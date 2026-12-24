/* GuruCode, première étape : une question, une réponse affichée au fil de
   l'eau. Tous les textes internes sont en UTF-8, convertis à l'affichage. */
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "json.h"
#include "reseau.h"
#include "texte.h"

long __stack = 32768;

static const char version[] __attribute__((used)) =
    "$VER: GuruCode 0.1 (24.12.2026)";

#define MODELE "HOTE/K,PORT/K/N,SANSREFLEXION/S,MESURE/S,QUESTION/F"
enum { A_HOTE, A_PORT, A_SANSREFLEXION, A_MESURE, A_QUESTION, A_NOMBRE };

static const char consignes[] =
    "Tu es GuruCode, un assistant qui travaille sur un Amiga sous AmigaOS 3.2. "
    "Réponds brièvement, dans la langue de l'utilisateur, en texte simple sans "
    "Markdown ni émoji.";

static APTR reserve;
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

/* Instants, en 1/50 s, pour MESURE. */
static LONG t_envoi, t_entete, t_reflexion, t_reponse, t_fin;

static LONG instant(void)
{
    struct DateStamp d;

    DateStamp(&d);
    return d.ds_Minute * 3000 + d.ds_Tick;
}

/* --- Ligne reçue, agrandie selon le besoin --- */

static char *tampon;
static ULONG tampon_taille;
#define LIGNE_MAX 262144UL

static BOOL agrandit(void)
{
    ULONG n = tampon_taille ? tampon_taille * 2 : 1024;
    char *t;

    if (n > LIGNE_MAX || !(t = AllocPooled(reserve, n))) return FALSE;
    if (tampon) {
        CopyMem(tampon, t, tampon_taille);
        FreePooled(reserve, tampon, tampon_taille);
    }
    tampon = t;
    tampon_taille = n;
    return TRUE;
}

/* 1 : une ligne dans `tampon` ; 0 : fin ; -1 : mémoire insuffisante. */
static int ligne_corps(void)
{
    ULONG n = 0;
    LONG c;

    for (;;) {
        c = reponse_octet();
        if (n + 1 >= tampon_taille && !agrandit()) return -1;
        if (c < 0 || c == '\n') break;
        if (c != '\r') tampon[n++] = c;
    }
    tampon[n] = 0;
    return c < 0 && !n ? 0 : 1;
}

/* --- Dialogue --- */

static void corps_requete(const char *question, BOOL reflexion)
{
    emet("{\"stream\":true,\"messages\":[{\"role\":\"system\",\"content\":\"");
    emet_json(consignes);
    emet("\"},{\"role\":\"user\",\"content\":\"");
    emet_json(question);
    emet("\"}]");
    if (!reflexion)
        emet(",\"reasoning_budget_tokens\":0,"
             "\"chat_template_kwargs\":{\"enable_thinking\":false}");
    emet("}");
}

static BOOL envoie(const char *hote, LONG port, const char *question, BOOL reflexion)
{
    LONG taille;

    compte_debut();
    corps_requete(question, reflexion);
    taille = compte_fin();

    emet("POST /v1/chat/completions HTTP/1.1\r\nHost: ");
    emet(hote);
    emet(":");
    emet_nombre(port);
    emet("\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: ");
    emet_nombre(taille);
    emet("\r\n\r\n");
    corps_requete(question, reflexion);
    return emet_fin();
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

/* Lit et affiche la réponse ; rend le code de retour du programme. */
static LONG recoit(void)
{
    enum { ATTENTE, REFLEXION, REPONSE } etat = ATTENTE;
    BOOL fini = FALSE, coupe = FALSE;
    LONG code = reponse_entete();
    int r;

    t_entete = instant();
    if (code < 0) return RETURN_FAIL;
    while ((r = ligne_corps()) > 0) {
        char *l = tampon, *choix, *delta, *t;

        if (code != 200) {
            erreur_serveur(l, code);
            return RETURN_FAIL;
        }
        if (strncmp(l, "data:", 5)) continue;
        l += 5;
        while (*l == ' ') l++;
        if (!strcmp(l, "[DONE]")) { fini = TRUE; break; }
        if (json_membre(l, "error")) {
            affiche("\n");
            erreur_serveur(l, 0);
            return RETURN_FAIL;
        }
        choix = json_element(json_membre(l, "choices"), 0);
        /* finish_reason d'abord : json_chaine modifie la ligne. */
        t = json_membre(choix, "finish_reason");
        if (t && !strncmp(t, "\"length\"", 8)) coupe = TRUE;
        delta = json_membre(choix, "delta");
        t = json_membre(delta, "reasoning_content");
        if (t && *t == '"' && etat == ATTENTE) {
            etat = REFLEXION;
            t_reflexion = instant();
            if (console) affiche("Réflexion…");
            Flush(Output());
        }
        t = json_chaine(json_membre(delta, "content"));
        if (t && *t) {
            if (etat == REFLEXION) commande("\r\x9B" "K");
            if (etat != REPONSE) t_reponse = instant();
            etat = REPONSE;
            affiche(t);
            Flush(Output());
        }
    }
    if (etat == REFLEXION) commande("\r\x9B" "K");
    if (etat == REPONSE) affiche("\n");
    if (r < 0) {
        affiche("Mémoire insuffisante pour lire la réponse.\n");
        return RETURN_FAIL;
    }
    if (reseau_erreur) return RETURN_FAIL;
    if (!fini) {
        affiche("La réponse s'est arrêtée avant la fin.\n");
        return RETURN_WARN;
    }
    if (coupe) {
        affiche("[Réponse coupée : contexte du modèle plein.]\n");
        return RETURN_WARN;
    }
    return RETURN_OK;
}

int main(void)
{
    LONG a[A_NOMBRE] = { 0 };
    struct RDArgs *ra;
    LONG retour = RETURN_FAIL, port;
    ULONG avant = AvailMem(MEMF_ANY);
    const char *hote;
    char *question;

    console = IsInteractive(Output());
    if (!(ra = ReadArgs((STRPTR)MODELE, a, NULL))) {
        PrintFault(IoErr(), (STRPTR)"GuruCode");
        return RETURN_ERROR;
    }
    if (!a[A_QUESTION] || !*(char *)a[A_QUESTION]) {
        affiche("Usage : GuruCode [HOTE adresse] [PORT n] [SANSREFLEXION] [MESURE] question\n");
        FreeArgs(ra);
        return RETURN_WARN;
    }
    hote = a[A_HOTE] ? (const char *)a[A_HOTE] : "127.0.0.1";
    port = a[A_PORT] ? *(LONG *)a[A_PORT] : 8081;

    if ((reserve = CreatePool(MEMF_ANY, 16384, 8192))
        && (question = AllocPooled(reserve, 2 * strlen((char *)a[A_QUESTION]) + 1))) {
        latin1_vers_utf8((char *)a[A_QUESTION], question);
        if (reseau_ouvre(hote, port)
            && envoie(hote, port, question, !a[A_SANSREFLEXION]))
        {
            t_envoi = instant();
            retour = recoit();
            t_fin = instant();
        }
        if (reseau_erreur) {
            affiche(reseau_erreur);
            affiche("\n");
            if (interrompu) retour = RETURN_WARN;
        }
        if (a[A_MESURE])
        {
            Printf("[%ld octets pris pendant l'execution, ligne : %ld]\n",
                   avant - AvailMem(MEMF_ANY), tampon_taille);
            Printf("[1/50 s : en-tete %ld, reflexion %ld, reponse %ld, fin %ld ; %ld lectures]\n",
                   t_entete - t_envoi, t_reflexion ? t_reflexion - t_envoi : -1,
                   t_reponse ? t_reponse - t_envoi : -1, t_fin - t_envoi, lectures);
        }
    } else affiche("Mémoire insuffisante.\n");

    reseau_ferme();
    if (reserve) DeletePool(reserve);
    FreeArgs(ra);
    return retour;
}
