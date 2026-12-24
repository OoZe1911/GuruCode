/* Passage entre l'UTF-8 du modèle et l'ISO 8859-1 de l'Amiga. */
#ifndef TEXTE_H
#define TEXTE_H

/* Un caractère UTF-8 peut arriver coupé entre deux morceaux : l'état garde
   le début. Mettre à zéro avant le premier appel. */
struct utf8 { unsigned long code; int reste; };

/* Ajoute un octet UTF-8. Rend le texte ISO 8859-1 à afficher, "" si le
   caractère est incomplet ou sans équivalent utile. Valable jusqu'à l'appel
   suivant. Les codes de commande de la console sont neutralisés. Le texte
   rendu n'est jamais plus long que le caractère UTF-8 d'origine. */
const char *utf8_vers_latin1(struct utf8 *e, unsigned char o);

/* Convertit vers l'UTF-8 ; `s` doit pouvoir contenir 2 * strlen(p) + 1. */
void latin1_vers_utf8(const char *p, char *s);

#endif
