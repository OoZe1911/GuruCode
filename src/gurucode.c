/* GuruCode, deuxième étape : une conversation suivie avec le modèle.
   Tous les textes internes sont en UTF-8, convertis à l'affichage. */
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "historique.h"
#include "json.h"
#include "reseau.h"
#include "texte.h"

long __stack = 32768;

static const char version[] __attribute__((used)) =
    "$VER: GuruCode 0.2 (24.12.2026)";

#define MODELE_ARGS "HOTE/K,PORT/K/N,CONTEXTE/K/N,SANSREFLEXION/S,MESURE/S,QUESTION/F"
enum { A_HOTE, A_PORT, A_CONTEXTE, A_SANSREFLEXION, A_MESURE, A_QUESTION, A_NOMBRE };

static const char consignes[] =
    "Tu es GuruCode, un assistant qui travaille sur un Amiga sous AmigaOS 3.2. "
    "Réponds brièvement, dans la langue de l'utilisateur, en texte simple sans "
    "Markdown ni émoji.";

static const char aide[] =
    "/nouveau  oublie la conversation\n"
    "/quitter  termine (ou Ctrl-\\)\n"
    "Ctrl-C interrompt une réponse.\n";

/* --- Réglages --- */

static const char *hote = "127.0.0.1";
static LONG port = 8081;
static LONG contexte;                       /* du modèle, en tokens */
static BOOL reflexion, mesure;

/* --- Mémoire --- */

static APTR reserve;
static ULONG pris, pris_max;

void *memoire_prend(unsigned long n)
{
    void *p = AllocPooled(reserve, n);

    if (p && (pris += n) > pris_max) pris_max = pris;
    return p;
}

void memoire_rend(void *p, unsigned long n)
{
    FreePooled(reserve, p, n);
    pris -= n;
}

/* Texte qui grandit selon le besoin, gardé d'un usage à l'autre. */
struct tampon { char *t; ULONG n, taille; };
#define TAMPON_MAX 262144UL

static struct tampon recu, reponse;         /* ligne reçue ; réponse du modèle */

static BOOL tampon_ajoute(struct tampon *b, char c)
{
    if (b->n + 1 >= b->taille) {
        ULONG taille = b->taille ? b->taille * 2 : 1024;
        char *t;

        if (taille > TAMPON_MAX || !(t = memoire_prend(taille))) return FALSE;
        if (b->t) {
            CopyMem(b->t, t, b->taille);
            memoire_rend(b->t, b->taille);
        }
        b->t = t;
        b->taille = taille;
    }
    b->t[b->n++] = c;
    b->t[b->n] = 0;
    return TRUE;
}

/* --- Affichage --- */

static struct utf8 ecran;
static BOOL console;                        /* sortie vers une fenêtre */

static void affiche(const char *p)
{
    BPTR s = Output();

    while (*p) FPuts(s, (STRPTR)utf8_vers_latin1(&ecran, *p++));
}

/* Séquence de la console : hors conversion, et jamais dans un fichier. */
static void commande(const char *p)
{
    if (console) FPuts(Output(), (STRPTR)p);
}

static void attente(BOOL debut)
{
    if (!console) return;
    if (debut) affiche("Réflexion…");
    else commande("\r\x9B" "K");
    Flush(Output());
}

static LONG instant(void)                   /* en 1/50 s */
{
    struct DateStamp d;

    DateStamp(&d);
    return d.ds_Minute * 3000 + d.ds_Tick;
}

/* --- Requête --- */

static void corps_requete(void)
{
    const struct message *m;

    emet("{\"stream\":true,\"stream_options\":{\"include_usage\":true}"
         ",\"messages\":[{\"role\":\"system\",\"content\":\"");
    emet_json(consignes);
    emet("\"}");
    for (m = hist_premier(); m; m = m->suivant) {
        emet(m->role == UTILISATEUR ? ",{\"role\":\"user\",\"content\":\""
                                    : ",{\"role\":\"assistant\",\"content\":\"");
        emet_json(m->texte);
        emet("\"}");
    }
    emet("]");
    if (!reflexion)
        emet(",\"reasoning_budget_tokens\":0,"
             "\"chat_template_kwargs\":{\"enable_thinking\":false}");
    emet("}");
}

static void entete_requete(const char *debut)
{
    emet(debut);
    emet(" HTTP/1.1\r\nHost: ");
    emet(hote);
    emet(":");
    emet_nombre(port);
    emet("\r\nConnection: close\r\n");
}

static BOOL envoie(void)
{
    LONG taille;

    compte_debut();
    corps_requete();
    taille = compte_fin();

    entete_requete("POST /v1/chat/completions");
    emet("Content-Type: application/json\r\nContent-Length: ");
    emet_nombre(taille);
    emet("\r\n\r\n");
    corps_requete();
    return emet_fin();
}

/* Taille du contexte annoncée par le serveur, 0 si inconnue. La réponse fait
   une vingtaine de Ko : on la parcourt sans la garder. */
static LONG demande_contexte(void)
{
    static const char cle[] = "\"n_ctx\":";
    LONG c, n = 0;
    int i = 0;

    if (reseau_ouvre(hote, port)) {
        entete_requete("GET /props");
        emet("\r\n");
        if (emet_fin() && reponse_entete() == 200) {
            while (cle[i] && (c = reponse_octet()) >= 0)
                i = c == cle[i] ? i + 1 : c == cle[0];
            if (!cle[i])
                while ((c = reponse_octet()) == ' ' || (c >= '0' && c <= '9'))
                    if (c != ' ') n = n * 10 + c - '0';
        }
    }
    reseau_ferme();
    return n;
}

/* --- Réponse --- */

/* 1 : une ligne dans `recu` ; 0 : fin ; -1 : mémoire insuffisante. */
static int ligne_corps(void)
{
    LONG c;

    recu.n = 0;
    while ((c = reponse_octet()) >= 0 && c != '\n')
        if (c != '\r' && !tampon_ajoute(&recu, c)) return -1;
    if (recu.n) return 1;
    if (c < 0) return 0;
    if (!tampon_ajoute(&recu, 0)) return -1;    /* ligne vide */
    return 1;
}

static void erreur_serveur(char *json, LONG code)
{
    char *m = json_chaine(json_membre(json_membre(json, "error"), "message"));

    affiche("Le serveur a refusé la demande");
    if (code) Printf(" (%ld)", code);
    affiche(" : ");
    affiche(m ? m : "raison inconnue");
    affiche("\n");
}

static LONG nombre(char *json) { return json ? atol(json) : 0; }

static LONG tokens_demande, tokens_lus;     /* envoyés ; relus par le serveur */

/* Lit la réponse, l'affiche et la range dans `reponse`. TRUE si complète. */
static BOOL recoit(void)
{
    enum { ATTENTE, REFLEXION, REPONSE } etat = ATTENTE;
    BOOL fini = FALSE, coupe = FALSE;
    LONG code = reponse_entete();
    int r;

    if (code < 0) return FALSE;
    while ((r = ligne_corps()) > 0) {
        char *l = recu.t, *choix, *delta, *t;

        if (code != 200) {
            erreur_serveur(l, code);
            return FALSE;
        }
        if (strncmp(l, "data:", 5)) continue;
        l += 5;
        while (*l == ' ') l++;
        if (!strcmp(l, "[DONE]")) { fini = TRUE; break; }
        if (json_membre(l, "error")) {
            if (etat == REFLEXION) attente(FALSE);
            else if (etat == REPONSE) affiche("\n");
            erreur_serveur(l, 0);
            return FALSE;
        }
        /* Les nombres d'abord : json_chaine modifie la ligne. */
        if ((t = json_membre(l, "usage")) && *t == '{')
            tokens_demande = nombre(json_membre(t, "prompt_tokens"));
        if ((t = json_membre(l, "timings")) && *t == '{')
            tokens_lus = nombre(json_membre(t, "prompt_n"));
        choix = json_element(json_membre(l, "choices"), 0);
        t = json_membre(choix, "finish_reason");
        if (t && !strncmp(t, "\"length\"", 8)) coupe = TRUE;
        delta = json_membre(choix, "delta");
        t = json_membre(delta, "reasoning_content");
        if (t && *t == '"' && etat == ATTENTE) {
            etat = REFLEXION;
            attente(TRUE);
        }
        t = json_chaine(json_membre(delta, "content"));
        if (t && *t) {
            if (etat == REFLEXION) attente(FALSE);
            etat = REPONSE;
            affiche(t);
            Flush(Output());
            while (*t)
                if (!tampon_ajoute(&reponse, *t++)) { r = -1; break; }
            if (r < 0) break;
        }
    }
    if (etat == REFLEXION) attente(FALSE);
    if (etat == REPONSE) affiche("\n");
    if (r < 0) affiche("Mémoire insuffisante pour lire la réponse.\n");
    else if (reseau_erreur) return FALSE;
    else if (!fini) affiche("La réponse s'est arrêtée avant la fin.\n");
    else if (coupe) affiche("[Réponse coupée : contexte du modèle plein.]\n");
    else if (etat != REPONSE) affiche("[Réponse vide.]\n");
    else return TRUE;
    return FALSE;
}

/* --- Conversation --- */

/* Tokens pour 1000 octets : prudent au départ, puis mesuré à chaque réponse. */
static ULONG densite = 350;

#define OCTETS_ENVOYES (hist_octets() + sizeof consignes)

/* Le serveur relit tout ce qui suit un oubli : on oublie donc rarement, mais
   d'un coup, en passant des trois quarts du contexte à la moitié de cela. */
static void fait_de_la_place(void)
{
    ULONG plein = contexte * 3 / 4, cible;
    int n;

    if (OCTETS_ENVOYES * densite / 1000 <= plein) return;
    cible = plein / 2 * 1000 / densite;
    cible = cible > sizeof consignes ? cible - sizeof consignes : 0;
    if ((n = hist_oublie(cible))) {
        affiche("[Contexte du modèle presque plein : ");
        Printf("%ld", (LONG)n);
        affiche(" messages anciens oubliés.]\n");
    }
}

/* Une demande en UTF-8 et sa réponse ; rend un code de retour AmigaDOS. */
static LONG echange(const char *question)
{
    LONG debut = instant();
    ULONG octets;
    BOOL ok;

    SetSignal(0, SIGBREAKF_CTRL_C);         /* un Ctrl-C tapé avant ne compte pas */
    if (!hist_ajoute(UTILISATEUR, question)) {
        affiche("Mémoire insuffisante pour cette demande.\n");
        return RETURN_FAIL;
    }
    fait_de_la_place();
    octets = OCTETS_ENVOYES;
    tokens_demande = tokens_lus = 0;
    reponse.n = 0;
    ok = reseau_ouvre(hote, port) && envoie() && recoit();
    reseau_ferme();
    if (reseau_erreur) {
        affiche(reseau_erreur);
        affiche("\n");
    }
    if (tokens_demande) densite = tokens_demande * 1000 / octets + 1;

    /* Une réponse interrompue reste utile ; une demande sans réponse, non. */
    if (!reponse.n) hist_retire_dernier();
    else if (!hist_ajoute(MODELE, reponse.t)) {
        affiche("Mémoire insuffisante : cet échange ne sera pas retenu.\n");
        hist_retire_dernier();
    }
    if (mesure)
        Printf("[%ld/50 s ; %ld tokens envoyes sur %ld, %ld relus ; memoire %ld, maximum %ld]\n",
               instant() - debut, tokens_demande, contexte, tokens_lus, pris, pris_max);
    return ok ? RETURN_OK : interrompu ? RETURN_WARN : RETURN_FAIL;
}

/* Convertit la saisie et lance l'échange. */
static LONG demande(const char *latin1)
{
    ULONG n = 2 * strlen(latin1) + 1;
    char *q = memoire_prend(n);
    LONG retour;

    if (!q) {
        affiche("Mémoire insuffisante pour cette demande.\n");
        return RETURN_FAIL;
    }
    latin1_vers_utf8(latin1, q);
    retour = echange(q);
    memoire_rend(q, n);
    return retour;
}

static LONG conversation(void)
{
    static char saisie[1024];
    BOOL clavier = IsInteractive(Input());
    LONG retour = RETURN_OK;

    affiche("GuruCode 0.2, contexte de ");
    Printf("%ld", contexte);
    affiche(" tokens. /aide pour les commandes.\n");
    for (;;) {
        char *s = saisie;
        LONG n;

        affiche("> ");
        Flush(Output());
        if (!FGets(Input(), (STRPTR)saisie, sizeof saisie - 1)) break;
        n = strlen(s);
        while (n && (s[n - 1] == '\n' || s[n - 1] == ' ')) s[--n] = 0;
        while (*s == ' ') s++;
        if (!clavier) Printf("%s\n", (LONG)s);  /* questions lues dans un fichier */
        if (!*s) continue;
        if (*s != '/') retour = demande(s);
        else if (!strcmp(s, "/quitter")) return retour;
        else if (!strcmp(s, "/nouveau")) {
            hist_vide();
            affiche("Conversation oubliée.\n");
        } else affiche(aide);
    }
    affiche("\n");
    return retour;
}

int main(void)
{
    LONG a[A_NOMBRE] = { 0 };
    struct RDArgs *ra;
    LONG retour = RETURN_FAIL;

    console = IsInteractive(Output());
    if (!(ra = ReadArgs((STRPTR)MODELE_ARGS, a, NULL))) {
        PrintFault(IoErr(), (STRPTR)"GuruCode");
        return RETURN_ERROR;
    }
    if (a[A_HOTE]) hote = (const char *)a[A_HOTE];
    if (a[A_PORT]) port = *(LONG *)a[A_PORT];
    reflexion = !a[A_SANSREFLEXION];
    mesure = a[A_MESURE] != 0;

    if (!(reserve = CreatePool(MEMF_ANY, 16384, 8192)))
        affiche("Mémoire insuffisante.\n");
    else {
        contexte = demande_contexte();
        if (reseau_erreur && !contexte) {
            affiche(reseau_erreur);
            affiche("\n");
        } else {
            if (!contexte) contexte = 8192;     /* serveur sans /props */
            if (a[A_CONTEXTE] && *(LONG *)a[A_CONTEXTE] > 0
                && *(LONG *)a[A_CONTEXTE] < contexte)
                contexte = *(LONG *)a[A_CONTEXTE];
            retour = a[A_QUESTION] && *(char *)a[A_QUESTION]
                   ? demande((char *)a[A_QUESTION]) : conversation();
        }
        DeletePool(reserve);
    }
    FreeArgs(ra);
    return retour;
}
