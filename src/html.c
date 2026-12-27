#include <stdlib.h>
#include <string.h>
#include "html.h"

static void (*emit)(char c);
static const struct url *address;
static enum { TEXT, OPENING, TAG, COMMENT, ENTITY } state;
static char tag[600], entity[12], link[300], skipped[12];
static size_t tag_len, entity_len;
static char quote;                          /* around a value in a tag, or 0 */
static int in_pre, line_empty, space_wanted, line_wanted, bullet_wanted, link_text;

/* --- Text --- */

static void out(char c)
{
    if (*skipped) return;
    if (in_pre && c == '\n') {
        emit('\n');
        line_empty = 1;
        space_wanted = line_wanted = 0;
        return;
    }
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        if (!in_pre) { space_wanted = 1; return; }
        if (c == '\r') return;
    }
    if (line_wanted && !line_empty) { emit('\n'); line_empty = 1; }
    if (bullet_wanted) { emit('-'); emit(' '); }
    else if (space_wanted && !line_empty) emit(' ');
    space_wanted = line_wanted = bullet_wanted = line_empty = 0;
    link_text = 1;
    emit(c);
}

static void out_text(const char *p) { while (*p) out(*p++); }

static void out_code(unsigned long c)
{
    if (c == 0xA0) out(' ');
    else if (c < 0x20 || c > 0x10FFFF) return;
    else if (c < 0x80) out(c);
    else {
        if (c < 0x800) out(0xC0 | c >> 6);
        else {
            if (c < 0x10000) out(0xE0 | c >> 12);
            else {
                out(0xF0 | c >> 18);
                out(0x80 | (c >> 12 & 0x3F));
            }
            out(0x80 | (c >> 6 & 0x3F));
        }
        out(0x80 | (c & 0x3F));
    }
}

/* Without & and ;. Returns 0 if unknown. */
static unsigned long entity_code(const char *name)
{
    static const struct { const char *name; unsigned short code; } names[] = {
        { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' },
        { "nbsp", 0xA0 }, { "copy", 0xA9 }, { "reg", 0xAE }, { "laquo", 0xAB },
        { "raquo", 0xBB }, { "middot", 0xB7 }, { "times", 0xD7 }, { "deg", 0xB0 },
        { "agrave", 0xE0 }, { "acirc", 0xE2 }, { "auml", 0xE4 }, { "ccedil", 0xE7 },
        { "egrave", 0xE8 }, { "eacute", 0xE9 }, { "ecirc", 0xEA }, { "euml", 0xEB },
        { "icirc", 0xEE }, { "iuml", 0xEF }, { "ocirc", 0xF4 }, { "ouml", 0xF6 },
        { "ugrave", 0xF9 }, { "ucirc", 0xFB }, { "uuml", 0xFC }, { "szlig", 0xDF },
        { "Eacute", 0xC9 }, { "Agrave", 0xC0 }, { "ndash", 0x2013 }, { "mdash", 0x2014 },
        { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D },
        { "bull", 0x2022 }, { "hellip", 0x2026 }, { "euro", 0x20AC }, { "larr", 0x2190 },
        { "rarr", 0x2192 },
    };
    unsigned i;

    if (*name == '#')
        return name[1] == 'x' || name[1] == 'X' ? strtoul(name + 2, NULL, 16) : strtoul(name + 1, NULL, 10);
    for (i = 0; i < sizeof names / sizeof *names; i++)
        if (!strcmp(name, names[i].name)) return names[i].code;
    return 0;
}

/* `c` ended it: a semicolon, or something else that is not part of it. */
static void end_entity(unsigned char c)
{
    unsigned long code;

    entity[entity_len] = 0;
    state = TEXT;
    if (entity_len && (code = entity_code(entity))) out_code(code);
    else {
        out('&');
        out_text(entity);
        if (c == ';') out(';');
    }
}

/* --- Tags --- */

static int is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static int in_list(const char *name, const char *list)
{
    char word[16];

    word[0] = ' ';
    strcpy(word + 1, name);
    strcat(word, " ");
    return strstr(list, word) != NULL;
}

/* Copies the address of the link in `tag` to `link`, empty if it is of no use. */
static void read_link(void)
{
    char *p = tag, *to = link, end = 0;

    *link = 0;
    for (;;) {                              /* find href, after a space */
        while (*p && !is_space(*p)) {
            if (*p == '"' || *p == '\'') {      /* skip the values of others */
                char q = *p++;
                while (*p && *p != q) p++;
                if (!*p) return;
            }
            p++;
        }
        while (is_space(*p)) p++;
        if (!*p) return;
        if ((p[0] | 32) == 'h' && (p[1] | 32) == 'r' && (p[2] | 32) == 'e' && (p[3] | 32) == 'f'
            && (p[4] == '=' || is_space(p[4]))) break;
    }
    p += 4;
    while (is_space(*p)) p++;
    if (*p++ != '=') return;
    while (is_space(*p)) p++;
    if (*p == '"' || *p == '\'') end = *p++;
    while (*p && (end ? *p != end : !is_space(*p)) && to < link + sizeof link - 1) {
        if (!strncmp(p, "&amp;", 5)) { *to++ = '&'; p += 5; }
        else if (!strncmp(p, "&#38;", 5)) { *to++ = '&'; p += 5; }
        else *to++ = *p++;
    }
    *to = 0;
    if (to == link + sizeof link - 1 || *link == '#' || !strncmp(link, "javascript:", 11)
        || !strncmp(link, "data:", 5)) *link = 0;
}

static void end_tag(void)
{
    char name[12];
    const char *p = tag;
    int closing = *p == '/';
    size_t n = 0;

    tag[tag_len] = 0;
    state = TEXT;
    p += closing;
    while (*p && !is_space(*p) && *p != '/' && n < sizeof name - 1) {
        name[n++] = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
        p++;
    }
    name[n] = 0;

    if (*skipped) {
        if (closing && !strcmp(name, skipped)) *skipped = 0;
        return;
    }
    if (!closing && in_list(name, " script style svg template ")) {
        if (tag[tag_len - 1] != '/') strcpy(skipped, name);
        return;
    }
    if (!strcmp(name, "a")) {
        if (closing) {
            if (*link && link_text) {
                struct url full = *address;

                space_wanted = 1;
                out('<');
                if (url_follow(&full, link)) out_text(link);    /* mailto: and others */
                else {
                    char text[sizeof full];

                    url_write(&full, text);
                    out_text(text);
                }
                out('>');
            }
            *link = 0;
        } else {
            read_link();
            link_text = 0;
        }
    } else if (!strcmp(name, "pre")) {
        line_wanted = 1;
        in_pre = !closing;
    } else if (in_list(name, " td th ")) {
        if (!closing && !line_empty && !line_wanted) { space_wanted = 1; out('|'); space_wanted = 1; }
    } else if (in_list(name, " p div br li tr h1 h2 h3 h4 h5 h6 ul ol dl dt dd table hr section "
                             "article header footer nav main aside form title option blockquote ")) {
        line_wanted = 1;
        if (!closing && !strcmp(name, "li")) bullet_wanted = 1;
    }
}

/* --- */

void html_start(void (*to)(char c), const struct url *page)
{
    emit = to;
    address = page;
    state = TEXT;
    *link = *skipped = 0;
    in_pre = space_wanted = line_wanted = bullet_wanted = link_text = 0;
    line_empty = 1;
}

void html_byte(unsigned char c)
{
    switch (state) {
    case ENTITY:
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '#') {
            if (entity_len < sizeof entity - 1) { entity[entity_len++] = c; return; }
        }
        end_entity(c);
        if (c == ';') return;
        /* fall through */
    case TEXT:
        if (c == '<') state = OPENING;
        else if (c == '&' && !*skipped) { state = ENTITY; entity_len = 0; }
        else out(c);
        return;
    case OPENING:                           /* a tag, or a plain < */
        if (c == '/' || c == '!' || c == '?' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            state = TAG;
            tag[0] = c;
            tag_len = 1;
            quote = 0;
        } else {
            state = TEXT;
            out('<');
            html_byte(c);
        }
        return;
    case COMMENT:                           /* the last two bytes are kept in `tag` */
        if (c == '>' && tag[0] == '-' && tag[1] == '-') state = TEXT;
        tag[0] = tag[1];
        tag[1] = c;
        return;
    case TAG:
        /* In a script, only its closing tag counts: quotes mean nothing. */
        if (quote) { if (c == quote) quote = 0; }
        else if ((c == '"' || c == '\'') && tag_len && tag[tag_len - 1] == '=' && !*skipped) quote = c;
        else if (c == '>') { end_tag(); return; }
        else if (c == '<' && *skipped) { state = OPENING; return; }
        if (tag_len < sizeof tag - 1) tag[tag_len++] = c;
        if (tag_len == 3 && !memcmp(tag, "!--", 3)) { state = COMMENT; tag[0] = tag[1] = 0; }
    }
}

void html_end(void)
{
    if (state == ENTITY) end_entity(0);
    if (!line_empty) emit('\n');
}
