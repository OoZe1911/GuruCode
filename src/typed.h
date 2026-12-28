/* What the user types. */
#ifndef TYPED_H
#define TYPED_H

#include <exec/types.h>

void typed_open(void);                       /* Esc clears the line; harmless if it fails */
void typed_close(void);                      /* always before the program ends */

/* Shows `mark`, then reads a line, both in the colour of the user. FALSE at the
   end of the input. */
BOOL read_typed(const char *mark, char *line, LONG size);

#endif
