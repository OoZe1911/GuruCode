/* Une requête HTTP à la fois, par bsdsocket.library. */
#ifndef RESEAU_H
#define RESEAU_H

#include <exec/types.h>

/* Toutes les fonctions qui échouent laissent ici un message en UTF-8.
   `interrompu` est vrai si la cause est un Ctrl-C. */
extern const char *reseau_erreur;
extern BOOL interrompu;
extern LONG lectures;                       /* nombre d'appels à recv() */

BOOL reseau_ouvre(const char *hote, LONG port);
void reseau_ferme(void);                    /* sans danger si rien d'ouvert */

/* Émission : tout passe par un petit tampon. Entre compte_debut et compte_fin,
   rien n'est envoyé, on mesure seulement la taille. */
void compte_debut(void);
LONG compte_fin(void);
void emet(const char *texte);
void emet_nombre(LONG n);
void emet_json(const char *utf8);           /* contenu d'une chaîne JSON */
BOOL emet_fin(void);                        /* vide le tampon ; FALSE si échec */

LONG reponse_entete(void);                  /* code HTTP, ou -1 */
/* Octet suivant du corps ; -1 à la fin ou en cas d'échec (reseau_erreur). */
LONG reponse_octet(void);

#endif
