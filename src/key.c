#include <string.h>
#include <proto/dos.h>
#include "config.h"
#include "key.h"

char api_key[300];

static const char key_letters[] = "abcdefghijklmnopqrstuvwxyz"
                                  "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.";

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
    if (n < 16 || n >= sizeof api_key || strspn(line, key_letters) != n)
        return "its first line does not hold a key";
    strcpy(api_key, line);
    memset(line, 0, sizeof line);
    return NULL;
}

BOOL is_key_file(const char *path)
{
    size_t n = strlen(path);
    BPTR a, b;
    BOOL same;

    if (n >= 4 && same_word(path + n - 4, ".key")) return TRUE;
    if (!*config.key_file) return FALSE;
    a = Lock((STRPTR)config.key_file, ACCESS_READ);
    b = Lock((STRPTR)path, ACCESS_READ);
    same = a && b && SameLock(a, b) == LOCK_SAME;
    if (a) UnLock(a);
    if (b) UnLock(b);
    return same;
}

/* OpenAI and Anthropic both start their keys with sk-. */
static BOOL looks_like_key(const char *text, ULONG i)
{
    return !strncmp(text + i, "sk-", 3) && strspn(text + i, key_letters) >= 20
        && (!i || !strchr(key_letters, text[i - 1]));
}

/* Its beginning is enough: the text may have been cut in the middle of the key. */
void hide_key(struct buffer *text)
{
    ULONG i;

    if (text->n < 12) return;
    for (i = 0; i + 12 <= text->n; i++)
        if ((*api_key && !memcmp(text->t + i, api_key, 12)) || looks_like_key(text->t, i))
            while (i < text->n && (unsigned char)text->t[i] > ' ') text->t[i++] = '*';
}
