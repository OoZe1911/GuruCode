/* Memory, growing text buffers and display, shared by the whole program. */
#ifndef COMMUN_H
#define COMMUN_H

#include <exec/types.h>

/* memoire_prend and memoire_rend are declared in historique.h. */
extern APTR reserve;
extern ULONG pris, pris_max;

/* Text buffer that grows on demand and is kept from one use to the next. Set
   `n` to zero to empty it. Always zero-terminated after an append. */
struct tampon { char *t; ULONG n, taille; };

BOOL tampon_ajoute(struct tampon *b, char c);
BOOL tampon_texte(struct tampon *b, const char *p); /* p may be empty */

extern BOOL console;                        /* output goes to a window */
void affiche(const char *utf8);
void commande(const char *p);               /* console escape sequence */

#endif
