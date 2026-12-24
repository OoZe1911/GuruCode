/* La conversation : une seule copie, en UTF-8. Sans dépendance à l'Amiga. */
#ifndef HISTORIQUE_H
#define HISTORIQUE_H

enum role { UTILISATEUR, MODELE };

struct message {
    struct message *suivant;
    unsigned long longueur;                 /* du texte, sans le zéro final */
    short role;
    char texte[2];
};

/* Fournies par le programme (ou par l'essai). */
void *memoire_prend(unsigned long n);
void memoire_rend(void *p, unsigned long n);

const struct message *hist_premier(void);
unsigned long hist_octets(void);            /* taille approchée une fois envoyé */
int hist_ajoute(enum role role, const char *texte); /* 0 si mémoire insuffisante */
void hist_retire_dernier(void);
void hist_vide(void);

/* Oublie d'un bloc les échanges les plus anciens, jusqu'à descendre sous
   `cible` octets si possible. La première demande et la dernière restent
   toujours. Rend le nombre de messages oubliés. */
int hist_oublie(unsigned long cible);

#endif
