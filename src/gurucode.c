/* GuruCode, a small coding agent for AmigaOS.
   All internal text is UTF-8, converted when displayed. */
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
    "$VER: GuruCode 0.4 (24.12.2026)";

#define MODELE_ARGS "HOST/K,PORT/K/N,CONTEXT/K/N,NOTHINK/S,STATS/S,PROMPT/F"
enum { A_HOST, A_PORT, A_CONTEXT, A_NOTHINK, A_STATS, A_PROMPT, A_NOMBRE };

static const char consignes[] =
    "You are GuruCode, an assistant working on an Amiga running AmigaOS 3.2. "
    "Always answer in the language the user writes in. Be brief and use plain "
    "text, without Markdown or emoji. You have tools: use them to check rather "
    "than guess. After an error, try another way before giving up.";

static const char aide[] =
    "/new   start a new conversation\n"
    "/quit  leave GuruCode (or Ctrl-\\)\n"
    "/help  show this list\n"
    "Ctrl-C interrupts an answer.\n";

/* --- Settings --- */

static const char *hote = "127.0.0.1";
static LONG port = 8081;
static LONG contexte;                       /* of the model, in tokens */
static BOOL reflexion, mesure;

static struct tampon recu, reponse;         /* received line; text from the model */

/* Tools called in the current answer. Any beyond this are ignored: seeing no
   result for them, the model will ask again. */
#define APPELS_MAX 8
static struct { struct tampon arguments; short outil; } appels[APPELS_MAX];
static int appels_n;

/* --- Display --- */

static void attente(BOOL debut)
{
    if (!console) return;
    if (debut) affiche("Thinking...");
    else commande("\r\x9B" "K");
    Flush(Output());
}

static LONG instant(void)                   /* in 1/50 s */
{
    struct DateStamp d;

    DateStamp(&d);
    return d.ds_Minute * 3000 + d.ds_Tick;
}

/* --- Request --- */

/* One turn of the model: its text, if any, and the tools it calls. Returns the
   last message used. */
static const struct message *emet_modele(const struct message *m)
{
    const struct message *dernier = m;

    emet(",{\"role\":\"assistant\",\"content\":\"");
    /* Several texts in a row: a note about forgotten messages, then the answer. */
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

/* Context size announced by the server, 0 if unknown. The reply is about 20 KB:
   we scan it without keeping it. */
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

/* --- Answer --- */

/* 1: a line in `recu`; 0: end; -1: out of memory. */
static int ligne_corps(void)
{
    LONG c;

    recu.n = 0;
    while ((c = reponse_octet()) >= 0 && c != '\n')
        if (c != '\r' && !tampon_ajoute(&recu, c)) return -1;
    if (recu.n) return 1;
    if (c < 0) return 0;
    if (!tampon_ajoute(&recu, 0)) return -1;    /* empty line */
    return 1;
}

static void erreur_serveur(char *json, LONG code)
{
    char *m = json_chaine(json_membre(json_membre(json, "error"), "message"));

    affiche("The server refused the request");
    if (code) Printf(" (%ld)", code);
    affiche(": ");
    affiche(m ? m : "unknown reason");
    affiche("\n");
}

static LONG nombre(char *json) { return json ? atol(json) : 0; }

static LONG tokens_demande, tokens_lus;     /* sent; actually processed by the server */

/* Fragments of tool calls. We start from the last one: decoding a string makes
   whatever follows it in the array unreadable. */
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

/* Reads the answer, displays it and stores it in `reponse` and `appels`. TRUE
   if complete. */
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
        /* Numbers first: json_chaine modifies the line. */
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
    if (r < 0) affiche("Not enough memory to read the answer.\n");
    else if (reseau_erreur) return FALSE;
    else if (!fini) affiche("The answer stopped before its end.\n");
    else if (coupe) affiche("[Answer cut short: the model's context is full.]\n");
    else if (etat != REPONSE && !appels_n) affiche("[Empty answer.]\n");
    else return TRUE;
    return FALSE;
}

/* --- Conversation --- */

/* Tokens per 1000 bytes: cautious at first, then measured on every answer. */
static ULONG densite = 350;

#define FIXE (sizeof consignes + outils_json_taille)
#define OCTETS_ENVOYES (hist_octets() + FIXE)

/* The server processes again everything after a cut. So we forget rarely but in
   bulk, going from three quarters of the context down to half of that. */
static void fait_de_la_place(void)
{
    ULONG plein = contexte * 3 / 4, cible;
    int n;

    if (OCTETS_ENVOYES * densite / 1000 <= plein) return;
    cible = plein / 2 * 1000 / densite;
    cible = cible > FIXE ? cible - FIXE : 0;
    if ((n = hist_oublie(cible))) {
        affiche("[Model context almost full: ");
        Printf("%ld", (LONG)n);
        affiche(" older messages forgotten.]\n");
    }
}

/* Sends the conversation and receives one turn of the model. TRUE if complete. */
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
        Printf("[%ld/50 s; %ld of %ld tokens sent, %ld processed; memory %ld, peak %ld]\n",
               instant() - debut, tokens_demande, contexte, tokens_lus, pris, pris_max);
    return ok;
}

/* Stores the calls, then runs each one. Every call must have its result, even
   after a Ctrl-C. FALSE if we must stop here. */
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

        /* A malformed argument would get the whole conversation refused. */
        if (!json_complet(a->n ? a->t : "")) {
            a->n = 0;
            if (!tampon_texte(a, "{}")) return FALSE;
        }
        if (!(m = hist_ajoute(APPEL, a->t))) goto plein;
        m->outil = appels[i].outil;
        m->numero = numero++;
    }
    for (i = 0; i < appels_n; i++) {
        const char *t = "Interrupted by the user.";

        if (suite) {
            resultat.n = 0;
            t = outil_execute(appels[i].outil, appels[i].arguments.t, &resultat)
                ? resultat.t : "Error: not enough memory on the Amiga.";
            if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
                affiche("Interrupted.\n");
                interrompu = TRUE;
                suite = FALSE;
            }
        }
        if (!(m = hist_ajoute(RESULTAT, t))
            && !(m = hist_ajoute(RESULTAT, "Error: not enough memory."))) goto plein;
        m->numero = premier + i;
    }
    return suite;

plein:
    /* No call without a result: remove this whole turn. */
    while ((m = hist_dernier()) && (m->role == APPEL || m->role == RESULTAT)
           && m->numero >= premier)
        hist_retire_dernier();
    affiche("Not enough memory to continue.\n");
    return FALSE;
}

/* One request in UTF-8, then as many turns as the model needs tools; returns an
   AmigaDOS return code. */
static LONG echange(const char *question)
{
    struct message *m;
    BOOL ok;

    SetSignal(0, SIGBREAKF_CTRL_C);         /* a Ctrl-C typed earlier does not count */
    interrompu = FALSE;
    if (!hist_ajoute(UTILISATEUR, question)) {
        affiche("Not enough memory for this request.\n");
        return RETURN_FAIL;
    }
    do {
        ok = tour();
        /* An interrupted text is still useful, a tool call is not. */
        if (reponse.n && !hist_ajoute(MODELE, reponse.t)) {
            affiche("Not enough memory: this answer will not be remembered.\n");
            ok = FALSE;
        }
    } while (ok && appels_n && (ok = travaille()));

    /* A request that got no answer at all is not kept. */
    if ((m = hist_dernier()) && m->role == UTILISATEUR) hist_retire_dernier();
    return ok ? RETURN_OK : interrompu ? RETURN_WARN : RETURN_FAIL;
}

/* Converts the input and starts the exchange. */
static LONG demande(const char *latin1)
{
    ULONG n = 2 * strlen(latin1) + 1;
    char *q = memoire_prend(n);
    LONG retour;

    if (!q) {
        affiche("Not enough memory for this request.\n");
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

    affiche("GuruCode 0.4, ");
    Printf("%ld", contexte);
    affiche(" token context. Type /help for commands.\n");
    for (;;) {
        char *s = saisie;
        LONG n;

        affiche("> ");
        Flush(Output());
        if (!FGets(Input(), (STRPTR)saisie, sizeof saisie - 1)) break;
        n = strlen(s);
        while (n && (s[n - 1] == '\n' || s[n - 1] == ' ')) s[--n] = 0;
        while (*s == ' ') s++;
        if (!clavier) Printf("%s\n", (LONG)s);  /* questions read from a file */
        if (!*s) continue;
        if (*s != '/') retour = demande(s);
        else if (!strcmp(s, "/quit")) return retour;
        else if (!strcmp(s, "/new")) {
            hist_vide();
            affiche("New conversation.\n");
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
    if (a[A_HOST]) hote = (const char *)a[A_HOST];
    if (a[A_PORT]) port = *(LONG *)a[A_PORT];
    reflexion = !a[A_NOTHINK];
    mesure = a[A_STATS] != 0;

    if (!(reserve = CreatePool(MEMF_ANY, 16384, 8192)))
        affiche("Not enough memory.\n");
    else {
        contexte = demande_contexte();
        if (reseau_erreur && !contexte) {
            affiche(reseau_erreur);
            affiche("\n");
        } else {
            if (!contexte) contexte = 8192;     /* server without /props */
            if (a[A_CONTEXT] && *(LONG *)a[A_CONTEXT] > 0
                && *(LONG *)a[A_CONTEXT] < contexte)
                contexte = *(LONG *)a[A_CONTEXT];
            outils_plafond(contexte);
            retour = a[A_PROMPT] && *(char *)a[A_PROMPT]
                   ? demande((char *)a[A_PROMPT]) : conversation();
        }
        DeletePool(reserve);
    }
    FreeArgs(ra);
    return retour;
}
