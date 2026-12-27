#include <stdlib.h>
#include <string.h>
#include "url.h"

void url_write(const struct url *u, char *text)
{
    strcpy(text, u->tls ? "https://" : "http://");
    strcat(text, u->host);
    if (u->port != (u->tls ? 443 : 80)) {
        char digits[8], *p = digits + sizeof digits - 1;
        long port = u->port;

        *p = 0;
        do *--p = '0' + port % 10; while (port /= 10);
        *--p = ':';
        strcat(text, p);
    }
    strcat(text, u->path);
}

static int starts_with(const char *p, const char *start)
{
    for (; *start; p++, start++)
        if ((*p >= 'A' && *p <= 'Z' ? *p + 32 : *p) != *start) return 0;
    return 1;
}

/* Adds to the path what follows, up to the fragment, and escapes what a request
   line cannot hold: a space or a line end would change the request. */
static const char *add_path(struct url *u, const char *p)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t n = strlen(u->path);
    unsigned char c;

    for (; (c = *p) && c != '#'; p++) {
        if (n + 4 > sizeof u->path) return "this address is too long";
        if (c <= ' ' || c >= 0x7F || strchr("\"<>\\^`{|}", c)) {
            u->path[n++] = '%';
            u->path[n++] = hex[c >> 4];
            u->path[n++] = hex[c & 15];
        } else u->path[n++] = c;
    }
    u->path[n] = 0;
    return NULL;
}

const char *url_parse(struct url *u, const char *p)
{
    size_t n, i;

    if (starts_with(p, "https://")) { u->tls = 1; p += 8; }
    else if (starts_with(p, "http://")) { u->tls = 0; p += 7; }
    else return "the address must start with http:// or https://";
    u->port = u->tls ? 443 : 80;
    n = strcspn(p, ":/?#");
    if (!n || n >= sizeof u->host) return "this address has no valid server name";
    for (i = 0; i < n; i++)
        if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_", p[i]))
            return "this address has no valid server name";
    memcpy(u->host, p, n);
    u->host[n] = 0;
    p += n;
    if (*p == ':') {
        char *end;

        if (p[1] < '0' || p[1] > '9') return "bad port number in this address";
        u->port = strtol(p + 1, &end, 10);
        if (u->port < 1 || u->port > 65535 || (*end && !strchr("/?#", *end)))
            return "bad port number in this address";
        p = end;
    }
    strcpy(u->path, *p == '/' ? "" : "/");
    return add_path(u, p);
}

/* Removes the ./ and ../ steps, before the query. */
static void clean_path(char *path)
{
    char *from = path, *to = path;

    while (*from && *from != '?') {
        if (!strncmp(from, "/./", 3)) from += 2;
        else if (!strncmp(from, "/../", 4)) {
            from += 3;
            while (to > path && *--to != '/') ;
        } else *to++ = *from++;
    }
    memmove(to, from, strlen(from) + 1);
}

const char *url_follow(struct url *u, const char *link)
{
    const char *error;
    char *end;

    if (starts_with(link, "http://") || starts_with(link, "https://")) return url_parse(u, link);
    if (link[0] == '/' && link[1] == '/') {
        char text[sizeof u->host + sizeof u->path];

        if (strlen(link) + 7 > sizeof text) return "this address is too long";
        strcpy(text, u->tls ? "https:" : "http:");
        strcat(text, link);
        return url_parse(u, text);
    }
    /* Another kind of address, such as mailto: or ftp: */
    if (link[strcspn(link, ":/?#")] == ':') return "this kind of address is not supported";
    if (*link == '/') u->path[0] = 0;
    else {
        if ((end = strchr(u->path, '?'))) *end = 0;
        if (*link != '?' && *link != '#') strrchr(u->path, '/')[1] = 0;
    }
    error = add_path(u, link);
    clean_path(u->path);
    return error;
}
