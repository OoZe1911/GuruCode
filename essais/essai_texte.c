/* Vérifie json.c et texte.c sur le Mac (make essai). */
#include <stdio.h>
#include <string.h>
#include "../src/json.h"
#include "../src/texte.h"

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
    latin1_vers_utf8("\xE9t\xE9", u);
    egal("vers utf8", u, "été");
    printf("%d essais, %d échec(s)\n", total, echecs);
    return echecs != 0;
}
