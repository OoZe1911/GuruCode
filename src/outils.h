/* Les outils offerts au modèle. */
#ifndef OUTILS_H
#define OUTILS_H

#include "commun.h"

#define OUTIL_INCONNU (-1)

extern const char outils_json[];            /* leur description, pour la requête */
extern const ULONG outils_json_taille;

short outil_numero(const char *nom);
const char *outil_nom(short outil);

/* Limite la taille des résultats selon le contexte du modèle, en tokens. */
void outils_plafond(LONG contexte);

/* Exécute l'outil, l'annonce à l'écran et écrit son résultat (UTF-8) dans `r`.
   `arguments` est modifié. FALSE si la mémoire manque. */
BOOL outil_execute(short outil, char *arguments, struct tampon *r);

#endif
