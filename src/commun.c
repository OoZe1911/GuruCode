#include <proto/exec.h>
#include <proto/dos.h>
#include "commun.h"
#include "historique.h"
#include "texte.h"

APTR reserve;
ULONG pris, pris_max;
BOOL console;

void *memoire_prend(unsigned long n)
{
    void *p = AllocPooled(reserve, n);

    if (p && (pris += n) > pris_max) pris_max = pris;
    return p;
}

void memoire_rend(void *p, unsigned long n)
{
    FreePooled(reserve, p, n);
    pris -= n;
}

#define TAMPON_MAX 262144UL

BOOL tampon_ajoute(struct tampon *b, char c)
{
    if (b->n + 1 >= b->taille) {
        ULONG taille = b->taille ? b->taille * 2 : 1024;
        char *t;

        if (taille > TAMPON_MAX || !(t = memoire_prend(taille))) return FALSE;
        if (b->t) {
            CopyMem(b->t, t, b->taille);
            memoire_rend(b->t, b->taille);
        }
        b->t = t;
        b->taille = taille;
    }
    b->t[b->n++] = c;
    b->t[b->n] = 0;
    return TRUE;
}

BOOL tampon_texte(struct tampon *b, const char *p)
{
    if (!*p) {
        if (!tampon_ajoute(b, 0)) return FALSE;
        b->n--;
    }
    while (*p) if (!tampon_ajoute(b, *p++)) return FALSE;
    return TRUE;
}

void affiche(const char *p)
{
    static struct utf8 etat;
    BPTR s = Output();

    while (*p) FPuts(s, (STRPTR)utf8_vers_latin1(&etat, *p++));
}

/* Not converted, and never written to a file. */
void commande(const char *p)
{
    if (console) FPuts(Output(), (STRPTR)p);
}
