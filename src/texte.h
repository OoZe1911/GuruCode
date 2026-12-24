/* Conversion between the model's UTF-8 and the Amiga's ISO 8859-1. */
#ifndef TEXTE_H
#define TEXTE_H

/* A UTF-8 character may arrive split between two chunks: the state keeps its
   beginning. Set to zero before the first call. */
struct utf8 { unsigned long code; int reste; };

/* Adds one UTF-8 byte. Returns the ISO 8859-1 text to display, "" if the
   character is incomplete or has no useful equivalent. Valid until the next
   call. Console control codes are neutralised. The returned text is never
   longer than the original UTF-8 character. */
const char *utf8_vers_latin1(struct utf8 *e, unsigned char o);

/* Converts to UTF-8; `s` must have room for 2 * strlen(p) + 1. */
void latin1_vers_utf8(const char *p, char *s);

#endif
