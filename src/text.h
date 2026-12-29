/* Conversion between the model's UTF-8 and the Amiga's ISO 8859-1. */
#ifndef TEXT_H
#define TEXT_H

/* A UTF-8 character may arrive split between two chunks: the state keeps its
   beginning. Set to zero before the first call. */
struct utf8 { unsigned long code; int left; };

/* Adds one UTF-8 byte. Returns the ISO 8859-1 text to display, "" if the
   character is incomplete or has no useful equivalent. Valid until the next
   call. Console control codes are neutralised. The returned text is never
   longer than the original UTF-8 character. */
const char *utf8_to_latin1(struct utf8 *e, unsigned char o);

/* Same, but control codes are kept: for file contents and names. */
const char *utf8_to_file(struct utf8 *e, unsigned char o);

/* Position of `what` in `in` from `start`, or -1. Works on any bytes. */
long find_bytes(const char *in, long in_len, const char *what, long len, long start);

/* The place of `in` that follows `what` the longest before it differs. Returns how
   many bytes are the same, 0 if none; `at` tells where they start in `in`. */
long closest_match(const char *in, long in_len, const char *what, long len, long *at);

/* For AmigaDOS, does this text have a comment, that is a ; outside quotes? */
int has_comment(const char *command);

/* Is `name` the command of the last line? Capitals do not matter. */
int last_command_is(const char *command, const char *name);

/* Does this typed line end with a \ (spaces may follow)? If so the \ is removed,
   in place, and the line ends with a newline: the request goes on. */
int goes_on(char *line);

/* Removes the console control sequences whole (colours, cursor...), in place.
   Returns the new length. */
long strip_sequences(char *p, long len);

/* Text from outside, one byte at a time: valid UTF-8 is kept, any other byte is
   taken for ISO 8859-1. Set to zero before the first call; give it a 0 at the end.
   Returns the UTF-8 to keep, valid until the next call. */
struct guess { unsigned char waiting[4]; int count, wanted; };
const char *guess_utf8(struct guess *g, unsigned char c);

/* Converts to UTF-8; `s` must have room for 2 * strlen(p) + 1. */
void latin1_to_utf8(const char *p, char *s);

#endif
