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
#include "typed.h"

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
    "The run tool uses the AmigaDOS Shell, not Unix. Several commands: one per line, "
    "never joined with ; or &&.\n"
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
    "If vc reports errors, correct the source with the edit tool and compile again. "
    "There is no memory protection: one mistake crashes the whole Amiga. So each time you "
    "have written or changed a C source, reread all of it before compiling, and correct "
    "these mistakes, old ones too: a result not stored or not checked (OpenLibrary alone "
    "leaves the library base at NULL: write XBase = OpenLibrary(...)), an index past the "
    "end of an array, something used after its release or never released, a write into the "
    "planes of a BitMap.";
static BOOL has_python, has_vbcc, has_tls;

static const char help_text[] =
    "/new               start a new conversation\n"
    "/compact [advice]  replace the conversation with a summary, to free the context\n"
    "/thinking [level]  show or set thinking: off, low, medium, high,\n"
    "                   xhigh (or /effort)\n"
    "/model [name]      show or set the model name\n"
    "/model list [text] list the models of the server, or those with this text\n"
    "/showthinking [on|off]  show or hide what the model thinks\n"
    "/confirm [on|off]  show or set asking before files, commands, internet\n"
    "/settings          show the current settings\n"
    "/help              show this list\n"
    "/quit, /exit       leave GuruCode (or Ctrl-\\)\n"
    "A \\ at the end of a line continues your request on the next line.\n"
    "Esc clears the line you are typing, Ctrl-C interrupts an answer.\n";

static LONG context;                        /* of the model, in tokens */

static struct buffer received, answer;         /* received line; text from the model */

/* Tools called in the current answer. Any beyond this are ignored: seeing no
   result for them, the model will ask again. */
#define MAX_CALLS 8
static struct {
    struct buffer arguments;
    short tool, number;                     /* number: see struct message */
    short start;                            /* of the arguments, after an identifier */
} calls[MAX_CALLS];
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

static BOOL thinking_shown, line_open;     /* as text; something was written */
static int line_ends;                       /* received, shown only before more text */

static void show_thinking(BOOL start)
{
    if (!console) return;
    if (start) {
        thinking_shown = config.show_thinking;
        line_open = FALSE;
        line_ends = 0;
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
    for (; *t == '\n'; t++) if (line_open) line_ends++;   /* no empty line at the top */
    if (!*t) return;
    for (; line_ends; line_ends--) print("\n");
    for (end = t + strlen(t); end[-1] == '\n'; *--end = 0) line_ends++;
    line_open = TRUE;
    for (end = t + strlen(t); end > t && end[-1] != ' ' && end[-1] != '\n'; end--) ;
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

/* The levels of the model: "low","medium","high"... Ollama also tells false,true
   or only false if the model cannot think. Empty if the server does not tell. */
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

/* The same tools, without the "function" object around each one. `start` opens a
   tool, `schema` is the name of its parameters. */
static void put_flat_tools(const char *start, const char *schema)
{
    static const char open[] = "{\"type\":\"function\",\"function\":{";
    static const char parameters[] = "\"parameters\"";
    const char *p = tools_json, *next;

    while ((next = strstr(p, open))) {
        put_part(p, next - p);
        put(start);
        p = next + sizeof open - 1;
        next = strstr(p, parameters);
        put_part(p, next - p);
        put(schema);
        p = next + sizeof parameters - 1;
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
    /* Claude only caches when asked to; the other models ignore this. */
    if (config.provider == OPENROUTER) put(",\"cache_control\":{\"type\":\"ephemeral\"}");
    put(",\"instructions\":\"");
    put_instructions();
    put("\",\"input\":[");
    for (m = history_first(); m; m = m->next) {
        if (m != history_first()) put(",");
        if (m->role == THOUGHT) {
            if (config.provider == OPENROUTER) put(m->text);
            else put_thoughts(m->text);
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
    put_flat_tools("{\"type\":\"function\",\"strict\":false,", "\"parameters\"");
    put("}");
}

/* Its identifier, or that of the call a result answers. */
static void put_call_id(const struct message *m)
{
    const struct message *call = history_first();

    while (call && (call->role != CALL || call->number != m->number)) call = call->next;
    if (call) put_part(call->text, strcspn(call->text, "\n"));
}

static void put_claude_block(const struct message *m)
{
    const char *t = m->text;
    size_t n = strcspn(t, "\n");            /* the first line, see history.h */

    if (m->role == USER || m->role == MODEL) {
        put("{\"type\":\"text\",\"text\":\"");
        put_json(t);
    } else if (m->role == RESULT) {
        put("{\"type\":\"tool_result\",\"tool_use_id\":\"");
        put_call_id(m);
        put("\",\"content\":\"");
        put_json(t);
    } else if (m->role == CALL) {
        put("{\"type\":\"tool_use\",\"id\":\"");
        put_call_id(m);
        put("\",\"name\":\"");
        put(tool_name(m->tool));
        put("\",\"input\":");
        put(t + n + 1);
        put("}");
        return;
    } else if (n) {
        put("{\"type\":\"thinking\",\"thinking\":\"");
        put_json(t + n + 1);
        put("\",\"signature\":\"");
        put_part(t, n);
    } else {
        put("{\"type\":\"redacted_thinking\",\"data\":\"");
        put(t + 1);
    }
    put("\"}");
}

/* Two places to cache: the instructions, which never change, then the whole
   conversation, for the next step. Tools come before the instructions. */
static void put_claude_body(void)
{
    static const char cache[] = "\"cache_control\":{\"type\":\"ephemeral\"}";
    const struct message *m;
    LONG budget = config_think_budget(context);
    int from_model = -1;                    /* the message being written */

    put("{\"model\":\"");
    put_json(config.model);
    put("\",");
    if (*config.temperature) {
        put("\"temperature\":");
        put(config.temperature);
        put(",");
    }
    put(cache);
    put(",\"stream\":true,\"max_tokens\":");      /* as for OpenAI */
    put_number(4 * budget + config_answer_limit(context));
    if (budget) {
        put(",\"thinking\":{\"type\":\"adaptive\"");
        if (config.show_thinking) put(",\"display\":\"summarized\"");
        put("},\"output_config\":{\"effort\":\"");
        put(config_thinking_name());
        put("\"}");
    } else put(",\"thinking\":{\"type\":\"disabled\"}");
    put(",\"tools\":");
    put_flat_tools("{", "\"input_schema\"");
    put(",\"system\":[{\"type\":\"text\",\"text\":\"");
    put_instructions();
    put("\",");
    put(cache);
    put("}],\"messages\":[");
    for (m = history_first(); m; m = m->next) {
        int model = m->role != USER && m->role != RESULT;

        if (model == from_model) put(",");
        else {
            if (from_model >= 0) put("]},");
            put(model ? "{\"role\":\"assistant\",\"content\":["
                      : "{\"role\":\"user\",\"content\":[");
            from_model = model;
        }
        put_claude_block(m);
    }
    put("]}]}");
}

static void put_body(void)
{
    const struct message *m;

    LONG budget = config_think_budget(context);
    const char *effort;

    if (config.provider == OPENAI || config.provider == OPENROUTER) {
        put_responses_body();
        return;
    }
    if (config.provider == CLAUDE) {
        put_claude_body();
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
    /* This level replaces the one the server was started with. */
    if ((effort = config_effort(think_values))) {
        put(",\"reasoning_effort\":\"");
        put(effort);
        put("\"");
    }
    /* A budget works with every model, unlike named effort levels. The message
       keeps the model from going on thinking in its answer, and must invite it to
       act: after "Final answer now", some announced their work and stopped there. */
    put(",\"reasoning_budget_tokens\":");
    put_number(budget);
    put(budget ? ",\"reasoning_budget_message\":\"\\nI have thought enough. If work remains, I call the next tool now; otherwise I answer.\""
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
        put(config.provider == CLAUDE ? "anthropic-version: 2026-10-21\r\nx-api-key: "
                                      : "Authorization: Bearer ");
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

    put_request_line("POST ", config.path, config.provider == OPENAI || config.provider == OPENROUTER
                     ? "/responses" : config.provider == CLAUDE ? "/messages" : "/chat/completions");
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
    BOOL again = TRUE, cut;

    do {
        if (config.tls) show_note("Connecting... ");
        if (!network_open(config.host, config.port, config.tls)) break;
        show_note(prefilling);
        cut = !send_request();
        if (!cut && (code = response_status()) > 0) return code;
        network_close();
        /* Either the server closed the connection we had kept, or it did not get
           the whole request, and ignored it: try once more. */
        if (!network_reused && cut && again) again = FALSE;
        else if (!network_reused) break;
    } while (!interrupted);
    show_note(NULL);
    return -1;
}

static enum { WAITING, THINKING, ANSWERING } state;
static BOOL done, after_tool;              /* answer complete; it follows a result */
static const char *stopped;                 /* why the answer is not whole, or NULL */
static const char cut_short[] = "[Answer cut short: it reached the token limit.]\n";
static struct buffer thoughts;              /* see THOUGHT */

static void start_thinking(void)
{
    if (state != WAITING) return;
    state = THINKING;
    show_thinking(TRUE);
}

static void start_call(void)
{
    if (state == ANSWERING) {               /* a few words came before the call */
        print("\n");
        state = WAITING;
    }
    if (!(state == THINKING && thinking_shown)) show_note(calling);
}

/* A piece of the answer. FALSE if out of memory. */
static BOOL receive_text(char *t)
{
    /* Claude wants its text back as it was. */
    if (config.provider == CLAUDE && t && !buffer_add_text(&answer, t)) return FALSE;
    if (t && state != ANSWERING) while (*t == '\n') t++;
    if (!t || !*t) return TRUE;
    if (state == THINKING) show_thinking(FALSE);
    show_note(NULL);
    /* An empty line between what a tool answered and the model. */
    if (state != ANSWERING && after_tool) print("\n");
    state = ANSWERING;
    print(t);
    Flush(Output());
    return config.provider == CLAUDE || buffer_add_text(&answer, t);
}

/* The three functions below read one line of the answer, and return FALSE if out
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
    if (t && !strncmp(t, "\"length\"", 8)) stopped = cut_short;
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

/* Defined below. */
static BOOL store_call(int i);
static BOOL store_answer(void);

/* Responses. For OpenRouter, the items are stored as they come, and the thinking
   as it is: its form depends on the model, and Claude checks the order. */
static BOOL receive_event(char *l)
{
    BOOL in_order = config.provider == OPENROUTER;
    char *type = json_member(l, "type"), *item = json_member(l, "item");
    char *kind = json_member(item, "type"), *t, *name;

    if (is_text(type, "response.output_text.delta"))
        return receive_text(json_string(json_member(l, "delta")));
    if (is_text(type, "response.reasoning_summary_text.delta")
        || is_text(type, "response.reasoning_text.delta")) {
        if ((t = json_string(json_member(l, "delta"))) && state == THINKING) show_thought(t);
    } else if (is_text(type, "response.reasoning_summary_text.done")
               || is_text(type, "response.reasoning_text.done")) {
        if (state == THINKING) show_thought("\n");
    } else if (is_text(type, "response.output_item.added")) {
        if (is_text(kind, "reasoning")) start_thinking();
        else if (is_text(kind, "function_call")) start_call();
        else if (in_order && state == ANSWERING) print("\n");
    } else if (is_text(type, "response.output_item.done")) {
        if (in_order && is_text(kind, "message")) return store_answer();
        if (in_order && is_text(kind, "reasoning")) {
            *json_end(item) = 0;
            return history_add(THOUGHT, item) != NULL;
        }
        if (is_text(kind, "reasoning")) {
            t = json_string(json_member(item, "encrypted_content"));
            return !t || (buffer_add_text(&thoughts, t) && buffer_add(&thoughts, '\n'));
        }
        if (is_text(kind, "function_call") && call_count < MAX_CALLS) {
            name = json_member(item, "name");
            t = json_string(json_member(item, "arguments"));
            calls[call_count].arguments.n = 0;
            calls[call_count].tool = (name = json_string(name)) ? tool_index(name) : UNKNOWN_TOOL;
            if (!buffer_add_text(&calls[call_count++].arguments, t ? t : "")) return FALSE;
            return !in_order || store_call(call_count - 1);
        }
    } else if (is_text(type, "response.completed") || is_text(type, "response.incomplete")) {
        done = TRUE;
        if (is_text(type, "response.incomplete")) stopped = cut_short;
        if ((t = json_member(json_member(l, "response"), "usage")) && *t == '{') {
            prompt_tokens = json_number(json_member(t, "input_tokens"));
            processed_tokens = prompt_tokens
                - json_number(json_member(json_member(t, "input_tokens_details"), "cached_tokens"));
        }
    }
    return TRUE;
}

/* Stores a call. FALSE if out of memory. */
static BOOL store_call(int i)
{
    static short number;
    struct buffer *a = &calls[i].arguments;
    struct message *m;

    /* A malformed argument would get the whole conversation refused. */
    if (a->n <= (ULONG)calls[i].start || !json_is_complete(a->t + calls[i].start)) {
        a->n = calls[i].start;
        if (!buffer_add_text(a, "{}")) return FALSE;
    }
    if (!(m = history_add(CALL, a->t))) return FALSE;
    m->tool = calls[i].tool;
    m->number = calls[i].number = number++;
    return TRUE;
}

/* Stores the text received. Nothing else than spaces is refused by Claude. */
static BOOL store_answer(void)
{
    BOOL ok = !answer.n || !answer.t[strspn(answer.t, " \t\r\n")] || history_add(MODEL, answer.t);

    answer.n = 0;
    return ok;
}

/* Messages. The blocks are stored as they come: their order matters, as each
   thinking block is only valid after what came before it. */
static BOOL receive_claude(char *l)
{
    static enum { OTHER, TEXT, THINKING_BLOCK, REDACTED, TOOL_USE } block;
    static struct buffer signature;
    char *type = json_member(l, "type"), *delta = json_member(l, "delta"), *b, *kind, *t, *name;

    if (is_text(type, "content_block_delta")) {
        kind = json_member(delta, "type");
        if (is_text(kind, "text_delta")) return receive_text(json_string(json_member(delta, "text")));
        if (is_text(kind, "input_json_delta")) {
            t = json_string(json_member(delta, "partial_json"));
            return !t || block != TOOL_USE || buffer_add_text(&calls[call_count - 1].arguments, t);
        }
        if (is_text(kind, "signature_delta")) {
            t = json_string(json_member(delta, "signature"));
            return !t || buffer_add_text(&signature, t);
        }
        if (is_text(kind, "thinking_delta") && (t = json_string(json_member(delta, "thinking")))) {
            if (!buffer_add_text(&thoughts, t)) return FALSE;
            if (state == THINKING) show_thought(t);
        }
    } else if (is_text(type, "content_block_start")) {
        b = json_member(l, "content_block");
        kind = json_member(b, "type");
        block = OTHER;
        thoughts.n = signature.n = 0;
        if (is_text(kind, "text")) {
            block = TEXT;
            if (state == ANSWERING) print("\n");
        } else if (is_text(kind, "thinking")) {
            block = THINKING_BLOCK;
            start_thinking();
        } else if (is_text(kind, "redacted_thinking")) {
            block = REDACTED;
            start_thinking();
            t = json_string(json_member(b, "data"));
            return !t || buffer_add_text(&thoughts, t);
        } else if (is_text(kind, "tool_use") && call_count < MAX_CALLS) {
            struct buffer *a = &calls[call_count].arguments;

            block = TOOL_USE;
            start_call();
            name = json_member(b, "name");
            t = json_string(json_member(b, "id"));
            a->n = 0;
            if (!buffer_add_text(a, t ? t : "") || !buffer_add(a, '\n')) return FALSE;
            calls[call_count].start = a->n;
            calls[call_count++].tool = (name = json_string(name)) ? tool_index(name) : UNKNOWN_TOOL;
        }
    } else if (is_text(type, "content_block_stop")) {
        if (block == TEXT) return store_answer();
        if (block == TOOL_USE) return store_call(call_count - 1);
        if (block == THINKING_BLOCK && state == THINKING && !line_ends) show_thought("\n");
        if (block == REDACTED || (block == THINKING_BLOCK && signature.n)) {
            received.n = 0;                 /* this line is no longer useful */
            return (!signature.n || buffer_add_text(&received, signature.t))
                && buffer_add(&received, '\n')
                && (!thoughts.n || buffer_add_text(&received, thoughts.t))
                && history_add(THOUGHT, received.t);
        }
    } else if (is_text(type, "message_start")) {
        b = json_member(json_member(l, "message"), "usage");
        processed_tokens = json_number(json_member(b, "input_tokens"))
            + json_number(json_member(b, "cache_creation_input_tokens"));
        prompt_tokens = processed_tokens + json_number(json_member(b, "cache_read_input_tokens"));
    } else if (is_text(type, "message_delta")) {
        t = json_member(delta, "stop_reason");
        if (is_text(t, "refusal")) stopped = "[The service declined this request.]\n";
        else if (t && *t == '"' && !is_text(t, "end_turn") && !is_text(t, "tool_use")
                 && !is_text(t, "stop_sequence")) stopped = cut_short;
    } else if (is_text(type, "message_stop")) done = TRUE;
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
    done = FALSE;
    stopped = NULL;
    after_tool = history_last()->role == RESULT;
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
        if (!(config.provider == OPENAI || config.provider == OPENROUTER ? receive_event(l)
              : config.provider == CLAUDE ? receive_claude(l) : receive_chunk(l))) { r = -1; break; }
    }
    if (state == THINKING) show_thinking(FALSE);
    show_note(NULL);
    if (state == ANSWERING) print("\n");
    if (r < 0) print("Not enough memory to read the answer.\n");
    else if (network_error) return FALSE;
    else if (!done) print("The answer stopped before its end.\n");
    else if (stopped) print(stopped);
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

/* Reads the levels of the model, up to the end of the list. */
static void read_think_values(void)
{
    LONG c;
    size_t len = 0;

    while ((c = response_byte()) >= 0 && c != ']')
        if (c != ' ' && len < sizeof think_values - 1) think_values[len++] = c;
    think_values[len] = 0;
}

/* The size of the context, or 0 if the server does not tell. Sets model_name. */
static LONG query_llamacpp(void)
{
    LONG c, n = 0;
    size_t len = 0;

    *think_values = 0;
    if (get("/props", "") == 200 && skip_to("\"n_ctx\":")) {
        n = read_number();
        if (skip_to("\"model_path\":") && skip_to("\"")) {
            /* The file name only, without its drawers and its ".gguf". */
            while ((c = response_byte()) >= 0 && c != '"')
                if (c == '/' || c == '\\') len = 0;
                else if (len < sizeof model_name - 1) model_name[len++] = c;
            if (len > 5 && !strncmp(model_name + len - 5, ".gguf", 5)) len -= 5;
            model_name[len] = 0;
            if (skip_to("\"reasoning_effort_levels\":[")) read_think_values();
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
    LONG code, n = 0;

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
    if (post_model("/api/show") == 200 && skip_to("\"thinking\":{\"values\":["))
        read_think_values();
    network_close();

    /* The list of loaded models. The name may be followed by ":latest". */
    if (get("/api/ps", "") == 200 && skip_to("\"name\":\"")
        && skip_to(config.model) && skip_to("\"context_length\":")) n = read_number();
    network_close();
    return n;
}

/* Every model of OpenRouter has its own limit. Also finds a wrong name at once. */
static LONG query_openrouter(void)
{
    static const char start[] = "/model/";
    char end[sizeof start + sizeof config.model], *p;
    LONG code, n = 0;

    strcpy(end, start);
    strcat(end, config.model);
    for (p = end; *p; p++) if ((unsigned char)*p <= ' ') *p = '_';  /* in an address */
    show_note("Connecting... ");
    code = get(config.path, end);
    show_note(NULL);
    if (code == 200 && skip_to("\"context_length\":")) n = read_number();
    else if (code && code != 200) {
        if (read_error_body()) server_error(received.t, code);
        else Printf("The server refused this model (%ld).\n", code);
        if (code == 404) print("MODEL starts with the company, such as openai/gpt-6-luna.\n");
        n = -1;
    }
    while (response_byte() >= 0) ;          /* to keep the connection */
    network_keep();
    return n;
}

/* The paid services. OpenAI and Claude are asked nothing here. Same result. */
static LONG query_service(void)
{
    const char *error = NULL;

    if (!*config.model) print("This service needs the name of a model: set MODEL in the settings.\n");
    else if (!config.tls) print("ENDPOINT must start with https://, to protect your key.\n");
    else if (!has_tls) print("https needs AmiSSL 6.1 or later, which is not installed.\n");
    else if (!*config.key_file) print("This service needs your key: set KEYFILE to the path of the file that holds it.\n");
    else if ((error = key_load())) Printf("%s: %s.\n", (LONG)config.key_file, (LONG)error);
    else return config.provider == OPENROUTER ? query_openrouter() : 0;
    return -1;
}

/* Used when CONTEXT is AUTO. These models have room for much more, but the whole
   conversation is sent, and paid for, at every step. */
#define SERVICE_CONTEXT 65536

/* Sets `context`. FALSE, with a message, if the server cannot be used. */
static BOOL query_server(void)
{
    LONG announced = config.provider >= OPENAI ? query_service()
                   : config.provider == OLLAMA ? query_ollama() : query_llamacpp();

    if (announced < 0) return FALSE;
    if (network_error && !announced) {
        print(network_error);
        print("\n");
        return FALSE;
    }
    /* Never more than the server has; 8192 if nobody knows. */
    context = config.context;
    if (!context && config.provider >= OPENAI) context = SERVICE_CONTEXT;
    if (!context || (announced && context > announced)) context = announced ? announced : 8192;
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

static BOOL compacting;                     /* the model is writing a summary */
static BOOL auto_compact(void);
/* When a single result fills the context, the model reads it, loses it to the
   summary and reads it again, forever. So during a work we wait a few turns
   between two summaries: forgetting always spares the last result. */
#define TURNS_APART 4
static int turns_since = TURNS_APART;

/* What fits beside the thinking and the answer. */
static ULONG full_mark(void)
{
    return context - config_think_budget(context) - config_answer_limit(context);
}

/* Tokens above which AUTOCOMPACT makes a summary: earlier than asked if the
   thinking and the answer need the room. */
static ULONG compact_mark(void)
{
    ULONG mark = context * config.auto_compact / 100, full = full_mark();

    return mark > full ? full : mark;
}

/* The server processes again everything after a cut. So we forget rarely but in
   bulk, going down to half of what fits beside the thinking and the answer.
   With AUTOCOMPACT a summary comes first, and forgetting is the last resort.
   FALSE if we must stop here. */
static BOOL make_room(void)
{
    LONG thinking = config_think_budget(context), answers = config_answer_limit(context);
    ULONG used = SENT_BYTES * density / 1000, full = full_mark();
    ULONG most = context - thinking - answers / 4;      /* a summary is short */
    ULONG mark = compact_mark(), target;
    int n;

    if (compacting) full = most;
    else if (!mark) {
        if (full > (ULONG)context * 3 / 4) full = context * 3 / 4;
    } else {
        /* Not when the instructions take most of the room: nothing to gain. */
        if (used > mark && used < most
            && (turns_since >= TURNS_APART || history_last()->role == USER)
            && history_bytes() * density / 1000 > mark / 4) {
            if (auto_compact()) return TRUE;
            if (interrupted) return FALSE;
            full = mark;
        }
    }

    if (used <= full) return TRUE;
    target = full / 2 * 1000 / density;
    target = target > FIXED_BYTES ? target - FIXED_BYTES : 0;
    if ((n = history_forget(target))) {
        print("[Model context almost full: ");
        Printf("%ld", (LONG)n);
        print(" older messages forgotten.]\n");
        /* Claude refuses thinking whose past has changed. */
        if (config.provider >= OPENROUTER) history_remove_thoughts();
    }
    return TRUE;
}

static struct message *before_turn;         /* the last one we sent */

/* Sends the conversation and receives one turn of the model. TRUE if complete. */
static BOOL turn(void)
{
    LONG start = now();
    ULONG bytes;
    BOOL ok;

    ok = make_room();
    before_turn = history_last();
    if (!ok) return FALSE;
    if (!compacting) turns_since++;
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
    if (config.stats) {
        Printf("[%ld/50 s; %ld of %ld tokens sent (%ld%%), %ld processed; ", now() - start,
               prompt_tokens, context, prompt_tokens * 100 / context, processed_tokens);
        if (config.auto_compact) {
            LONG left = (LONG)compact_mark() - (LONG)prompt_tokens;

            Printf("%ld%% left before compacting; ", left > 0 ? left * 100 / (LONG)context : 0);
        }
        Printf("memory %ld, peak %ld]\n", mem_used, mem_peak);
    }
    return ok;
}

/* Runs each call. Every call must have its result, even after a Ctrl-C. FALSE if
   we must stop here. */
static BOOL run_calls(void)
{
    static struct buffer result;
    struct message *m;
    BOOL go_on = TRUE;
    int i;

    tool_refused = FALSE;
    for (i = 0; i < call_count; i++) {
        const char *t = tool_refused ? "Not run: the user refused the previous change."
                                     : "Interrupted by the user.";

        if (go_on) {
            result.n = 0;
            t = tool_run(calls[i].tool, calls[i].arguments.t + calls[i].start, &result)
                ? result.t : "Error: not enough memory on the Amiga.";
            if (tool_refused) go_on = FALSE;    /* the user takes over */
            if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
                print("Interrupted.\n");
                interrupted = TRUE;
                go_on = FALSE;
            }
        }
        if (!(m = history_add(RESULT, t))
            && !(m = history_add(RESULT, "Error: not enough memory."))) {
            history_drop_turn(before_turn);     /* no call without a result */
            print("Not enough memory to continue.\n");
            return FALSE;
        }
        m->number = calls[i].number;
    }
    return go_on;
}

/* Stores what the model just sent, unless it was done on arrival. */
static BOOL store_turn(void)
{
    int i;

    if (config.provider >= OPENROUTER) return TRUE;
    if (call_count && thoughts.n && !history_add(THOUGHT, thoughts.t)) return FALSE;
    if (!store_answer()) return FALSE;
    for (i = 0; i < call_count; i++)
        if (!store_call(i)) return FALSE;
    return TRUE;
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
        if (ok && !store_turn()) {
            print("Not enough memory: this answer will not be remembered.\n");
            ok = FALSE;
        }
        /* An interrupted text is still useful, a tool call is not. */
        if (!ok) {
            history_drop_turn(before_turn);
            store_answer();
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

static const char compact_prompt[] =
    "Summarize our conversation so far. Your summary will replace it: you will no longer "
    "see the rest. Keep what is needed to go on: what the user wants and decided, which "
    "requests are already done, the files "
    "created or changed with their full path, what was learned, and what remains to be done. "
    "Repeat what an earlier summary says, including each file already read. "
    "Do not invent anything and do not call any tool. Write brief plain text, in the "
    "language the user writes in, and begin by saying that it is a summary. ";

/* The model writes the summary. Without a good one, nothing changes. */
static BOOL compact(const char *latin1)
{
    static struct buffer request;
    const struct message *first = history_first();
    ULONG before = history_bytes(), n = 2 * strlen(latin1) + 1;
    struct message *asked = NULL;
    char *advice;
    BOOL ok;

    if (!first || !first->next || !first->next->next) {
        print("Nothing to compact yet.\n");
        return FALSE;
    }
    if ((advice = mem_alloc(n))) {
        latin1_to_utf8(latin1, advice);
        request.n = 0;
        if (buffer_add_text(&request, compact_prompt) && buffer_add_text(&request, advice))
            asked = history_add(USER, request.t);
        mem_free(advice, n);
    }
    if (!asked) {
        print("Not enough memory to compact.\n");
        return FALSE;
    }
    compacting = TRUE;
    ok = turn() && !call_count && store_turn() && history_last()->role == MODEL;
    compacting = FALSE;
    history_remove_thoughts();
    if (ok && history_last()->length + first->length >= before) {
        print("The summary is not shorter.\n");
        ok = FALSE;
    }
    if (ok && history_compact(history_last()->text)) {
        Printf("[Conversation compacted: %ld bytes instead of %ld.]\n", (LONG)history_bytes(), (LONG)before);
        return TRUE;
    }
    while (history_last() != asked) history_remove_last();
    history_remove_last();
    print("[Not compacted: the conversation is unchanged.]\n");
    return FALSE;
}

/* Called before a turn. The request in progress is set aside, then given again
   after the summary. */
static BOOL auto_compact(void)
{
    static const char go_on[] = "\n[This work has begun: go on with it, from the summary above.]";
    static struct buffer pending;
    const struct message *m, *request = NULL;
    BOOL begun, ok;
    int count = 0;

    for (m = history_first(); m; m = m->next, count++)
        if (m->role == USER) request = m;
    if (!request) return FALSE;
    begun = request->next != NULL;
    if (count < (begun ? 3 : 4)) return FALSE;      /* nothing to summarize */

    pending.n = 0;
    /* The first request stays: no need to repeat it. */
    if (!buffer_add_text(&pending, request == history_first() ? "" : request->text)) return FALSE;
    if (begun && !strstr(request->text, go_on) && !buffer_add_text(&pending, go_on)) return FALSE;

    print("[Model context almost full: compacting.]\n");
    if (!begun) history_remove_last();
    if ((ok = compact(""))) turns_since = 0;
    if ((ok || !begun) && !history_add(USER, pending.t)) {
        print("Not enough memory to continue.\n");
        interrupted = TRUE;
        return FALSE;
    }
    return ok;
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
    else if (budget && config.provider == LLAMACPP) {
        const char *effort = config_effort(think_values);

        if (effort && strcmp(effort, config_thinking_name()))
            Printf(" (%s for this model)", (LONG)effort);
        Printf(", up to %ld tokens", budget);
    }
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
    if (config.auto_compact) Printf("Auto compact at %ld%% of the context\n", (LONG)config.auto_compact);
    else print("Auto compact off\n");
    Printf("Show thinking %s\n", (LONG)(config.show_thinking ? "on" : "off"));
    show_confirm("Confirm      ");
    Printf("AmiSSL       %s\n", (LONG)(has_tls ? "found" : "not found"));
    Printf("MicroPython  %s\n", (LONG)(has_python ? "found" : "not found"));
    Printf("vbcc         %s\n", (LONG)(has_vbcc ? "found" : "not found"));
    Printf("Autodocs     %s\n", (LONG)(has_autodocs ? autodocs : "not found"));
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

/* Every server answers in the same way. The list is not kept in memory. */
static void list_models(const char *text)
{
    char name[sizeof config.model];
    LONG code, c, total = 0, shown = 0;

    SetSignal(0, SIGBREAKF_CTRL_C);
    show_note("Asking the server... ");
    code = get(config.path, config.provider == CLAUDE ? "/models?limit=1000"
               : config.provider == OPENROUTER ? "/models?supported_parameters=tools" : "/models");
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
    } else if (same_word(s, "/compact")) {
        SetSignal(0, SIGBREAKF_CTRL_C);     /* a Ctrl-C typed earlier does not count */
        interrupted = tool_refused = FALSE;
        compact(value);
    } else if (same_word(s, "/thinking") || same_word(s, "/effort")) {
        if (*value) error = config_set("THINKING", value);
        if (!error) show_level("Thinking: ");
    } else if (same_word(s, "/model") && (same_word(value, "list") || !Strnicmp(value, "list ", 5))) {
        for (value += 4; *value == ' '; value++) ;
        list_models(value);
    } else if (same_word(s, "/model")) {
        char before[sizeof config.model];

        strcpy(before, config.model);
        if (*value && !(error = config_set("MODEL", value))
            && (config.provider == OLLAMA || config.provider == OPENROUTER)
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

/* Reads a whole request: a \ at the end of a line continues it on the next one,
   because consoles limit a line (KingCON to 511 characters, CON: to 1022).
   Empty without enough memory. FALSE at the end of the input. */
static BOOL read_request(struct buffer *request, BOOL interactive)
{
    char line[1024];
    const char *mark = "> ";
    BOOL whole, more = FALSE;

    request->n = 0;
    do {
        if (!read_typed(mark, line, sizeof line))
            return request->n && !interactive;  /* a file may end anywhere */
        whole = strchr(line, '\n') != NULL;     /* else the rest is still to be read */
        if (whole) more = goes_on(line);
        if (!buffer_add_text(request, line)) {
            print("Not enough memory for this request.\n");
            request->n = 0;
            return TRUE;
        }
        mark = whole ? ">> " : "";
    } while (!whole || more);
    return TRUE;
}

static LONG chat_loop(void)
{
    static struct buffer request;
    BOOL interactive = IsInteractive(Input());
    LONG status = RETURN_OK;

    show_model();
    Printf("Drawer       ");
    print(drawer);
    print("\n\nType /help for commands.\n\n");
    for (;;) {
        char *s;
        LONG n;

        if (!read_request(&request, interactive)) break;
        if (!request.n) continue;
        s = request.t;
        n = strlen(s);
        while (n && (s[n - 1] == '\n' || s[n - 1] == ' ')) s[--n] = 0;
        while (*s == ' ') s++;
        if (!interactive) Printf("%s\n", (LONG)s);  /* questions read from a file */
        if (!*s) continue;
        if (same_word(s, "/quit") || same_word(s, "/exit")) return status;
        print("\n");                        /* the answer stands apart */
        if (*s != '/') status = ask(s);
        else command(s);
        print("\n");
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
    static const char *const mottos[] = {
        "Less meditation. More computation.",
        "No Guru Meditation. Just GuruCode.",
        "Software Failure. Ask the Guru to continue.",
        "The only Guru you want to see.",
        "#81000004 reasons to code.",
        "Only Amiga makes it possible. Still.",
        "Billions of parameters. One Boing Ball.",
        "Chip RAM, Fast RAM, and now some brain RAM.",
        "Please insert brain in any drive.",
        "Preemptive multitasking since 1985. AI since last week.",
        "Keep calm and SetPatch.",
    };

    print("  ____                   ____          _\n"
          " / ___|_   _ _ __ _   _ / ___|___   __| | ___\n"
          "| |  _| | | | '__| | | | |   / _ \\ / _` |/ _ \\   Version " VERSION "\n"
          "| |_| | |_| | |  | |_| | |__| (_) | (_| |  __/   Built on " BUILD_DATE "\n"
          " \\____|\\__,_|_|   \\__,_|\\____\\___/ \\__,_|\\___|   For " BUILD_CPU " and up\n\n");
    /* The clock is random enough. */
    Printf("Agentic harness for AmigaOS / %s\n\n",
           (LONG)mottos[now() % (sizeof mottos / sizeof *mottos)]);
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
        has_python = found("Which >NIL: micropython") || find_beside("micropython");
        has_vbcc = found("Which >NIL: vc");
        find_drawer();
        if (!find_guides(has_vbcc, has_python)) print("Not enough memory for the guides.\n");
        if (chat) show_logo(has_network);
        typed_open();
        if (query_server()) status = chat ? chat_loop() : ask((char *)a[A_PROMPT]);
        typed_close();
        network_end();
        DeletePool(pool);
    }
    FreeArgs(ra);
    return status;
}
