/* The key of an internet service, in a file of its own. It goes to the server and
   nowhere else: the model must never see it, as it could send it away. */
#ifndef KEY_H
#define KEY_H

#include "common.h"

extern char api_key[300];                   /* empty if there is none */

/* Reads KEYFILE. Returns NULL, or what is wrong. */
const char *key_load(void);
BOOL is_key_file(const char *latin1);
void hide_key(struct buffer *text);         /* replaces it with stars */

#endif
