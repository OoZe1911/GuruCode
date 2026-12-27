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
#include <proto/utility.h>
#include "common.h"
#include "config.h"
#include "guides.h"
#include "history.h"
#include "json.h"
#include "tools.h"
#include "key.h"
#include "network.h"
#include "text.h"
#include "tls.h"

long __stack = 65536;                       /* for AmiSSL; needs ___stkinit, see Makefile */

#define VERSION "0.9"

#if defined(__mc68060__)
#define BUILD_CPU "68060"
#elif defined(__mc68040__)
#define BUILD_CPU "68040"
#elif defined(__mc68030__)
#define BUILD_CPU "68030"
#elif defined(__mc68020__)
#define BUILD_CPU "68020"
#else
#define BUILD_CPU "68000"
#endif

static const char version[] __attribute__((used)) =
    "$VER: GuruCode " VERSION " (" BUILD_DATE ")";

#define ARG_TEMPLATE "CONFIG/K,ENDPOINT/K,MODEL/K,CONTEXT/K,THINKING/K,STATS/S,PROMPT/F"
#define CONFIG_FILE "PROGDIR:GuruCode.conf"
enum { A_CONFIG, A_ENDPOINT, A_MODEL, A_CONTEXT, A_THINKING, A_STATS, A_PROMPT, A_COUNT };

static const char system_prompt[] =
    "You are GuruCode, an assistant working on an Amiga running AmigaOS 3.2. "
    "Always answer in the language the user writes in, with its accented letters "
    "(é, à, ü...). Be brief and use plain "
    "text, without Markdown or emoji. You have tools: use them to check rather "
    "than guess. After an error, try another way before giving up.\n"
    "The run tool uses the AmigaDOS Shell, not Unix.\n"
    "Paths: Volume:drawer/file (SYS:, RAM:, S:). No leading /; a single / is the "
    "parent drawer. There is no . or .. here: for a file of the current drawer, give "
    "its name alone. Quote names with spaces.\n"
    "Pattern: #? instead of *. Options are keywords, without dashes.\n"
    "Commands, one per line, with their use after the semicolon:\n"
    "List ; names in the current drawer\n"
    "List drawer ; names in a drawer (to see inside a file, use the read tool)\n"
    "Dir drawer ALL ; contents, with the drawers inside\n"
    "Info ; free disk space\n"
    "Avail ; free memory\n"
    "Copy from TO to ALL CLONE ; copy (ALL for a drawer and its contents)\n"
    "Delete path ALL ; delete (ALL for a drawer and its contents)\n"
    "Rename old TO new ; rename or move\n"
    "MakeDir path ; create a drawer\n"
    "Search path \"text\" ALL ; look for text in files\n"
    "Version file ; version number\n"
    "Status ; running Shell processes\n"
    "program ; run a program and see what it prints\n"
    "Run >NIL: <NIL: program ; only for a program that stays open, such as one "
    "with a window: what it prints and its errors are lost";

/* Added to the system prompt, followed by the current drawer. */
static const char drawer_prompt[] =
    "\nYou can create any kind of file: text, source code in any language. Create "
    "what the user asks for in the current drawer, with a plain name such as "
    "notes.txt, unless the user names another place. T: is erased at each reboot: "
    "never put there what the user asked for. The current drawer is ";
static char drawer[256];                    /* UTF-8 */

/* Added to the system prompt when MicroPython is installed. */
static const char python_prompt[] =
    "\nMicroPython is installed. A script the user asks for goes in the current "
    "drawer, like any other file. Only when you need a result yourself (calculation, "
    "text processing), write a throwaway script to T:temp.py with the write tool, "
    "print the result, and run it:\n"
    "micropython T:temp.py ; run a script\n"
    "micropython -m 1024 T:temp.py ; same, with 1024 KB of memory instead of 128\n"
    "It has the usual small modules (math, re, json, os, time, random, struct), "
    "not the whole Python library.";

/* Added to the system prompt when the C compiler vbcc is installed. */
static const char c_prompt[] =
    "\nThe C compiler vbcc is installed. Its command is vc:\n"
    "vc name.c -o name -lmieee -lauto -lamiga ; compile, always with all of this\n"
    "name ; then run it, to check what it prints\n"
    "It accepts C99 and the standard library, not POSIX (no unistd.h, no fork). "
    "Prefer stdio.h. Only when AmigaOS functions are needed (windows, system), include "
    "proto/exec.h, proto/dos.h, proto/intuition.h...: the libraries open by themselves. "
    "Never invent an AmigaOS function. "
    "If vc reports errors, correct the source with the edit tool and compile again.";
static BOOL has_python, has_vbcc, has_tls;

static const char help_text[] =
    "/new               start a new conversation\n"
    "/thinking [level]  show or set thinking: off, low, medium, high (or /effort)\n"
    "/model [name]      show or set the model name\n"
    "/model list [text] list the models of the server, or those with this text\n"
    "/showthinking [on|off]  show or hide what the model thinks\n"
    "/confirm [on|off]  show or set asking before files, commands, internet\n"
    "/settings          show the current settings\n"
    "/help              show this list\n"
    "/quit, /exit       leave GuruCode (or Ctrl-\\)\n"
    "Ctrl-C interrupts an answer.\n";

static LONG context;                        /* of the model, in tokens */

static struct buffer received, answer;         /* received line; text from the model */

/* Tools called in the current answer. Any beyond this are ignored: seeing no
   result for them, the model will ask again. */
#define MAX_CALLS 8
static struct { struct buffer arguments; short tool; } calls[MAX_CALLS];
static int call_count;

/* --- Display --- */

/* Italics too: a Workbench with four colours has no dark grey. */
#define THINKING_STYLE "\x9B" "3;34m"

/* What the model is doing, until something replaces it. NULL erases it. */
static void show_note(const char *text)
{
    static const char *shown;

    if (!console || text == shown) return;
    if (shown) print_escape("\r\x9B" "K");
    if ((shown = text)) {
        print_escape(THINKING_STYLE);
        print_escape(text);
        print_escape(PLAIN_STYLE);
    }
    Flush(Output());
}

/* The space keeps the slanted edge of the last letter. */
static const char prefilling[] = "Prefilling... ";    /* reading what we sent */
static const char thinking[] = "Thinking... ";
static const char calling[] = "Calling a tool... ";   /* long if it writes a file */

static BOOL thinking_shown, line_open;     /* as text; unfinished line */

static void show_thinking(BOOL start)
{
    if (!console) return;
    if (start) {
        thinking_shown = config.show_thinking;
        line_open = FALSE;
        show_note(thinking_shown ? NULL : thinking);
        if (thinking_shown) print_escape(THINKING_STYLE);
    } else if (thinking_shown) {
        print_escape(PLAIN_STYLE);
        if (line_open) print("\n");
    } else show_note(NULL);
    Flush(Output());
}

/* The console cuts the slanted edge of the last letter of each write, so what
   follows the last space waits in the output buffer for the next piece. */
static void show_thought(char *t)
{
    char *end, next;

    if (!console || !thinking_shown) return;
    if (!line_open) while (*t == '\n') t++;     /* no empty line at the top */
    if (!*t) return;
    for (end = t + strlen(t); end > t && end[-1] != ' ' && end[-1] != '\n'; end--) ;
    line_open = t[strlen(t) - 1] != '\n';
    if (end > t) {
        next = *end;
        *end = 0;
        print(t);
        Flush(Output());
        *end = next;
    }
    print(end);
}

static LONG now(void)                   /* in 1/50 s */
{
    struct DateStamp d;

    DateStamp(&d);
    return d.ds_Minute * 3000 + d.ds_Tick;
}

/* --- Request --- */

/* Told by Ollama: false,true or "low","medium","high"... or only false if the
   model cannot think. Empty if it does not tell. */
static char think_values[100];

static BOOL has_think_value(const char *value)
{
    char quoted[12] = "\"";

    strcat(quoted, value);
    strcat(quoted, "\"");
    return strstr(think_values, quoted) != NULL;
}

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

static void put_instructions(void)
{
    put_json(system_prompt);
    put_json(drawer_prompt);
    put_json(drawer);
    if (has_python) put_json(python_prompt);
    if (has_vbcc) put_json(c_prompt);
    put_json(guides.t);
}

/* The same tools, without the "function" object around each one. */
static void put_flat_tools(void)
{
    static const char open[] = "\"function\":{";
    const char *p = tools_json, *next;

    while ((next = strstr(p, open))) {
        put_part(p, next - p);
        put("\"strict\":false,");
        p = next + sizeof open - 1;
        /* Up to the end of this tool, less one brace. */
        next = strstr(p, "},{\"type\":\"function\"");
        if (!next) next = p + strlen(p) - 2;
        put_part(p, next - p);
        p = next + 1;
    }
    put(p);
}

/* One item per line of a THOUGHT. */
static void put_thoughts(const char *t)
{
    const char *before = "";
    size_t n;

    for (; (n = strcspn(t, "\n")); t += n + (t[n] != 0)) {
        put(before);
        put("{\"type\":\"reasoning\",\"summary\":[],\"encrypted_content\":\"");
        put_part(t, n);
        put("\"}");
        before = ",";
    }
}

static void put_responses_body(void)
{
    const struct message *m;
    LONG budget = config_think_budget(context);

    put("{\"model\":\"");
    put_json(config.model);
    if (*config.temperature) {
        put("\",\"temperature\":");
        put(config.temperature);
        put(",\"store\":false");
    } else put("\",\"store\":false");
    /* The thinking counts too, and only follows a named level: leave it room, or
       it would use up the whole answer. */
    put(",\"stream\":true,\"max_output_tokens\":");
    put_number(4 * budget + config_answer_limit(context));
    put(",\"reasoning\":{\"effort\":\"");
    put(budget ? config_thinking_name() : "none");
    put(budget && config.show_thinking ? "\",\"summary\":\"auto\"}" : "\"}");
    put(",\"instructions\":\"");
    put_instructions();
    put("\",\"input\":[");
    for (m = history_first(); m; m = m->next) {
        if (m != history_first()) put(",");
        if (m->role == THOUGHT) {
            put_thoughts(m->text);
            continue;
        }
        if (m->role == USER) put("{\"role\":\"user\",\"content\":\"");
        else if (m->role == MODEL) put("{\"role\":\"assistant\",\"content\":\"");
        else {
            put(m->role == CALL ? "{\"type\":\"function_call\",\"call_id\":\"c"
                                : "{\"type\":\"function_call_output\",\"call_id\":\"c");
            put_number(m->number);
            if (m->role == CALL) {
                put("\",\"name\":\"");
                put(tool_name(m->tool));
                put("\",\"arguments\":\"");
            } else put("\",\"output\":\"");
        }
        put_json(m->text);
        put("\"}");
    }
    put("],\"tools\":");
    put_flat_tools();
    put("}");
}

static void put_body(void)
{
    const struct message *m;

    LONG budget = config_think_budget(context);

    if (config.provider == OPENAI) {
        put_responses_body();
        return;
    }
    put("{");
    if (*config.model) {
        put("\"model\":\"");
        put_json(config.model);
        put("\",");
    }
    if (*config.temperature) {
        put("\"temperature\":");
        put(config.temperature);
        put(",");
    }
    put("\"max_tokens\":");
    put_number(budget + config_answer_limit(context));
    put(",\"stream\":true,\"stream_options\":{\"include_usage\":true}"
         ",\"messages\":[{\"role\":\"system\",\"content\":\"");
    put_instructions();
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
    if (config.provider == OLLAMA) {
        /* It has no limit in tokens, and adapts a level the model does not have.
           Some models follow the levels without telling so. */
        if (strcmp(think_values, "false")) {
            put(",\"reasoning_effort\":\"");
            put(budget ? config_thinking_name() : "none");
            put("\"");
        }
        put("}");
        return;
    }
    /* A budget works with every model, unlike named effort levels. The message
       keeps the model from going on thinking in its answer. */
    put(",\"reasoning_budget_tokens\":");
    put_number(budget);
    put(budget ? ",\"reasoning_budget_message\":\"\\nI have thought enough. Final answer now.\""
                 ",\"chat_template_kwargs\":{\"enable_thinking\":true}}"
               : ",\"chat_template_kwargs\":{\"enable_thinking\":false}}");
}

static void put_request_line(const char *method, const char *path, const char *end)
{
    put(method);
    put(path);
    put(end);
    put(" HTTP/1.1\r\nHost: ");
    put(config.host);
    if (config.port != (config.tls ? 443 : 80)) {
        put(":");
        put_number(config.port);
    }
    put(config.tls ? "\r\n" : "\r\nConnection: close\r\n");
    if (config.tls && *api_key) {           /* never without encryption */
        put("Authorization: Bearer ");
        put(api_key);
        put("\r\n");
    }
}

static BOOL send_request(void)
{
    LONG size;

    count_begin();
    put_body();
    size = count_end();

    put_request_line("POST ", config.path, config.provider == OPENAI ? "/responses" : "/chat/completions");
    put("Content-Type: application/json\r\nContent-Length: ");
    put_number(size);
    put("\r\n\r\n");
    put_body();
    return put_flush();
}

static char model_name[64];                 /* told by the server, or empty */

/* Reads the answer up to the end of `key`. FALSE if it is not there. */
static BOOL skip_to(const char *key)
{
    LONG c;
    int i = 0;

    while (key[i] && (c = response_byte()) >= 0)
        i = c == key[i] ? i + 1 : c == key[0];
    return !key[i];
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

/* The whole answer in `received`: an error may take several lines. */
static BOOL read_error_body(void)
{
    LONG c;

    received.n = 0;
    while (received.n < 4000 && (c = response_byte()) >= 0)
        if (!buffer_add(&received, c)) return FALSE;
    return received.n > 0;
}

static void server_error(char *json, LONG code)
{
    char *error = json_member(json, "error");
    char *m = json_string(json_member(error, "message"));

    if (!m) m = json_string(error);         /* Ollama's own requests */
    if (!m) m = json_string(json_member(json, "message"));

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

/* Sends the conversation. Returns the HTTP code of the answer, or -1. */
static LONG request(void)
{
    LONG code = -1;

    do {
        if (config.tls) show_note("Connecting... ");
        if (!network_open(config.host, config.port, config.tls)) break;
        show_note(prefilling);
        if (send_request() && (code = response_status()) > 0) return code;
        network_close();
        /* The server closed the connection we had kept: open another one. */
    } while (network_reused && !interrupted);
    show_note(NULL);
    return -1;
}

static enum { WAITING, THINKING, ANSWERING } state;
static BOOL done, cut;                      /* answer complete; by the token limit */
static struct buffer thoughts;              /* see THOUGHT */

static void start_thinking(void)
{
    if (state != WAITING) return;
    state = THINKING;
    show_thinking(TRUE);
}

static void start_call(void)
{
    if (state != ANSWERING && !(state == THINKING && thinking_shown)) show_note(calling);
}

/* A piece of the answer. FALSE if out of memory. */
static BOOL receive_text(char *t)
{
    if (t && state != ANSWERING) while (*t == '\n') t++;
    if (!t || !*t) return TRUE;
    if (state == THINKING) show_thinking(FALSE);
    show_note(NULL);
    /* An empty line between what a tool answered and the model. */
    if (state != ANSWERING && history_last()->role == RESULT) print("\n");
    state = ANSWERING;
    print(t);
    Flush(Output());
    return buffer_add_text(&answer, t);
}

/* The two functions below read one line of the answer, and return FALSE if out
   of memory. Numbers first: json_string modifies the line. */

static BOOL receive_chunk(char *l)          /* Chat Completions */
{
    char *t, *choice, *delta, *tool_calls, *thought;

    if ((t = json_member(l, "usage")) && *t == '{')
        prompt_tokens = json_number(json_member(t, "prompt_tokens"));
    if ((t = json_member(l, "timings")) && *t == '{')
        processed_tokens = json_number(json_member(t, "prompt_n"));
    choice = json_element(json_member(l, "choices"), 0);
    t = json_member(choice, "finish_reason");
    if (t && !strncmp(t, "\"length\"", 8)) cut = TRUE;
    delta = json_member(choice, "delta");
    thought = json_member(delta, config.provider == OLLAMA ? "reasoning" : "reasoning_content");
    if (thought && *thought == '"') start_thinking();
    tool_calls = json_member(delta, "tool_calls");
    if (tool_calls && *tool_calls == '[') start_call();
    t = json_member(delta, "content");
    if (tool_calls && !receive_calls(tool_calls)) return FALSE;
    t = json_string(t);
    thought = json_string(thought);
    if (thought && state == THINKING) show_thought(thought);
    return receive_text(t);
}

static BOOL is_text(const char *json, const char *text)
{
    size_t n = strlen(text);

    return json && *json == '"' && !strncmp(json + 1, text, n) && json[n + 1] == '"';
}

static BOOL receive_event(char *l)          /* Responses */
{
    char *type = json_member(l, "type"), *item = json_member(l, "item");
    char *kind = json_member(item, "type"), *t, *name;

    if (is_text(type, "response.output_text.delta"))
        return receive_text(json_string(json_member(l, "delta")));
    if (is_text(type, "response.reasoning_summary_text.delta")) {
        if ((t = json_string(json_member(l, "delta"))) && state == THINKING) show_thought(t);
    } else if (is_text(type, "response.reasoning_summary_text.done")) {
        if (state == THINKING) show_thought("\n");
    } else if (is_text(type, "response.output_item.added")) {
        if (is_text(kind, "reasoning")) start_thinking();
        else if (is_text(kind, "function_call")) start_call();
    } else if (is_text(type, "response.output_item.done")) {
        if (is_text(kind, "reasoning")) {
            t = json_string(json_member(item, "encrypted_content"));
            return !t || (buffer_add_text(&thoughts, t) && buffer_add(&thoughts, '\n'));
        }
        if (is_text(kind, "function_call") && call_count < MAX_CALLS) {
            name = json_member(item, "name");
            t = json_string(json_member(item, "arguments"));
            calls[call_count].arguments.n = 0;
            calls[call_count].tool = (name = json_string(name)) ? tool_index(name) : UNKNOWN_TOOL;
            return !t || buffer_add_text(&calls[call_count++].arguments, t);
        }
    } else if (is_text(type, "response.completed") || is_text(type, "response.incomplete")) {
        done = TRUE;
        cut = is_text(type, "response.incomplete");
        if ((t = json_member(json_member(l, "response"), "usage")) && *t == '{') {
            prompt_tokens = json_number(json_member(t, "input_tokens"));
            processed_tokens = prompt_tokens
                - json_number(json_member(json_member(t, "input_tokens_details"), "cached_tokens"));
        }
    }
    return TRUE;
}

/* The object that tells an error, or NULL. */
static char *find_error(char *l)
{
    if (json_member(l, "error") || is_text(json_member(l, "type"), "error")) return l;
    return is_text(json_member(l, "type"), "response.failed") ? json_member(l, "response") : NULL;
}

/* Reads the answer, displays it and stores it in `answer`, `calls` and
   `thoughts`. TRUE if complete. */
static BOOL receive_answer(LONG code)
{
    int r;

    state = WAITING;
    done = cut = FALSE;
    if (code != 200) {
        show_note(NULL);
        if (code < 0) return FALSE;
        if (read_error_body()) server_error(received.t, code);
        else if (!network_error) Printf("The server refused the request (%ld).\n", code);
        return FALSE;
    }
    while (!done && (r = read_body_line()) > 0) {
        char *l = received.t, *error;

        if (strncmp(l, "data:", 5)) continue;
        l += 5;
        while (*l == ' ') l++;
        if (!strcmp(l, "[DONE]")) { done = TRUE; break; }
        if ((error = find_error(l))) {
            if (state == THINKING) show_thinking(FALSE);
            else if (state == ANSWERING) print("\n");
            show_note(NULL);
            server_error(error, 0);
            return FALSE;
        }
        if (!(config.provider == OPENAI ? receive_event(l) : receive_chunk(l))) { r = -1; break; }
    }
    if (state == THINKING) show_thinking(FALSE);
    show_note(NULL);
    if (state == ANSWERING) print("\n");
    if (r < 0) print("Not enough memory to read the answer.\n");
    else if (network_error) return FALSE;
    else if (!done) print("The answer stopped before its end.\n");
    else if (cut) print("[Answer cut short: it reached the token limit.]\n");
    else if (state != ANSWERING && !call_count) print("[Empty answer.]\n");
    else return TRUE;
    return FALSE;
}

/* --- What the server tells about the model --- */

static LONG read_number(void)
{
    LONG c, n = 0;

    while ((c = response_byte()) == ' ' || (c >= '0' && c <= '9'))
        if (c != ' ') n = n * 10 + c - '0';
    return n;
}

/* Asks for this address. Returns the HTTP code, 0 without an answer. */
static LONG get(const char *path, const char *end)
{
    LONG code;

    do {
        if (!network_open(config.host, config.port, config.tls)) return 0;
        put_request_line("GET ", path, end);
        put("\r\n");
        if (put_flush() && (code = response_status()) > 0) return code;
        network_close();                    /* maybe a kept connection, now closed */
    } while (network_reused && !interrupted);
    return 0;
}

/* The size of the context, or 0 if the server does not tell. Sets model_name. */
static LONG query_llamacpp(void)
{
    LONG c, n = 0;
    size_t len = 0;

    if (get("/props", "") == 200 && skip_to("\"n_ctx\":")) {
        n = read_number();
        if (skip_to("\"model_path\":") && skip_to("\"")) {
            /* The file name only, without its drawers and its ".gguf". */
            while ((c = response_byte()) >= 0 && c != '"')
                if (c == '/' || c == '\\') len = 0;
                else if (len < sizeof model_name - 1) model_name[len++] = c;
            if (len > 5 && !strncmp(model_name + len - 5, ".gguf", 5)) len -= 5;
            model_name[len] = 0;
        }
    }
    network_close();
    return n;
}

static void put_model(void)
{
    put("{\"model\":\"");
    put_json(config.model);
    put("\",\"stream\":false}");
}

/* Sends the name of the model there. Returns the HTTP code, 0 without an answer. */
static LONG post_model(const char *path)
{
    LONG size, code;

    if (!network_open(config.host, config.port, config.tls)) return 0;
    count_begin();
    put_model();
    size = count_end();
    put_request_line("POST ", path, "");
    put("Content-Type: application/json\r\nContent-Length: ");
    put_number(size);
    put("\r\n\r\n");
    put_model();
    return put_flush() && (code = response_status()) > 0 ? code : 0;
}

/* Ollama only knows the size of the context once the model is loaded, which the
   first question would do anyway. Same result, or -1 if it cannot be used. */
static LONG query_ollama(void)
{
    LONG code, c, n = 0;

    if (!*config.model) {
        print("Ollama needs the name of a model: set MODEL in the settings.\n");
        return -1;
    }
    show_note("Loading the model... ");
    code = post_model("/api/generate");
    show_note(NULL);
    if (code && code != 200) {
        if (read_error_body()) server_error(received.t, code);
        else Printf("The server refused to load the model (%ld).\n", code);
        n = -1;
    }
    network_close();
    if (code != 200) return n;

    *think_values = 0;
    if (post_model("/api/show") == 200 && skip_to("\"thinking\":{\"values\":[")) {
        size_t len = 0;

        while ((c = response_byte()) >= 0 && c != ']')
            if (c != ' ' && len < sizeof think_values - 1) think_values[len++] = c;
        think_values[len] = 0;
    }
    network_close();

    /* The list of loaded models. The name may be followed by ":latest". */
    if (get("/api/ps", "") == 200 && skip_to("\"name\":\"")
        && skip_to(config.model) && skip_to("\"context_length\":")) n = read_number();
    network_close();
    return n;
}

/* A service on the internet tells nothing useful. Same result. */
static LONG query_openai(void)
{
    const char *error = NULL;

    if (!*config.model) print("This service needs the name of a model: set MODEL in the settings.\n");
    else if (!config.tls) print("ENDPOINT must start with https://, to protect your key.\n");
    else if (!has_tls) print("https needs AmiSSL 6.1 or later, which is not installed.\n");
    else if ((error = key_load())) Printf("%s: %s.\n", (LONG)config.key_file, (LONG)error);
    else return 0;
    return -1;
}

/* Used when nobody tells. These models have room for much more, but the whole
   conversation is sent, and paid for, at every step. */
#define OPENAI_CONTEXT 65536

/* Sets `context`. FALSE, with a message, if the server cannot be used. */
static BOOL query_server(void)
{
    LONG announced = config.provider == OPENAI ? query_openai()
                   : config.provider == OLLAMA ? query_ollama() : query_llamacpp();

    if (announced < 0) return FALSE;
    if (network_error && !announced) {
        print(network_error);
        print("\n");
        return FALSE;
    }
    /* Never more than the server has; 8192 if nobody knows. */
    context = config.context;
    if (!context || (announced && context > announced))
        context = announced ? announced : config.provider == OPENAI ? OPENAI_CONTEXT : 8192;
    tools_set_limit(context);
    return TRUE;
}

/* --- Conversation --- */

/* Tokens per 1000 bytes: cautious at first, then measured on every answer. */
static ULONG density = 350;

#define FIXED_BYTES (sizeof system_prompt + sizeof drawer_prompt + strlen(drawer) \
                     + (has_python ? sizeof python_prompt : 0) \
                     + (has_vbcc ? sizeof c_prompt : 0) + guides.n + tools_json_size)
#define SENT_BYTES (history_bytes() + FIXED_BYTES)

/* The server processes again everything after a cut. So we forget rarely but in
   bulk, going down to half of what fits beside the thinking and the answer. */
static void make_room(void)
{
    LONG room = context - config_think_budget(context) - config_answer_limit(context);
    ULONG full, target;
    int n;

    if (room > context * 3 / 4) room = context * 3 / 4;
    if (room < context / 4) room = context / 4;
    full = room;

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
    answer.n = thoughts.n = 0;
    call_count = 0;
    ok = receive_answer(request());
    if (ok && config.tls) network_keep();
    else network_close();
    if (network_error) {
        print(network_error);
        print("\n");
    }
    if (prompt_tokens) density = prompt_tokens * 1000 / bytes + 1;
    if (config.stats)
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

    tool_refused = FALSE;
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
        const char *t = tool_refused ? "Not run: the user refused the previous change."
                                     : "Interrupted by the user.";

        if (go_on) {
            result.n = 0;
            t = tool_run(calls[i].tool, calls[i].arguments.t, &result)
                ? result.t : "Error: not enough memory on the Amiga.";
            if (tool_refused) go_on = FALSE;    /* the user takes over */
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
    interrupted = tool_refused = FALSE;
    if (!history_add(USER, question)) {
        print("Not enough memory for this request.\n");
        return RETURN_FAIL;
    }
    do {
        ok = turn();
        if (ok && call_count && thoughts.n && !history_add(THOUGHT, thoughts.t)) {
            print("Not enough memory to continue.\n");
            ok = FALSE;
        }
        /* An interrupted text is still useful, a tool call is not. */
        if (answer.n && !history_add(MODEL, answer.t)) {
            print("Not enough memory: this answer will not be remembered.\n");
            ok = FALSE;
        }
    } while (ok && call_count && (ok = run_calls()));

    history_remove_thoughts();              /* only useful during the work */
    /* A request that got no answer at all is not kept. */
    if ((m = history_last()) && m->role == USER) history_remove_last();
    return ok ? RETURN_OK : interrupted || tool_refused ? RETURN_WARN : RETURN_FAIL;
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

/* What Ollama will do with the level: it depends on the model. */
static void show_ollama_level(void)
{
    BOOL off = config.thinking == THINK_OFF;

    if (!*think_values || (!off && has_think_value(config_thinking_name()))) return;
    if (!strcmp(think_values, "false")) print(" (this model cannot think)");
    else if (off) {
        if (!strstr(think_values, "false")) print(" (this model may think all the same)");
    } else if (strstr(think_values, "true")) print(" (this model only has on and off)");
    else {
        print(" (not a level of this model, which has: ");
        print(think_values);
        print(")");
    }
}

static void show_level(const char *title)
{
    LONG budget = config_think_budget(context);

    Printf("%s%s", (LONG)title, (LONG)config_thinking_name());
    if (config.provider == OLLAMA) show_ollama_level();
    else if (budget && config.provider == LLAMACPP) Printf(", up to %ld tokens", budget);
    print("\n");
}

static void show_model(void)
{
    Printf("Model        %s\n", (LONG)(*config.model ? config.model
           : *model_name ? model_name : "(chosen by the server)"));
    show_level("Thinking     ");
    Printf("Context      %ld tokens\n", context);
}

static void show_confirm(const char *title)
{
    Printf("%sfiles %s, commands %s, internet %s\n", (LONG)title, (LONG)(config.confirm ? "on" : "off"),
           (LONG)(config.confirm_run ? "on" : "off"), (LONG)(config.confirm_fetch ? "on" : "off"));
}

static void show_settings(void)
{
    Printf("Provider     %s\n", (LONG)config_provider_name());
    Printf("Endpoint     http%s://%s:%ld%s\n", (LONG)(config.tls ? "s" : ""), (LONG)config.host, config.port, (LONG)config.path);
    show_model();
    Printf("Answers      up to %ld tokens\n", config_answer_limit(context));
    Printf("Show thinking %s\n", (LONG)(config.show_thinking ? "on" : "off"));
    show_confirm("Confirm      ");
    Printf("AmiSSL       %s\n", (LONG)(has_tls ? "found" : "not found"));
    Printf("MicroPython  %s\n", (LONG)(has_python ? "found" : "not found"));
    Printf("vbcc         %s\n", (LONG)(has_vbcc ? "found" : "not found"));
    Printf("Autodocs     %s\n", (LONG)(has_autodocs ? config.autodocs : "not found"));
    Printf("Guides       %ld\n", (LONG)guide_count);
    Printf("Temperature  %s\n", (LONG)(*config.temperature ? config.temperature : "(chosen by the server)"));
}

/* A line starting with /, except /quit and /exit. */
static BOOL contains(const char *name, const char *text)
{
    size_t i;

    for (; *name; name++) {
        for (i = 0; text[i] && ToLower(name[i]) == ToLower(text[i]); i++) ;
        if (!text[i]) return TRUE;
    }
    return !*text;
}

/* The three servers answer in the same way. The list is not kept in memory. */
static void list_models(const char *text)
{
    char name[sizeof config.model];
    LONG code, c, total = 0, shown = 0;

    SetSignal(0, SIGBREAKF_CTRL_C);
    show_note("Asking the server... ");
    code = get(config.path, "/models");
    show_note(NULL);
    if (code == 200) {
        while (skip_to("\"id\"") && skip_to("\"")) {
            size_t len = 0;

            while ((c = response_byte()) >= 0 && c != '"')
                if (len < sizeof name - 1) name[len++] = c;
            name[len] = 0;
            if (c < 0) break;
            total++;
            if (!contains(name, text)) continue;
            shown++;
            print("  ");
            print(name);
            print("\n");
        }
        if (!network_error) Printf("%ld of %ld models.\n", shown, total);
    } else if (code && read_error_body()) server_error(received.t, code);
    else if (!network_error) Printf("The server refused the request (%ld).\n", code);
    if (network_error) Printf("%s\n", (LONG)network_error);
    if (code == 200 && config.tls) network_keep();
    else network_close();
}

static void command(char *s)
{
    char *value = s;
    const char *error = NULL;

    while (*value && *value != ' ') value++;
    if (*value) *value++ = 0;
    while (*value == ' ') value++;

    if (same_word(s, "/new")) {
        history_clear();
        print("New conversation.\n");
    } else if (same_word(s, "/thinking") || same_word(s, "/effort")) {
        if (*value) error = config_set("THINKING", value);
        if (!error) show_level("Thinking: ");
    } else if (same_word(s, "/model") && (same_word(value, "list") || !Strnicmp(value, "list ", 5))) {
        for (value += 4; *value == ' '; value++) ;
        list_models(value);
    } else if (same_word(s, "/model")) {
        char before[sizeof config.model];

        strcpy(before, config.model);
        if (*value && !(error = config_set("MODEL", value)) && config.provider == OLLAMA
            && !query_server()) strcpy(config.model, before);
        if (!error) Printf("Model: %s\n",
                           (LONG)(*config.model ? config.model : "(chosen by the server)"));
    } else if (same_word(s, "/showthinking")) {
        if (*value) error = config_set("SHOWTHINKING", value);
        if (!error) Printf("Show thinking: %s\n", (LONG)(config.show_thinking ? "on" : "off"));
    } else if (same_word(s, "/confirm")) {
        if (*value && !(error = config_set("CONFIRM", value)))
            config.confirm_run = config.confirm_fetch = config.confirm;
        if (!error) show_confirm("Confirm: ");
    } else if (same_word(s, "/settings")) show_settings();
    else {
        if (!same_word(s, "/help")) Printf("Unknown command: %s\n", (LONG)s);
        print(help_text);
    }
    if (error) Printf("%s: %s\n", (LONG)s, (LONG)error);
}

static LONG chat_loop(void)
{
    static char input_line[1024];
    BOOL interactive = IsInteractive(Input());
    LONG status = RETURN_OK;

    show_model();
    Printf("Drawer       ");
    print(drawer);
    print("\n\nType /help for commands.\n");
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
        else if (same_word(s, "/quit") || same_word(s, "/exit")) return status;
        else command(s);
    }
    print("\n");
    return status;
}

/* --- Start --- */

/* Reads the configuration file. Without a file of its own the program runs on
   its defaults, but a file named by the user must exist. */
static BOOL read_config(const char *name)
{
    char line[256];
    const char *error = NULL;
    LONG number = 0;
    BPTR f = Open((STRPTR)(name ? name : CONFIG_FILE), MODE_OLDFILE);

    if (!f) {
        if (name || IoErr() != ERROR_OBJECT_NOT_FOUND) {
            PrintFault(IoErr(), (STRPTR)(name ? name : CONFIG_FILE));
            return FALSE;
        }
        return TRUE;
    }
    while (!error && FGets(f, (STRPTR)line, sizeof line - 1)) {
        number++;
        error = config_line(line);
    }
    Close(f);
    if (error) Printf("%s, line %ld: %s\n", (LONG)(name ? name : CONFIG_FILE), number, (LONG)error);
    return !error;
}

/* Options given on the command line win over the file. */
static BOOL read_options(const LONG *a)
{
    static const struct { short index; const char *name; } options[] = {
        { A_ENDPOINT, "ENDPOINT" }, { A_MODEL, "MODEL" },
        { A_CONTEXT, "CONTEXT" }, { A_THINKING, "THINKING" },
    };
    unsigned i;

    for (i = 0; i < sizeof options / sizeof *options; i++) {
        const char *error, *value = (const char *)a[options[i].index];

        if (value && (error = config_set(options[i].name, value))) {
            Printf("%s: %s\n", (LONG)options[i].name, (LONG)error);
            return FALSE;
        }
    }
    if (a[A_STATS]) config.stats = TRUE;
    return TRUE;
}

static void show_logo(BOOL has_network)
{
    print("  ____                   ____          _\n"
          " / ___|_   _ _ __ _   _ / ___|___   __| | ___\n"
          "| |  _| | | | '__| | | | |   / _ \\ / _` |/ _ \\   Version " VERSION "\n"
          "| |_| | |_| | |  | |_| | |__| (_) | (_| |  __/   Built on " BUILD_DATE "\n"
          " \\____|\\__,_|_|   \\__,_|\\____\\___/ \\__,_|\\___|   For " BUILD_CPU " and up\n\n");
    Printf("bsdsocket.library  %s\n", (LONG)(has_network ? "true" : "false"));
    Printf("AmiSSL (HTTPS)     %s\n", (LONG)(has_tls ? "true" : "false"));
    Printf("MicroPython        %s\n", (LONG)(has_python ? "true" : "false"));
    Printf("vbcc (C compiler)  %s\n", (LONG)(has_vbcc ? "true" : "false"));
    Printf("NDK Autodocs       %s\n", (LONG)(has_autodocs ? "true" : "false"));
    Printf("Guides             %ld\n\n", (LONG)guide_count);
    Flush(Output());
}

static void find_drawer(void)
{
    char name[128];
    BPTR lock = Lock((STRPTR)"", ACCESS_READ);

    if (!lock || !NameFromLock(lock, (STRPTR)name, sizeof name)) strcpy(name, "SYS:");
    if (lock) UnLock(lock);
    latin1_to_utf8(name, drawer);
}

/* Uses the same path as the run tool. */
static BOOL found(const char *which)
{
    return SystemTagList((STRPTR)which, NULL) == 0;
}

int main(void)
{
    LONG a[A_COUNT] = { 0 };
    struct RDArgs *ra;
    LONG status = RETURN_FAIL;

    (void)*(const volatile char *)version;  /* or the linker drops it */
    console = IsInteractive(Output());
    if (!(ra = ReadArgs((STRPTR)ARG_TEMPLATE, a, NULL))) {
        PrintFault(IoErr(), (STRPTR)"GuruCode");
        return RETURN_ERROR;
    }
    if (!read_config((const char *)a[A_CONFIG]) || !read_options(a)) status = RETURN_ERROR;
    else if (!(pool = CreatePool(MEMF_ANY, 16384, 8192)))
        print("Not enough memory.\n");
    else {
        BOOL chat = !a[A_PROMPT] || !*(char *)a[A_PROMPT], has_network = network_available();

        has_tls = tls_available();
        has_python = found("Which >NIL: micropython");
        has_vbcc = found("Which >NIL: vc");
        find_drawer();
        if (!find_guides(has_vbcc, has_python)) print("Not enough memory for the guides.\n");
        if (chat) show_logo(has_network);
        if (query_server()) status = chat ? chat_loop() : ask((char *)a[A_PROMPT]);
        network_end();
        DeletePool(pool);
    }
    FreeArgs(ra);
    return status;
}
