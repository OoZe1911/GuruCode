#include <stddef.h>
#include <string.h>
#include "historique.h"

/* Balises JSON et marques du modèle autour de chaque message. */
#define ENVELOPPE 24
#define TAILLE(m) (sizeof(struct message) + (m)->longueur)

static const char note[] = "[Des échanges anciens ont été oubliés ici, faute de place.]";

static struct message *tete;
static unsigned long octets;

const struct message *hist_premier(void) { return tete; }
unsigned long hist_octets(void) { return octets; }

static struct message *cree(enum role role, const char *texte)
{
    unsigned long n = strlen(texte);
    struct message *m = memoire_prend(sizeof *m + n);

    if (!m) return NULL;
    m->suivant = NULL;
    m->longueur = n;
    m->role = role;
    memcpy(m->texte, texte, n + 1);
    octets += n + ENVELOPPE;
    return m;
}

/* Détache et libère le message désigné par le lien `l`. */
static void retire(struct message **l)
{
    struct message *m = *l;

    *l = m->suivant;
    octets -= m->longueur + ENVELOPPE;
    memoire_rend(m, TAILLE(m));
}

int hist_ajoute(enum role role, const char *texte)
{
    struct message **l = &tete, *m = cree(role, texte);

    if (!m) return 0;
    while (*l) l = &(*l)->suivant;
    *l = m;
    return 1;
}

void hist_retire_dernier(void)
{
    struct message **l = &tete;

    if (!tete) return;
    while ((*l)->suivant) l = &(*l)->suivant;
    retire(l);
}

void hist_vide(void) { while (tete) retire(&tete); }

int hist_oublie(unsigned long cible)
{
    struct message *m, *derniere = tete;
    int n = 0;

    if (!tete) return 0;
    for (m = tete; m; m = m->suivant)
        if (m->role == UTILISATEUR) derniere = m;
    if (derniere == tete) return 0;

    /* On s'arrête toujours devant une demande, jamais au milieu d'un échange. */
    while (tete->suivant != derniere
           && (tete->suivant->role != UTILISATEUR
               || octets + sizeof note + ENVELOPPE > cible)) {
        if (strcmp(tete->suivant->texte, note)) n++;
        retire(&tete->suivant);
    }
    /* La note garde l'alternance demande / réponse et prévient le modèle. */
    if (tete->suivant->role == UTILISATEUR && (m = cree(MODELE, note))) {
        m->suivant = tete->suivant;
        tete->suivant = m;
    }
    return n;
}
