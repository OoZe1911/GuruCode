#include <stdlib.h>
#include <string.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "json.h"
#include "tools.h"
#include "text.h"

const char tools_json[] =
    "[{\"type\":\"function\",\"function\":{\"name\":\"read\","
    "\"description\":\"Reads a text file. A long file is returned in several parts.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path, for example S:Startup-Sequence\"},"
    "\"line\":{\"type\":\"integer\",\"description\":\"First line to read, default 1\"}}}}}]";
const ULONG tools_json_size = sizeof tools_json;

static const char *const names[] = { "read" };
enum { TOOL_READ, TOOL_COUNT };

static ULONG limit = 12000;               /* bytes returned by a tool */

short tool_index(const char *name)
{
    short i;

    for (i = 0; i < TOOL_COUNT; i++) if (!strcmp(name, names[i])) return i;
    return UNKNOWN_TOOL;
}

const char *tool_name(short i)
{
    return i >= 0 && i < TOOL_COUNT ? names[i] : "unknown";
}

/* A quarter of the context, at three bytes per token. */
void tools_set_limit(LONG context)
{
    limit = context * 3 / 4;
    if (limit < 500) limit = 500;
    if (limit > 32000) limit = 32000;
}

/* --- Helpers --- */

/* In place: the conversion never makes the text longer. */
static char *to_latin1(char *p)
{
    struct utf8 e = { 0, 0 };
    char *l = p, *s = p;

    while (*l) {
        const char *c = utf8_to_latin1(&e, *l++);
        while (*c) *s++ = *c++;
    }
    *s = 0;
    return p;
}

static BOOL add_latin1(struct buffer *r, unsigned char c)
{
    if (c < 0x80) return buffer_add(r, c);
    return buffer_add(r, 0xC0 | c >> 6) && buffer_add(r, 0x80 | (c & 0x3F));
}

static BOOL add_number(struct buffer *r, ULONG n)
{
    char t[12], *p = t + sizeof t - 1;

    *p = 0;
    do *--p = '0' + n % 10; while (n /= 10);
    return buffer_add_text(r, p);
}

/* Gives the AmigaDOS message to the model and displays it. */
static BOOL dos_error(struct buffer *r, LONG code)
{
    char t[82], *p = t;

    Fault(code, NULL, (STRPTR)t, sizeof t);
    Printf(": %s\n", (LONG)t);
    if (!buffer_add_text(r, "AmigaDOS error ") || !add_number(r, code)
        || !buffer_add_text(r, ": ")) return FALSE;
    while (*p) if (!add_latin1(r, *p++)) return FALSE;
    return TRUE;
}

static BOOL tool_error(struct buffer *r, const char *message)
{
    print(": ");
    print(message);
    print("\n");
    return buffer_add_text(r, "Error: ") && buffer_add_text(r, message);
}

/* --- Read --- */

static BOOL read_file(char *path, LONG first_line, struct buffer *r)
{
    static struct FileInfoBlock fib __attribute__((aligned(4)));
    BPTR f;
    LONG c = 0, line = 1, code;
    ULONG line_end = 0;                    /* end of the last whole line */
    BOOL ok = TRUE;

    if (!(f = Lock((STRPTR)path, ACCESS_READ))) return dos_error(r, IoErr());
    code = Examine(f, &fib) ? 0 : IoErr();
    UnLock(f);
    if (code) return dos_error(r, code);
    if (fib.fib_DirEntryType > 0)
        return tool_error(r, "this is a drawer, not a file");
    if (!(f = Open((STRPTR)path, MODE_OLDFILE))) return dos_error(r, IoErr());

    if (first_line < 1) first_line = 1;
    while (line < first_line && (c = FGetC(f)) >= 0) {
        if (c == '\n') {
            line++;
            if (!(line & 63) && (SetSignal(0, 0) & SIGBREAKF_CTRL_C)) break;
        }
    }
    while (ok && r->n < limit && (c = FGetC(f)) >= 0) {
        if (!c) {
            Close(f);
            r->n = 0;
            return tool_error(r, "binary file, not readable as text");
        }
        ok = add_latin1(r, c);
        if (c == '\n') { line++; line_end = r->n; }
    }
    if (ok && c >= 0) c = FGetC(f);         /* is there anything left? */
    Close(f);
    if (!ok) return FALSE;

    if (!r->n) {
        if (first_line > 1) return tool_error(r, "the file has fewer lines");
        print(": empty\n");
        return buffer_add_text(r, "[Empty file]");
    }
    Printf(" (%ld bytes%s)\n", r->n, (LONG)(c >= 0 ? ", cut" : ""));
    if (c < 0) return TRUE;
    if (!line_end)
        return buffer_add_text(r, "\n[Cut: this line is too long to be read whole]");
    r->n = line_end;
    return buffer_add_text(r, "[Cut here. To go on, read again with line=")
        && add_number(r, line) && buffer_add_text(r, "]");
}

/* --- */

BOOL tool_run(short tool, char *arguments, struct buffer *r)
{
    /* Locate everything before decoding: json_string modifies the text. */
    char *path = json_member(arguments, "path");
    char *line = json_member(arguments, "line");
    LONG first_line = line ? atol(*line == '"' ? line + 1 : line) : 1;

    path = json_string(path);
    print("* ");
    print(tool_name(tool));
    if (tool == UNKNOWN_TOOL) return tool_error(r, "this tool does not exist");
    if (!path || !*path) return tool_error(r, "path is missing");
    print(" ");
    print(path);
    if (first_line > 1) Printf(", line %ld", first_line);
    Flush(Output());
    return read_file(to_latin1(path), first_line, r);
}
