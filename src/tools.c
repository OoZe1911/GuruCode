#include <stdlib.h>
#include <string.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "config.h"
#include "history.h"
#include "json.h"
#include "tools.h"
#include "text.h"

const char tools_json[] =
    "[{\"type\":\"function\",\"function\":{\"name\":\"read\","
    "\"description\":\"Reads a text file. A long file is returned in several parts.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path, for example S:Startup-Sequence\"},"
    "\"line\":{\"type\":\"integer\",\"description\":\"First line to read, default 1\"}}}}},"

    "{\"type\":\"function\",\"function\":{\"name\":\"write\","
    "\"description\":\"Creates a text file or replaces it whole. To change part of a file, use edit.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\",\"content\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path\"},"
    "\"content\":{\"type\":\"string\",\"description\":\"Complete content of the file\"}}}}},"

    "{\"type\":\"function\",\"function\":{\"name\":\"edit\","
    "\"description\":\"Replaces one passage of a file and leaves the rest untouched. Read the file first.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\",\"old_text\",\"new_text\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path\"},"
    "\"old_text\":{\"type\":\"string\",\"description\":\"Exact passage to replace, found only once in the file\"},"
    "\"new_text\":{\"type\":\"string\",\"description\":\"Replaces old_text only. Never repeat here the lines before or after old_text\"}}}}}]";
const ULONG tools_json_size = sizeof tools_json;

static const char *const names[] = { "read", "write", "edit" };
enum { TOOL_READ, TOOL_WRITE, TOOL_EDIT, TOOL_COUNT };

BOOL tool_refused;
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
        const char *c = utf8_to_file(&e, *l++);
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

/* Tells the user and the model that all went well. */
static BOOL done(struct buffer *r, const char *message)
{
    print("  ");
    print(message);
    print("\n");
    return buffer_add_text(r, message);
}

static struct FileInfoBlock fib __attribute__((aligned(4)));

/* Fills `fib`; returns 0 or an AmigaDOS error. */
static LONG examine(const char *path)
{
    BPTR lock = Lock((STRPTR)path, ACCESS_READ);
    LONG code;

    if (!lock) return IoErr();
    code = Examine(lock, &fib) ? 0 : IoErr();
    UnLock(lock);
    return code;
}

/* --- Read --- */

static BOOL read_file(char *path, LONG first_line, struct buffer *r)
{
    BPTR f;
    LONG c = 0, line = 1, code = examine(path);
    ULONG line_end = 0;                     /* end of the last whole line */
    BOOL ok = TRUE;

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

/* --- Confirmation --- */

#define PREVIEW_LINES 16

/* Shows UTF-8 text with a sign before each line. Returns the lines left out. */
static LONG show_lines(const char *sign, const char *p, LONG max)
{
    LONG n = 0;

    while (*p) {
        if (n++ < max) print(sign);
        do {
            char one[2] = { *p, 0 };
            if (n <= max) print(one);
        } while (*p++ != '\n' && *p);
    }
    if (n && p[-1] != '\n' && n <= max) print("\n");
    if (n <= max) return 0;
    Printf("  ... %ld more lines\n", n - max);
    return n - max;
}

/* Shows the change and asks. `old` may be NULL. TRUE to go on. */
static BOOL confirm(const char *old, const char *new)
{
    LONG hidden = 0;
    char line[80];

    if (old) hidden = show_lines("- ", old, PREVIEW_LINES);
    hidden += show_lines("+ ", new, PREVIEW_LINES);
    if (!config.confirm) return TRUE;
    for (;;) {
        print(hidden ? "Yes / No / Always / View all? " : "Yes / No / Always? ");
        Flush(Output());
        if (!FGets(Input(), (STRPTR)line, sizeof line - 1)) {
            print("\n");
            return FALSE;
        }
        if (!IsInteractive(Input())) Printf("%s", (LONG)line);
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) return FALSE;
        switch (*line | 0x20) {
        case 'y': return TRUE;
        case 'n': return FALSE;
        case 'a':
            config.confirm = FALSE;
            print("  No more questions in this session. /confirm on to change that.\n");
            return TRUE;
        case 'v':
            if (old) show_lines("- ", old, 0x7FFFFFFF);
            show_lines("+ ", new, 0x7FFFFFFF);
        }
    }
}

static BOOL refused(struct buffer *r)
{
    print("  Not changed. What should be done instead?\n");
    tool_refused = TRUE;
    return buffer_add_text(r, "The user refused this change. Nothing was written.");
}

/* --- Write and edit --- */

#define TEMP_NAME "GuruCode.tmp"

struct piece { const char *p; LONG n; };

/* Can this file be written? `*exists` tells whether it is already there, and
   `fib` then describes it. Otherwise the error is reported and FALSE returned;
   `*ok` is FALSE if out of memory. */
static BOOL can_save(const char *path, BOOL *exists, struct buffer *r, BOOL *ok)
{
    char drawer[256];
    LONG code = examine(path), n = (char *)PathPart((STRPTR)path) - path;

    *exists = !code;
    if (!code && fib.fib_DirEntryType > 0)
        *ok = tool_error(r, "this is a drawer, not a file");
    else if (!code && (fib.fib_Protection & FIBF_WRITE))
        *ok = dos_error(r, ERROR_WRITE_PROTECTED);
    else if (code && code != ERROR_OBJECT_NOT_FOUND)
        *ok = dos_error(r, code);
    else if (strlen(path) + sizeof TEMP_NAME > sizeof drawer
             || same_word((char *)FilePart((STRPTR)path), TEMP_NAME)
             || !*(char *)FilePart((STRPTR)path))
        *ok = tool_error(r, "this file name cannot be used");
    else {
        BPTR lock;

        CopyMem((APTR)path, drawer, n);
        drawer[n] = 0;
        if ((lock = Lock((STRPTR)drawer, ACCESS_READ))) {
            UnLock(lock);
            return TRUE;
        }
        *ok = tool_error(r, "the drawer does not exist");
    }
    return FALSE;
}

/* Writes a temporary file next to the old one, then swaps them: a full disk
   never costs the old file. `fib` describes it if `exists`. Returns 0 or an
   AmigaDOS error. */
static LONG save(const char *path, const struct piece *pieces, int count, BOOL exists)
{
    char temp[256];
    LONG n = (char *)PathPart((STRPTR)path) - path, code = 0;
    BPTR f;
    int i;

    CopyMem((APTR)path, temp, n);
    temp[n] = 0;
    AddPart((STRPTR)temp, (STRPTR)TEMP_NAME, sizeof temp);
    if (!(f = Open((STRPTR)temp, MODE_NEWFILE))) return IoErr();
    for (i = 0; i < count && !code; i++)
        if (pieces[i].n && Write(f, (APTR)pieces[i].p, pieces[i].n) != pieces[i].n)
            code = IoErr() ? IoErr() : ERROR_DISK_FULL;
    if (!Close(f) && !code) code = IoErr() ? IoErr() : ERROR_DISK_FULL;
    if (!code && exists) {
        SetProtection((STRPTR)temp, fib.fib_Protection & ~FIBF_ARCHIVE);
        if (*fib.fib_Comment) SetComment((STRPTR)temp, fib.fib_Comment);
        if (!DeleteFile((STRPTR)path)) code = IoErr();
    }
    if (code) {
        SetProtection((STRPTR)temp, 0);
        DeleteFile((STRPTR)temp);
        return code;
    }
    if (Rename((STRPTR)temp, (STRPTR)path)) return 0;
    code = IoErr();
    Printf("  The new version was left in %s\n", (LONG)temp);
    return code;
}

static BOOL write_file(const char *path, char *content, struct buffer *r)
{
    struct piece piece;
    BOOL exists, ok = TRUE;
    LONG code;

    if (!can_save(path, &exists, r, &ok)) return ok;
    if (exists) Printf(" (replaces %ld bytes)\n", fib.fib_Size);
    else print(" (new file)\n");
    if (!confirm(NULL, content)) return refused(r);
    piece.p = to_latin1(content);
    piece.n = strlen(content);
    if ((code = save(path, &piece, 1, exists))) return dos_error(r, code);
    return done(r, "written");
}

/* Gives the model the lines it changed, with two lines around them, so that it
   can see a mistake. */
static BOOL show_result(const struct piece *p, struct buffer *r)
{
    LONG from = p[0].n, to = 0, i;
    int lines = 0;

    while (from && !(p[0].p[from - 1] == '\n' && ++lines == 3)) from--;
    for (lines = 0; to < p[2].n && !(p[2].p[to] == '\n' && ++lines == 3); to++) ;
    if (p[0].n - from + p[1].n + to > 2000) return TRUE;
    if (!buffer_add_text(r, ". These lines are now:\n")) return FALSE;
    for (i = from; i < p[0].n; i++) if (!add_latin1(r, p[0].p[i])) return FALSE;
    for (i = 0; i < p[1].n; i++) if (!add_latin1(r, p[1].p[i])) return FALSE;
    for (i = 0; i < to; i++) if (!add_latin1(r, p[2].p[i])) return FALSE;
    return TRUE;
}

static BOOL edit_file(const char *path, char *old, char *new, struct buffer *r)
{
    struct piece pieces[3];
    BOOL exists, ok = TRUE, agreed;
    LONG code, size, at, old_len;
    char *data;
    BPTR f;

    if (!can_save(path, &exists, r, &ok)) return ok;
    if (!exists) return dos_error(r, ERROR_OBJECT_NOT_FOUND);
    if (!*old) return tool_error(r, "old_text is empty");
    if (!strcmp(old, new)) return tool_error(r, "old_text and new_text are the same");
    if (!(size = fib.fib_Size)) return tool_error(r, "the file is empty, use write");
    if (!(data = mem_alloc(size))) return tool_error(r, "not enough memory for this file");
    if (!(f = Open((STRPTR)path, MODE_OLDFILE))) code = IoErr();
    else {
        code = Read(f, data, size) == size ? 0 : IoErr() ? IoErr() : ERROR_SEEK_ERROR;
        Close(f);
    }
    if (code) {
        ok = dos_error(r, code);
        goto end;
    }

    /* Shown as the model wrote them, searched as the file holds them. The
       search comes first, so `old` is converted in a copy. */
    old_len = strlen(old);
    {
        char *raw = mem_alloc(old_len + 1);

        if (!raw) {
            ok = tool_error(r, "not enough memory for this file");
            goto end;
        }
        strcpy(raw, old);
        to_latin1(raw);
        code = strlen(raw);
        at = find_bytes(data, size, raw, code, 0);
        exists = at >= 0 && find_bytes(data, size, raw, code, at + 1) >= 0;
        mem_free(raw, old_len + 1);
        old_len = code;
    }
    if (at < 0) {
        ok = tool_error(r, "old_text was not found. It must match the file exactly, spaces included. Read the file again");
        goto end;
    }
    if (exists) {
        ok = tool_error(r, "old_text was found several times. Include more of the text around it");
        goto end;
    }
    print("\n");
    agreed = confirm(old, new);
    if (!agreed) ok = refused(r);
    else {
        pieces[0].p = data;
        pieces[0].n = at;
        pieces[1].p = to_latin1(new);
        pieces[1].n = strlen(new);
        pieces[2].p = data + at + old_len;
        pieces[2].n = size - at - old_len;
        code = save(path, pieces, 3, TRUE);
        ok = code ? dos_error(r, code) : done(r, "changed") && show_result(pieces, r);
    }
end:
    mem_free(data, size);
    return ok;
}

/* --- */

static BOOL run(short tool, char *arguments, struct buffer *r)
{
    /* Locate everything before decoding: json_string modifies the text. */
    char *path = json_member(arguments, "path");
    char *line = json_member(arguments, "line");
    char *content = json_member(arguments, "content");
    char *old = json_member(arguments, "old_text");
    char *new = json_member(arguments, "new_text");
    LONG first_line = line ? atol(*line == '"' ? line + 1 : line) : 1;

    path = json_string(path);
    content = json_string(content);
    old = json_string(old);
    new = json_string(new);
    print("* ");
    print(tool_name(tool));
    if (tool == UNKNOWN_TOOL) return tool_error(r, "this tool does not exist");
    if (!path || !*path) return tool_error(r, "path is missing");
    print(" ");
    print(path);
    to_latin1(path);
    if (tool == TOOL_WRITE)
        return content ? write_file(path, content, r) : tool_error(r, "content is missing");
    if (tool == TOOL_EDIT)
        return old && new ? edit_file(path, old, new, r) : tool_error(r, "old_text or new_text is missing");
    if (first_line > 1) Printf(", line %ld", first_line);
    Flush(Output());
    return read_file(path, first_line, r);
}

BOOL tool_run(short tool, char *arguments, struct buffer *r)
{
    /* No "Please insert volume" window: the model gets the error instead. */
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR window = me->pr_WindowPtr;
    BOOL ok;

    me->pr_WindowPtr = (APTR)-1;
    ok = run(tool, arguments, r);
    me->pr_WindowPtr = window;
    return ok;
}
