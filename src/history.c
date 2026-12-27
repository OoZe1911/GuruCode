#include <stddef.h>
#include <string.h>
#include "history.h"

/* JSON markup and model markers around each message. */
#define OVERHEAD 24
#define MESSAGE_SIZE(m) (sizeof(struct message) + (m)->length)

static const char note[] = "[Older messages were forgotten here to make room.]";
static const char summary_note[] =
    "[The messages that were here are done. They were replaced by this summary, to be trusted.]\n";

static struct message *head;
static unsigned long bytes;

const struct message *history_first(void) { return head; }
unsigned long history_bytes(void) { return bytes; }

/* `intro` comes before the text. */
static struct message *create(enum role role, const char *intro, const char *text)
{
    unsigned long start = strlen(intro), n = start + strlen(text);
    struct message *m = mem_alloc(sizeof *m + n);

    if (!m) return NULL;
    m->next = NULL;
    m->length = n;
    m->role = role;
    m->tool = m->number = 0;
    memcpy(m->text, intro, start);
    memcpy(m->text + start, text, n - start + 1);
    bytes += n + OVERHEAD;
    return m;
}

/* Unlinks and frees the message that link `l` points to. */
static void remove_message(struct message **l)
{
    struct message *m = *l;

    *l = m->next;
    bytes -= m->length + OVERHEAD;
    mem_free(m, MESSAGE_SIZE(m));
}

struct message *history_last(void)
{
    struct message *m = head;

    while (m && m->next) m = m->next;
    return m;
}

struct message *history_add(enum role role, const char *text)
{
    struct message **l = &head, *m = create(role, "", text);

    if (!m) return NULL;
    while (*l) l = &(*l)->next;
    *l = m;
    return m;
}

void history_remove_last(void)
{
    struct message **l = &head;

    if (!head) return;
    while ((*l)->next) l = &(*l)->next;
    remove_message(l);
}

void history_remove_thoughts(void)
{
    struct message **l = &head;

    while (*l)
        if ((*l)->role == THOUGHT) remove_message(l);
        else l = &(*l)->next;
}

void history_drop_turn(struct message *last)
{
    struct message **l = &last->next;

    while (*l)
        if ((*l)->role != MODEL) remove_message(l);
        else l = &(*l)->next;
}

int history_compact(const char *summary)
{
    struct message *m = create(MODEL, summary_note, summary);

    if (!m) return 0;
    while (head->next) remove_message(&head->next);
    head->next = m;
    return 1;
}

void history_clear(void) { while (head) remove_message(&head); }

/* True if we can cut between `before` and `m` without separating a call from its
   result. */
static int can_cut(const struct message *before, const struct message *m)
{
    return m->role == USER
        || (before->role == RESULT && m->role != RESULT);
}

/* Removes what follows `anchor`, up to `end` at most, and leaves the note. */
static int forget_after(struct message *anchor, const struct message *end,
                        unsigned long target)
{
    struct message *m;
    int n = 0, cut = 1, changed = 0;

    while (anchor->next != end
           && (!cut || bytes + sizeof note + OVERHEAD > target)) {
        m = anchor->next;
        cut = m->next && can_cut(m, m->next);
        if (strcmp(m->text, note)) n++;
        remove_message(&anchor->next);
        changed = 1;
    }
    /* The note keeps the roles alternating and tells the model. */
    if (changed && (m = create(MODEL, "", note))) {
        m->next = anchor->next;
        anchor->next = m;
    }
    return n;
}

int history_forget(unsigned long target)
{
    struct message *m, *last_request = head, *last_step = NULL;
    int n = 0;

    if (!head) return 0;
    for (m = head; m; m = m->next)
        if (m->role == USER) last_request = m;
    if (last_request != head && bytes > target)
        n = forget_after(head, last_request, target);
    if (bytes > target) {
        for (m = last_request; m->next; m = m->next)
            if (can_cut(m, m->next)) last_step = m->next;
        if (last_step) n += forget_after(last_request, last_step, target);
    }
    return n;
}
