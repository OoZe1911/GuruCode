/* Mémoire, textes qui grandissent et affichage, partagés par le programme. */
#ifndef COMMUN_H
#define COMMUN_H

#include <exec/types.h>

/* memoire_prend et memoire_rend sont déclarées dans historique.h. */
extern APTR reserve;
extern ULONG pris, pris_max;

/* Texte qui grandit selon le besoin, gardé d'un usage à l'autre. Mettre `n` à
   zéro pour le vider. Toujours terminé par un zéro après un ajout. */
struct tampon { char *t; ULONG n, taille; };

BOOL tampon_ajoute(struct tampon *b, char c);
BOOL tampon_texte(struct tampon *b, const char *p); /* même vide */

extern BOOL console;                        /* sortie vers une fenêtre */
void affiche(const char *utf8);
void commande(const char *p);               /* séquence de la console */

#endif
