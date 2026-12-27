/* HTTPS through AmiSSL 6.1 or later. The library is large: it is only opened by
   the first connection that needs it, then kept until tls_end. */
#ifndef TLS_H
#define TLS_H

#include <exec/types.h>

BOOL tls_available(void);                   /* is AmiSSL installed? */

/* Secures the connected socket and checks the certificate of `host`. Returns
   NULL, or an error message. `bsdsocket` must stay open until tls_end. */
const char *tls_open(struct Library *bsdsocket, LONG sock, const char *host);
void tls_close(void);                       /* the connection, not the library */
LONG tls_send(const char *p, LONG n);       /* as send() */
LONG tls_recv(unsigned char *p, LONG n);    /* as recv() */
void tls_end(void);                         /* closes the library */

#endif
