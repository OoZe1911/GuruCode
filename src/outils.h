/* The tools offered to the model. */
#ifndef OUTILS_H
#define OUTILS_H

#include "commun.h"

#define OUTIL_INCONNU (-1)

extern const char outils_json[];            /* their description, for the request */
extern const ULONG outils_json_taille;

short outil_numero(const char *nom);
const char *outil_nom(short outil);

/* Limits the size of results according to the model's context, in tokens. */
void outils_plafond(LONG contexte);

/* Runs the tool, announces it on screen and writes its result (UTF-8) to `r`.
   `arguments` is modified. FALSE if out of memory. */
BOOL outil_execute(short outil, char *arguments, struct tampon *r);

#endif
