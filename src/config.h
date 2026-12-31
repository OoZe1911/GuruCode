/* User settings: defaults, configuration file, options and commands all go
   through config_set. No Amiga dependency. */
#ifndef CONFIG_H
#define CONFIG_H

enum thinking { THINK_OFF, THINK_LOW, THINK_MEDIUM, THINK_HIGH, THINK_XHIGH };

/* The first two speak Chat Completions, the older protocol of OpenAI, with their
   own additions. OPENAI uses Responses: its models only think there with tools.
   OPENROUTER too, for the models of many companies. CLAUDE uses Messages, the
   protocol of Anthropic. From OPENAI on, they are paid services with a key. */
enum provider { LLAMACPP, OLLAMA, OPENAI, OPENROUTER, CLAUDE };

struct config {
    int provider;
    char host[64], path[64];                /* from ENDPOINT; path without final / */
    long port;
    char model[64];                         /* empty: not sent; required by the others */
    long context;                           /* 0: ask the server */
    int thinking;
    long think_tokens;                      /* 0: depends on the context */
    long answer_tokens;
    char temperature[8];                    /* empty: not sent */
    int stats;
    int confirm;                            /* ask before changing a file */
    int confirm_run;                        /* ask before running a command */
    int confirm_fetch;                      /* ask before going on the internet */
    char autodocs[128];                     /* drawer of the NDK documentation */
    int show_thinking;                      /* its text, not only "Thinking..." */
    int tls;                                /* ENDPOINT is in https */
    int auto_compact;                       /* % of the context, 0: never */
    char key_file[128];                     /* path of the key of a service, any name */
};

extern struct config config;

/* Changes a setting. Returns NULL, or what is wrong with it. */
const char *config_set(const char *name, const char *value);

/* Handles one line of the file, modified in the process. Same result. */
const char *config_line(char *line);

const char *config_thinking_name(void);
const char *config_provider_name(void);

/* The level to ask from a model that accepts these, such as "low","high": the
   nearest one to THINKING, or "none" to turn it off. NULL if it has no levels. */
const char *config_effort(const char *accepted);

/* Thinking tokens allowed for this context size, 0 if thinking is off. */
long config_think_budget(long context);

/* Largest answer in tokens: ANSWERTOKENS, but at most a quarter of the context. */
long config_answer_limit(long context);

int same_word(const char *a, const char *b);    /* ignores case */

#endif
