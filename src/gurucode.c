/* GuruCode, a small coding agent for AmigaOS.
   All internal text is UTF-8, converted when displayed. */
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "common.h"
#include "history.h"
#include "json.h"
#include "tools.h"
#include "network.h"
#include "text.h"

long __stack = 32768;

static const char version[] __attribute__((used)) =
    "$VER: GuruCode 0.4 (24.12.2026)";

#define ARG_TEMPLATE "HOST/K,PORT/K/N,CONTEXT/K/N,NOTHINK/S,STATS/S,PROMPT/F"
enum { A_HOST, A_PORT, A_CONTEXT, A_NOTHINK, A_STATS, A_PROMPT, A_COUNT };

static const char system_prompt[] =
    "You are GuruCode, an assistant working on an Amiga running AmigaOS 3.2. "
    "Always answer in the language the user writes in. Be brief and use plain "
    "text, without Markdown or emoji. You have tools: use them to check rather "
    "than guess. After an error, try another way before giving up.";

static const char help_text[] =
    "/new   start a new conversation\n"
    "/quit  leave GuruCode (or Ctrl-\\)\n"
    "/help  show this list\n"
    "Ctrl-C interrupts an answer.\n";

/* --- Settings --- */

static const char *host = "127.0.0.1";
static LONG port = 8081;
static LONG context;                       /* of the model, in tokens */
static BOOL thinking, stats;

static struct buffer received, answer;         /* received line; text from the model */

/* Tools called in the current answer. Any beyond this are ignored: seeing no
   result for them, the model will ask again. */
#define MAX_CALLS 8
static struct { struct buffer arguments; short tool; } calls[MAX_CALLS];
static int call_count;

/* --- Display --- */

static void show_thinking(BOOL start)
{
    if (!console) return;
    if (start) print("Thinking...");
    else print_escape("\r\x9B" "K");
    Flush(Output());
}

static LONG now(void)                   /* in 1/50 s */
{
    struct DateStamp d;

    DateStamp(&d);
    return d.ds_Minute * 3000 + d.ds_Tick;
}

/* --- Request --- */

/* One turn of the model: its text, if any, and the tools it calls. Returns the
   last message used. */
static const struct message *put_model_turn(const struct message *m)
{
    const struct message *last = m;

    put(",{\"role\":\"assistant\",\"content\":\"");
    /* Several texts in a row: a note about forgotten messages, then the answer. */
    for (; m && m->role == MODEL; last = m, m = m->next) {
        if (last != m) put("\\n");
        put_json(m->text);
    }
    put("\"");
    if (m && m->role == CALL) {
        const char *before = ",\"tool_calls\":[";

        for (; m && m->role == CALL; last = m, m = m->next) {
            put(before);
            put("{\"type\":\"function\",\"id\":\"c");
            put_number(m->number);
            put("\",\"function\":{\"name\":\"");
            put(tool_name(m->tool));
            put("\",\"arguments\":\"");
            put_json(m->text);
            put("\"}}");
            before = ",";
        }
        put("]");
    }
    put("}");
    return last;
}

static void put_body(void)
{
    const struct message *m;

    put("{\"stream\":true,\"stream_options\":{\"include_usage\":true}"
         ",\"messages\":[{\"role\":\"system\",\"content\":\"");
    put_json(system_prompt);
    put("\"}");
    for (m = history_first(); m; m = m->next) {
        if (m->role == USER) {
            put(",{\"role\":\"user\",\"content\":\"");
            put_json(m->text);
            put("\"}");
        } else if (m->role == RESULT) {
            put(",{\"role\":\"tool\",\"tool_call_id\":\"c");
            put_number(m->number);
            put("\",\"content\":\"");
            put_json(m->text);
            put("\"}");
        } else m = put_model_turn(m);
    }
    put("],\"tools\":");
    put(tools_json);
    if (!thinking)
        put(",\"reasoning_budget_tokens\":0,"
             "\"chat_template_kwargs\":{\"enable_thinking\":false}");
    put("}");
}

static void put_request_line(const char *start)
{
    put(start);
    put(" HTTP/1.1\r\nHost: ");
    put(host);
    put(":");
    put_number(port);
    put("\r\nConnection: close\r\n");
}

static BOOL send_request(void)
{
    LONG size;

    count_begin();
    put_body();
    size = count_end();

    put_request_line("POST /v1/chat/completions");
    put("Content-Type: application/json\r\nContent-Length: ");
    put_number(size);
    put("\r\n\r\n");
    put_body();
    return put_flush();
}

/* Context size announced by the server, 0 if unknown. The reply is about 20 KB:
   we scan it without keeping it. */
static LONG query_context(void)
{
    static const char key[] = "\"n_ctx\":";
    LONG c, n = 0;
    int i = 0;

    if (network_open(host, port)) {
        put_request_line("GET /props");
        put("\r\n");
        if (put_flush() && response_status() == 200) {
            while (key[i] && (c = response_byte()) >= 0)
                i = c == key[i] ? i + 1 : c == key[0];
            if (!key[i])
                while ((c = response_byte()) == ' ' || (c >= '0' && c <= '9'))
                    if (c != ' ') n = n * 10 + c - '0';
        }
    }
    network_close();
    return n;
}

/* --- Answer --- */

/* 1: a line in `received`; 0: end; -1: out of memory. */
static int read_body_line(void)
{
    LONG c;

    received.n = 0;
    while ((c = response_byte()) >= 0 && c != '\n')
        if (c != '\r' && !buffer_add(&received, c)) return -1;
    if (received.n) return 1;
    if (c < 0) return 0;
    if (!buffer_add(&received, 0)) return -1;    /* empty line */
    return 1;
}

static void server_error(char *json, LONG code)
{
    char *m = json_string(json_member(json_member(json, "error"), "message"));

    print("The server refused the request");
    if (code) Printf(" (%ld)", code);
    print(": ");
    print(m ? m : "unknown reason");
    print("\n");
}

static LONG json_number(char *json) { return json ? atol(json) : 0; }

static LONG prompt_tokens, processed_tokens;     /* sent; actually processed by the server */

/* Fragments of tool calls. We start from the last one: decoding a string makes
   whatever follows it in the array unreadable. */
static BOOL receive_calls(char *array)
{
    int i = 0;

    while (json_element(array, i)) i++;
    while (i--) {
        char *e = json_element(array, i), *f = json_member(e, "function");
        LONG n = json_number(json_member(e, "index"));
        char *name = json_member(f, "name"), *t = json_member(f, "arguments");

        if (n < 0 || n >= MAX_CALLS) continue;
        while (call_count <= n) {
            calls[call_count].arguments.n = 0;
            calls[call_count++].tool = UNKNOWN_TOOL;
        }
        t = json_string(t);
        if ((name = json_string(name)) && *name) calls[n].tool = tool_index(name);
        if (t && !buffer_add_text(&calls[n].arguments, t)) return FALSE;
    }
    return TRUE;
}

/* Reads the answer, displays it and stores it in `answer` and `calls`. TRUE
   if complete. */
static BOOL receive_answer(void)
{
    enum { WAITING, THINKING, ANSWERING } state = WAITING;
    BOOL done = FALSE, cut = FALSE;
    LONG code = response_status();
    int r;

    if (code < 0) return FALSE;
    while ((r = read_body_line()) > 0) {
        char *l = received.t, *choice, *delta, *t, *tool_calls;

        if (code != 200) {
            server_error(l, code);
            return FALSE;
        }
        if (strncmp(l, "data:", 5)) continue;
        l += 5;
        while (*l == ' ') l++;
        if (!strcmp(l, "[DONE]")) { done = TRUE; break; }
        if (json_member(l, "error")) {
            if (state == THINKING) show_thinking(FALSE);
            else if (state == ANSWERING) print("\n");
            server_error(l, 0);
            return FALSE;
        }
        /* Numbers first: json_string modifies the line. */
        if ((t = json_member(l, "usage")) && *t == '{')
            prompt_tokens = json_number(json_member(t, "prompt_tokens"));
        if ((t = json_member(l, "timings")) && *t == '{')
            processed_tokens = json_number(json_member(t, "prompt_n"));
        choice = json_element(json_member(l, "choices"), 0);
        t = json_member(choice, "finish_reason");
        if (t && !strncmp(t, "\"length\"", 8)) cut = TRUE;
        delta = json_member(choice, "delta");
        t = json_member(delta, "reasoning_content");
        if (t && *t == '"' && state == WAITING) {
            state = THINKING;
            show_thinking(TRUE);
        }
        tool_calls = json_member(delta, "tool_calls");
        t = json_member(delta, "content");
        if (tool_calls && !receive_calls(tool_calls)) { r = -1; break; }
        t = json_string(t);
        if (t && *t) {
            if (state == THINKING) show_thinking(FALSE);
            state = ANSWERING;
            print(t);
            Flush(Output());
            if (!buffer_add_text(&answer, t)) { r = -1; break; }
        }
    }
    if (state == THINKING) show_thinking(FALSE);
    if (state == ANSWERING) print("\n");
    if (r < 0) print("Not enough memory to read the answer.\n");
    else if (network_error) return FALSE;
    else if (!done) print("The answer stopped before its end.\n");
    else if (cut) print("[Answer cut short: the model's context is full.]\n");
    else if (state != ANSWERING && !call_count) print("[Empty answer.]\n");
    else return TRUE;
    return FALSE;
}

/* --- Conversation --- */

/* Tokens per 1000 bytes: cautious at first, then measured on every answer. */
static ULONG density = 350;

#define FIXED_BYTES (sizeof system_prompt + tools_json_size)
#define SENT_BYTES (history_bytes() + FIXED_BYTES)

/* The server processes again everything after a cut. So we forget rarely but in
   bulk, going from three quarters of the context down to half of that. */
static void make_room(void)
{
    ULONG full = context * 3 / 4, target;
    int n;

    if (SENT_BYTES * density / 1000 <= full) return;
    target = full / 2 * 1000 / density;
    target = target > FIXED_BYTES ? target - FIXED_BYTES : 0;
    if ((n = history_forget(target))) {
        print("[Model context almost full: ");
        Printf("%ld", (LONG)n);
        print(" older messages forgotten.]\n");
    }
}

/* Sends the conversation and receives one turn of the model. TRUE if complete. */
static BOOL turn(void)
{
    LONG start = now();
    ULONG bytes;
    BOOL ok;

    make_room();
    bytes = SENT_BYTES;
    prompt_tokens = processed_tokens = 0;
    answer.n = 0;
    call_count = 0;
    ok = network_open(host, port) && send_request() && receive_answer();
    network_close();
    if (network_error) {
        print(network_error);
        print("\n");
    }
    if (prompt_tokens) density = prompt_tokens * 1000 / bytes + 1;
    if (stats)
        Printf("[%ld/50 s; %ld of %ld tokens sent, %ld processed; memory %ld, peak %ld]\n",
               now() - start, prompt_tokens, context, processed_tokens, mem_used, mem_peak);
    return ok;
}

/* Stores the calls, then runs each one. Every call must have its result, even
   after a Ctrl-C. FALSE if we must stop here. */
static BOOL run_calls(void)
{
    static struct buffer result;
    static short number;
    short first = number;
    struct message *m;
    BOOL go_on = TRUE;
    int i;

    for (i = 0; i < call_count; i++) {
        struct buffer *a = &calls[i].arguments;

        /* A malformed argument would get the whole conversation refused. */
        if (!json_is_complete(a->n ? a->t : "")) {
            a->n = 0;
            if (!buffer_add_text(a, "{}")) return FALSE;
        }
        if (!(m = history_add(CALL, a->t))) goto full;
        m->tool = calls[i].tool;
        m->number = number++;
    }
    for (i = 0; i < call_count; i++) {
        const char *t = "Interrupted by the user.";

        if (go_on) {
            result.n = 0;
            t = tool_run(calls[i].tool, calls[i].arguments.t, &result)
                ? result.t : "Error: not enough memory on the Amiga.";
            if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
                print("Interrupted.\n");
                interrupted = TRUE;
                go_on = FALSE;
            }
        }
        if (!(m = history_add(RESULT, t))
            && !(m = history_add(RESULT, "Error: not enough memory."))) goto full;
        m->number = first + i;
    }
    return go_on;

full:
    /* No call without a result: remove this whole turn. */
    while ((m = history_last()) && (m->role == CALL || m->role == RESULT)
           && m->number >= first)
        history_remove_last();
    print("Not enough memory to continue.\n");
    return FALSE;
}

/* One request in UTF-8, then as many turns as the model needs tools; returns an
   AmigaDOS return code. */
static LONG exchange(const char *question)
{
    struct message *m;
    BOOL ok;

    SetSignal(0, SIGBREAKF_CTRL_C);         /* a Ctrl-C typed earlier does not count */
    interrupted = FALSE;
    if (!history_add(USER, question)) {
        print("Not enough memory for this request.\n");
        return RETURN_FAIL;
    }
    do {
        ok = turn();
        /* An interrupted text is still useful, a tool call is not. */
        if (answer.n && !history_add(MODEL, answer.t)) {
            print("Not enough memory: this answer will not be remembered.\n");
            ok = FALSE;
        }
    } while (ok && call_count && (ok = run_calls()));

    /* A request that got no answer at all is not kept. */
    if ((m = history_last()) && m->role == USER) history_remove_last();
    return ok ? RETURN_OK : interrupted ? RETURN_WARN : RETURN_FAIL;
}

/* Converts the input and starts the exchange. */
static LONG ask(const char *latin1)
{
    ULONG n = 2 * strlen(latin1) + 1;
    char *q = mem_alloc(n);
    LONG status;

    if (!q) {
        print("Not enough memory for this request.\n");
        return RETURN_FAIL;
    }
    latin1_to_utf8(latin1, q);
    status = exchange(q);
    mem_free(q, n);
    return status;
}

static LONG chat_loop(void)
{
    static char input_line[1024];
    BOOL interactive = IsInteractive(Input());
    LONG status = RETURN_OK;

    print("GuruCode 0.4, ");
    Printf("%ld", context);
    print(" token context. Type /help for commands.\n");
    for (;;) {
        char *s = input_line;
        LONG n;

        print("> ");
        Flush(Output());
        if (!FGets(Input(), (STRPTR)input_line, sizeof input_line - 1)) break;
        n = strlen(s);
        while (n && (s[n - 1] == '\n' || s[n - 1] == ' ')) s[--n] = 0;
        while (*s == ' ') s++;
        if (!interactive) Printf("%s\n", (LONG)s);  /* questions read from a file */
        if (!*s) continue;
        if (*s != '/') status = ask(s);
        else if (!strcmp(s, "/quit")) return status;
        else if (!strcmp(s, "/new")) {
            history_clear();
            print("New conversation.\n");
        } else print(help_text);
    }
    print("\n");
    return status;
}

int main(void)
{
    LONG a[A_COUNT] = { 0 };
    struct RDArgs *ra;
    LONG status = RETURN_FAIL;

    console = IsInteractive(Output());
    if (!(ra = ReadArgs((STRPTR)ARG_TEMPLATE, a, NULL))) {
        PrintFault(IoErr(), (STRPTR)"GuruCode");
        return RETURN_ERROR;
    }
    if (a[A_HOST]) host = (const char *)a[A_HOST];
    if (a[A_PORT]) port = *(LONG *)a[A_PORT];
    thinking = !a[A_NOTHINK];
    stats = a[A_STATS] != 0;

    if (!(pool = CreatePool(MEMF_ANY, 16384, 8192)))
        print("Not enough memory.\n");
    else {
        context = query_context();
        if (network_error && !context) {
            print(network_error);
            print("\n");
        } else {
            if (!context) context = 8192;     /* server without /props */
            if (a[A_CONTEXT] && *(LONG *)a[A_CONTEXT] > 0
                && *(LONG *)a[A_CONTEXT] < context)
                context = *(LONG *)a[A_CONTEXT];
            tools_set_limit(context);
            status = a[A_PROMPT] && *(char *)a[A_PROMPT]
                   ? ask((char *)a[A_PROMPT]) : chat_loop();
        }
        DeletePool(pool);
    }
    FreeArgs(ra);
    return status;
}
