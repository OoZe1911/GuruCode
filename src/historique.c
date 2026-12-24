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
    m->outil = m->numero = 0;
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

struct message *hist_dernier(void)
{
    struct message *m = tete;

    while (m && m->suivant) m = m->suivant;
    return m;
}

struct message *hist_ajoute(enum role role, const char *texte)
{
    struct message **l = &tete, *m = cree(role, texte);

    if (!m) return NULL;
    while (*l) l = &(*l)->suivant;
    *l = m;
    return m;
}

void hist_retire_dernier(void)
{
    struct message **l = &tete;

    if (!tete) return;
    while ((*l)->suivant) l = &(*l)->suivant;
    retire(l);
}

void hist_vide(void) { while (tete) retire(&tete); }

/* Vrai si l'on peut couper entre `avant` et `m` sans séparer un appel de son
   résultat. */
static int coupure(const struct message *avant, const struct message *m)
{
    return m->role == UTILISATEUR
        || (avant->role == RESULTAT && m->role != RESULTAT);
}

/* Retire ce qui suit `ancre`, au plus jusqu'à `fin`, et laisse la note. */
static int oublie_apres(struct message *ancre, const struct message *fin,
                        unsigned long cible)
{
    struct message *m;
    int n = 0, coupe = 1, touche = 0;

    while (ancre->suivant != fin
           && (!coupe || octets + sizeof note + ENVELOPPE > cible)) {
        m = ancre->suivant;
        coupe = m->suivant && coupure(m, m->suivant);
        if (strcmp(m->texte, note)) n++;
        retire(&ancre->suivant);
        touche = 1;
    }
    /* La note garde l'alternance des rôles et prévient le modèle. */
    if (touche && (m = cree(MODELE, note))) {
        m->suivant = ancre->suivant;
        ancre->suivant = m;
    }
    return n;
}

int hist_oublie(unsigned long cible)
{
    struct message *m, *derniere = tete, *etape = NULL;
    int n = 0;

    if (!tete) return 0;
    for (m = tete; m; m = m->suivant)
        if (m->role == UTILISATEUR) derniere = m;
    if (derniere != tete && octets > cible)
        n = oublie_apres(tete, derniere, cible);
    if (octets > cible) {
        for (m = derniere; m->suivant; m = m->suivant)
            if (coupure(m, m->suivant)) etape = m->suivant;
        if (etape) n += oublie_apres(derniere, etape, cible);
    }
    return n;
}
