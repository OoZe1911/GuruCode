/* JSON reading without allocation: we move around in the received text. */
#ifndef JSON_H
#define JSON_H

/* Value of member `name` of object `p`, or NULL. */
char *json_member(char *p, const char *name);
/* Element `n` of array `p`, or NULL. */
char *json_element(char *p, int n);
/* The first character after value `p`. */
char *json_end(char *p);

/* Decodes string `p` in place to zero-terminated UTF-8; NULL if it is not a
   string. The JSON around it can no longer be read afterwards. */
char *json_string(char *p);
/* True if `p` is a whole object: braces and quotes are closed. */
int json_is_complete(char *p);

#endif
