/* La conversation : une seule copie, en UTF-8. Sans dépendance à l'Amiga. */
#ifndef HISTORIQUE_H
#define HISTORIQUE_H

/* APPEL : outil demandé par le modèle, `texte` contient ses arguments (JSON).
   RESULTAT : ce que l'outil a rendu, relié à l'appel par `numero`. */
enum role { UTILISATEUR, MODELE, APPEL, RESULTAT };

struct message {
    struct message *suivant;
    unsigned long longueur;                 /* du texte, sans le zéro final */
    short role, outil, numero;
    char texte[2];
};

/* Fournies par le programme (ou par l'essai). */
void *memoire_prend(unsigned long n);
void memoire_rend(void *p, unsigned long n);

const struct message *hist_premier(void);
unsigned long hist_octets(void);            /* taille approchée une fois envoyé */
struct message *hist_dernier(void);
/* NULL si mémoire insuffisante. */
struct message *hist_ajoute(enum role role, const char *texte);
void hist_retire_dernier(void);
void hist_vide(void);

/* Oublie d'un bloc le plus ancien, jusqu'à descendre sous `cible` octets si
   possible : d'abord des échanges entiers, puis, s'il le faut, les premières
   étapes du travail en cours. La première demande, la dernière et la dernière
   étape restent toujours. Rend le nombre de messages oubliés. */
int hist_oublie(unsigned long cible);

#endif
