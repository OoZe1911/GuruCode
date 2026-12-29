#include <string.h>
#include "text.h"

static const struct { unsigned short code; const char *text; } replacements[] = {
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

static const char *convert_char(unsigned long c, int keep)
{
    static char one[2];
    unsigned i;

    if (keep && c && c < 0x100) {
        one[0] = c;
        return one;
    }
    if (c < 0x20 && c != '\n' && c != '\t') return "";
    if (c >= 0x7F && c < 0xA0) return "";   /* including 0x9B, which starts a console command */
    if (c < 0x100) {
        one[0] = c;
        return one;
    }
    for (i = 0; i < sizeof replacements / sizeof *replacements; i++)
        if (replacements[i].code == c) return replacements[i].text;
    return "?";
}

static const char *convert(struct utf8 *e, unsigned char o, int keep)
{
    if ((o & 0xC0) == 0x80) {
        if (!e->left) return "?";
        e->code = e->code << 6 | (o & 0x3F);
        return --e->left ? "" : convert_char(e->code, keep);
    }
    e->left = 0;
    if (o < 0x80) return convert_char(o, keep);
    if (o >= 0xF0) { e->code = o & 0x07; e->left = 3; }
    else if (o >= 0xE0) { e->code = o & 0x0F; e->left = 2; }
    else { e->code = o & 0x1F; e->left = 1; }
    return "";
}

const char *utf8_to_latin1(struct utf8 *e, unsigned char o) { return convert(e, o, 0); }
const char *utf8_to_file(struct utf8 *e, unsigned char o) { return convert(e, o, 1); }

long find_bytes(const char *in, long in_len, const char *what, long len, long start)
{
    if (len <= 0) return -1;
    for (; start + len <= in_len; start++)
        if (in[start] == *what && !memcmp(in + start, what, len)) return start;
    return -1;
}

long closest_match(const char *in, long in_len, const char *what, long len, long *at)
{
    long start, n, best = 0;

    for (start = 0; start < in_len; start++) {
        if (in[start] != *what) continue;
        for (n = 0; n < len && start + n < in_len && in[start + n] == what[n]; n++) ;
        if (n > best) { best = n; *at = start; }
    }
    return best;
}

long strip_sequences(char *p, long len)
{
    long from = 0, to = 0;

    while (from < len) {
        unsigned char c = p[from++];

        if (c == 0x1B && from < len) {
            if (p[from++] != '[') continue;     /* Esc and one letter */
            c = 0x9B;
        }
        if (c != 0x9B) p[to++] = c;
        else {
            while (from < len && p[from] >= 0x20 && p[from] < 0x40) from++;
            if (from < len && p[from] >= 0x40 && p[from] < 0x7F) from++;
        }
    }
    return to;
}

const char *guess_utf8(struct guess *g, unsigned char c)
{
    static char text[16];
    char *to = text;
    int i;

    if (g->count && (c & 0xC0) == 0x80) {
        g->waiting[g->count++] = c;
        if (g->count < g->wanted) return "";
        memcpy(text, g->waiting, g->count);
        text[g->count] = 0;
        g->count = 0;
        return text;
    }
    for (i = 0; i < g->count; i++) {        /* it was not UTF-8 after all */
        *to++ = 0xC0 | g->waiting[i] >> 6;
        *to++ = 0x80 | (g->waiting[i] & 0x3F);
    }
    g->count = 0;
    if (c < 0x80) *to++ = c;
    else if (c >= 0xC2 && c < 0xF5) {
        g->waiting[g->count++] = c;
        g->wanted = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    } else {
        *to++ = 0xC0 | c >> 6;
        *to++ = 0x80 | (c & 0x3F);
    }
    *to = 0;
    return text;
}

void latin1_to_utf8(const char *p, char *s)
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

int has_comment(const char *command)
{
    int quoted = 0;

    for (; *command; command++) {
        if (*command == '\n') quoted = 0;
        else if (quoted && *command == '*' && command[1] && command[1] != '\n') command++;
        else if (*command == '"') quoted = !quoted;
        else if (*command == ';' && !quoted) return 1;
    }
    return 0;
}

int goes_on(char *line)
{
    size_t n = strlen(line);

    while (n && strchr(" \t\r\n", line[n - 1])) n--;
    if (!n || line[n - 1] != '\\') return 0;
    line[n - 1] = 0;
    strcat(line, "\n");
    return 1;
}

int last_command_is(const char *command, const char *name)
{
    const char *p, *line = command;

    for (p = command; *p; p++)
        if (*p == '\n' && p[1 + strspn(p + 1, " \t\r\n")]) line = p + 1;
    line += strspn(line, " \t\r\n");
    for (; *name; line++, name++)
        if ((*line >= 'A' && *line <= 'Z' ? *line + 32 : *line) != *name) return 0;
    return !*line || strchr(" \t\r\n", *line) != NULL;
}
