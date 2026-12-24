#include <proto/exec.h>
#include <proto/dos.h>
#include "common.h"
#include "history.h"
#include "text.h"

APTR pool;
ULONG mem_used, mem_peak;
BOOL console;

void *mem_alloc(unsigned long n)
{
    void *p = AllocPooled(pool, n);

    if (p && (mem_used += n) > mem_peak) mem_peak = mem_used;
    return p;
}

void mem_free(void *p, unsigned long n)
{
    FreePooled(pool, p, n);
    mem_used -= n;
}

#define MAX_BUFFER 262144UL

BOOL buffer_add(struct buffer *b, char c)
{
    if (b->n + 1 >= b->size) {
        ULONG size = b->size ? b->size * 2 : 1024;
        char *t;

        if (size > MAX_BUFFER || !(t = mem_alloc(size))) return FALSE;
        if (b->t) {
            CopyMem(b->t, t, b->size);
            mem_free(b->t, b->size);
        }
        b->t = t;
        b->size = size;
    }
    b->t[b->n++] = c;
    b->t[b->n] = 0;
    return TRUE;
}

BOOL buffer_add_text(struct buffer *b, const char *p)
{
    if (!*p) {
        if (!buffer_add(b, 0)) return FALSE;
        b->n--;
    }
    while (*p) if (!buffer_add(b, *p++)) return FALSE;
    return TRUE;
}

void print(const char *p)
{
    static struct utf8 state;
    BPTR s = Output();

    while (*p) FPuts(s, (STRPTR)utf8_to_latin1(&state, *p++));
}

/* Not converted, and never written to a file. */
void print_escape(const char *p)
{
    if (console) FPuts(Output(), (STRPTR)p);
}
