/* Web addresses. No Amiga dependency. */
#ifndef URL_H
#define URL_H

struct url {
    int tls;                                /* https */
    long port;
    char host[128];
    char path[900];                         /* with the query, ready to be sent */
};

/* The full address. `text` needs the size of the structure. */
void url_write(const struct url *u, char *text);

/* Both return NULL, or what is wrong with the address. */
const char *url_parse(struct url *u, const char *text);
/* Follows a link or a redirection found at `u`. */
const char *url_follow(struct url *u, const char *link);

#endif
