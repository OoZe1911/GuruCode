/* GuruCode, troisième étape : un agent qui sait lire des fichiers.
   Tous les textes internes sont en UTF-8, convertis à l'affichage. */
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "commun.h"
#include "historique.h"
#include "json.h"
#include "outils.h"
#include "reseau.h"
#include "texte.h"

long __stack = 32768;

static const char version[] __attribute__((used)) =
    "$VER: GuruCode 0.3 (24.12.2026)";

#define MODELE_ARGS "HOTE/K,PORT/K/N,CONTEXTE/K/N,SANSREFLEXION/S,MESURE/S,QUESTION/F"
enum { A_HOTE, A_PORT, A_CONTEXTE, A_SANSREFLEXION, A_MESURE, A_QUESTION, A_NOMBRE };

static const char consignes[] =
    "Tu es GuruCode, un assistant qui travaille sur un Amiga sous AmigaOS 3.2. "
    "Réponds brièvement, dans la langue de l'utilisateur, en texte simple sans "
    "Markdown ni émoji. Tu disposes d'outils : sers-t'en pour vérifier plutôt "
    "que de supposer. Après une erreur, cherche une autre voie avant d'abandonner.";

static const char aide[] =
    "/nouveau  oublie la conversation\n"
    "/quitter  termine (ou Ctrl-\\)\n"
    "Ctrl-C interrompt une réponse.\n";

/* --- Réglages --- */

static const char *hote = "127.0.0.1";
static LONG port = 8081;
static LONG contexte;                       /* du modèle, en tokens */
static BOOL reflexion, mesure;

static struct tampon recu, reponse;         /* ligne reçue ; texte du modèle */

/* Outils demandés dans la réponse en cours. Ceux au-delà sont ignorés : le
   modèle, ne voyant pas leur résultat, les redemandera. */
#define APPELS_MAX 8
static struct { struct tampon arguments; short outil; } appels[APPELS_MAX];
static int appels_n;

/* --- Affichage --- */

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

/* Un tour du modèle : son texte, s'il y en a, et les outils qu'il demande.
   Rend le dernier message utilisé. */
static const struct message *emet_modele(const struct message *m)
{
    const struct message *dernier = m;

    emet(",{\"role\":\"assistant\",\"content\":\"");
    /* Plusieurs textes à la suite : une note d'oubli, puis la vraie réponse. */
    for (; m && m->role == MODELE; dernier = m, m = m->suivant) {
        if (dernier != m) emet("\\n");
        emet_json(m->texte);
    }
    emet("\"");
    if (m && m->role == APPEL) {
        const char *avant = ",\"tool_calls\":[";

        for (; m && m->role == APPEL; dernier = m, m = m->suivant) {
            emet(avant);
            emet("{\"type\":\"function\",\"id\":\"c");
            emet_nombre(m->numero);
            emet("\",\"function\":{\"name\":\"");
            emet(outil_nom(m->outil));
            emet("\",\"arguments\":\"");
            emet_json(m->texte);
            emet("\"}}");
            avant = ",";
        }
        emet("]");
    }
    emet("}");
    return dernier;
}

static void corps_requete(void)
{
    const struct message *m;

    emet("{\"stream\":true,\"stream_options\":{\"include_usage\":true}"
         ",\"messages\":[{\"role\":\"system\",\"content\":\"");
    emet_json(consignes);
    emet("\"}");
    for (m = hist_premier(); m; m = m->suivant) {
        if (m->role == UTILISATEUR) {
            emet(",{\"role\":\"user\",\"content\":\"");
            emet_json(m->texte);
            emet("\"}");
        } else if (m->role == RESULTAT) {
            emet(",{\"role\":\"tool\",\"tool_call_id\":\"c");
            emet_nombre(m->numero);
            emet("\",\"content\":\"");
            emet_json(m->texte);
            emet("\"}");
        } else m = emet_modele(m);
    }
    emet("],\"tools\":");
    emet(outils_json);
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

/* Morceaux d'appels d'outils. On part du dernier : décoder une chaîne rend
   illisible ce qui la suit dans le tableau. */
static BOOL recoit_appels(char *tableau)
{
    int i = 0;

    while (json_element(tableau, i)) i++;
    while (i--) {
        char *e = json_element(tableau, i), *f = json_membre(e, "function");
        LONG n = nombre(json_membre(e, "index"));
        char *nom = json_membre(f, "name"), *t = json_membre(f, "arguments");

        if (n < 0 || n >= APPELS_MAX) continue;
        while (appels_n <= n) {
            appels[appels_n].arguments.n = 0;
            appels[appels_n++].outil = OUTIL_INCONNU;
        }
        t = json_chaine(t);
        if ((nom = json_chaine(nom)) && *nom) appels[n].outil = outil_numero(nom);
        if (t && !tampon_texte(&appels[n].arguments, t)) return FALSE;
    }
    return TRUE;
}

/* Lit la réponse, l'affiche et la range dans `reponse` et `appels`. TRUE si complète. */
static BOOL recoit(void)
{
    enum { ATTENTE, REFLEXION, REPONSE } etat = ATTENTE;
    BOOL fini = FALSE, coupe = FALSE;
    LONG code = reponse_entete();
    int r;

    if (code < 0) return FALSE;
    while ((r = ligne_corps()) > 0) {
        char *l = recu.t, *choix, *delta, *t, *outils;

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
        outils = json_membre(delta, "tool_calls");
        t = json_membre(delta, "content");
        if (outils && !recoit_appels(outils)) { r = -1; break; }
        t = json_chaine(t);
        if (t && *t) {
            if (etat == REFLEXION) attente(FALSE);
            etat = REPONSE;
            affiche(t);
            Flush(Output());
            if (!tampon_texte(&reponse, t)) { r = -1; break; }
        }
    }
    if (etat == REFLEXION) attente(FALSE);
    if (etat == REPONSE) affiche("\n");
    if (r < 0) affiche("Mémoire insuffisante pour lire la réponse.\n");
    else if (reseau_erreur) return FALSE;
    else if (!fini) affiche("La réponse s'est arrêtée avant la fin.\n");
    else if (coupe) affiche("[Réponse coupée : contexte du modèle plein.]\n");
    else if (etat != REPONSE && !appels_n) affiche("[Réponse vide.]\n");
    else return TRUE;
    return FALSE;
}

/* --- Conversation --- */

/* Tokens pour 1000 octets : prudent au départ, puis mesuré à chaque réponse. */
static ULONG densite = 350;

#define FIXE (sizeof consignes + outils_json_taille)
#define OCTETS_ENVOYES (hist_octets() + FIXE)

/* Le serveur relit tout ce qui suit un oubli : on oublie donc rarement, mais
   d'un coup, en passant des trois quarts du contexte à la moitié de cela. */
static void fait_de_la_place(void)
{
    ULONG plein = contexte * 3 / 4, cible;
    int n;

    if (OCTETS_ENVOYES * densite / 1000 <= plein) return;
    cible = plein / 2 * 1000 / densite;
    cible = cible > FIXE ? cible - FIXE : 0;
    if ((n = hist_oublie(cible))) {
        affiche("[Contexte du modèle presque plein : ");
        Printf("%ld", (LONG)n);
        affiche(" messages anciens oubliés.]\n");
    }
}

/* Envoie la conversation et reçoit un tour du modèle. TRUE si complet. */
static BOOL tour(void)
{
    LONG debut = instant();
    ULONG octets;
    BOOL ok;

    fait_de_la_place();
    octets = OCTETS_ENVOYES;
    tokens_demande = tokens_lus = 0;
    reponse.n = 0;
    appels_n = 0;
    ok = reseau_ouvre(hote, port) && envoie() && recoit();
    reseau_ferme();
    if (reseau_erreur) {
        affiche(reseau_erreur);
        affiche("\n");
    }
    if (tokens_demande) densite = tokens_demande * 1000 / octets + 1;
    if (mesure)
        Printf("[%ld/50 s ; %ld tokens envoyes sur %ld, %ld relus ; memoire %ld, maximum %ld]\n",
               instant() - debut, tokens_demande, contexte, tokens_lus, pris, pris_max);
    return ok;
}

/* Range les appels, puis exécute chacun. Chaque appel doit avoir son résultat,
   même après un Ctrl-C. FALSE s'il faut s'arrêter là. */
static BOOL travaille(void)
{
    static struct tampon resultat;
    static short numero;
    short premier = numero;
    struct message *m;
    BOOL suite = TRUE;
    int i;

    for (i = 0; i < appels_n; i++) {
        struct tampon *a = &appels[i].arguments;

        /* Un argument mal formé ferait refuser toute la conversation. */
        if (!json_complet(a->n ? a->t : "")) {
            a->n = 0;
            if (!tampon_texte(a, "{}")) return FALSE;
        }
        if (!(m = hist_ajoute(APPEL, a->t))) goto plein;
        m->outil = appels[i].outil;
        m->numero = numero++;
    }
    for (i = 0; i < appels_n; i++) {
        const char *t = "Interrompu par l'utilisateur.";

        if (suite) {
            resultat.n = 0;
            t = outil_execute(appels[i].outil, appels[i].arguments.t, &resultat)
                ? resultat.t : "Erreur : mémoire insuffisante sur l'Amiga.";
            if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
                affiche("Interrompu.\n");
                interrompu = TRUE;
                suite = FALSE;
            }
        }
        if (!(m = hist_ajoute(RESULTAT, t))
            && !(m = hist_ajoute(RESULTAT, "Erreur : mémoire insuffisante."))) goto plein;
        m->numero = premier + i;
    }
    return suite;

plein:
    /* Pas d'appel sans résultat : on retire tout ce tour. */
    while ((m = hist_dernier()) && (m->role == APPEL || m->role == RESULTAT)
           && m->numero >= premier)
        hist_retire_dernier();
    affiche("Mémoire insuffisante pour continuer.\n");
    return FALSE;
}

/* Une demande en UTF-8, puis autant de tours que le modèle demande d'outils ;
   rend un code de retour AmigaDOS. */
static LONG echange(const char *question)
{
    struct message *m;
    BOOL ok;

    SetSignal(0, SIGBREAKF_CTRL_C);         /* un Ctrl-C tapé avant ne compte pas */
    interrompu = FALSE;
    if (!hist_ajoute(UTILISATEUR, question)) {
        affiche("Mémoire insuffisante pour cette demande.\n");
        return RETURN_FAIL;
    }
    do {
        ok = tour();
        /* Un texte interrompu reste utile, un appel d'outil non. */
        if (reponse.n && !hist_ajoute(MODELE, reponse.t)) {
            affiche("Mémoire insuffisante : cette réponse ne sera pas retenue.\n");
            ok = FALSE;
        }
    } while (ok && appels_n && (ok = travaille()));

    /* Une demande restée sans aucune suite n'est pas gardée. */
    if ((m = hist_dernier()) && m->role == UTILISATEUR) hist_retire_dernier();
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

    affiche("GuruCode 0.3, contexte de ");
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
            outils_plafond(contexte);
            retour = a[A_QUESTION] && *(char *)a[A_QUESTION]
                   ? demande((char *)a[A_QUESTION]) : conversation();
        }
        DeletePool(reserve);
    }
    FreeArgs(ra);
    return retour;
}
