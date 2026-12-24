#include <stdlib.h>
#include <string.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "json.h"
#include "outils.h"
#include "texte.h"

const char outils_json[] =
    "[{\"type\":\"function\",\"function\":{\"name\":\"read\","
    "\"description\":\"Reads a text file. A long file is returned in several parts.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path, for example S:Startup-Sequence\"},"
    "\"line\":{\"type\":\"integer\",\"description\":\"First line to read, default 1\"}}}}}]";
const ULONG outils_json_taille = sizeof outils_json;

static const char *const noms[] = { "read" };
enum { LIRE, NOMBRE };

static ULONG plafond = 12000;               /* octets rendus par un outil */

short outil_numero(const char *nom)
{
    short i;

    for (i = 0; i < NOMBRE; i++) if (!strcmp(nom, noms[i])) return i;
    return OUTIL_INCONNU;
}

const char *outil_nom(short i)
{
    return i >= 0 && i < NOMBRE ? noms[i] : "unknown";
}

/* Un quart du contexte, à raison de trois octets par token. */
void outils_plafond(LONG contexte)
{
    plafond = contexte * 3 / 4;
    if (plafond < 500) plafond = 500;
    if (plafond > 32000) plafond = 32000;
}

/* --- Aides --- */

/* Sur place : la conversion n'allonge jamais le texte. */
static char *vers_latin1(char *p)
{
    struct utf8 e = { 0, 0 };
    char *l = p, *s = p;

    while (*l) {
        const char *c = utf8_vers_latin1(&e, *l++);
        while (*c) *s++ = *c++;
    }
    *s = 0;
    return p;
}

static BOOL ajoute_latin1(struct tampon *r, unsigned char c)
{
    if (c < 0x80) return tampon_ajoute(r, c);
    return tampon_ajoute(r, 0xC0 | c >> 6) && tampon_ajoute(r, 0x80 | (c & 0x3F));
}

static BOOL ajoute_nombre(struct tampon *r, ULONG n)
{
    char t[12], *p = t + sizeof t - 1;

    *p = 0;
    do *--p = '0' + n % 10; while (n /= 10);
    return tampon_texte(r, p);
}

/* Rend le message d'AmigaDOS au modèle et l'affiche. */
static BOOL erreur_dos(struct tampon *r, LONG code)
{
    char t[82], *p = t;

    Fault(code, NULL, (STRPTR)t, sizeof t);
    Printf(": %s\n", (LONG)t);
    if (!tampon_texte(r, "AmigaDOS error ") || !ajoute_nombre(r, code)
        || !tampon_texte(r, ": ")) return FALSE;
    while (*p) if (!ajoute_latin1(r, *p++)) return FALSE;
    return TRUE;
}

static BOOL erreur(struct tampon *r, const char *message)
{
    affiche(": ");
    affiche(message);
    affiche("\n");
    return tampon_texte(r, "Error: ") && tampon_texte(r, message);
}

/* --- Lire --- */

static BOOL lit(char *chemin, LONG premiere, struct tampon *r)
{
    static struct FileInfoBlock fib __attribute__((aligned(4)));
    BPTR f;
    LONG c = 0, ligne = 1, code;
    ULONG fin_ligne = 0;                    /* fin de la dernière ligne entière */
    BOOL ok = TRUE;

    if (!(f = Lock((STRPTR)chemin, ACCESS_READ))) return erreur_dos(r, IoErr());
    code = Examine(f, &fib) ? 0 : IoErr();
    UnLock(f);
    if (code) return erreur_dos(r, code);
    if (fib.fib_DirEntryType > 0)
        return erreur(r, "this is a drawer, not a file");
    if (!(f = Open((STRPTR)chemin, MODE_OLDFILE))) return erreur_dos(r, IoErr());

    if (premiere < 1) premiere = 1;
    while (ligne < premiere && (c = FGetC(f)) >= 0) {
        if (c == '\n') {
            ligne++;
            if (!(ligne & 63) && (SetSignal(0, 0) & SIGBREAKF_CTRL_C)) break;
        }
    }
    while (ok && r->n < plafond && (c = FGetC(f)) >= 0) {
        if (!c) {
            Close(f);
            r->n = 0;
            return erreur(r, "binary file, not readable as text");
        }
        ok = ajoute_latin1(r, c);
        if (c == '\n') { ligne++; fin_ligne = r->n; }
    }
    if (ok && c >= 0) c = FGetC(f);         /* reste-t-il quelque chose ? */
    Close(f);
    if (!ok) return FALSE;

    if (!r->n) {
        if (premiere > 1) return erreur(r, "the file has fewer lines");
        affiche(": empty\n");
        return tampon_texte(r, "[Empty file]");
    }
    Printf(" (%ld bytes%s)\n", r->n, (LONG)(c >= 0 ? ", cut" : ""));
    if (c < 0) return TRUE;
    if (!fin_ligne)
        return tampon_texte(r, "\n[Cut: this line is too long to be read whole]");
    r->n = fin_ligne;
    return tampon_texte(r, "[Cut here. To go on, read again with line=")
        && ajoute_nombre(r, ligne) && tampon_texte(r, "]");
}

/* --- */

BOOL outil_execute(short outil, char *arguments, struct tampon *r)
{
    /* Tout repérer avant de décoder : json_chaine modifie le texte. */
    char *chemin = json_membre(arguments, "path");
    char *ligne = json_membre(arguments, "line");
    LONG premiere = ligne ? atol(*ligne == '"' ? ligne + 1 : ligne) : 1;

    chemin = json_chaine(chemin);
    affiche("* ");
    affiche(outil_nom(outil));
    if (outil == OUTIL_INCONNU) return erreur(r, "this tool does not exist");
    if (!chemin || !*chemin) return erreur(r, "path is missing");
    affiche(" ");
    affiche(chemin);
    if (premiere > 1) Printf(", line %ld", premiere);
    Flush(Output());
    return lit(vers_latin1(chemin), premiere, r);
}
