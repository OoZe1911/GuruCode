#include "texte.h"

static const struct { unsigned short code; const char *texte; } remplacements[] = {
    { 0x0152, "OE" }, { 0x0153, "oe" }, { 0x0178, "Y" },
    { 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2013, "-" },
    { 0x2014, "-" }, { 0x2018, "'" }, { 0x2019, "'" }, { 0x201A, "," },
    { 0x201C, "\"" }, { 0x201D, "\"" }, { 0x201E, "\"" },
    { 0x2022, "*" }, { 0x2026, "..." }, { 0x202F, "\xA0" }, { 0x2009, " " },
    { 0x20AC, "EUR" }, { 0x2122, "TM" },
    { 0x2190, "<-" }, { 0x2192, "->" }, { 0x21D2, "=>" },
    { 0x2212, "-" }, { 0x2248, "~" }, { 0x2260, "!=" },
    { 0x2264, "<=" }, { 0x2265, ">=" },
    { 0x200B, "" }, { 0x200D, "" }, { 0xFE0F, "" }, { 0xFEFF, "" },
};

static const char *caractere(unsigned long c)
{
    static char un[2];
    unsigned i;

    if (c < 0x20 && c != '\n' && c != '\t') return "";
    if (c >= 0x7F && c < 0xA0) return "";   /* including 0x9B, which starts a console command */
    if (c < 0x100) {
        un[0] = c;
        return un;
    }
    for (i = 0; i < sizeof remplacements / sizeof *remplacements; i++)
        if (remplacements[i].code == c) return remplacements[i].texte;
    return "?";
}

const char *utf8_vers_latin1(struct utf8 *e, unsigned char o)
{
    if ((o & 0xC0) == 0x80) {
        if (!e->reste) return "?";
        e->code = e->code << 6 | (o & 0x3F);
        return --e->reste ? "" : caractere(e->code);
    }
    e->reste = 0;
    if (o < 0x80) return caractere(o);
    if (o >= 0xF0) { e->code = o & 0x07; e->reste = 3; }
    else if (o >= 0xE0) { e->code = o & 0x0F; e->reste = 2; }
    else { e->code = o & 0x1F; e->reste = 1; }
    return "";
}

void latin1_vers_utf8(const char *p, char *s)
{
    unsigned char c;

    while ((c = *p++)) {
        if (c < 0x80) *s++ = c;
        else {
            *s++ = 0xC0 | c >> 6;
            *s++ = 0x80 | (c & 0x3F);
        }
    }
    *s = 0;
}
