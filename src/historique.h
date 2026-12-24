/* The conversation: a single copy, in UTF-8. No Amiga dependency. */
#ifndef HISTORIQUE_H
#define HISTORIQUE_H

/* APPEL: a tool call from the model, `texte` holds its arguments (JSON).
   RESULTAT: what the tool returned, linked to its call by `numero`. */
enum role { UTILISATEUR, MODELE, APPEL, RESULTAT };

struct message {
    struct message *suivant;
    unsigned long longueur;                 /* of the text, without the final zero */
    short role, outil, numero;
    char texte[2];
};

/* Supplied by the program (or by the test). */
void *memoire_prend(unsigned long n);
void memoire_rend(void *p, unsigned long n);

const struct message *hist_premier(void);
unsigned long hist_octets(void);            /* approximate size once sent */
struct message *hist_dernier(void);
/* NULL if out of memory. */
struct message *hist_ajoute(enum role role, const char *texte);
void hist_retire_dernier(void);
void hist_vide(void);

/* Forgets the oldest part in one go, until the size drops below `cible` bytes
   if possible: whole exchanges first, then, if needed, the first steps of the
   work in progress. The first request, the last one and the last step always
   stay. Returns the number of messages forgotten. */
int hist_oublie(unsigned long cible);

#endif
