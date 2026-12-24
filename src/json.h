/* JSON reading without allocation: we move around in the received text. */
#ifndef JSON_H
#define JSON_H

/* Value of member `nom` of object `p`, or NULL. */
char *json_membre(char *p, const char *nom);
/* Element `n` of array `p`, or NULL. */
char *json_element(char *p, int n);
/* Decodes string `p` in place to zero-terminated UTF-8; NULL if it is not a
   string. The JSON around it can no longer be read afterwards. */
char *json_chaine(char *p);
/* True if `p` is a whole object: braces and quotes are closed. */
int json_complet(char *p);

#endif
