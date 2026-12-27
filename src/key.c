#include <string.h>
#include <proto/dos.h>
#include "config.h"
#include "key.h"

char api_key[300];

const char *key_load(void)
{
    char line[sizeof api_key + 2];
    BPTR f = Open((STRPTR)config.key_file, MODE_OLDFILE);
    size_t n;

    *api_key = 0;
    if (!f) return "there is no such file. Create it, with the key alone on its first line";
    if (!FGets(f, (STRPTR)line, sizeof line - 1)) *line = 0;
    Close(f);
    n = strcspn(line, " \t\r\n");
    line[n] = 0;
    /* Anything else would change the request. */
    if (n < 16 || n >= sizeof api_key || strspn(line, "abcdefghijklmnopqrstuvwxyz"
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") != n)
        return "its first line does not hold a key";
    strcpy(api_key, line);
    memset(line, 0, sizeof line);
    return NULL;
}

BOOL is_key_file(const char *path)
{
    BPTR a = Lock((STRPTR)config.key_file, ACCESS_READ), b = Lock((STRPTR)path, ACCESS_READ);
    BOOL same = a && b && SameLock(a, b) == LOCK_SAME;

    if (a) UnLock(a);
    if (b) UnLock(b);
    return same;
}

/* Its beginning is enough: the text may have been cut in the middle of the key. */
void hide_key(struct buffer *text)
{
    ULONG i;

    if (!*api_key || text->n < 12) return;
    for (i = 0; i + 12 <= text->n; i++)
        if (!memcmp(text->t + i, api_key, 12))
            while (i < text->n && (unsigned char)text->t[i] > ' ') text->t[i++] = '*';
}
