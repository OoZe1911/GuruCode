/* Memory, growing text buffers and display, shared by the whole program. */
#ifndef COMMON_H
#define COMMON_H

#include <exec/types.h>

/* mem_alloc and mem_free are declared in history.h. */
extern APTR pool;
extern ULONG mem_used, mem_peak;

/* Text buffer that grows on demand and is kept from one use to the next. Set
   `n` to zero to empty it. Always zero-terminated after an append. */
struct buffer { char *t; ULONG n, size; };

BOOL buffer_add(struct buffer *b, char c);
BOOL buffer_add_text(struct buffer *b, const char *p); /* p may be empty */

extern BOOL console;                        /* output goes to a window */
void print(const char *utf8);
#define PLAIN_STYLE "\x9B" "0m"
void print_escape(const char *p);               /* console escape sequence */

#endif
