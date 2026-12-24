/* Checks json.c, texte.c and historique.c on the Mac (make essai). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/json.h"
#include "../src/texte.h"
#include "../src/historique.h"

static long pris;
void *memoire_prend(unsigned long n) { pris += n; return malloc(n); }
void memoire_rend(void *p, unsigned long n) { pris -= n; free(p); }

/* The conversation in short: role letter and first character of the text. */
static const char *resume(void)
{
    static char s[200];
    const struct message *m;
    char *p = s;
    for (m = hist_premier(); m; m = m->suivant) {
        *p++ = "UMAR"[m->role];
        *p++ = m->texte[0];
    }
    *p = 0;
    return s;
}
static void remplit(int n)
{
    char t[101];
    int i;
    memset(t, 'x', 100); t[100] = 0;
    for (i = 0; i < n; i++) {
        t[0] = '1' + i; hist_ajoute(UTILISATEUR, t);
        t[0] = 'a' + i; hist_ajoute(MODELE, t);
    }
}

static int echecs, total;
static void egal(const char *quoi, const char *a, const char *b)
{
    total++;
    if (a == b || (a && b && !strcmp(a, b))) return;
    echecs++;
    printf("ECHEC %s : [%s] au lieu de [%s]\n", quoi, a ? a : "NULL", b ? b : "NULL");
}
static const char *latin(const char *p)
{
    static char s[200];
    struct utf8 e = { 0, 0 };
    for (s[0] = 0; *p; p++) strcat(s, utf8_vers_latin1(&e, *p));
    return s;
}
static char *delta(char *l, const char *nom)
{
    return json_chaine(json_membre(json_membre(json_element(
        json_membre(l, "choices"), 0), "delta"), nom));
}
int main(void)
{
    char a[] = "{\"x\":{\"content\":\"piege\",\"t\":[1,{\"a\":\"}]\"}]},\"choices\" : [ {\"finish_reason\":null,\"delta\":{\"content\":\"l\\\"\\u00e9t\\u00e9\\n\\\\\\ud83d\\ude00\"}}]}";
    char b[] = "{\"choices\":[],\"usage\":{\"n\":3}}";
    char c[] = "{\"choices\":[{\"delta\":{\"role\":\"assistant\",\"content\":null}}]}";
    char d[] = "{\"choices\":[{\"delta\":{\"content\":\"coup";
    char e[] = "[10,\"deux\",[3]]";
    char u[20];
    int i;
    egal("echappements", delta(a, "content"), "l\"été\n\\\xF0\x9F\x98\x80");
    egal("tableau vide", delta(b, "content"), NULL);
    egal("null", delta(c, "content"), NULL);
    egal("absent", delta(c, "reasoning_content"), NULL);
    egal("tronque", delta(d, "content"), "coup");
    egal("element", json_chaine(json_element(e, 1)), "deux");
    egal("hors tableau", json_element(e, 3), NULL);
    egal("accents", latin("été ç"), "\xE9t\xE9 \xE7");
    egal("remplacements", latin("l’œuf — 5 € → “oui”…"), "l'oeuf - 5 EUR -> \"oui\"...");
    egal("emoji", latin("a😀b"), "a?b");
    egal("commande console", latin("a\x1B[2Jb\xC2\x9B" "c"), "a[2Jbc");
    egal("utf8 invalide", latin("a\x80" "b\xC3z"), "a?bz");
    {   /* no replacement longer than the original, over the whole basic plane */
        long c; int pire = 0;
        for (c = 0x80; c < 0x10000; c++) {
            struct utf8 x = { 0, 0 };
            int n = c < 0x800 ? 2 : 3, k; size_t s = 0;
            for (k = 0; k < n; k++)
                s += strlen(utf8_vers_latin1(&x, k ? 0x80 | (c >> 6 * (n - 1 - k) & 0x3F)
                    : (n == 2 ? 0xC0 : 0xE0) | c >> 6 * (n - 1)));
            if ((int)s > n) pire++;
        }
        egal("longueur", pire ? "trop long" : "", "");
    }
    latin1_vers_utf8("\xE9t\xE9", u);
    egal("vers utf8", u, "été");
    remplit(5);
    hist_ajoute(UTILISATEUR, "?");
    egal("suite", resume(), "U1MaU2MbU3McU4MdU5MeU?");
    hist_oublie(750);
    egal("oubli", resume(), "U1M[U4MdU5MeU?");
    egal("sous la cible", hist_octets() <= 750 ? "oui" : "non", "oui");
    hist_oublie(500);
    egal("second oubli", resume(), "U1M[U5MeU?");
    hist_oublie(0);
    egal("oubli extreme", resume(), "U1M[U?");
    egal("plus rien", hist_oublie(0) ? "oui" : "non", "non");
    egal("note unique", resume(), "U1M[U?");
    hist_retire_dernier();
    egal("retrait", resume(), "U1M[");
    hist_vide();
    egal("une seule demande", (remplit(0), hist_ajoute(UTILISATEUR, "z"), hist_oublie(0), resume()), "Uz");
    hist_vide();
    hist_ajoute(UTILISATEUR, "1");
    for (i = 0; i < 4; i++) {
        char x[101];
        memset(x, 'x', 100); x[100] = 0;
        x[0] = 'a' + i; hist_ajoute(APPEL, x);
        x[0] = 'A' + i; hist_ajoute(RESULTAT, x);
    }
    egal("etapes", resume(), "U1AaRAAbRBAcRCAdRD");
    hist_oublie(700);
    egal("oubli d'etapes", resume(), "U1M[AcRCAdRD");
    hist_oublie(0);
    egal("derniere etape gardee", resume(), "U1M[AdRD");
    hist_ajoute(MODELE, "fin"); hist_ajoute(UTILISATEUR, "2");
    hist_oublie(0);
    egal("etapes d'un echange passe", resume(), "U1M[U2");
    hist_vide();
    egal("complet", json_complet(" {\"a\":\"}\",\"b\":[1]} ") ? "oui" : "non", "oui");
    egal("incomplet", json_complet("{\"a\":\"b}") || json_complet("{\"a\":[1}") || json_complet("") ? "oui" : "non", "non");
    egal("memoire", pris || hist_octets() ? "fuite" : "", "");
    printf("%d essais, %d échec(s)\n", total, echecs);
    return echecs != 0;
}
