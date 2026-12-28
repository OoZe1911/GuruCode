/* The tools offered to the model. */
#ifndef TOOLS_H
#define TOOLS_H

#include "common.h"

#define UNKNOWN_TOOL (-1)

extern const char tools_json[];            /* their description, for the request */
extern const ULONG tools_json_size;

short tool_index(const char *name);
const char *tool_name(short tool);

/* Limits the size of results according to the model's context, in tokens. */
void tools_set_limit(LONG context);

/* Set when the user says no to a change or a command: the model must stop and wait. */
extern BOOL tool_refused;

/* Looks for a command in the drawer of GuruCode. If it is there, the run tool
   will find it too. */
BOOL find_beside(const char *command);

/* Runs the tool, announces it on screen and writes its result (UTF-8) to `r`.
   `arguments` is modified. FALSE if out of memory. */
BOOL tool_run(short tool, char *arguments, struct buffer *r);

#endif
