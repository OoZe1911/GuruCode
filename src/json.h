/* Lecture de JSON sans allocation : on se déplace dans le texte reçu. */
#ifndef JSON_H
#define JSON_H

/* Valeur du membre `nom` de l'objet `p`, ou NULL. */
char *json_membre(char *p, const char *nom);
/* Élément `n` du tableau `p`, ou NULL. */
char *json_element(char *p, int n);
/* Décode sur place la chaîne `p` en UTF-8 terminé par zéro ; NULL si ce n'est
   pas une chaîne. Le JSON qui l'entoure n'est plus lisible ensuite. */
char *json_chaine(char *p);
/* Vrai si `p` est un objet entier : accolades et guillemets fermés. */
int json_complet(char *p);

#endif
