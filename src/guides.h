/* What the model can read when it needs it: the guides beside the program and
   the Autodocs of the NDK. */
#ifndef GUIDES_H
#define GUIDES_H

#include "common.h"

extern struct buffer guides;                /* added to the system prompt, UTF-8 */
extern int guide_count;
extern BOOL has_autodocs;
extern char autodocs[256];                  /* their drawer, if has_autodocs */

/* Fills them. Guides in C or Python are left out if they cannot be used. */
BOOL find_guides(BOOL has_c, BOOL has_python);

#endif
