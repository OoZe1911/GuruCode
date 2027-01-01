#include <stdlib.h>
#include <string.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include "config.h"
#include "history.h"
#include "html.h"
#include "key.h"
#include "json.h"
#include "network.h"
#include "tools.h"
#include "text.h"
#include "tls.h"
#include "typed.h"
#include "url.h"

const char tools_json[] =
    "[{\"type\":\"function\",\"function\":{\"name\":\"read\","
    "\"description\":\"Reads a text file. A long file is returned in several parts.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path, for example S:Startup-Sequence\"},"
    "\"line\":{\"type\":\"integer\",\"description\":\"First line to read, default 1\"}}}}},"

    "{\"type\":\"function\",\"function\":{\"name\":\"write\","
    "\"description\":\"Creates a text file or replaces it whole. To change part of a file, use edit.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\",\"content\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path. A plain name is in the current drawer\"},"
    "\"content\":{\"type\":\"string\",\"description\":\"Complete content of the file\"}}}}},"

    "{\"type\":\"function\",\"function\":{\"name\":\"edit\","
    "\"description\":\"Replaces one passage of a file and leaves the rest untouched. Read the file first.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"path\",\"old_text\",\"new_text\"],\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"AmigaDOS path\"},"
    "\"old_text\":{\"type\":\"string\",\"description\":\"Exact passage to replace, found only once in the file\"},"
    "\"new_text\":{\"type\":\"string\",\"description\":\"Replaces old_text only. Never repeat here the lines before or after old_text\"}}}}},"

    "{\"type\":\"function\",\"function\":{\"name\":\"run\","
    "\"description\":\"Runs an AmigaDOS command and returns its output. It cannot ask the user anything.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"command\"],\"properties\":{"
    "\"command\":{\"type\":\"string\",\"description\":\"AmigaDOS command line\"}}}}},"

    "{\"type\":\"function\",\"function\":{\"name\":\"fetch\","
    "\"description\":\"Gives you the text of an internet page. Links in it look like <address>. With save_as, downloads a file to the disk instead.\","
    "\"parameters\":{\"type\":\"object\",\"required\":[\"url\"],\"properties\":{"
    "\"url\":{\"type\":\"string\",\"description\":\"Full address, with http:// or https://\"},"
    "\"save_as\":{\"type\":\"string\",\"description\":\"Only for a download: AmigaDOS path of the file to create\"},"
    "\"line\":{\"type\":\"integer\",\"description\":\"First line to read, default 1\"}}}}}]";
const ULONG tools_json_size = sizeof tools_json;

static const char *const names[] = { "read", "write", "edit", "run", "fetch" };
enum { TOOL_READ, TOOL_WRITE, TOOL_EDIT, TOOL_RUN, TOOL_FETCH, TOOL_COUNT };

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

/* What a tool answers must not look like the answer of the model. */
#define CALL_STYLE "\x9B" "33m"            /* bold is unreadable in narrow fonts */
#define RESULT_STYLE "\x9B" "34m"

static void print_result(const char *text)
{
    print_escape(RESULT_STYLE);
    print("  ");
    print(text);
    print_escape(PLAIN_STYLE);
    print("\n");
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

/* `shown` is for the user, `message` for the model. */
static BOOL tool_error_as(struct buffer *r, const char *shown, const char *message)
{
    print(": ");
    print(shown);
    print("\n");
    return buffer_add_text(r, "Error: ") && buffer_add_text(r, message);
}

static BOOL tool_error(struct buffer *r, const char *message)
{
    return tool_error_as(r, message, message);
}

/* Tells the user and the model that all went well. */
static BOOL done(struct buffer *r, const char *message)
{
    print_result(message);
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

/* Loads a whole file of `size` bytes, to be freed by the caller. NULL if it
   fails, with an AmigaDOS error in `*code`. */
static char *load_file(const char *path, LONG size, LONG *code)
{
    char *data = mem_alloc(size);
    BPTR f;

    *code = ERROR_NO_FREE_STORE;
    if (!data) return NULL;
    if (!(f = Open((STRPTR)path, MODE_OLDFILE))) *code = IoErr();
    else {
        *code = Read(f, data, size) == size ? 0 : IoErr() ? IoErr() : ERROR_SEEK_ERROR;
        Close(f);
    }
    if (!*code) return data;
    mem_free(data, size);
    return NULL;
}

/* --- Read --- */

/* Without it, the model gives up at once on a misspelt name. */
static const char not_found_hint[] =
    "The name may be misspelt. Call run now with List and the drawer, to find the right one.";

/* Stops at a page break: the Autodocs have one before each function, so that
   a function can be read alone in a very long file. */
#define PAGE_BREAK 12

/* In an AmigaGuide file, each page ends with this line. Read from a given line,
   such a file stops there too; read from the start, it does not. */
static const char guide_page_end[] = "@endnode";

static BOOL read_file(char *path, LONG first_line, struct buffer *r)
{
    BPTR f;
    LONG c = 0, line = 1, code = examine(path);
    ULONG line_end = 0;                     /* end of the last whole line */
    BOOL ok = TRUE;

    if (code) {
        ok = dos_error(r, code);
        if (ok && code == ERROR_OBJECT_NOT_FOUND) ok = buffer_add_text(r, "\n") && buffer_add_text(r, not_found_hint);
        return ok;
    }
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
        if (c == PAGE_BREAK && line > first_line && r->n == line_end) break;
        ok = add_latin1(r, c);
        if (c == '\n') {
            const char *start = r->t + line_end;
            BOOL page_end = first_line > 1 && r->n - line_end >= sizeof guide_page_end
                && !Strnicmp((STRPTR)start, (STRPTR)guide_page_end, sizeof guide_page_end - 1);

            line++;
            line_end = r->n;
            if (page_end) break;
        }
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

/* Shows ISO 8859-1 text, exactly what the file holds or will hold, with a sign
   before each line. Returns the number of lines left out. */
/* Pens 2 and 3 exist even on a Workbench with four colours. */
#define REMOVED_STYLE "\x9B" "33m"
#define ADDED_STYLE "\x9B" "32m"

static LONG show_lines(const char *sign, const char *style, const char *p, LONG len, LONG max)
{
    const char *end = p + len;
    BPTR out = Output();
    LONG n = 0;

    while (p < end) {
        BOOL shown = n++ < max;
        unsigned char c = 0;

        if (shown) {
            print_escape(style);
            print(sign);
        }
        while (p < end && (c = *p++) != '\n')
            if (shown && (c >= 0xA0 || (c >= 0x20 && c < 0x7F) || c == '\t')) FPutC(out, c);
        if (shown) {
            print_escape(PLAIN_STYLE);
            FPutC(out, '\n');
        }
    }
    if (n <= max) return 0;
    print_escape(RESULT_STYLE);
    Printf("  ... %ld more lines", n - max);
    print_escape(PLAIN_STYLE);
    print("\n");
    return n - max;
}

/* What was typed before a question cannot be its answer. The console holds our
   output while a line is being typed: the first Flush waits for its Return. */
static void drop_typed_ahead(void)
{
    BPTR in = Input();
    char c[32];

    if (!IsInteractive(in)) return;
    Flush(Output());
    Flush(in);
    SetMode(in, 1);
    while (WaitForChar(in, 1) && Read(in, c, sizeof c) > 0) ;
    SetMode(in, 0);
}

/* Asks the user. `flag` is the setting that "Always" turns off, `what` its
   name on screen. Returns the letter typed: y, n, or v if `view`. */
static char ask_user(int *flag, const char *what, BOOL view)
{
    char line[80];

    if (!*flag) return 'y';
    drop_typed_ahead();
    for (;;) {
        print(view ? "Yes / No / Always / View all? " : "Yes / No / Always? ");
        if (!read_typed("", line, sizeof line)) {
            print("\n");
            return 'n';
        }
        if (!IsInteractive(Input())) Printf("%s", (LONG)line);
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) return 'n';
        switch (*line | 0x20) {
        case 'y': return 'y';
        case 'n': return 'n';
        case 'v': if (view) return 'v'; break;
        case 'a':
            *flag = FALSE;
            Printf("  No more questions about %s in this session. /confirm on to change that.\n",
                   (LONG)what);
            return 'y';
        }
    }
}

/* Shows the change, both sides in ISO 8859-1, and asks. TRUE to go on. */
static BOOL confirm(const char *old, LONG old_len, const char *new, LONG new_len)
{
    LONG hidden = show_lines("- ", REMOVED_STYLE, old, old_len, PREVIEW_LINES)
                + show_lines("+ ", ADDED_STYLE, new, new_len, PREVIEW_LINES);
    char c;

    while ((c = ask_user(&config.confirm, "files", hidden != 0)) == 'v') {
        show_lines("- ", REMOVED_STYLE, old, old_len, 0x7FFFFFFF);
        show_lines("+ ", ADDED_STYLE, new, new_len, 0x7FFFFFFF);
    }
    return c == 'y';
}

static BOOL refused(struct buffer *r)
{
    print("  Not done. What should be done instead?\n");
    tool_refused = TRUE;
    return buffer_add_text(r, "The user refused. Nothing was done.");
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

/* New content first goes to a temporary file next to the old one, then takes its
   place: a full disk never costs the old file. Fills `temp`; 0 if it fails. */
static BPTR open_temp(const char *path, char temp[256])
{
    LONG n = (char *)PathPart((STRPTR)path) - path;

    CopyMem((APTR)path, temp, n);
    temp[n] = 0;
    AddPart((STRPTR)temp, (STRPTR)TEMP_NAME, 256);
    return Open((STRPTR)temp, MODE_NEWFILE);
}

/* Closes `f` and puts it in place, or deletes it if `code` is an error. `fib`
   describes the old file if `exists`. Returns 0 or an AmigaDOS error. */
static LONG swap_files(BPTR f, const char *temp, const char *path, BOOL exists, LONG code)
{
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

/* Returns 0 or an AmigaDOS error. */
static LONG save(const char *path, const struct piece *pieces, int count, BOOL exists)
{
    char temp[256];
    LONG code = 0;
    BPTR f = open_temp(path, temp);
    int i;

    if (!f) return IoErr();
    for (i = 0; i < count && !code; i++)
        if (pieces[i].n && Write(f, (APTR)pieces[i].p, pieces[i].n) != pieces[i].n)
            code = IoErr() ? IoErr() : ERROR_DISK_FULL;
    return swap_files(f, temp, path, exists, code);
}

/* Shows only the lines that differ: those at the start and at the end that stay
   the same are skipped. */
static BOOL confirm_rewrite(const char *old, LONG old_len, const char *new, LONG new_len)
{
    LONG start = 0, i, same = 0;

    /* A missing end of line at the very end must not hide equal lines. */
    if (old_len && old[old_len - 1] == '\n') old_len--;
    if (new_len && new[new_len - 1] == '\n') new_len--;
    if (old_len == new_len && !memcmp(old, new, old_len))
        print("  (only the end of the last line changes)\n");
    for (i = 0; i < old_len && i < new_len && old[i] == new[i]; i++)
        if (old[i] == '\n') { start = i + 1; same++; }
    old += start; old_len -= start;
    new += start; new_len -= start;
    for (i = 1, start = 0; i <= old_len && i <= new_len && old[old_len - i] == new[new_len - i]; i++)
        /* `i` bytes are the same: cut here if a line starts there in both. */
        if ((i == old_len || old[old_len - i - 1] == '\n')
            && (i == new_len || new[new_len - i - 1] == '\n')) start = i;
    if (start) same++;                      /* the last one has no end here */
    for (i = 1; i <= start; i++) if (old[old_len - i] == '\n') same++;
    if (same) Printf("  (%ld lines stay the same)\n", same);
    return confirm(old, old_len - start, new, new_len - start);
}

/* Recalls the rule of c_prompt when it matters. The rule itself must stay there: in
   the result of a tool, a model rightly takes it for an order from a stranger. */
static const char source_hint[] =
    "\n[C source: reread it before compiling, as your instructions say.]";

static BOOL add_source_hint(const char *path, struct buffer *r)
{
    ULONG n = strlen(path);

    return n < 2 || !same_word(path + n - 2, ".c") || buffer_add_text(r, source_hint);
}

static BOOL write_file(const char *path, char *content, struct buffer *r)
{
    struct piece piece;
    BOOL exists, ok = TRUE, agreed;
    LONG code, size;
    char *old;

    if (!can_save(path, &exists, r, &ok)) return ok;
    piece.p = to_latin1(content);
    piece.n = strlen(content);
    if (exists && (size = fib.fib_Size)) {
        if (!(old = load_file(path, size, &code))) return dos_error(r, code);
        Printf(" (replaces %ld bytes)\n", size);
        if (size == piece.n && !memcmp(old, piece.p, size)) {
            mem_free(old, size);
            return done(r, "the file already has this content");
        }
        agreed = confirm_rewrite(old, size, piece.p, piece.n);
        mem_free(old, size);
    } else {
        print(exists ? " (empty until now)\n" : " (new file)\n");
        agreed = confirm(NULL, 0, piece.p, piece.n);
    }
    if (!agreed) return refused(r);
    if ((code = save(path, &piece, 1, exists))) return dos_error(r, code);
    return done(r, "written") && add_source_hint(path, r);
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

/* The line of `p` around position `i`, for the user and for the model. */
static BOOL show_line_at(const char *name, const char *p, LONG n, LONG i, struct buffer *r)
{
    LONG from = i, to = i, k;

    while (from && p[from - 1] != '\n') from--;
    while (to < n && p[to] != '\n') to++;
    if (to - from > 200) to = from + 200;
    show_lines(name, RESULT_STYLE, p + from, to - from, 1);
    if (!buffer_add_text(r, name)) return FALSE;
    for (k = from; k < to; k++) if (!add_latin1(r, p[k])) return FALSE;
    return buffer_add(r, '\n');
}

/* The model gave a text that is not in the file. Shows where they differ, if the
   beginning is there. */
static BOOL misquoted(const char *data, LONG size, const char *old, LONG len, struct buffer *r)
{
    LONG skip = 0, same;
    long at = 0;

    if (!tool_error_as(r, "not changed, the model misquoted the file",
                       "old_text was not found. It must match the file exactly, spaces included.")) return FALSE;
    while (skip < len && (old[skip] == ' ' || old[skip] == '\n')) skip++;
    same = closest_match(data, size, old + skip, len - skip, &at);
    if (skip + same == len) same = 0;       /* only the spaces before it differ */
    else if (same < 8) return buffer_add(r, '\n') && show_line_at("  model: ", old, len, skip, r)
        && buffer_add_text(r, "This line is not in the file. Read the file again");
    return buffer_add_text(r, " The first difference is here:\n")
        && show_line_at("  file:  ", data, size, at + same, r)
        && show_line_at("  model: ", old, len, skip + same, r)
        && buffer_add_text(r, "Copy the line of the file, or use a shorter old_text");
}

static BOOL edit_file(const char *path, char *old, char *new, struct buffer *r)
{
    struct piece pieces[3];
    BOOL exists, ok = TRUE;
    LONG code, size, at, old_len, new_len;
    char *data;

    if (!can_save(path, &exists, r, &ok)) return ok;
    if (!exists) return dos_error(r, ERROR_OBJECT_NOT_FOUND);
    old_len = strlen(to_latin1(old));
    new_len = strlen(to_latin1(new));
    if (!old_len) return tool_error(r, "old_text is empty");
    if (!strcmp(old, new)) return tool_error_as(r, "not changed, the model gave the same text twice",
                                               "old_text and new_text are the same");
    if (!(size = fib.fib_Size)) return tool_error(r, "the file is empty, use write");
    if (!(data = load_file(path, size, &code))) return dos_error(r, code);

    at = find_bytes(data, size, old, old_len, 0);
    if (at < 0)
        ok = misquoted(data, size, old, old_len, r);
    else if (find_bytes(data, size, old, old_len, at + 1) >= 0)
        ok = tool_error_as(r, "not changed, this text is there several times in the file",
                           "old_text was found several times. Include more of the text around it");
    else {
        print("\n");
        if (!confirm(old, old_len, new, new_len)) ok = refused(r);
        else {
            pieces[0].p = data;
            pieces[0].n = at;
            pieces[1].p = new;
            pieces[1].n = new_len;
            pieces[2].p = data + at + old_len;
            pieces[2].n = size - at - old_len;
            code = save(path, pieces, 3, TRUE);
            ok = code ? dos_error(r, code) : done(r, "changed") && show_result(pieces, r)
                && add_source_hint(path, r);
        }
    }
    mem_free(data, size);
    return ok;
}

/* --- Run --- */

/* The command writes here. One file per GuruCode, by its Shell number. */
#define OUTPUT_NAME "T:GuruCode.out"

/* The Shell adds this line at the end, with the return code. */
#define MARK "[GuruCode RC "

/* Sends Ctrl-C to the Shell process that writes to `out`. */
static void break_command(BPTR out)
{
    ULONG i;

    Forbid();
    for (i = 1; i <= MaxCli(); i++) {
        struct Process *p = FindCliProc(i);
        struct CommandLineInterface *cli = p ? BADDR(p->pr_CLI) : NULL;

        if (cli && cli->cli_StandardOutput == out) Signal(&p->pr_Task, SIGBREAKF_CTRL_C);
    }
    Permit();
}

/* Waits until the command has closed its output, and opens it. A first Ctrl-C
   is passed on to the command, a second one stops waiting. 0 if it fails. */
static BPTR wait_output(const char *name, BPTR out, BOOL *stopped)
{
    BPTR f;

    *stopped = FALSE;
    while (!(f = Open((STRPTR)name, MODE_OLDFILE)) && IoErr() == ERROR_OBJECT_IN_USE) {
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
            if (*stopped) return 0;
            *stopped = TRUE;
            break_command(out);
        }
        Delay(2);
    }
    return f;
}

/* The models often join commands with ; as in Unix: only the first one runs. */
static const char comment_hint[] =
    "\n[Warning: everything after ; was ignored. In AmigaDOS it starts a comment. "
    "Put each command on its own line.]";
/* Search only returns 5, which the models do not understand. */
static const char search_hint[] =
    "\n[Search did not find this text. Try a shorter text or another file, or a whole "
    "drawer with ALL.]";
/* RX says "Command returned 5/1: Program not found" for a script that is there. */
static const char rexx_error[] = " 5/1:";
static const char rexx_hint[] =
    "\n[RX was found, but not the script, or the script does not start with a comment: "
    "its first line must be /* something */.]";

/* Reads the output of `command` from `f` into `r`, up to the limit, and shows it. */
static BOOL read_output(BPTR f, const char *command, struct buffer *r)
{
    char tail[65], *data, *mark = NULL, *p;
    LONG size, n, i, code = -1;
    BOOL ok = TRUE;

    Seek(f, 0, OFFSET_END);
    size = Seek(f, 0, OFFSET_BEGINNING);
    n = size < 64 ? size : 64;
    Seek(f, size - n, OFFSET_BEGINNING);
    if ((n = Read(f, tail, n)) < 0) n = 0;
    tail[n] = 0;
    for (i = 0; (i = find_bytes(tail, n, MARK, sizeof MARK - 1, i)) >= 0; i++) mark = tail + i;
    if (mark) {
        code = atol(mark + sizeof MARK - 1);
        size -= tail + n - mark;
    }
    n = size < (LONG)limit ? size : (LONG)limit;
    if (n > 0) {
        if (!(data = mem_alloc(n))) return FALSE;
        Seek(f, 0, OFFSET_BEGINNING);
        i = Read(f, data, n);
        i = strip_sequences(data, i);
        show_lines("  ", RESULT_STYLE, data, i > 0 ? i : 0, PREVIEW_LINES);
        for (p = data; ok && i > 0; i--, p++) if (*p) ok = add_latin1(r, *p);
        mem_free(data, n);
        if (ok && r->n && r->t[r->n - 1] != '\n') ok = buffer_add(r, '\n');
    } else ok = buffer_add_text(r, "[No output]\n");
    if (ok && size > n) ok = buffer_add_text(r, "[Output cut here, it was too long]\n");
    if (code > 0) {
        print_escape(RESULT_STYLE);
        Printf("  return code %ld", code);
        print_escape(PLAIN_STYLE);
        print("\n");
    }
    return ok && buffer_add_text(r, "[Return code ")
        && (code < 0 ? buffer_add_text(r, "unknown") : add_number(r, code))
        && buffer_add_text(r, "]")
        && (code != 5 || !last_command_is(command, "search") || buffer_add_text(r, search_hint))
        && (code != 5 || find_bytes(r->t, r->n, rexx_error, sizeof rexx_error - 1, 0) < 0
            || buffer_add_text(r, rexx_hint))
        && (!has_comment(command) || buffer_add_text(r, comment_hint));
}

/* Shell line that adds the drawer of GuruCode to the command path, or empty. */
static char path_line[280];

/* Is this command next to GuruCode? If so, let the run tool find it there.
   Each command has its own Shell: the path of the user does not change. */
BOOL find_beside(const char *command)
{
    static const char start[] = "Path >NIL: \"", end[] = "\" ADD\n";
    BPTR home = GetProgramDir(), old, lock;
    BOOL is_file = FALSE;

    if (!home) return FALSE;
    old = CurrentDir(home);
    if ((lock = Lock((STRPTR)command, ACCESS_READ))) {
        is_file = Examine(lock, &fib) && fib.fib_DirEntryType < 0;  /* not a drawer */
        UnLock(lock);
    }
    CurrentDir(old);
    if (!is_file) return FALSE;
    strcpy(path_line, start);
    if (!NameFromLock(home, (STRPTR)path_line + sizeof start - 1,
                      sizeof path_line - sizeof start - sizeof end)) {
        *path_line = 0;
        return FALSE;
    }
    strcat(path_line, end);
    return TRUE;
}

static BOOL run_command(char *command, struct buffer *r)
{
    /* Without FailAt, a serious error would stop the Shell before the mark. */
    static const char start[] = "FailAt 2000000000\n";
    static const char end[] = "\nEcho \"" MARK "$RC]\"\n";
    LONG len = sizeof start + strlen(path_line) + strlen(command) + sizeof end;
    BPTR in, out, f;
    char name[32], *line;
    BOOL stopped, ok;
    LONG code;
    struct Process *me = (struct Process *)FindTask(NULL);
    LONG number = me->pr_TaskNum;

    if (ask_user(&config.confirm_run, "commands", FALSE) != 'y') return refused(r);

    strcpy(name, OUTPUT_NAME);
    line = name + strlen(name);
    do *line++ = '0' + number % 10; while (number /= 10);
    *line = 0;
    if (!(line = mem_alloc(len))) return FALSE;
    strcpy(line, start);
    strcat(line, path_line);
    strcat(line, command);
    strcat(line, end);
    in = Open((STRPTR)"NIL:", MODE_OLDFILE);
    out = Open((STRPTR)name, MODE_NEWFILE);
    code = IoErr();
    if (in && out) {
        struct TagItem tags[] = {
            { SYS_Input, in }, { SYS_Output, out }, { SYS_Asynch, TRUE },
            { SYS_UserShell, TRUE }, { NP_WindowPtr, (ULONG)-1 },
            { NP_StackSize, 32768 }, { TAG_DONE, 0 }
        };
        code = SystemTagList((STRPTR)line, tags) == -1 ? IoErr() : 0;
    }
    mem_free(line, len);
    if (!in || !out || code) {              /* otherwise the Shell closes them */
        if (in) Close(in);
        if (out) Close(out);
        return dos_error(r, code ? code : ERROR_NO_FREE_STORE);
    }

    f = wait_output(name, out, &stopped);
    if (f) {
        ok = read_output(f, command, r);
        Close(f);
        DeleteFile((STRPTR)name);
        if (ok && stopped) ok = buffer_add_text(r, "\n[Interrupted by the user]");
    } else if (stopped) {
        print_result("The command is still running.");
        ok = buffer_add_text(r, "The user stopped waiting. The command is still running.");
    } else ok = dos_error(r, IoErr());
    /* Raise it again: the agent must stop too. */
    if (stopped) SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
    return ok;
}

static const char key_refused[] = "this file holds a private key of the user and stays closed";

/* --- Fetch --- */

static struct url url;

/* Asks for `url`, following redirections. Returns the HTTP code, or -1 with an
   error in network_error. The answer is ready to be read. */
static LONG request_url(void)
{
    static char full[sizeof url];
    LONG code = -1;
    int i;

    for (i = 0; i < 6; i++) {
        network_close();
        if (!network_open(url.host, url.port, url.tls)) return -1;
        put("GET ");
        put(url.path);
        put(" HTTP/1.1\r\nHost: ");
        put(url.host);
        if (url.port != (url.tls ? 443 : 80)) {
            put(":");
            put_number(url.port);
        }
        put("\r\nUser-Agent: AmigaOS\r\nAccept: text/html, text/plain, */*\r\n"
            "Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
        if (!put_flush() || (code = response_status()) < 0) return -1;
        if (code < 301 || code > 308 || !*response_location) return code;
        if (url_follow(&url, response_location)) return code;
        print_escape(RESULT_STYLE);
        print("  -> ");
        url_write(&url, full);
        print(full);
        print_escape(PLAIN_STYLE);
        print("\n");
    }
    return code;
}

/* The page read by the model: only its lines from `page_first` on, up to the
   limit. */
static struct buffer *page;
static LONG page_line, page_first;
static ULONG page_line_end;                 /* end of the last whole line kept */
static struct guess page_guess;
static BOOL page_full, page_failed;

static void add_to_page(char c)
{
    const char *p;

    for (p = guess_utf8(&page_guess, c); *p && !page_full; p++) {
        if (page_line >= page_first) {
            /* Addresses cost many tokens: half of what other tools may return. */
            if (page->n >= limit / 2) { page_full = TRUE; return; }
            if (!buffer_add(page, *p)) { page_failed = page_full = TRUE; return; }
        }
        if (*p == '\n') {
            page_line++;
            page_line_end = page->n;
        }
    }
}

/* Once the question is answered, a message has its own line. */
static BOOL fetch_error(struct buffer *r, const char *message)
{
    print_result(message);
    return buffer_add_text(r, "Error: ") && buffer_add_text(r, message);
}

static BOOL read_page(LONG first_line, struct buffer *r)
{
    BOOL html = find_bytes(response_type, strlen(response_type), "html", 4, 0) >= 0;
    LONG c, size = 0;

    page = r;
    page_line = 1;
    page_first = first_line;
    page_line_end = 0;
    memset(&page_guess, 0, sizeof page_guess);
    page_full = page_failed = FALSE;
    if (html) html_start(add_to_page, &url);
    while (!page_full && (c = response_byte()) >= 0) {
        if (!c) {
            r->n = 0;
            return fetch_error(r, "this is not text. To download it, call fetch again with save_as, the file to create");
        }
        size++;
        if (html) html_byte(c);
        else if (c != '\r') add_to_page(c);
    }
    if (!page_full && html) html_end();
    if (!page_full) add_to_page(0);
    if (page_failed) return FALSE;
    if (network_error) {
        r->n = 0;
        return fetch_error(r, network_error);
    }
    if (!r->n) return fetch_error(r, first_line > 1 ? "the page has fewer lines" : "the page is empty");
    print_escape(RESULT_STYLE);
    Printf("  %ld bytes received, %ld bytes of text%s", size, r->n, (LONG)(page_full ? ", cut" : ""));
    print_escape(PLAIN_STYLE);
    print("\n");
    if (!page_full) return TRUE;
    if (!page_line_end) return buffer_add_text(r, "\n[Cut: this line is too long to be read whole]");
    r->n = page_line_end;
    return buffer_add_text(r, "[The page is longer: this is only a part. For the rest, fetch it again with line=")
        && add_number(r, page_line) && buffer_add_text(r, "]");
}

static void show_progress(LONG size)
{
    if (!console) return;
    Printf("\r  %ld KB", size / 1024);
    if (response_size > 0) Printf(" of %ld", response_size / 1024);
    Flush(Output());
}

static BOOL download(const char *path, BOOL exists, struct buffer *r)
{
    char temp[256], block[512];
    BPTR f = open_temp(path, temp);
    LONG c = 0, n, size = 0, code = 0;

    if (!f) return dos_error(r, IoErr());
    while (!code && c >= 0) {
        for (n = 0; n < (LONG)sizeof block && (c = response_byte()) >= 0; n++) block[n] = c;
        if (n && FWrite(f, block, n, 1) != 1) code = IoErr() ? IoErr() : ERROR_DISK_FULL;
        size += n;
        if (!(size & 32767)) show_progress(size);
    }
    print_escape("\r\x9B" "K");
    if (network_error) {                    /* an incomplete file is of no use */
        swap_files(f, temp, path, exists, ERROR_BREAK);
        return fetch_error(r, network_error);
    }
    if ((code = swap_files(f, temp, path, exists, code))) return dos_error(r, code);
    print_escape(RESULT_STYLE);
    Printf("  %ld bytes downloaded", size);
    print_escape(PLAIN_STYLE);
    print("\n");
    return buffer_add_text(r, "Downloaded, ") && add_number(r, size) && buffer_add_text(r, " bytes");
}

static BOOL fetch(const char *address, char *path, LONG first_line, struct buffer *r)
{
    const char *error = url_parse(&url, address);
    BOOL exists = FALSE, ok = TRUE;
    LONG code;

    if (error) return tool_error(r, error);
    if (url.tls && !tls_available())
        return tool_error(r, "https needs AmiSSL, which is not installed on this Amiga. Only http:// addresses work");
    if (path && *path) {
        print(" to ");
        print(path);
        if (is_key_file(to_latin1(path))) return tool_error(r, key_refused);
        if (!can_save(path, &exists, r, &ok)) return ok;
        if (exists) Printf(" (replaces %ld bytes)", fib.fib_Size);
    } else {
        path = NULL;
        if (first_line > 1) Printf(", line %ld", first_line);
    }
    print("\n");
    if (ask_user(&config.confirm_fetch, "the internet", FALSE) != 'y') return refused(r);
    /* "Always" for the internet says nothing about losing a file. */
    if (exists && !config.confirm_fetch) {
        if (ask_user(&config.confirm, "files", FALSE) != 'y') return refused(r);
    }

    code = request_url();
    if (code < 0) ok = fetch_error(r, network_error);
    else if (code != 200) {
        print_escape(RESULT_STYLE);
        Printf("  HTTP error %ld", code);
        print_escape(PLAIN_STYLE);
        print("\n");
        ok = buffer_add_text(r, "Error: the server answered with HTTP code ") && add_number(r, code);
    } else ok = path ? download(path, exists, r) : read_page(first_line, r);
    network_close();
    /* Raise it again: the agent must stop too. */
    if (interrupted) SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
    return ok;
}

/* --- */

static BOOL dispatch(short tool, char *arguments, struct buffer *r)
{
    /* Locate everything before decoding: json_string modifies the text. */
    char *path = json_member(arguments, "path");
    char *line = json_member(arguments, "line");
    char *content = json_member(arguments, "content");
    char *old = json_member(arguments, "old_text");
    char *new = json_member(arguments, "new_text");
    char *command = json_member(arguments, "command");
    char *address = json_member(arguments, "url");
    char *save_as = json_member(arguments, "save_as");
    const char *text;
    LONG first_line = line ? atol(*line == '"' ? line + 1 : line) : 1;

    path = json_string(path);
    content = json_string(content);
    old = json_string(old);
    new = json_string(new);
    command = json_string(command);
    address = json_string(address);
    save_as = json_string(save_as);
    text = tool == TOOL_RUN ? command : tool == TOOL_FETCH ? address : path;
    print_escape(CALL_STYLE);
    print("* ");
    print(tool_name(tool));
    if (text) {
        print(" ");
        print(text);
    }
    print_escape(PLAIN_STYLE);
    if (tool == UNKNOWN_TOOL)               /* often the name of a command */
        return tool_error(r, "this tool does not exist")
            && buffer_add_text(r, ". The only tools are read, write, edit, run and fetch. "
                                  "To launch a command or a program, call run with its command line.");
    if (tool == TOOL_RUN) {
        if (!command || !*command) return tool_error(r, "command is missing");
        print("\n");
        return run_command(to_latin1(command), r);
    }
    if (tool == TOOL_FETCH)
        return address ? fetch(address, save_as, first_line, r) : tool_error(r, "url is missing");
    if (!path || !*path) return tool_error(r, "path is missing");
    if (is_key_file(to_latin1(path))) return tool_error(r, key_refused);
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
    ok = dispatch(tool, arguments, r);
    hide_key(r);
    me->pr_WindowPtr = window;
    return ok;
}
