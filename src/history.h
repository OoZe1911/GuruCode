/* The conversation: a single copy, in UTF-8. No Amiga dependency. */
#ifndef HISTORY_H
#define HISTORY_H

/* CALL: a tool call from the model, `text` holds its arguments (JSON).
   RESULT: what the tool returned, linked to its call by `number`.
   THOUGHT: encrypted thinking that the service wants back with the results of
   the calls that follow it, unchanged. OpenAI: one item per line. OpenRouter: one
   whole item, in JSON. Claude: the
   signature on the first line, then the summary; or an empty line, then data.
   For Claude a CALL starts with its identifier, on a line of its own. */
enum role { USER, MODEL, CALL, RESULT, THOUGHT };

struct message {
    struct message *next;
    unsigned long length;                 /* of the text, without the final zero */
    short role, tool, number;
    char text[2];
};

/* Supplied by the program (or by the test). */
void *mem_alloc(unsigned long n);
void mem_free(void *p, unsigned long n);

const struct message *history_first(void);
unsigned long history_bytes(void);            /* approximate size once sent */
struct message *history_last(void);
/* NULL if out of memory. */
struct message *history_add(enum role role, const char *text);
void history_remove_last(void);
void history_remove_thoughts(void);
/* Removes what follows `last`, except the text of the model. */
void history_drop_turn(struct message *last);
/* Replaces all that follows the first request with this summary. Returns 0, and
   changes nothing, if out of memory. */
int history_compact(const char *summary);
void history_clear(void);

/* Forgets the oldest part in one go, until the size drops below `target` bytes
   if possible: whole exchanges first, then, if needed, the first steps of the
   work in progress. The first request, the last one and the last step always
   stay. Returns the number of messages forgotten. */
int history_forget(unsigned long target);

#endif
