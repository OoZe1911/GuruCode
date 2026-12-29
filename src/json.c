#include <stddef.h>
#include <string.h>
#include "json.h"

static char *skip_spaces(char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

/* p is on the opening quote; returns the position after the closing one. */
static char *after_string(char *p)
{
    for (p++; *p && *p != '"'; p++)
        if (*p == '\\' && p[1]) p++;
    return *p ? p + 1 : p;
}

static char *after_value(char *p)
{
    int depth = 0;

    p = skip_spaces(p);
    while (*p) {
        if (*p == '"') {
            p = after_string(p);
            if (!depth) return p;
            continue;
        }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') {
            if (!depth) return p;          /* end of the container */
            if (!--depth) return p + 1;
        } else if (*p == ',' && !depth) return p;
        p++;
    }
    return p;
}

char *json_end(char *p) { return after_value(p); }

char *json_member(char *p, const char *name)
{
    size_t n = strlen(name);

    if (!p) return NULL;
    p = skip_spaces(p);
    if (*p != '{') return NULL;
    p = skip_spaces(p + 1);
    while (*p == '"') {
        char *key = p + 1, *end = after_string(p);
        int found = (size_t)(end - key) == n + 1 && !memcmp(key, name, n);

        p = skip_spaces(end);
        if (*p != ':') return NULL;
        p = skip_spaces(p + 1);
        if (found) return p;
        p = skip_spaces(after_value(p));
        if (*p != ',') return NULL;
        p = skip_spaces(p + 1);
    }
    return NULL;
}

char *json_element(char *p, int n)
{
    if (!p) return NULL;
    p = skip_spaces(p);
    if (*p != '[') return NULL;
    p = skip_spaces(p + 1);
    if (*p == ']') return NULL;
    while (n--) {
        p = skip_spaces(after_value(p));
        if (*p != ',') return NULL;
        p = skip_spaces(p + 1);
    }
    return *p ? p : NULL;
}

/* Four hexadecimal digits, or -1. */
static long hex4(const char *p)
{
    long v = 0;
    int i;

    for (i = 0; i < 4; i++) {
        char c = p[i];
        if (c >= '0' && c <= '9') c -= '0';
        else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
        else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
        else return -1;
        v = v << 4 | c;
    }
    return v;
}

char *json_string(char *p)
{
    char *start, *s;

    if (!p) return NULL;
    p = skip_spaces(p);
    if (*p != '"') return NULL;
    start = s = ++p;
    while (*p && *p != '"') {
        long c, low;

        if (*p != '\\') { *s++ = *p++; continue; }
        if (!*++p) break;
        switch (*p++) {
        case 'n': *s++ = '\n'; break;
        case 't': *s++ = '\t'; break;
        case 'r': *s++ = '\r'; break;
        case 'b': *s++ = '\b'; break;
        case 'f': *s++ = '\f'; break;
        case 'u':
            if ((c = hex4(p)) < 0) break;
            p += 4;
            if (c >= 0xD800 && c < 0xDC00 && p[0] == '\\' && p[1] == 'u'
                && (low = hex4(p + 2)) >= 0xDC00 && low < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                p += 6;
            }
            if (!c) break;
            if (c < 0x80) *s++ = c;
            else if (c < 0x800) {
                *s++ = 0xC0 | c >> 6;
                *s++ = 0x80 | (c & 0x3F);
            } else if (c < 0x10000) {
                *s++ = 0xE0 | c >> 12;
                *s++ = 0x80 | (c >> 6 & 0x3F);
                *s++ = 0x80 | (c & 0x3F);
            } else {
                *s++ = 0xF0 | c >> 18;
                *s++ = 0x80 | (c >> 12 & 0x3F);
                *s++ = 0x80 | (c >> 6 & 0x3F);
                *s++ = 0x80 | (c & 0x3F);
            }
            break;
        default: *s++ = p[-1];              /* \" \\ \/ */
        }
    }
    *s = 0;
    return start;
}

int json_is_complete(char *p)
{
    char *q = skip_spaces(p);
    int depth = 0;

    if (*q != '{') return 0;
    while (*q) {
        if (*q == '"') {
            q = after_string(q);
            if (q[-1] != '"') return 0;
            continue;
        }
        if (*q == '{' || *q == '[') depth++;
        else if ((*q == '}' || *q == ']') && !--depth) return !*skip_spaces(q + 1);
        q++;
    }
    return 0;
}
