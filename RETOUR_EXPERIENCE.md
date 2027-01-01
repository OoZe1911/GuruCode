# Retour d'expérience : ajuster les consignes d'un agent

GuruCode est un agent pour Amiga : une boucle relie un modèle de langage à cinq outils (`read`, `write`,
`edit`, `run`, `fetch`). Ce document rassemble les cas qui nous ont obligés à modifier ce que le modèle
lit, entre le 24/12/2026 et le 01/01/2027.

L'Amiga est un bon révélateur : les modèles le connaissent mal, le confondent avec Unix, et rien n'y
protège la mémoire. Une erreur ailleurs bénigne s'y voit tout de suite.

## Comment lire ce document

Chaque cas suit le même plan : **texte d'origine**, **problème**, **texte modifié**, **résultat**.

« Consignes » désigne tout ce que le modèle lit de notre part. Il y a cinq endroits où écrire :

| Endroit | Quand le modèle le lit |
|---|---|
| Consignes de départ | à chaque demande |
| Description d'un outil | à chaque demande |
| Résultat d'un outil | juste après l'action concernée |
| Fiche (`Guides/`) | seulement s'il l'ouvre ; seul son sujet est envoyé à chaque demande |
| Message ajouté par le harnais | à un moment précis (fin de réflexion, résumé) |

La solidité de chaque résultat est indiquée :

- **Mesuré** : même essai répété ou série de cas, avant et après.
- **Observé** : vu une fois ou deux en situation réelle. Encourageant, mais pas une preuve.
- **Non mesuré** : correction faite, effet non chiffré.

Les textes cités sont tirés de l'historique git ou des journaux de travail. Ils sont en anglais car GuruCode
parle anglais au modèle ; les « […] » signalent une coupe. Les nombres d'essais sont petits : ils montrent
une tendance, pas une statistique.

## Vue d'ensemble

| N° | Cas | Où la correction a été faite | Avant | Après | Solidité |
|---|---|---|---|---|---|
| 1 | Il se croit sous Unix | consignes | 0 sur 5 | toutes justes | mesuré |
| 2 | Il abandonne sur un nom mal écrit | résultat d'outil | échec | réussi | mesuré |
| 3 | Il abîme le fichier qu'il modifie | description d'outil | 3 sur 6 | 6 sur 6 | mesuré |
| 4 | Il range les fichiers au mauvais endroit | consignes | fichiers dans `T:` | au bon endroit | mesuré |
| 5 | Il annonce un succès qui n'existe pas | consignes | programme jamais lancé | lancé et vérifié | observé |
| 6 | Il invente des fonctions | fiche | échec | compilé du premier coup | observé |
| 7 | Une consigne en dérègle une autre | fiche au lieu des consignes | lecture simple cassée | 27 sur 27 | mesuré |
| 8 | Il appelle un outil qui n'existe pas | résultat d'outil | échec constant | se reprend seul | observé |
| 9 | Il remplit un paramètre facultatif | nom du paramètre | télécharge tout | lit la page | observé |
| 10 | Il se trompe de syntaxe sans le voir | fiche | 1 sur 5 | 5 sur 5 | mesuré |
| 11 | Il ne croit pas son propre résumé | message du harnais | résumé ignoré | résumé utilisé | observé |
| 12 | Il cherche la documentation à tâtons | consignes | près de 20 000 tokens | trouvé aussitôt | observé |
| 13 | Il lit mal un échec silencieux | résultat d'outil | recherche perdue | il reformule | observé |
| 14 | Il recopie les défauts de l'exemple | fiche | défaut recopié | exemple corrigé | non mesuré |
| 15 | Il pilote une application au hasard | fiche (méthode) | boucle sans fin | réussi en 3 min | observé |
| 16 | Il annonce son travail et s'arrête | message du harnais | 5 arrêts sur 15 | 0 sur 15 | mesuré |
| 17 | Il ne connaît pas la bonne méthode | fiche | plus d'une heure, avec aide | 8 min, sans aide | observé |
| 18 | Il écrit du code dangereux | consignes et rappel d'outil | 1 sur 11 | 9 sur 9 | mesuré |
| 19 | La consigne qu'il fallait retirer | consigne supprimée | calcul faux | outil réparé | mesuré |
| 20 | Il trouve le défaut qu'on lui suggère | question posée | défauts inventés | réponse juste | observé |

---

## 1. Il se croit sous Unix

*24/12, gemma 4 12B, sans réflexion, outils simulés.*

**Texte d'origine** (premier essai, alors en français)

```
Tu es GuruCode, un assistant qui travaille sur un Amiga sous AmigaOS 3.2.
Tu agis avec les outils fournis. Réponds en français, brièvement.
Le Shell est celui d'AmigaDOS, pas un shell Unix.
```

**Problème.** Dire « ce n'est pas Unix » ne suffit pas. Le modèle écrit `ls RAM:` ou `free`, invente
`fs_info`, et oublie `ALL` pour copier un tiroir entier.

**Texte modifié** : un aide-mémoire d'environ 165 tokens (version passée ensuite en anglais)

```
The run tool uses the AmigaDOS Shell, not Unix.
Paths: Volume:drawer/file (SYS:, RAM:, S:). No leading /; a single / is the parent drawer. […]
Pattern: #? instead of *. Options are keywords, without dashes.
Commands, one per line, with their use after the semicolon:
Dir drawer ALL ; contents, with the drawers inside
Avail ; free memory
Copy from TO to ALL CLONE ; copy (ALL for a drawer and its contents)
[…]
```

**Résultat (mesuré).** Commandes justes : **0 sur 5 sans** l'aide-mémoire, **toutes avec**. Série complète :
9 cas sur 10, le dernier étant le cas n° 2.

**À retenir.** Interdire ne renseigne pas. Il faut montrer ce qui est juste.

---

## 2. Il abandonne sur un nom mal écrit

*24/12, gemma 4 12B, sans réflexion.*

**Texte d'origine** : une règle générale dans les consignes, et une erreur brute dans l'outil

```
After an error, try another way before giving up.
```
```
Error: object not found
```

**Problème.** Devant `S:Startup-Sequense` (faute de frappe), le modèle invite l'utilisateur à vérifier
l'orthographe au lieu de regarder dans le tiroir. Préciser la règle dans les consignes (« if a file is not
found, list its drawer to find the right name ») n'a pas suffi.

**Texte modifié** : le même conseil, mais dans le résultat de l'outil

```
Error: object not found
The name may be misspelt. Call run now with List and the drawer, to find the right one.
```

**Résultat (mesuré).** Cas réussi, série à **11 sur 11**. Confirmé sur l'Amiga : il trouve seul le bon nom et
lit le fichier.

**À retenir.** Un conseil est mieux suivi au moment où il sert que noyé dans les consignes de départ.

---

## 3. Il abîme le fichier qu'il modifie

*24/12, gemma 4 12B, sans réflexion.*

**Texte d'origine** : description de l'outil `edit`

```
Replaces one passage of a file. Read the file first.
  old : Exact text to replace, found only once in the file
  new : Text to put in its place
```

**Problème.** Une fois sur deux, le modèle recopie dans `new` les lignes voisines du passage. Elles se
retrouvent en double dans le fichier.

**Texte modifié**

```
Replaces one passage of a file and leaves the rest untouched. Read the file first.
  old_text : Exact passage to replace, found only once in the file
  new_text : Replaces old_text only. Never repeat here the lines before or after old_text
```

**Résultat (mesuré).** **3 réussites sur 6 avant, 6 sur 6 après.** Aucune ligne de code n'a changé de
comportement : seuls les mots ont changé.

**À retenir.** La description d'un outil est une consigne comme une autre, noms des paramètres compris.

---

## 4. Il range les fichiers au mauvais endroit

*26/12, gemma 4 12B.*

**Texte d'origine**

```
MicroPython is installed. For calculations, text processing or anything the commands cannot do,
write a short script to T:name.py with the write tool, print the result, and run it […]
```

**Problème.** Les fichiers demandés par l'utilisateur partent eux aussi dans `T:`, effacé à chaque
redémarrage. Travail perdu, sans aucune erreur.

**Texte modifié**

```
Create what the user asks for in the current drawer, with a plain name such as notes.txt, unless the
user names another place. T: is erased at each reboot: never put there what the user asked for.
The current drawer is […]

A script the user asks for goes in the current drawer, like any other file. Only when you need a result
yourself (calculation, text processing), write a throwaway script to T:temp.py […]
```

**Résultat (mesuré).** La règle seule donnait 15 cas sur 16 : l'exemple `T:name.py` attirait encore le modèle.
Remplacé par un nom fixe, `T:temp.py`, les fichiers vont au bon endroit, les scripts jetables restent dans `T:`.

**À retenir.** Un exemple pèse plus lourd que la règle qui l'entoure.

---

## 5. Il annonce un succès qui n'existe pas

*26/12, gemma 4 12B. Demande : écrire, compiler et lancer un programme de Fibonacci.*

**Texte d'origine** : rien sur le compilateur, et cette ligne dans l'aide-mémoire

```
Run >NIL: <NIL: program ; start a program that stays open
```

**Problème.** Le code est juste, mais le modèle oublie `-o fib` (le programme s'appelle alors `a.out`), lance
un `fib` inexistant par `Run >NIL:`, qui cache l'erreur, puis annonce une réussite. **Rien ne s'est exécuté.**

**Texte modifié**

```
program ; run a program and see what it prints
Run >NIL: <NIL: program ; only for a program that stays open, such as one with a window:
what it prints and its errors are lost

The C compiler vbcc is installed. Its command is vc:
vc name.c -o name -lmieee -lauto -lamiga ; compile, always with all of this
name ; then run it, to check what it prints
[…] If vc reports errors, correct the source with the edit tool and compile again.
```

**Résultat (observé).** Même demande : compilé, lancé, résultat juste. Un programme contenant deux erreurs est
ensuite corrigé, recompilé et vérifié. Coût : de 880 à 1 090 tokens à lire.

**À retenir.** Le modèle croit ce qu'il voit. S'il ne voit pas l'erreur, il annonce un succès. Une seule
commande qui convient partout vaut mieux que plusieurs variantes à choisir.

---

## 6. Il invente des fonctions

*26/12, gemma 4 12B. Demande : ensemble de Mandelbrot dans une fenêtre.*

**Texte d'origine** : les consignes du cas n° 5, sans exemple de fenêtre.

**Problème.** Le calcul est juste, mais le modèle invente toute l'interface graphique (`GraphicsOpen`,
`WIN_ICONIC`…). Les erreurs du compilateur ne suffisent pas à le remettre sur la voie.

**Texte modifié** : un programme complet, compilé et vérifié, et l'ordre de le lire

```
Before writing a program with a window or graphics, read the file PROGDIR:window.c with the read tool:
it is a working example, start from it. Never invent an AmigaOS function […]
```

**Résultat (observé).** Même demande, tiroir vide : compilé et dessiné **du premier coup**.

**À retenir.** Pour du code, un exemple qui marche vaut mieux qu'une explication, et on peut le vérifier.

---

## 7. Une consigne en dérègle une autre

*26/12, gemma 4 12B, sans réflexion.*

**Texte d'origine** : mode d'emploi de la documentation, placé dans les consignes de départ

```
When a function is not in a guide, or vc rejects it, look it up in two steps:
1. run {command: Search AUTODOCS/graphics.doc "/WritePixel"} ; gives line numbers
2. read {path: AUTODOCS/graphics.doc, line: the last number} ; returns the text of this function alone
```

**Problème.** La recherche dans la documentation marche, mais des demandes **sans aucun rapport** échouent :
pour lire un simple fichier, le modèle se met à lancer une commande.

**Texte modifié** : le mode d'emploi part dans une fiche, `autodocs.txt`. Il ne reste dans les consignes que la
liste des fiches et une règle, tout à la fin

```
Guides, with their subject after the semicolon:
[…]
Before a task that matches the subject of a guide, first call read with the path of this guide,
then work from it.
```

**Résultat (mesuré).** **27 cas sur 27.** Une fiche coûte environ 30 tokens par demande, son contenu n'est lu
qu'au besoin.

**À retenir.** Chaque ajout peut casser autre chose. Sans série d'essais à repasser à chaque changement, nous
ne l'aurions pas vu.

---

## 8. Il appelle un outil qui n'existe pas

*26/12, gemma 4 12B et qwen3.5 avec Ollama.*

**Texte d'origine** : réponse à un appel inconnu

```
this tool does not exist
```

**Problème.** Le modèle prend le nom d'une commande pour un outil (`avail`, `vc`, `micropython`). Pour la
mémoire libre, gemma refait la même erreur à chaque essai.

**Texte modifié** (la liste compte aujourd'hui `fetch` en plus)

```
this tool does not exist. The only tools are read, write, edit and run.
To launch a command or a program, call run with its command line.
```

**Résultat (observé).** Le premier appel reste faux, mais le modèle **se reprend aussitôt** sans l'utilisateur.
Vérifié sur trois configurations et sur l'Amiga.

**À retenir.** On n'empêche pas toutes les erreurs. Un bon message d'erreur dit quoi faire ensuite.

---

## 9. Il remplit un paramètre facultatif

*27/12, gemma 4 12B. Outil `fetch`, pour lire une page Internet.*

**Texte d'origine**

```
Gives you the text of an internet page. With path, it saves a file on the disk instead […]
  path : Leave it out to read a page. AmigaDOS path of the file to create, for a download
```

**Problème.** Malgré « Leave it out », le modèle remplit `path` à chaque fois : il télécharge au lieu de lire.

**Texte modifié**

```
Gives you the text of an internet page. […] With save_as, downloads a file to the disk instead.
  save_as : Only for a download: AmigaDOS path of the file to create
```

**Résultat (observé).** Lecture directe dès le changement de nom. Le taux avant et après n'a pas été relevé.

**À retenir.** Le nom d'un paramètre compte plus que sa description. `path` appelle une valeur, `save_as` non.

---

## 10. Il se trompe de syntaxe sans le voir

*27/12, gemma 4 12B. Archives avec la commande `lha`.*

**Texte d'origine** : rien sur `lha`.

**Problème.** Il oublie l'action (`a` pour créer), reçoit une erreur, « corrige » en archivant le mauvais
répertoire, puis annonce « L'archive a été créée avec succès ».

**Texte modifié** : d'abord une ligne dans les consignes, insuffisante ; puis une fiche, reformulée plusieurs fois

```
Archives .lha: read this before any lha command (create, list, test, extract)

The word after lha is always the action: a, v, t or x.

Create, with all sub-drawers:   lha a -r -N RAM:x.lha Work:Drawer
[…]
"No files extracted" is a failure, even if lha then says "Operation successful".
```

**Résultat (mesuré, cinq demandes simulées).**

| Aide | Sans réflexion | Avec réflexion |
|---|---|---|
| Aucune | échec, annoncé comme réussi | 1 sur 5 |
| Une ligne dans les consignes (70 tokens) | 2 sur 5 | non mesuré |
| Première fiche | 2 sur 5 | non relevé ici |
| Fiche retenue (29 tokens, plus sa lecture) | **5 sur 5** | **5 sur 5** |

**À retenir.** Faire réfléchir davantage ne remplace pas une information manquante. Et la première rédaction
d'une fiche est rarement la bonne : sujet mal formulé, elle n'est pas ouverte ; exemple mal écrit, il est mal
recopié.

---

## 11. Il ne croit pas son propre résumé

*27/12, `gpt-6-luna`. La commande `/compact` remplace une longue conversation par un résumé.*

**Texte d'origine** : le résumé, placé tel quel dans la conversation.

**Problème.** Le modèle ne tient pas compte du résumé qu'il vient lui-même d'écrire.

**Texte modifié** : une phrase fixe devant le résumé

```
[The messages that were here are done. They were replaced by this summary, to be trusted.]
```

**Résultat (observé).** Nom du projet, tiroir et fichiers retrouvés ensuite.

**Suite, le 28/12.** Avec un contexte trop petit, le résumé automatique bouclait : lire, résumer, relire, **32
fois** avant arrêt, sur un service payant. Ici, aucune consigne : le code impose au moins quatre étapes entre deux
résumés, et le même essai se termine.

**À retenir.** Dire au modèle d'où vient un texte et ce qu'il vaut. Mais une boucle se bloque dans le code, pas
dans les consignes.

---

## 12. Il cherche la documentation à tâtons

*28 et 29/12, Muse-Glimmer 1.5 30B.*

**Texte d'origine** : des chemins propres au harnais (`PROGDIR:`, `vincludeos3:`), et rien sur les en-têtes C.

**Problème.** Ces chemins, justes pour GuruCode, ne fonctionnent pas ou mal dans les commandes lancées par le
modèle. Il explore le disque : près de 20 000 tokens, presque un tiers de son contexte.

**Texte modifié** : le vrai chemin, trouvé par GuruCode au démarrage, avec un exemple à recopier

```
The C headers of AmigaOS (structures, tags, constants) are in <vrai chemin>.
To look up a name, search the header of its subject, for example:
Search <vrai chemin>/intuition/screens.h "SA_"
For the arguments of a function, search the file of its library in clib instead […]
Never search all the headers: it is slow.
```

**Résultat (observé).** Au même travail, le bon en-tête est trouvé à **5 % du contexte**, contre toujours
introuvable à 60 % auparavant.

**À retenir.** Ce que le programme peut savoir, il doit le donner. Ne pas le faire chercher au modèle.

---

## 13. Il lit mal un échec silencieux

*29/12, Muse-Glimmer 1.5 30B.*

**Texte d'origine** : la sortie brute des commandes.

**Problème.** Deux pièges d'AmigaDOS, sans message d'erreur :

- `;` ouvre un commentaire. Le modèle joint ses commandes comme sous Unix : seule la première s'exécute. Une
  fois, une seule recherche sur cinq a répondu.
- `Search` rend seulement le code 5 s'il ne trouve rien. Le modèle croit à une panne.

**Texte modifié** : une phrase dans les consignes, et deux explications dans le résultat

```
Several commands: one per line, never joined with ; or &&.
```
```
[Warning: everything after ; was ignored. In AmigaDOS it starts a comment. Put each command on its own line.]
[Search did not find this text. Try a shorter text or another file, or a whole drawer with ALL.]
```

**Résultat (observé).** Après une recherche vide, il raccourcit le texte cherché. L'effet sur les `;` n'a pas été
chiffré.

**À retenir.** Un échec sans message doit être traduit par le harnais.

---

## 14. Il recopie les défauts de l'exemple

*29/12, Muse-Glimmer 1.5 30B. Mandelbrot en plein écran, avec menus et souris.*

**Texte d'origine.** Sans fiche, le premier essai écrasait la mémoire. La fiche `screen.c` a réglé cela
(compilé du premier coup), mais contenait :

```c
SA_ShowTitle, FALSE,                /* the window covers the title bar */
```

**Problème.** Cette ligne cache la barre de titre, donc le bouton pour changer d'écran. Le modèle l'a recopiée
fidèlement : l'utilisateur n'avait plus ce bouton pour revenir au bureau.

**Texte modifié**

```c
/* Always leave the title bar of the screen visible: its depth gadget is how the
   user goes to the other screens. The drawing begins just below. */
```

**Résultat (non mesuré).** L'exemple est juste et vérifié. Autre fiche ajoutée le même jour, `mouse.c` : un
cadre invisible, cherché longtemps à tâtons, a été corrigé en 6 min une fois la fiche disponible (observé).

**À retenir.** Un exemple fourni au modèle doit être irréprochable : ses défauts se propagent aussi bien que ses
qualités.

---

## 15. Il pilote une application au hasard

*29 et 30/12, Muse-Glimmer 1.5 30B. Commander d'autres logiciels par des scripts ARexx.*

**Texte d'origine** : rien sur ARexx.

**Problème.** Il invente le nom du port et les commandes, et son script tourne sans fin.

**Texte modifié** : une fiche qui donne une **méthode** et un seul exemple vérifié, pas une liste de commandes

```
1. Find the commands of the application. Never guess them: each application has its own.
   - Its drawer, if you do not know it […]
   - Its documentation, often a .guide file […]
   - If there is none, read the scripts that came with the application […]
2. List the ports of the running applications […]
3. Write a script to T: from the example below, and run it […]
```

**Résultat (observé).**

| Application | Résultat |
|---|---|
| TextEdit, sans la fiche | échec, script sans fin |
| TextEdit, avec la fiche | réussi en 3 min |
| CygnusEd, absent de la fiche | réussi en 22 min, puis 8 min une fois la lecture des manuels corrigée |
| ADPro, sans manuel | réussi 3 fois sur 3 essais terminés (8 à 12 min) |

Détail utile : les exemples utilisaient d'abord le mot `TheApplication`, que le modèle tapait tel quel. Il a
été remplacé par un vrai nom de logiciel.

**À retenir.** Enseigner une méthode s'étend à des cas jamais prévus. Une liste, non.

---

## 16. Il annonce son travail et s'arrête

*30/12, Muse-Glimmer 1.5 30B.*

**Texte d'origine** : phrase ajoutée quand la réflexion atteint sa limite

```
I have thought enough. Final answer now.
```

**Problème.** Le modèle annonce les corrections qu'il va faire, puis s'arrête sans appeler d'outil. Une demande a
pris 37 min et deux relances. Le modèle n'était pas en cause : il **obéissait** à notre phrase.

**Texte modifié**

```
I have thought enough. If work remains, I call the next tool now; otherwise I answer.
```

**Résultat (mesuré).** Même situation rejouée, avec une limite volontairement basse : **5 arrêts sur 15 avant, 0
sur 15 après.** Sur l'Amiga, la même demande se termine en 16 min 30 sans relance. La limite de réflexion, trop
basse, a aussi été relevée.

**À retenir.** Avant d'accuser le modèle, relire ce qu'on lui dit. Nous avions failli ajouter une relance
automatique, qui aurait caché la cause.

---

## 17. Il ne connaît pas la bonne méthode

*01/01, Muse-Glimmer 1.5 30B, réflexion `xhigh`. Mandelbrot en vraies couleurs.*

**Texte d'origine** : les fiches existantes, qui ne traitaient que des écrans à 256 couleurs.

**Problème.** Le modèle donne des couleurs 32 bits à une fonction qui n'en veut pas (image rayée), puis veut
écrire directement dans la mémoire d'image, au risque de planter la machine.

**Texte modifié** : une fiche `rtg.c`, exemple complet et vérifié, annoncée par son sujet. Rien d'autre n'a changé
dans les consignes.

**Résultat (observé, un seul essai de chaque côté, sur deux machines différentes).**

| | Sans la fiche | Avec la fiche |
|---|---|---|
| Durée | plus d'une heure | environ 8 min |
| Aide humaine | deux programmes refusés, solution donnée | aucune |
| Contexte utilisé | plus de 85 000 tokens | 5 000 tokens |
| Image | rayée d'abord, juste à la fin | juste tout de suite |

**À retenir.** Une fiche courte fait gagner en temps, en coût et en sûreté à la fois. Nous n'en écrivons que
lorsqu'un essai échoue.

---

## 18. Il écrit du code dangereux

*01/01, Muse-Glimmer 1.5 30B, réflexion `xhigh`.*

**Texte d'origine**

```
If vc reports errors, correct the source with the edit tool and compile again.
```

**Problème.** Deux programmes de suite auraient planté la machine. Dans l'un, le résultat d'`OpenLibrary` n'était
pas rangé dans sa variable. Le compilateur ne dit rien, car c'est du C valable, et la fiche montrait pourtant la
bonne ligne.

**Première correction, ratée en partie** : toute la règle dans le résultat de l'outil, après chaque écriture

```
written
[Before compiling, reread this source and correct it if needed. There is no memory protection: one mistake
crashes the whole Amiga. Is every library, window or memory block stored in its variable, and checked […]
```

Très efficace sur un programme neuf (11 corrigés sur 11), nulle sur la petite modification d'un ancien
programme (0 sur 6). Sa réflexion l'explique : le modèle a pris ce texte pour une **instruction pirate** glissée
dans un résultat d'outil, et l'a écarté.

**Texte modifié** : la règle dans les consignes, un simple renvoi dans l'outil

```
There is no memory protection: one mistake crashes the whole Amiga. So each time you have written or changed a C
source, reread all of it before compiling, and correct these mistakes, old ones too: a result not stored or not
checked (OpenLibrary alone leaves the library base at NULL: write XBase = OpenLibrary(...)), an index past the end
of an array, something used after its release or never released, a write into the planes of a BitMap.
```
```
written
[C source: reread it before compiling, as your instructions say.]
```

**Résultat (mesuré).**

| Programme fautif | Sans rappel | Règle dans l'outil | Règle dans les consignes, renvoi dans l'outil |
|---|---|---|---|
| Vient d'être écrit | 1 corrigé sur 11 | 11 sur 11 | **9 sur 9** |
| Ancien, petite modification | non mesuré | 0 sur 6 | **2 sur 4** |
| Programme correct | laissé intact | laissé intact | laissé intact (3 sur 3) |

Coût : 50 s à 3 min par programme.

**À retenir.** Un bon modèle se méfie des ordres qui arrivent par un outil, et il a raison. L'autorité est dans
les consignes, le rappel dans l'outil. La protection reste partielle : une relecture humaine avant de lancer est
toujours nécessaire.

---

## 19. La consigne qu'il fallait retirer

*25 et 26/12. Calculs avec MicroPython.*

**Texte d'origine** : avertissement ajouté après des calculs faux

```
Floats have only 7 digits and x**0.5 is not exact: prefer integers, test i*i <= n for divisors,
use math.sqrt for roots.
```

**Problème.** Une somme de nombres premiers donnait 78 147 au lieu de 76 127, sans aucune erreur. La consigne
faisait contourner le défaut au modèle, à chaque demande, sans le réparer.

**Solution** : chercher la cause. Le défaut était dans l'outil (précision du processeur mal réglée, puis fonction
`pow` inexacte), corrigé dans MicroPython. **La consigne a été supprimée.**

**Résultat (mesuré).** Après correction, les 4 095 racines carrées essayées sont exactes, sans rien demander au
modèle.

**À retenir.** Une consigne qui compense un défaut d'outil est une dette. Réparer l'outil, puis l'enlever.

---

## 20. Il trouve le défaut qu'on lui suggère

*01/01, Muse-Glimmer 1.5 30B avec vision, réflexion `xhigh`. Essai fait depuis le Mac, hors de GuruCode : on montre
au modèle la capture d'un Mandelbrot **réussi** et on lui demande son avis.*

**Question d'origine**

```
[…] Le résultat est-il conforme ? S'il ne l'est pas, décris précisément ce que tu vois de faux et la cause la
plus probable dans le programme.
```

**Problème.** Le modèle cherche un défaut jusqu'à la limite de réflexion, puis en invente : « frontières franches »
entre les couleurs, écran limité à 256 couleurs alors que la question disait 32 bits. Laissé seul, il aurait pu
« corriger » un programme qui marche.

**Question modifiée**

```
[…] Décris ce que tu vois dans la fenêtre Mandelbrot : la forme, la couleur de l'intérieur de l'ensemble, et les
couleurs à l'extérieur. Dis ensuite si l'image correspond à cette demande : […] Elle peut très bien être correcte.
```

**Résultat (observé, un essai par question).**

| Image | Question | Verdict | Durée |
|---|---|---|---|
| Fautive | d'origine | non conforme : juste, mais mauvaise cause | 9 min 30 |
| Réussie | d'origine | non conforme : **faux** | 9 min 50 |
| Réussie | modifiée | conforme : **juste** | 4 min |

Réserve : sa réflexion montre qu'il a pris « elle peut très bien être correcte » pour un indice. La question modifiée
n'a pas été essayée sur l'image fautive ; elle pourrait pousser dans l'autre sens.

**À retenir.** Même image, même modèle, deux verdicts opposés. Faire décrire avant de faire juger, et toujours essayer
une question de contrôle sur un cas sans défaut.

---

## Autres ajustements, plus brefs

Notés au fil du travail. Ils sont observés, sans mesure détaillée, sauf si un chiffre est donné.

| Ce que le modèle faisait | Ce que nous avons changé | Leçon |
|---|---|---|
| Il recopiait le « : » qui suivait une commande dans l'aide-mémoire (`Dir GuruCode ALL:`) | explication séparée par « ; », qui ouvre un commentaire en AmigaDOS | la ponctuation des exemples est recopiée aussi |
| Il tapait `List .`, le répertoire courant d'Unix | ajout de « There is no . or .. here » et de ce qu'il faut écrire à la place | dire ce qui n'existe pas, puis la bonne forme |
| Il écrivait un simple « hello » avec les fonctions du système | ajout de « Prefer stdio.h » | dire quel est le choix ordinaire |
| Il tapait tel quel le mot `DRAWER` d'une fiche | chemins concrets à la place | pas de mot à remplacer dans un exemple |
| Deux phrases de trop dans une fiche faisaient échouer un cas | phrases retirées | plus long n'est pas plus clair |
| Il ignorait un paramètre facultatif « nombre de lignes » et lisait 32 000 octets | l'outil s'arrête seul à la fin de la page : 957 octets | mieux vaut un bon comportement par défaut qu'une option |
| Il complétait mal les liens courts d'une page Internet | l'outil donne les adresses entières | ne pas laisser au modèle un calcul que le code fait sans erreur |
| Sans phrase de fin de réflexion, il continuait à réfléchir dans sa réponse ; envoyée réflexion coupée, cette phrase faisait échouer `edit` à chaque fois | phrase envoyée seulement quand la réflexion est active | un message utile dans un cas peut nuire dans un autre |
| Après un refus de l'utilisateur, il essayait aussitôt un autre moyen | un refus arrête le travail et rend la main (dans le code) | un refus ne se confie pas aux consignes |
| Il citait mal le passage à modifier, deux fois de suite | l'erreur montre la première ligne qui diffère (essayé avec un faux service seulement) | un message d'erreur doit être précis |

## La demande de l'utilisateur compte autant

*30/12, Muse-Glimmer 1.5 30B, même programme à corriger. Un essai de chaque côté, avec des défauts en partie
différents.*

| Demande | Résultat |
|---|---|
| Défauts seulement décrits | 37 min, deux relances, fichier entier réécrit, une erreur nouvelle |
| Défauts, méthode à suivre et consigne d'utiliser `edit` | 12 min 30, tout juste du premier coup |

Une partie de l'écart vient sans doute du cas n° 16, corrigé ensuite.

## Les mêmes consignes, d'un modèle à l'autre

Cas réussis avec les consignes du moment. Le nombre de cas a changé d'un jour à l'autre : comparer surtout les
deux colonnes d'une même ligne.

| Modèle | Sans réflexion | Avec réflexion |
|---|---|---|
| gemma 4 12B (llama.cpp) | 27 sur 27 | non repassé en entier |
| gemma 4 e4b (8B) | 9 sur 27 | 19 sur 20 |
| qwen3.5 (variante) | 24 sur 27 | 20 sur 26 |
| MiMo 9B | 16 sur 28 | 18 sur 28 |
| LFM3 1.7B | 10 sur 16 | 11 sur 15 |
| Inkling-2-Mini | 26 sur 39 | 32 sur 39 |
| Qwen3.8 27B (Q2_K_XL) | 38 sur 39 | non passé |
| Muse-Glimmer 1.5 30B (IQ3_XXS) | non passé | 36 sur 39 |

- La réflexion sauve un petit modèle (e4b) et en dessert un autre (qwen3.5) : à mesurer, pas à supposer.
- Réussir ces cas courts ne garantit pas un long travail. gemma 4 12B, 27 sur 27 ici, échoue sur une horloge en C
  que Muse termine.
- Sous 32 000 tokens de contexte, aucun modèle essayé ne nous a paru utilisable pour du code.

## Ce que nous en retenons

1. **Montrer plutôt qu'interdire** (1, 4, 6). Un exemple juste agit plus qu'une règle, et un mauvais exemple aussi.
2. **Parler au bon moment** (2, 8, 13). Le résultat d'un outil est souvent le meilleur endroit pour un conseil.
3. **Mais garder les ordres dans les consignes** (18). Un ordre venu d'un outil ressemble à une attaque.
4. **Soigner les mots des outils** (3, 9). Noms et descriptions de paramètres sont des consignes.
5. **Rester court** (7, 10). Le détail va dans des fiches lues au besoin.
6. **Donner ce que l'on sait** (12). Chemins, versions, emplacement : au programme de les trouver.
7. **Chercher la cause chez soi d'abord** (16, 19, 20). La consigne, l'outil ou la question était parfois le coupable.
8. **Mesurer avant et après** (toutes). Et repasser toute la série, car une amélioration peut casser autre chose.
9. **Ne pas tout confier aux consignes** (11, 18). Boucle sans fin, confirmation avant d'agir : cela relève du code et
   de l'humain.
10. **Accepter les limites.** Un modèle trop petit ne se rattrape pas par des consignes : nous avons renoncé à les
    adapter pour deux d'entre eux.

## Limites de ce retour d'expérience

- Peu d'essais par cas, souvent entre 1 et 15, et parfois un seul.
- Les consignes ont été mises au point avec deux modèles surtout, gemma 4 12B puis Muse-Glimmer 1.5 30B : les scores
  leur sont un peu favorables.
- Les séries utilisent des outils simulés ; les cas importants ont aussi été essayés sur l'Amiga.
- La série d'essais a grandi de 10 à 58 cas : les scores de dates différentes ne se comparent pas directement. La
  dernière, avec Muse, donne 51 cas sur 58 ; la plupart des écarts sont des prudences (il regarde avant d'agir).
- Certaines corrections ont été faites ensemble : leur effet propre n'est pas toujours séparé.
