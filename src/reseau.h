/* One HTTP request at a time, through bsdsocket.library. */
#ifndef RESEAU_H
#define RESEAU_H

#include <exec/types.h>

/* Every function that fails leaves a UTF-8 message here. `interrompu` is true
   if the cause is a Ctrl-C. */
extern const char *reseau_erreur;
extern BOOL interrompu;
extern LONG lectures;                       /* number of recv() calls */

BOOL reseau_ouvre(const char *hote, LONG port);
void reseau_ferme(void);                    /* safe if nothing is open */

/* Sending: everything goes through a small buffer. Between compte_debut and
   compte_fin nothing is sent, only the size is measured. */
void compte_debut(void);
LONG compte_fin(void);
void emet(const char *texte);
void emet_nombre(LONG n);
void emet_json(const char *utf8);           /* contents of a JSON string */
BOOL emet_fin(void);                        /* flushes the buffer; FALSE on failure */

LONG reponse_entete(void);                  /* HTTP status, or -1 */
/* Next byte of the body; -1 at the end or on failure (reseau_erreur). */
LONG reponse_octet(void);

#endif
