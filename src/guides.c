#include <string.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "config.h"
#include "guides.h"
#include "text.h"

#define DRAWER "PROGDIR:Guides"
#define MAX_TEXT 4000                       /* bytes sent with every request */

struct buffer guides;
int guide_count;
BOOL has_autodocs;
char autodocs[256];

/* Their real path: in a command of the run tool, PROGDIR: is the drawer of this
   command (C: for List), not ours. */
static char drawer[256];

/* The headers of the NDK. Without their path, the model searches the whole disk. */
#define ONE_HEADER "vincludeos3:intuition/screens.h"
static const char headers_prompt[] =
    "\nThe C headers of AmigaOS (structures, tags, constants) are in ";
static const char headers_example[] =
    ". To look up a name, search the header of its subject, for example:\nSearch ";
static const char headers_end[] = "/intuition/screens.h \"SA_\"\n"
    "For the arguments of a function, search the file of its library in clib instead: "
    "clib/graphics_protos.h, clib/intuition_protos.h... Never search all the headers: it is slow.";

static const char guides_prompt[] = "\nGuides, with their subject after the semicolon:\n";

/* At the end, or the model forgets it. */
static const char guides_rule[] =
    "Before a task that matches the subject of a guide, first call read with the path "
    "of this guide, then work from it.";

/* How to use the Autodocs is in this guide: said here, it disturbed requests that
   had nothing to do with C. Only their drawer is added to its subject. */
#define AUTODOCS_GUIDE "autodocs.txt"

/* Other files (icons, those of the emulator...) are ignored. */
static BOOL usable(const char *name, BOOL has_c, BOOL has_python)
{
    const char *end = strrchr(name, '.');

    if (!end || end == name) return FALSE;
    if (same_word(name, AUTODOCS_GUIDE)) return has_autodocs;
    if (same_word(end, ".c")) return has_c;
    if (same_word(end, ".py")) return has_python;
    return same_word(end, ".txt") || same_word(end, ".rexx");
}

/* Adds the first line of the guide, without its comment marks. */
static BOOL add_subject(const char *path, BOOL with_drawer)
{
    static const char marks[] = "/*#;\" \t\r\n";
    char line[120], utf8[2 * sizeof line], *p = line;
    char docs[2 * sizeof autodocs];
    BPTR f = Open((STRPTR)path, MODE_OLDFILE);
    size_t n;

    if (!f) return TRUE;
    if (!FGets(f, (STRPTR)line, sizeof line - 1)) *line = 0;
    Close(f);
    while (*p && strchr(marks, *p)) p++;
    n = strlen(p);
    while (n && strchr(marks, p[n - 1])) p[--n] = 0;
    latin1_to_utf8(p, utf8);
    if (!buffer_add_text(&guides, utf8)) return FALSE;
    if (!with_drawer) return TRUE;
    latin1_to_utf8(autodocs, docs);
    return buffer_add_text(&guides, ", in ") && buffer_add_text(&guides, docs);
}

static BOOL list_guides(BOOL has_c, BOOL has_python)
{
    static struct FileInfoBlock fib __attribute__((aligned(4)));
    BPTR lock = Lock((STRPTR)DRAWER, ACCESS_READ);
    BOOL ok = TRUE;

    if (!lock) return TRUE;
    if (!NameFromLock(lock, (STRPTR)drawer, sizeof drawer)) strcpy(drawer, DRAWER);
    if (Examine(lock, &fib) && fib.fib_DirEntryType > 0)
        while (ok && guides.n < MAX_TEXT && ExNext(lock, &fib)) {
            const char *name = (const char *)fib.fib_FileName;
            char path[sizeof drawer + sizeof fib.fib_FileName + 1];
            char utf8[2 * sizeof path];

            if (fib.fib_DirEntryType > 0 || !usable(name, has_c, has_python)) continue;
            strcpy(path, drawer);
            strcat(path, "/");
            strcat(path, name);
            latin1_to_utf8(path, utf8);
            ok = (guide_count++ || buffer_add_text(&guides, guides_prompt))
                && buffer_add_text(&guides, utf8) && buffer_add_text(&guides, " ; ")
                && add_subject(path, same_word(name, AUTODOCS_GUIDE))
                && buffer_add(&guides, '\n');
        }
    UnLock(lock);
    return ok && (!guide_count || buffer_add_text(&guides, guides_rule));
}

/* Finds the real path of the Autodocs. With vincludeos3:, an assign to several
   drawers, a file opens but List and Search ALL only look in the first one. */
static BOOL find_autodocs(void)
{
    BPTR lock = Lock((STRPTR)config.autodocs, ACCESS_READ);

    if (!lock) return FALSE;
    if (!NameFromLock(lock, (STRPTR)autodocs, sizeof autodocs))
        strcpy(autodocs, config.autodocs);
    UnLock(lock);
    return TRUE;
}

/* From the lock of one header: the assign also has a drawer of vbcc, without them. */
static BOOL add_headers(void)
{
    char path[256], utf8[2 * sizeof path];
    BPTR lock = Lock((STRPTR)ONE_HEADER, ACCESS_READ);
    BOOL known;

    if (!lock) return TRUE;
    known = NameFromLock(lock, (STRPTR)path, sizeof path) != 0;
    UnLock(lock);
    if (!known) return TRUE;
    *PathPart((STRPTR)path) = 0;            /* less screens.h, then intuition */
    *PathPart((STRPTR)path) = 0;
    latin1_to_utf8(path, utf8);
    return buffer_add_text(&guides, headers_prompt) && buffer_add_text(&guides, utf8)
        && buffer_add_text(&guides, headers_example) && buffer_add_text(&guides, utf8)
        && buffer_add_text(&guides, headers_end);
}

BOOL find_guides(BOOL has_c, BOOL has_python)
{
    /* No "Please insert volume" window if an assign does not exist. */
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR window = me->pr_WindowPtr;
    BOOL ok;

    me->pr_WindowPtr = (APTR)-1;
    has_autodocs = has_c && find_autodocs();
    ok = buffer_add_text(&guides, "") && (!has_c || add_headers()) && list_guides(has_c, has_python);
    me->pr_WindowPtr = window;
    return ok;
}
