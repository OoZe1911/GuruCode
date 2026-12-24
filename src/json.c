#include <stddef.h>
#include <string.h>
#include "json.h"

static char *blancs(char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

/* p is on the opening quote; returns the position after the closing one. */
static char *apres_chaine(char *p)
{
    for (p++; *p && *p != '"'; p++)
        if (*p == '\\' && p[1]) p++;
    return *p ? p + 1 : p;
}

static char *apres_valeur(char *p)
{
    int niveau = 0;

    p = blancs(p);
    while (*p) {
        if (*p == '"') {
            p = apres_chaine(p);
            if (!niveau) return p;
            continue;
        }
        if (*p == '{' || *p == '[') niveau++;
        else if (*p == '}' || *p == ']') {
            if (!niveau) return p;          /* end of the container */
            if (!--niveau) return p + 1;
        } else if (*p == ',' && !niveau) return p;
        p++;
    }
    return p;
}

char *json_membre(char *p, const char *nom)
{
    size_t n = strlen(nom);

    if (!p) return NULL;
    p = blancs(p);
    if (*p != '{') return NULL;
    p = blancs(p + 1);
    while (*p == '"') {
        char *cle = p + 1, *fin = apres_chaine(p);
        int trouve = (size_t)(fin - cle) == n + 1 && !memcmp(cle, nom, n);

        p = blancs(fin);
        if (*p != ':') return NULL;
        p = blancs(p + 1);
        if (trouve) return p;
        p = blancs(apres_valeur(p));
        if (*p != ',') return NULL;
        p = blancs(p + 1);
    }
    return NULL;
}

char *json_element(char *p, int n)
{
    if (!p) return NULL;
    p = blancs(p);
    if (*p != '[') return NULL;
    p = blancs(p + 1);
    if (*p == ']') return NULL;
    while (n--) {
        p = blancs(apres_valeur(p));
        if (*p != ',') return NULL;
        p = blancs(p + 1);
    }
    return *p ? p : NULL;
}

/* Four hexadecimal digits, or -1. */
static long hexa4(const char *p)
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

char *json_chaine(char *p)
{
    char *debut, *s;

    if (!p) return NULL;
    p = blancs(p);
    if (*p != '"') return NULL;
    debut = s = ++p;
    while (*p && *p != '"') {
        long c, bas;

        if (*p != '\\') { *s++ = *p++; continue; }
        if (!*++p) break;
        switch (*p++) {
        case 'n': *s++ = '\n'; break;
        case 't': *s++ = '\t'; break;
        case 'r': *s++ = '\r'; break;
        case 'b': *s++ = '\b'; break;
        case 'f': *s++ = '\f'; break;
        case 'u':
            if ((c = hexa4(p)) < 0) break;
            p += 4;
            if (c >= 0xD800 && c < 0xDC00 && p[0] == '\\' && p[1] == 'u'
                && (bas = hexa4(p + 2)) >= 0xDC00 && bas < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (bas - 0xDC00);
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
    return debut;
}

int json_complet(char *p)
{
    char *q = blancs(p);
    int niveau = 0;

    if (*q != '{') return 0;
    while (*q) {
        if (*q == '"') {
            q = apres_chaine(q);
            if (q[-1] != '"') return 0;
            continue;
        }
        if (*q == '{' || *q == '[') niveau++;
        else if ((*q == '}' || *q == ']') && !--niveau) return !*blancs(q + 1);
        q++;
    }
    return 0;
}
