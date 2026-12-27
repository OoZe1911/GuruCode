/* One HTTP request at a time, through bsdsocket.library. */
#ifndef NETWORK_H
#define NETWORK_H

#include <exec/types.h>

/* Every function that fails leaves a UTF-8 message here. `interrupted` is true
   if the cause is a Ctrl-C. */
extern const char *network_error;
extern BOOL interrupted;
extern LONG recv_count;                       /* number of recv() calls */

BOOL network_available(void);               /* is there a bsdsocket.library? */
/* If the connection kept is to the same server, it is used again and
   `network_reused` is true: the server may have closed it since. */
BOOL network_open(const char *host, LONG port, BOOL tls);
extern BOOL network_reused;
/* Instead of network_close, after an answer: opening HTTPS takes seconds. */
void network_keep(void);
void network_close(void);                    /* safe if nothing is open */
void network_end(void);                      /* before leaving the program */

/* Sending: everything goes through a small buffer. Between count_begin and
   count_end nothing is sent, only the size is measured. */
void count_begin(void);
LONG count_end(void);
void put(const char *text);
void put_part(const char *text, LONG n);
void put_number(LONG n);
void put_json(const char *utf8);           /* contents of a JSON string */
BOOL put_flush(void);                        /* flushes the buffer; FALSE on failure */

LONG response_status(void);                  /* HTTP status, or -1 */
extern char response_type[64];               /* Content-Type; both may be empty */
extern char response_location[900];          /* where a redirection leads */
extern LONG response_size;                   /* of the body, -1 if unknown */
/* Next byte of the body; -1 at the end or on failure (network_error). */
LONG response_byte(void);

#endif
