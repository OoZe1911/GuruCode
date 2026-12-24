#include <string.h>
#include <stdlib.h>
#include <exec/types.h>
#include <dos/dos.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <proto/exec.h>
#include <proto/bsdsocket.h>
#include "reseau.h"

struct Library *SocketBase;
const char *reseau_erreur;
BOOL interrompu;
LONG lectures;

static LONG prise = -1;

static char sortie[1024];
static LONG sortie_n, compte;
static BOOL compte_seul;

static unsigned char entree[4096];
static LONG entree_n, entree_i;
static BOOL fragmente;
static LONG reste;                          /* of the chunk or of the body; -1: unknown */

/* A Ctrl-C wakes up the network call without consuming the signal. */
static BOOL echec(const char *message)
{
    if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
        interrompu = TRUE;
        message = "Interrupted.";
    }
    if (!reseau_erreur) reseau_erreur = message;
    return FALSE;
}

BOOL reseau_ouvre(const char *hote, LONG port)
{
    struct sockaddr_in a;

    reseau_erreur = NULL;
    interrompu = FALSE;
    sortie_n = entree_n = entree_i = 0;
    compte_seul = FALSE;
    if (!SocketBase && !(SocketBase = OpenLibrary("bsdsocket.library", 4)))
        return echec("No bsdsocket.library: the network is not running.");

    memset(&a, 0, sizeof a);
    a.sin_len = sizeof a;
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = inet_addr((STRPTR)hote);
    if (a.sin_addr.s_addr == INADDR_NONE) {
        struct hostent *h = gethostbyname((STRPTR)hote);
        if (!h) return echec("Server name not found.");
        memcpy(&a.sin_addr, h->h_addr_list[0], sizeof a.sin_addr);
    }
    if ((prise = socket(AF_INET, SOCK_STREAM, 0)) < 0)
        return echec("Cannot create a connection.");
    if (connect(prise, (struct sockaddr *)&a, sizeof a) < 0)
        return echec("The server does not answer: is it running?");
    return TRUE;
}

void reseau_ferme(void)
{
    if (prise >= 0) CloseSocket(prise);
    prise = -1;
    if (SocketBase) CloseLibrary(SocketBase);
    SocketBase = NULL;
}

/* --- Sending --- */

static void vide(void)
{
    LONG i = 0, n;

    while (i < sortie_n && !reseau_erreur) {
        n = send(prise, sortie + i, sortie_n - i, 0);
        if (n <= 0) echec("The server broke off while sending.");
        else i += n;
    }
    sortie_n = 0;
}

static void emet_octet(char c)
{
    if (compte_seul) { compte++; return; }
    if (sortie_n == sizeof sortie) vide();
    sortie[sortie_n++] = c;
}

void compte_debut(void) { compte_seul = TRUE; compte = 0; }
LONG compte_fin(void) { compte_seul = FALSE; return compte; }

void emet(const char *p) { while (*p) emet_octet(*p++); }

void emet_nombre(LONG n)
{
    char t[12], *p = t + sizeof t - 1;

    *p = 0;
    do *--p = '0' + n % 10; while (n /= 10);
    emet(p);
}

void emet_json(const char *p)
{
    static const char hexa[] = "0123456789abcdef";
    unsigned char c;

    while ((c = *p++)) {
        if (c == '"' || c == '\\') { emet_octet('\\'); emet_octet(c); }
        else if (c == '\n') emet("\\n");
        else if (c < 0x20) {
            emet("\\u00");
            emet_octet(hexa[c >> 4]);
            emet_octet(hexa[c & 15]);
        } else emet_octet(c);
    }
}

BOOL emet_fin(void) { vide(); return !reseau_erreur; }

/* --- Receiving --- */

static LONG octet(void)
{
    if (entree_i == entree_n) {
        if (reseau_erreur) return -1;
        entree_i = 0;
        entree_n = recv(prise, entree, sizeof entree, 0);
        lectures++;
        if (entree_n <= 0) {
            if (entree_n < 0) echec("Connection lost while receiving.");
            entree_n = 0;
            return -1;
        }
        /* The signal may come while data is already available. */
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) {
            echec(NULL);
            entree_n = 0;
            return -1;
        }
    }
    return entree[entree_i++];
}

/* Line without its ending, cut to `max`; FALSE if the connection is lost. */
static BOOL ligne(char *s, LONG max)
{
    LONG n = 0, c;

    while ((c = octet()) != '\n') {
        if (c < 0) return echec("Incomplete answer from the server.");
        if (c != '\r' && n < max - 1) s[n++] = c;
    }
    s[n] = 0;
    return TRUE;
}

/* Value of the header if `l` has this name (given in lower case), or NULL. */
static const char *entete(const char *l, const char *nom)
{
    for (; *nom; l++, nom++)
        if ((*l >= 'A' && *l <= 'Z' ? *l + 32 : *l) != *nom) return NULL;
    while (*l == ' ') l++;
    return l;
}

LONG reponse_entete(void)
{
    char l[256];
    const char *v;
    LONG code;

    fragmente = FALSE;
    reste = -1;
    if (!ligne(l, sizeof l)) return -1;
    if (strncmp(l, "HTTP/1.", 7) || strlen(l) < 12) {
        echec("This server does not speak HTTP.");
        return -1;
    }
    code = atol(l + 9);
    for (;;) {
        if (!ligne(l, sizeof l)) return -1;
        if (!*l) break;
        if ((v = entete(l, "content-length:"))) reste = atol(v);
        else if ((v = entete(l, "transfer-encoding:")) && entete(v, "chunked"))
            fragmente = TRUE;
    }
    if (fragmente) reste = 0;
    return code;
}

LONG reponse_octet(void)
{
    LONG c;

    if (fragmente && reste == 0) {
        char l[32];

        if (!ligne(l, sizeof l)) return -1;
        if (!*l && !ligne(l, sizeof l)) return -1;  /* end of the previous chunk */
        reste = strtol(l, NULL, 16);
        if (reste <= 0) {
            fragmente = FALSE;
            reste = 0;
            return -1;
        }
    }
    if (reste == 0) return -1;
    if ((c = octet()) < 0) {
        if (reste > 0) echec("Incomplete answer from the server.");
        return -1;
    }
    if (reste > 0) reste--;
    return c;
}
