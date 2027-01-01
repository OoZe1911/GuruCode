# GuruCode

Harnais d'agent pour Amiga, dans l'esprit de Pi : une boucle minimale qui
relie un modèle de langage à quelques outils (lire, écrire, modifier un
fichier, lancer une commande). Le nom vient de la Guru Meditation. Volonté de
l'utilisateur : rester simple, à l'opposé d'Amicode, jugé trop complexe.

Projet créé le 24/12/2026. État (version 0.9, 29/12/2026) : conversation suivie
avec oubli par blocs, boucle d'agent, réglages, et les cinq outils `read`,
`write`, `edit`, `run` et `fetch`, avec confirmation ; MicroPython et vbcc signalés au
modèle s'ils sont installés ; services llama.cpp, Ollama, OpenAI, OpenRouter et Claude. Le `CLAUDE.md` du dossier parent décrit la machine cible
(THEA1200, AmigaOS 3.2.3, RTG, 156 Mo) et les moyens de test ; il est chargé automatiquement.

## Cible

- AmigaOS 3.2.3, 68020 au minimum, `bsdsocket.library` présente.
- Machines d'essai : WinUAE pour Mac (configuration `A4000`) et THEA1200.
- Première version en ligne de commande (Shell), interface MUI ensuite.

## Modèle de langage

- Modèles locaux servis par llama.cpp sur le Mac (`/Volumes/Gros disque/llama`,
  ne rien y modifier). Premier modèle essayé : gemma 4. Cible : n'importe
  quel modèle (utilisateur, 26/12/2026) ; ne rien écrire dans le code qui soit
  propre à l'un d'eux. Autres disponibles : Qwen, LFM.
- Consignes et outils : environ 1200 tokens (mesurés avec gemma), à lire en entier
  à la première question. Nom du modèle et contexte ne sont lus qu'au démarrage :
  relancer GuruCode après un changement de modèle.
- Le serveur de llama.cpp parle le protocole d'OpenAI en HTTP simple : ni
  chiffrement ni clef d'accès pour la première version. AmiSSL ne servira que
  pour viser plus tard un service distant.
- Depuis WinUAE, le Mac se joint par `127.0.0.1` ; depuis THEA1200, par son
  adresse sur le réseau local, et le serveur doit alors écouter sur le réseau.
- Le serveur est lancé par l'utilisateur, à la demande de Claude, jamais par
  Claude. Script : `/Volumes/Gros disque/llama/run_llama.sh` (lecture seule) ;
  il écoute sur `0.0.0.0`, port 8081, une seule requête à la fois
  (`--parallel 1`). Modèle, niveau de réflexion et taille du contexte sont
  choisis au lancement (gemma : 16k par défaut).
- À évaluer tôt : la fiabilité de chaque modèle pour les appels d'outils.
- Vérifié le 24/12/2026 : `/props` donne la taille du contexte
  (`default_generation_settings.n_ctx`) ; le serveur accepte l'envoi
  fragmenté ; `chat_template_kwargs: {"enable_thinking": false}` et
  `reasoning_budget_tokens: 0` dans la requête coupent la réflexion, même si
  le serveur est lancé avec.
- Essai `tests/model_tools.py` (outils simulés, un passage par cas), gemma 4
  12B, sans réflexion, le 24/12/2026 : 9 cas réussis sur 10 avec un aide-mémoire
  AmigaDOS d'environ 165 tokens dans les consignes. Sans lui, 0 sur 5 pour les
  commandes (`ls`, `free`, `fs_info`, `ALL` oublié) : il est indispensable.
  Seul échec : après un fichier introuvable, le modèle s'arrête au lieu de
  chercher le bon nom. Format des appels toujours valide.
- Qwen3.8 27B (Q3_K_S, contexte 32k, 63 couches sur la carte et 2 sur le
  processeur), 26/12/2026 : 16 cas sur 16 sans réflexion, sans rien changer aux
  consignes. Sous WinUAE, réflexion « medium » : script lu, corrigé et vérifié
  sans erreur en 70 s environ. Lecture 20 tokens/s, écriture 10 à 12 : 40 à 50 s
  avant la première réponse, le temps de lire les consignes (1 136 tokens avec la
  question ; la suite est reprise du cache du serveur).
- Même modèle en version Q2_K_XL (llama.cpp sur le MacBook Air M2, contexte 32k), 28/12/2026 :
  38 cas sur 39 sans réflexion, en 757 s. Seul écart, `lha_one` : il liste l'archive avant
  d'extraire, ce qui se défend. 45 s pour le premier cas (lecture des consignes), puis 6 à
  58 s par cas ; écriture 5,7 tokens/s, puis 3,6 (le MacBook chauffe sans doute).
  Dans GuruCode sous WinUAE, sans réflexion, horloge à aiguilles en C (la tâche réussie par
  `gpt-6.2-sol`) : arrêtée sans succès après 23 min environ. `window.c` lu d'abord, erreurs de
  `vc` corrigées une à une, mais fonctions inventées (`GetSystemTime`, `TickClock`), cherchées
  ensuite dans les en-têtes (`grep`, `2>NIL:`) au lieu des Autodocs. Réglages : `qwen.conf`,
  sur l'Amiga seulement.
- Évaluation de modèles (demandée par l'utilisateur, 28/12/2026) : les juger tels quels, sans
  ajouter de fiche pour eux. Trois épreuves : les 39 cas, la vitesse, l'horloge à aiguilles en C
  dans GuruCode, arrêtée à 10 min. Sur l'Amiga, lancer par `Run ... >sortie` dans un tiroir à
  part : deux modèles sur deux serveurs peuvent passer en même temps.
- Inkling-2-Mini (Q2_K_XL, llama.cpp sur le MacBook Air M2, contexte 32k), 28/12/2026 : 7,8
  tokens/s ; 26 cas sur 39 sans réflexion (994 s), 32 sur 39 avec 512 tokens (718 s). Il
  réfléchit toujours un peu, même avec `reasoning_effort: none` ; `reasoning_budget_tokens: 0`
  le fait répéter des balises à vide : ne pas couper sa réflexion. Il liste volontiers avant
  d'agir, d'où plusieurs cas comptés faux. Horloge : aucun fichier écrit en 10 min.
- gemma 4 12B, horloge, réflexion « medium », 28/12/2026 : échec aussi. Fonctions inventées
  (`Circle`, `Line`, `GetTime`), fichier réécrit huit fois mais compilé deux fois seulement, puis
  arrêt sur un programme jamais compilé. Autodocs non consultées.
- Muse-Glimmer-1.5 30B (IQ3_XXS, llama.cpp sur le MacBook Air M2, contexte 32k), 28/12/2026 :
  6 tokens/s à froid ; 36 cas sur 39 avec 512 tokens de réflexion (1 328 s). Il réfléchit même
  avec `reasoning_budget_tokens: 0` : série sans réflexion non passée. Écarts : `copy` et
  `lha_make` (il regarde d'abord), `c_build` (compile et lance d'un coup, ce qui se défend).
  Horloge : rien d'écrit à 10 min ; relancé avec 30 min (la lenteur ne gêne pas l'utilisateur),
  fichier écrit et compilé, une seule erreur, `DrawLine` inventée, comprise à la fin mais pas
  corrigée à temps. Remplacée à la main par `Move` et `Draw`, l'horloge marche ; couleurs
  fausses (fond magenta, aiguille des secondes invisible). Le meilleur des modèles locaux ici.
- Même modèle en Q3_K_S sur le Mac Mini (Radeon 6900 XT, contexte 64k), 28/12/2026 : 37 cas
  sur 40 avec 512 tokens de réflexion, en 606 s ; écarts `copy`, `lha_make` et `lha_one` (il
  regarde d'abord). Horloge terminée en 11 min, compilée sans aide : Autodocs et `window.c` lus
  avant d'écrire, aucune fonction inventée. Elle avance et se ferme bien, mais tourne d'un quart
  de tour (décalage de 90 degrés oublié). Premier modèle local à finir cette épreuve ; la fiche
  des Autodocs avait été corrigée entre-temps.
- vbcc peut s'arrêter sur une erreur interne (`internal error 0 in line 2470 of file ic.c`), vue
  sur un `sin()` calculé dans les arguments d'un appel. Muse a réécrit ce calcul avec des
  variables, et le programme s'est compilé. Cause exacte non cherchée.
- Défaut vu pendant ces essais : `List` et `Search ... ALL` sur `vincludeos3:/Autodocs`
  échouaient. Corrigé le 28/12/2026, voir « Guides ». Les horloges jugées avant ne sont donc
  pas tout à fait comparables aux suivantes.
- `PROGDIR:` dans une commande de `run` désigne `C:` et non le tiroir de GuruCode. Le modèle
  reçoit donc le vrai chemin des fiches (29/12/2026).
- LFM3 1.7B (Q8_0), 26/12/2026 : 10 cas sur 16 sans réflexion (13 s), 11 sur 15
  avec réflexion de 512 tokens (`no_tool` non passé). Format des appels toujours
  valide ; commandes simples justes, mais erreurs dès qu'il faut deux étapes ou
  choisir l'emplacement d'un fichier. Trop petit pour ce travail : ne pas adapter
  les consignes pour lui.
- Avec 33 couches seulement sur la carte graphique, lecture à environ
  10 tokens/s : trop lent pour un agent.
- Modèle entier sur la carte (99 couches, après redémarrage du Mac et avant
  d'ouvrir WinUAE), mêmes 10 cas : sans réflexion 9 sur 10 en 18 s ; avec
  réflexion « medium » 10 sur 10 en 62 s (110 à 290 tokens écrits par cas, le
  fichier introuvable est alors traité par `List S:`).
  Avec WinUAE ouvert, la vitesse tient : environ 27 tokens/s reçus.

## Services pris en charge

Décision de l'utilisateur (26/12/2026) : llama.cpp, Ollama, les services au
protocole d'OpenAI, et Claude avec son propre protocole. Étapes : 1. `PROVIDER` et
Ollama (fait) ; 2. AmiSSL et clef API (fait avec OpenAI) ; 3. protocole de
Claude, dont le cache des consignes (fait).

- `PROVIDER = LLAMACPP`, `OLLAMA`, `OPENAI` ou `CLAUDE` : les deux premiers parlent `chat/completions`, l'ancien protocole d'OpenAI. Ce qui
  est propre à chacun est dans `put_body`, `query_llamacpp` et `query_ollama`.
- Ollama : `MODEL` obligatoire. Au démarrage, le modèle est chargé (`/api/generate`
  sans question), puis son contexte est lu dans `/api/ps`. Il ne se règle que dans
  Ollama (`num_ctx` d'un `Modelfile`), souvent 4 096 par défaut.
- Réflexion avec Ollama : `reasoning_effort` avec le nom du niveau, sans limite en
  tokens ; texte reçu dans `reasoning`. Les niveaux dépendent du modèle : ils sont
  lus dans `/api/show` (`thinking.values`) et `/thinking` dit ce que le modèle en
  fait. Certains modèles n'annoncent rien et suivent pourtant les niveaux (qwen3.5) :
  le niveau est envoyé dans tous les cas, sauf si le modèle dit ne pas réfléchir.
  Pas encore essayé : modèle qui annonce des niveaux, modèle qui ne réfléchit pas.
- gemma4 e4b (8B, Q4_K_M, contexte 32k, MacBook Air M2, 100 % GPU), 26/12/2026 : sans
  réflexion 9 cas sur 27, il écrit les commandes en texte au lieu d'appeler l'outil ;
  avec réflexion 19 sur 20, 2 à 9 s par cas (`c_window` non terminé en 60 s, 6 cas
  non passés). Réflexion indispensable pour ce modèle.
- qwen3.5 (variante `doeringlouis09/qwen3.5-improved`, 7,6 Go, contexte 32k, même
  MacBook), 26/12/2026 : 24 cas sur 27 sans réflexion, environ 2 s par cas. Échecs :
  `here_c` (fichier mis dans `T:`), `c_build` (outil `vc` inventé), `c_window` (fiche
  non lue). Avec réflexion : 20 sur 26, 3 à 10 s par cas en général ; `here_c` non
  compté (balises d'appel mal formées, Ollama répond par une erreur 500). Le
  laisser sans réflexion.
- gemma 4 12B (`gemma4:12b-it-qat`, Q4_0, contexte 32k, même MacBook), 26/12/2026 :
  26 cas sur 27 sans réflexion, 129 s en tout. Seul échec, constant : `memory`, outil
  `avail` inventé ; llama.cpp avec le même modèle appelle bien `run`.
- MiMo (`mimo-v2.6:9b`, Qwen 3.5 9B distillé par Xiaomi, contexte 32k, même MacBook),
  26/12/2026 : 16 cas sur 28 sans réflexion, 18 sur 28 avec. Habitudes d'Unix (`&&`,
  `ls`, `<<EOF`, `/tmp`) et plusieurs appels à la fois. Moins bon que gemma 4 12B et
  que qwen3.5 : ne pas adapter les consignes pour lui.
- Défaut commun à plusieurs modèles : le nom d'une commande pris pour un outil (`vc`,
  `micropython`, `avail`). GuruCode répond que l'outil n'existe pas et
  rappelle les outils, dont `run` pour les commandes (cas `bad_tool`).
- `tests/model_tools.py` tourne à température 0 : refaire un cas redonne en principe
  le même résultat.
- Essais : `tests/model_tools.py --url http://ADRESSE:11434 --ollama MODELE`. Seul le
  premier appel du modèle est jugé. Un seul essai à la fois par serveur.
- Sur l'Amiga : `GuruCode CONFIG ollama.conf` (gemma 4 12B du MacBook, sans réflexion ;
  adresse du MacBook dans `ENDPOINT`, à corriger si elle change).
- « The server does not answer » alors que `curl` y arrive depuis le Mac : macOS peut
  bloquer l'accès de WinUAE au réseau local, à autoriser par l'utilisateur
  (26/12/2026).
- `PROVIDER = OPENAI` (27/12/2026, essayé sous WinUAE avec `gpt-6-luna`) : HTTPS
  obligatoire, `MODEL` obligatoire, réglages dans `openai.conf`. Deux questions avec
  `run` réussies ; les consignes sont reprises du cache d'OpenAI (32 à 112 tokens
  nouveaux par étape sur 1 300 à 1 400). Première étape 8,7 s, ouverture HTTPS
  comprise, puis 1,3 s environ : la connexion est gardée (`network_keep`).
- `OPENAI` parle le protocole `/v1/responses` (`put_responses_body`, `receive_event`) :
  dans `/v1/chat/completions`, `gpt-6-luna` et `gpt-6.2-sol` refusent la réflexion avec
  des outils (erreur 400), et `gpt-6.2-sol` refuse aussi `THINKING = OFF`. Les autres
  services au protocole d'OpenAI n'ont donc pas encore de `PROVIDER`.
- La réflexion revient chiffrée et doit être renvoyée avec les résultats d'outils :
  messages `THOUGHT`, retirés à la fin de chaque demande. Son résumé n'est demandé que
  si `SHOWTHINKING` est à `ON` ; le modèle peut ne rien résumer.
- `gpt-6.2-sol`, réflexion `low`, 27/12/2026 : horloge à aiguilles en C écrite et
  compilée du premier coup après lecture de `window.c`, 24 s en 4 étapes sans compter les
  outils ; lancée, elle marche. Le cache d'OpenAI ne sert pas à chaque étape. Mémoire :
  37 Ko au plus. `gpt-6-luna` en `medium` : calcul par MicroPython juste.
- `/model list [texte]` (27/12/2026) : liste demandée au service (`/v1/models`), filtrée
  sans tenir compte des majuscules, affichée au fil de l'eau sans être gardée.
- Contexte de `gpt-6-luna` : 1,05 million de tokens d'après la documentation, que le
  service n'annonce pas ; 65 536 par défaut dans GuruCode, pour le coût et la durée d'envoi.
- `PROVIDER = CLAUDE` (27/12/2026) : protocole Messages d'Anthropic
  (`put_claude_body`, `receive_claude`), réglages dans `claude.conf`,
  `anthropic-version: 2026-10-21`. Règle du service : chaque
  bloc de réflexion est signé et n'est valable que si rien n'a changé avant lui
  (consignes, outils, messages) ; sinon erreur 400 (Opus 5.6). D'où : les blocs vont dans
  l'historique dans l'ordre reçu, texte et identifiants d'appel compris ; toute la
  réflexion est retirée à la fin de chaque demande et après chaque oubli.
- Cache de Claude : une marque après les consignes, une sur la fin de la conversation.
  Mesuré : 82 à 720 tokens nouveaux par étape sur 2 400 à 3 400 (1 818 sur 5 485 après
  une longue réflexion).
- Opus 5.6, Sonnet 5.6 et Fable 5.2 refusent `THINKING = OFF` d'après la documentation ;
  aucun n'accepte `TEMPERATURE`. Haiku 4.5 et plus anciens : réflexion sous une autre
  forme, non prévue. Un refus de répondre (`refusal`) est signalé ; le passage automatique
  à un autre modèle (`fallbacks`) n'est pas demandé.
- Essais sous WinUAE le 27/12/2026 : `claude-haiku-5-5` (Kickstart et mémoire, 0,9 s puis
  1,7 s) ; `claude-opus-5-6` (somme de nombres premiers en C puis en MicroPython, six
  reines avec réflexion renvoyée) réussis. Ordre des blocs, réflexion masquée, refus,
  réponse coupée et oubli : vérifiés avec un faux service local sur le Mac, qui
  contrôlait les signatures. OpenAI et gemma revérifiés ensuite, Ollama non.
- `PROVIDER = OPENROUTER` (29/12/2026, demandé par un utilisateur de GuruCode) : protocole
  `/v1/responses`, comme `OPENAI`, réglages dans `openrouter.conf`. Avec `PROVIDER = OPENAI` et
  l'adresse d'OpenRouter, cela marchait déjà, mais sans cache pour Claude et en perdant la
  réflexion hors OpenAI. Différences : chaque élément de réflexion est gardé tel quel, dans l'ordre
  reçu (`THOUGHT`), car sa forme dépend du modèle (`reasoning_text`, signature, texte chiffré) ;
  `cache_control` est toujours envoyé, seul Claude en a besoin ; `/v1/model/<nom>` donne au
  démarrage le contexte du modèle et signale un nom faux ; la connexion est gardée ensuite.
- Essais sous WinUAE le 29/12/2026, deux commandes puis une question : `openai/gpt-6-luna`,
  `anthropic/claude-haiku-5.5`, `meta/muse-glimmer-1.5` et `z-ai/glm-5.3` réussis, réflexion `low` ;
  environ 1 à 3 s par étape ; Haiku : 71 à 168 tokens nouveaux par étape au lieu de 2 600 à 2 900.
  OpenAI et Claude en direct revérifiés ensuite. Pas essayés : `THINKING = OFF`, modèles gratuits,
  long travail avec oubli ou résumé.
- `/model list` ne demande à OpenRouter que les modèles avec outils : 368 avec la clef de
  l'utilisateur, 402 sans clef. Solde : `/api/v1/key` (plafond de la clef) et `/api/v1/credits`.
- Clef (`src/key.c`) : chemin donné par `KEYFILE`, sans nom imposé ni valeur par
  défaut (décision de l'utilisateur, 27/12/2026). Ce fichier et tout fichier en `.key` sont
  refusés par les outils sur fichiers ; la clef chargée et tout mot de 20
  caractères ou plus en `sk-` sont masqués dans les résultats d'outils. Essayer cette protection
  avec une fausse clef et le modèle local, jamais avec la vraie. L'utilisateur la tape
  lui-même dans son fichier : ne jamais l'afficher ni l'enregistrer dans git. Modèle de code : `modssl.c` du portage MicroPython ; il
  ne semble pas vérifier les certificats, à ne pas reproduire.

## Organisation du code

- `src/gurucode.c` : options, requête, lecture de la réponse, boucle d'agent.
- `src/config.c` : réglages ; fichier, options et commandes passent tous par
  `config_set`.
- `src/history.c` : la conversation et l'oubli. Une demande d'outil (`CALL`)
  et son résultat (`RESULT`) partent toujours ensemble.
- `src/tools.c` : description et exécution des outils.
- `src/typed.c` : lecture de ce que tape l'utilisateur, touche Échap.
- `src/guides.c` : liste des fiches et emplacement des Autodocs.
- `src/key.c` : clef du service distant.
- `src/tls.c`, `src/url.c`, `src/html.c` : HTTPS, adresses et pages pour `fetch`.
- `src/network.c`, `src/json.c`, `src/text.c`, `src/common.c` : le reste.
- `config.c`, `history.c`, `json.c`, `text.c`, `url.c` et `html.c` ne dépendent pas de l'Amiga et
  sont vérifiés sur le Mac par `make test`.
- L'oubli se déclenche quand il ne reste plus la place de la réflexion et de la
  réponse (au plus tard aux trois quarts du contexte) et descend à la moitié de
  ce seuil, car le serveur relit tout ce qui suit la partie retirée. La
  densité (tokens par octet) est mesurée à chaque réponse.
- Un résultat d'outil est limité à un quart du contexte environ ; au-delà, le
  modèle est invité à relire avec `line=N`.
- `/compact [consigne]` (27/12/2026) : le modèle résume, puis il reste la première demande
  et le résumé (`history_compact`). Échec, appel d'outil, Ctrl-C ou résumé plus long :
  l'historique reste tel quel.
  Le résumé est précédé d'une phrase fixe (`summary_note`) : sans elle, `gpt-6-luna` l'ignorait.
  Sous WinUAE : gemma 5 622 octets réduits à 466 en 23 s, Haiku 6 008 à 1 220 en 4 s,
  `gpt-6-luna` 5 684 à 550 en 2 s ; nom de projet et fichiers retrouvés ensuite par les trois.
- `AUTOCOMPACT` (demandé par l'utilisateur, 28/12/2026) : `OFF` par défaut, ou un pourcentage
  du contexte, de 30 à 95. Le seuil réel est abaissé s'il ne reste plus la place de la
  réflexion et de la réponse. Vérifié avant chaque étape (`make_room`), donc aussi en plein
  travail : la demande en cours est alors redonnée après le résumé (`auto_compact`).
  L'oubli ne sert plus que de secours : résumé impossible ou raté.
- Sans limite, un résultat qui remplit à lui seul le contexte bouclait sans fin (lire,
  résumer, relire : 32 fois avec un contexte de 5 000). D'où `TURNS_APART` : pendant un travail,
  quatre étapes au moins entre deux résumés ; l'oubli, lui, garde toujours le dernier résultat.
- Essayé sous WinUAE avec gemma, Haiku et `gpt-6-luna`, seuil de 30 ou 40 % et contexte de
  5 000 à 12 000 : travail repris après le résumé. Pas essayé : 85 % d'un vrai grand contexte.
- La réflexion du modèle n'est jamais gardée, sauf chez OpenAI et Claude le temps d'une
  demande.
- Langue (décision de l'utilisateur, 24/12/2026) : commandes (`/new`, `/quit` ou `/exit`,
  `/help`), options et textes à l'écran en anglais, comme Pi, OpenCode ou
  Claude Code ; textes destinés au modèle en anglais aussi, avec la consigne de
  répondre dans la langue de l'utilisateur. Code entièrement en anglais (noms et
  commentaires) ; `CLAUDE.md` et messages git en français.
- Envoi coupé (29/12/2026) : « The server broke off while sending », vu une fois au lancement d'un
  programme qui ouvre un écran et calcule. Pas reproduit ensuite (quatre lancements, 100 Ko
  envoyés) : cause inconnue. Le délai de lecture de llama.cpp (une heure) n'est pas en cause ; un
  calcul en cours fait passer cet envoi de 0,3 à 6 s, voire 11 s avec trois. GuruCode réessaie une
  fois (`request`), puis affiche le code d'erreur du système. Vérifié avec des coupures provoquées.
- Pour essayer sans clavier : `GuruCode <questions.txt`, et `CONTEXT n` pour
  provoquer l'oubli avec un petit contexte.

## Accueil et répertoire courant

- Décision de l'utilisateur (26/12/2026) : ce qu'il demande de créer va dans le
  répertoire courant, sauf avis contraire ; seuls les scripts que le modèle écrit
  pour ses propres calculs vont dans `T:`. Le chemin courant est donné au modèle
  (`drawer_prompt`). Le nom fixe `T:temp.py` compte : avec `T:name.py` en
  exemple, gemma y mettait aussi les scripts demandés.
- Accueil : logo, version, date de compilation et processeur, puis
  `bsdsocket.library`, MicroPython et vbcc (true / false), puis modèle, réflexion,
  contexte et répertoire. Affiché en conversation seulement, pas avec une
  question en argument. Sans `bsdsocket.library` : message, code 20, mémoire
  rendue (essayé avec une version cherchant une bibliothèque inexistante).
- Numéro de version : `VERSION` dans `gurucode.c` ; la date vient du `Makefile`.
- Le nom du modèle vient de `model_path` dans `/props`.
- ScreenSharing prend environ 6,3 Mo dès qu'un client VNC se connecte : en tenir
  compte dans les mesures de mémoire, et faire `Avail FLUSH` avant et après.

## Écriture des fichiers

- Le nouveau contenu passe par `GuruCode.tmp`, dans le même tiroir, puis
  remplace l'ancien ; protections et commentaire sont conservés, un fichier
  protégé en écriture est refusé. Le cas du disque plein est prévu dans le code
  mais n'a pas été essayé.
- `edit` cherche les octets exacts et recopie le reste tel quel (vérifié avec
  des codes de commande, des fins de ligne Windows et des octets 0x80 à 0xFF).
- `edit` refusé (29/12/2026) : l'écran dit « not changed, the model misquoted the file » et montre la
  ligne du fichier et celle du modèle au premier endroit où elles diffèrent (`misquoted`,
  `closest_match`) ; le modèle reçoit la même précision. Muse échouait deux fois de suite sans que
  l'on puisse savoir pourquoi. Essayé avec un faux service local ; pas encore vu avec un vrai modèle.
- Un refus arrête le travail et rend la main : sinon gemma essaie aussitôt un
  autre moyen. « Always » vaut pour la session (`/confirm on` pour revenir).
- Ce qui a été tapé avant une demande de confirmation est ignoré, sans message
  (`drop_typed_ahead`, demandé par l'utilisateur le 26/12/2026) : un `y` tapé
  pendant une longue attente validait une commande jamais lue. KingCON suspend
  l'affichage tant qu'une ligne est commencée : vider la sortie avant d'écarter
  les touches. Sans effet si l'entrée vient d'un fichier.
- `pr_WindowPtr` vaut -1 pendant un outil : pas de fenêtre « Please insert
  volume » pour un volume inventé par le modèle.
- Description de `edit` : avec `old` / `new`, gemma recopiait les lignes
  voisines (3 réussites sur 6) ; avec `old_text` / `new_text` et la précision
  « Never repeat here the lines before or after », 6 sur 6 (24/12/2026).
- Risque connu : le modèle peut employer `write` sur un fichier existant et en
  perdre une partie. Avant la question, `write` montre donc les lignes qui
  disparaissent et celles qui arrivent, sans celles qui restent au début et à la
  fin. Avec « Always », cet aperçu reste affiché mais n'arrête rien.

## Commandes AmigaDOS (`run`)

- « Always » distinct de celui des fichiers (`CONFIRMRUN`) ; `/confirm on|off`
  règle les deux.
- La commande part dans un Shell à part (`SystemTagList`, `SYS_Asynch`), entrée
  sur `NIL:`, sortie dans `T:GuruCode.out<n>`. Fin détectée quand ce fichier
  peut être ouvert. Un premier Ctrl-C est transmis à la commande, un second
  cesse de l'attendre (vérifié par `Break` le 29/12/2026 : `RX` ignore le premier, le script
  continue ; la commande `HI` arrête tous les scripts ARexx).
- Le code de retour vient d'une ligne `Echo` ajoutée après la commande ;
  `FailAt` est nécessaire avant, sinon le Shell s'arrête dès le code 10.
- Un programme qui reste ouvert doit être lancé par `Run >NIL: <NIL:`, sinon
  GuruCode l'attend (indiqué au modèle ; vérifié sur THEA1200 le 28/12/2026).
- `;` commence un commentaire en AmigaDOS : Muse joignait ses commandes ainsi, et seule la
  première s'exécutait, sans erreur. Un avertissement est ajouté au résultat (`has_comment`), et
  les consignes demandent une commande par ligne (29/12/2026).
- `Search` qui ne trouve rien ne rend que le code 5, que Muse prenait pour une panne : une
  phrase l'explique (`search_hint`). Vérifié : il raccourcit alors le texte cherché.
- `Cd` ne vaut que pour la commande en cours : chaque commande a son Shell.
- Aide-mémoire du modèle dans `system_prompt` : pas de « : » après une commande,
  gemma le recopiait (`Dir GuruCode ALL:`).
- Fichier introuvable : l'indication « List and the drawer » est dans le résultat
  de `read`. Placée dans les consignes, elle ne suffisait pas sans réflexion.
- `tests/model_tools.py` lit consignes et outils dans le code C. Le 24/12/2026,
  gemma 4 12B sans réflexion : 11 sur 11 en 20 s. Ne pas envoyer
  `reasoning_budget_message` quand la réflexion est coupée : `edit` échouait à
  chaque fois.

## MicroPython

- Au démarrage, `Which >NIL: micropython` (même chemin que `run`) ; s'il est
  trouvé, `python_prompt` s'ajoute aux consignes. `/settings` l'indique.
- Sinon, `PROGDIR:micropython` est accepté (demandé par l'utilisateur, 28/12/2026) :
  `find_beside` fait ajouter le tiroir de GuruCode au chemin de chaque commande lancée par
  `run` (`Path ... ADD`), sans changer celui de l'utilisateur ni les consignes. Vérifié sous
  WinUAE avec une espace dans le chemin ; un tiroir nommé `micropython` est ignoré. La version
  n'est pas contrôlée : le premier trouvé dans le chemin est utilisé, même ancien.
- Essais sous WinUAE : un fichier remplacé par un tiroir du même nom depuis le Mac reste un
  fichier pour l'Amiga. Faire ce genre de changement depuis l'Amiga.
- Le modèle écrit un script dans `T:` avec `write`, puis le lance avec `run` :
  deux confirmations. `-c` est évité, à cause des guillemets d'AmigaDOS.
- Constaté le 25/12/2026 sur la version compilée ce jour-là : `x**0.5` est
  inexact (`961**0.5` = 30.999998), `math.sqrt` est juste. Un calcul de nombres
  premiers était faux sans aucune erreur (78 147 au lieu de 76 127) ; corrigé
  depuis dans le portage (voir plus bas).
- Cause trouvée le 25/12/2026 : ouvrir `mathieeesingbas` ou `mathieeesingtrans`
  (fait par libnix) met le registre FPCR du processeur flottant à 0x40, simple
  précision, pour tout le programme ; même `pow()` en double est alors calculé en
  simple. Les bibliothèques `mathieeedoub*` le mettent à 0x10 (arrondi vers
  zéro). Avec FPCR = 0 : 0 racine fausse sur 4 095, contre 3 397. Corrigé
  dans le portage par l'utilisateur le même jour (`reset_fpcr()` dans `main.c`),
  vérifié sous WinUAE : `test_pow.py` répond `ALL OK`. Vaut aussi pour GuruCode s'il utilise un
  jour des nombres à virgule.
- Second défaut, corrigé par l'utilisateur le 25/12/2026 (version 244) : le
  ramasse-miettes libérait de la mémoire encore utilisée. GCC pour 68000 n'aligne
  les pointeurs que sur 2 octets, dans la pile et dans les structures ; la
  mémoire est maintenant examinée de 2 en 2. `alloca` décalait aussi la pile.
  Vérifié sous WinUAE avec le tas de 128 Ko, sans perte de vitesse mesurable.
  Avant la version 244, ne pas se fier aux résultats de MicroPython.
- Décision de l'utilisateur (26/12/2026) : GuruCode ne compense pas les limites
  de MicroPython ; tout souci lui est remonté et c'est lui qui le corrige et
  recompile. Les mises en garde sur les nombres à virgule ont donc été retirées
  des consignes.
- Version 245 (26/12/2026) : double précision, `math.pi` juste à 10 décimales,
  même vitesse que la 244. Essai sous WinUAE : `test_gc.py` passe, `test_pow.py`
  échoue (il passe sous vamos) : `x**0.5` n'est exact que pour 634 carrés sur
  4 095, somme des nombres premiers sous 1 000 fausse (77 390). Cause : le `pow()` de
  libnix se trompe du dernier chiffre, même avec FPCR = 0. `sqrt()` et le
  `lib/libm_dbl/pow.c` de MicroPython donnent 4 095 sur 4 095. Corrigé
  par l'utilisateur dans la version 246 (`lib/libm_dbl/pow.c`) : `test_pow.py` et
  `test_gc.py` répondent `ALL OK` sous WinUAE. vamos ne suffit pas pour juger
  les calculs à virgule.
- Version 247 (26/12/2026) : `ticks_ms()` et `ticks_us()` fonctionnent
  (`ReadEClock()`), essayés sous WinUAE : 5 000 ms pour 5 s, `timer.device` bien
  refermé après une erreur ou un Ctrl-C, mémoire rendue sur 20 lancements.
  Avant cette version, ils renvoyaient toujours 0.

- Version 248 (27/12/2026) : AmiSSL 6 et certificats vérifiés. Sous WinUAE,
  `test_ssl.py`, `test_pow.py`, `test_gc.py` et `test_ticks.py` répondent `ALL OK` ;
  AmiSSL ne dérègle pas le processeur flottant (1 000 racines justes avant, pendant
  et après des connexions).

## Compilateur C sur l'Amiga (vbcc)

- Installé par l'utilisateur sous WinUAE le 26/12/2026 : vbcc 0.9h (mars 2022)
  dans `System:Utils/vbcc`, NDK 3.2 R4 dans `System:Utils/NDK32` (archive sans
  tiroir principal ni installateur). Assignations dans `S:User-Startup`.
- La commande est `vc`, pas `vbcc` : `vc hello.c -o hello`. Vérifié avec la pile
  de 4 096 octets : C99 (`for (int i...`), et en-têtes du NDK avec `-lamiga`.
- `Which >NIL: vc` au démarrage ; si `vc` est trouvé, `c_prompt` s'ajoute aux
  consignes. Sans elles, gemma oubliait `-o`, lançait un programme inexistant par
  `Run >NIL:` et annonçait un succès.
- Une seule commande est donnée au modèle : `vc x.c -o x -lmieee -lauto -lamiga`.
  Sans `-lmieee`, `sqrt` manque ; sans `-lauto`, `IntuitionBase` manque. Coût des
  trois : 3,4 Ko par programme. Compter une dizaine de secondes sous WinUAE avec
  les en-têtes d'Intuition, 3 s environ sans eux.
- « Prefer stdio.h » est nécessaire : sinon gemma écrit un simple « hello » avec
  les fonctions d'AmigaOS.
- gemma employait `.` pour le répertoire courant (`List .`), qui n'existe pas en
  AmigaDOS : précisé dans `system_prompt`.
- `vc` est réglé par défaut sur les calculs par logiciel (`-amiga-softfloat`). Avec
  `-cpu=68020 -fpu=68881` et `-lm881` à la place de `-lmieee`, un calcul de Mandelbrot va 4,3 fois
  plus vite (1 280 ms contre 5 600, WinUAE, 29/12/2026) et donne exactement le résultat du Mac ;
  avec `-lmieee`, écart dès la 8e décimale. Le programme exige alors un coprocesseur.
  Décision de l'utilisateur (29/12/2026) : ne jamais compiler ainsi de soi-même, même si la
  machine a un coprocesseur, car l'exécutable peut être distribué ; seulement s'il le demande.
  La fiche `fpu.c` donne alors la commande. `clock()` ne mesure rien, `DateStamp` si.
- Vérifié sous WinUAE le 26/12/2026 (gemma, réflexion « medium ») : programme
  écrit, compilé et lancé ; programme fautif corrigé, recompilé et vérifié.
  `tests/model_tools.py` comptait alors 24 cas (28 le soir même) ; les 23 premiers réussis sans réflexion
  avant l'ajout de `window.c`, puis les 9 cas liés au C et au nouveau texte.
- Fenêtres : gemma ne connaît pas l'API d'Intuition et invente des fonctions
  (`GraphicsOpen`...) ; les erreurs de `vc` ne suffisent pas à le remettre sur la
  voie. La fiche `window.c` (voir « Guides ») est un exemple juste, à
  lire avant d'écrire un programme avec fenêtre. Même demande ensuite (ensemble de Mandelbrot, 26/12/2026) :
  compilé et dessiné du premier coup, puis couleurs corrigées à la demande. Les
  proportions, signalées dans la même phrase, n'ont pas été corrigées.
- Pour un long calcul lancé par GuruCode : `ChangeTaskPri -1` dans le Shell avant,
  la commande en hérite et l'écran reste visible par VNC.

- Relecture avant compilation (demandée par l'utilisateur, 01/01/2027, après deux programmes de Muse qui
  auraient planté l'Amiga). Règle à la fin de `c_prompt` (erreurs à chercher, `XBase = OpenLibrary(...)`) ;
  `write` et `edit` d'un `.c` la rappellent en une phrase (`source_hint`). Mesuré avec Muse `xhigh`, sur
  des programmes fautifs qui viennent d'être écrits (bibliothèque non rangée, table trop petite, fenêtre
  utilisée après sa fermeture) : 9 corrigés sur 9 ; sans rien, 1 sur 11 ; programme correct laissé
  intact 3 fois sur 3. Coût : 50 s à 3 min par programme.
- Limite : petite modification d'un programme ancien qui contient déjà l'erreur, 2 corrigés sur 4 seulement.
  Toujours relire avant de lancer, et essayer sous WinUAE d'abord.
- La règle doit rester dans les consignes : mise entière dans le résultat de l'outil, Muse l'a prise pour une
  instruction pirate (il l'écrit dans sa réflexion) et ne l'a pas suivie sur ce cas (0 sur 6). Une liste
  plus détaillée n'a pas fait mieux (2 sur 5) et le faisait fouiller les en-têtes.
- Série `model_tools.py` avec ces consignes, Muse, 512 tokens de réflexion : 51 cas sur 58 en 995 s.
  Nouveaux écarts : `c_amiga` (compile et lance d'un coup) et `c_header` (liste d'abord le tiroir).
  Version de 97 000 octets, essayée sous WinUAE (mémoire rendue) et installée sur THEA1200.

- vbcc avec AmiSSL 6.2 (essayé sous WinUAE le 27/12/2026, `src/tls.c` compris) : le
  `inline/amissl_protos.h` du kit a une ligne mal générée (16002) et demande 7 minutes
  de lecture avant l'erreur. Remplacer `proto/amissl.h` par un petit fichier qui ne
  reprend que les fonctions utiles : 2 min 20 par source, à cause de `ssl.h`.
  Inclure `utility/tagitem.h` avant. Exemple : `HDWine/GuruCode/AmiSSL-vbcc`. GuruCode
  reste compilé par GCC sur le Mac.

## Guides (décidé avec l'utilisateur le 26/12/2026)

- Répertoire `Guides`, à côté du programme (`PROGDIR:Guides`), à copier avec lui :
  exemples et fiches que le modèle lit au besoin. Seule la première ligne de
  chaque fiche (son sujet) est envoyée au modèle : une vingtaine de tokens. Ajouter
  une fiche ne demande pas de recompiler. Extensions reconnues : `.txt`, `.rexx`,
  `.c` (si vbcc est là), `.py` (si MicroPython est là).
- Une fiche par sujet, en anglais, et seulement quand un essai échoue. Pour du
  code, préférer un exemple commenté qui se compile à une explication.
- Autodocs du NDK : trouvées par `vincludeos3:/Autodocs` (assignation faite par
  vbcc, `/` = tiroir parent de `Include_H`), sinon réglage `AUTODOCS`. La fiche
  `autodocs.txt` dit comment y chercher ; elle n'est proposée que si elles existent.
- `vincludeos3:` désigne deux tiroirs (vbcc et NDK) : ouvrir un fichier marche, mais `List` et
  `Search ... ALL` ne regardent que le premier. `find_autodocs` donne donc au modèle le vrai
  chemin (`System:Utils/NDK32/Autodocs`), à côté du sujet de la fiche (28/12/2026).
- Fouiller toutes les Autodocs prend plus d'une minute et bloque l'écran par VNC. La fiche fait
  chercher dans `AG/INDEX` (130 Ko, quelques secondes) : `"/Draw"` donne les fonctions dont le
  nom commence ainsi, et l'absence de réponse prouve que la fonction n'existe pas.
- Dans cette fiche, un mot comme `DRAWER` à la place du chemin trompait gemma : garder des
  chemins concrets. Consignes courtes aussi : deux phrases de trop faisaient échouer `doc_search`.
- Question « DrawLine existe-t-elle, sinon quoi ? » sous WinUAE : Muse répond juste (`Move`,
  `Draw`, arguments lus) ; gemma trouve qu'elle n'existe pas, puis invente `DrawLine8`.
- `read` s'arrête au saut de page (code 12) : lu à partir de sa ligne, le texte
  d'une fonction arrive seul (957 octets pour `DrawEllipse`, au lieu de 32 000).
  Un paramètre facultatif « nombre de lignes » était ignoré par gemma.
- Le mode d'emploi des Autodocs mis dans les consignes faussait des demandes sans
  rapport (`List` au lieu de `read`) : garder les consignes courtes et finir par
  la règle « lire d'abord la fiche » (`guides_rule`). Repasser tous les cas de
  `tests/model_tools.py` à chaque changement.
- `Search vincludeos3:clib` échoue (« object not found »).
- `Commande ?` avec l'entrée sur `NIL:` affiche les options puis exécute la
  commande : ne pas le conseiller au modèle.
- Vérifié sous WinUAE : recherche de `DrawEllipse` dans les Autodocs, arguments
  justes. 27 cas sur 27 sans réflexion.

- En-têtes du NDK (29/12/2026) : leur vrai chemin est donné au modèle (`add_headers`), avec un
  exemple de recherche. Sans lui, Muse les cherchait à tâtons, pour près de 20 000 tokens. Les
  prototypes des fonctions sont dans `clib/*_protos.h`, ce qui est précisé aussi.
- Fiches `screen.c` (écran 256 couleurs, palette, menus GadTools) et `mouse.c` (boutons,
  mouvements, cadre), 29/12/2026, essayées sous WinUAE, mémoire rendue. Pièges
  vus chez Muse, d'où leur contenu : `NM_END` au milieu des menus, table de `LoadRGB32` trop
  petite, couleur 0 changée (menus noirs sur noir), `WA_ReportMouse` oublié (aucun
  `IDCMP_MOUSEMOVE`).
- Essai poussé avec Muse-Glimmer Q3_K_S (réflexion `medium`, contexte 64k), 29/12/2026 : programme
  Mandelbrot sur écran 256 couleurs, avec palettes, zoom à la souris, `Reset` et `Quit`, réussi
  sous WinUAE, mémoire rendue. Claude relisait chaque étape et décrivait les défauts. Sans les
  fiches, le premier essai écrasait la mémoire ; avec `screen.c`, compilé du premier coup. Cadre
  invisible : cherché à tâtons sans `mouse.c`, trouvé en 6 min avec elle. Erreurs restantes de
  Muse : couleur 1 crue blanche (elle est noire, 2 est blanche ; ajouté aux fiches), valeurs de
  `LoadRGB32` sur 8 bits au lieu de 32. Série `model_tools.py` ce jour-là : 41 cas sur 45 avec
  512 tokens de réflexion, en 629 s.
- La barre de titre d'un écran doit rester visible : son icône de profondeur sert à passer aux
  autres écrans (demande de l'utilisateur, 29/12/2026). `screen.c` la cachait par
  `SA_ShowTitle, FALSE`, et Muse avait recopié ce défaut. Corrigé, essayé sous WinUAE.
- Fiche `fpu.c` (29/12/2026) : en `.c` pour n'être proposée qu'avec vbcc. Compilée et lancée sous
  WinUAE, résultat identique à celui du Mac. Muse l'ouvre aussi quand on demande seulement un
  calcul rapide, mais compile alors normalement (`c_no_fpu_read`).
- Fiche `rtg.c` (01/01/2027) : vraies couleurs RGB dans une fenêtre, par `WritePixelArray` de
  `cybergraphics.library`. Sans elle, sur THEA1200, Muse (`xhigh`) passait des couleurs 32 bits à
  `SetAPen` (rayures), puis voulait écrire dans `Planes[0]` et se trompait d'arguments : près d'une
  heure, avec l'aide de Claude. Avec elle, même demande de zéro sous WinUAE : juste et compilée du
  premier coup en 8 min environ, sans aide (un seul essai, `HDWine/GuruCode/essai-rtg/zero`).
  `proto/cybergraphics.h` de vbcc ne se compile pas (`clib/cybergraphics_protos.h` absent) : inclure
  `inline/cybergraphics_protos.h`. Cas `c_rtg`, `c_window` et `c_screen` réussis, série non repassée.
- Coût des fiches, mesuré avec Muse le 29/12/2026 : environ 30 tokens par fiche dans les
  consignes (chemin et première ligne), 45 pour `autodocs.txt` ; contenu lu au besoin, 230 à
  1 320 tokens. Consignes entières : environ 1 020 tokens, outils 570.
- Fiche `lha.txt` (27/12/2026, LhA 2.15 dans `C:`). Sans elle, gemma 12B : 1 demande
  sur 5 avec réflexion ; sans réflexion, une mauvaise archive annoncée comme un succès
  (action oubliée, LhA semble alors prendre la première lettre du mot suivant). Une
  ligne dans les consignes : 2 sur 5 pour 70 tokens. Avec la fiche : cas `lha_*`
  tous réussis, avec et sans réflexion, et vérifié sous WinUAE.
- Pièges de LhA : l'action juste après `lha` (`lha a -r -N`) ; `l` n'affiche pas les
  tiroirs, `v` si ; un seul fichier s'extrait par `#?Nom`, le nom seul n'extrait rien
  et LhA dit pourtant « Operation successful ».
- Fiche `arexx.rexx` (29/12/2026, demandée par un utilisateur de GuruCode). Décision de
  l'utilisateur : aucune liste de commandes d'applications, GuruCode trouve lui-même le guide de
  chacune. La fiche donne donc une méthode (tiroir, guide, chapitre ARexx, sinon scripts fournis,
  sinon Internet), et un exemple vérifié avec TextEdit, livré avec AmigaOS 3.2.
- Essais avec Muse (Q3_K_S, réflexion `medium`) : TextEdit, échec sans la fiche (port et commandes
  inventés, boucle sans fin), réussi en 3 min avec elle. CygnusEd, absent de la fiche : réussi en
  22 min, puis en 8 min une fois la lecture des guides corrigée, sans lui dire où il est installé.
- Application sans guide, essayée avec ADPro le 30/12/2026 (charger une image, donner ses
  dimensions) : réussi trois fois sur trois essais menés à terme, en 11, 12 puis 8 min, d'après les
  scripts livrés avec lui (`LOADER`, `XSIZE`, `YSIZE`, réponse dans `ADPRO_RESULT` et non `RESULT`).
  Un quatrième essai a été coupé par le relais de contrôle de Claude. La fiche dit maintenant que ces
  scripts portent souvent le nom de l'application comme extension (`.adpro`).
- `Search` sur tout le tiroir d'une application est trop lent (1 min pour ADPro, 11 min pour
  Netsurf, à cause des programmes et du cache) : lister par extension, puis chercher dans le seul
  tiroir des scripts, avec `QUIET` qui ne rend que les noms des fichiers trouvés (2 s).
- Dans la fiche, `TheApplication` était tapé tel quel par Muse : remplacé par un vrai nom,
  `TurboText`. Cas `rexx_*` : 4 sur 5 ; `rexx_examples` liste le tiroir une fois de trop. Pas
  de nouvel essai réel depuis ces dernières reformulations.
- ADPro enregistre ses réglages en se fermant : le lancer avec `NOSAVESETTINGS` pour un essai.
- `read` à partir d'une ligne s'arrête aussi à `@endnode` : une page d'un guide AmigaGuide est lue
  seule. Avant, chaque lecture ramenait tout le texte suivant du manuel, jusqu'à provoquer un résumé.
- Pièges d'ARexx : un script sans commentaire en première ligne donne « Program not found », et Muse
  cherchait alors `RX` partout ; `run` l'explique maintenant (`rexx_hint`, reconnu à « 5/1: »).
  `RESULT` garde son ancienne valeur après une erreur. RexxMast n'apparaît pas dans `Status`.
  `QUIT FORCE` de TextEdit rend 0 mais ne ferme pas un texte modifié ; `CLOSE FORCE` ferme le texte.
- Fiche `search.txt` (29/12/2026) : wiki d'AmigaOS, Aminet et Wiby par `fetch`. Moteurs généraux
  essayés avec l'identité de GuruCode, tous inutilisables : DuckDuckGo (bloque après une requête),
  Brave et Mojeek (contrôle anti-robot), Google (JavaScript), Qwant (page sans résultats), Bing
  (résultats sans rapport), Yahoo (pas de réponse). Un service de recherche avec clef a été proposé ;
  l'utilisateur y réfléchit (29/12/2026).
- Série `model_tools.py` avec Muse, 512 tokens de réflexion, 29/12/2026 : 48 cas sur 54 en 856 s ;
  `rexx_page` et `c_header` repassés avec succès après une précision dans la fiche. Restent `copy`,
  `lha_make`, `lha_one` et `c_no_fpu`, déjà manqués avant.
- Décision de l'utilisateur (27/12/2026) : GuruCode doit offrir ses outils même sans
  MicroPython. Proposé : outil en C si AmigaOS n'a rien d'équivalent, sinon une fiche.
  `fetch` est fait (voir « Internet »).
- Codes de la console dans la sortie des commandes : séquence entière retirée
  (`strip_sequences`, 27/12/2026, vérifié avec LhA sous WinUAE).

## Internet (`fetch`, 27/12/2026)

- `url`, `save_as` (téléchargement au lieu de lecture) et `line` (suite d'une page).
  Avec le nom `path`, gemma le remplissait à chaque fois et téléchargeait tout.
- Confirmation à part, `CONFIRMFETCH`, réglée aussi par `/confirm`. Un fichier déjà
  présent demande en plus l'accord sur les fichiers.
- Page réduite en texte au fil de l'eau (`src/html.c`) ; les liens sont donnés en
  entier, car gemma complétait mal un lien court. Une adresse coûte cher en tokens :
  une page est donc limitée à la moitié des autres résultats, et la suite se demande.
- Jusqu'à 5 redirections, affichées. Un fichier binaire n'est pas lu. Un
  téléchargement interrompu ne laisse pas de fichier.
- HTTPS (`src/tls.c`) : AmiSSL 6.1 ou plus, ouverte à la première adresse `https` et
  gardée jusqu'à la sortie. AmiSSL 5 seule donne `false`. Certificats vérifiés : périmé, autre nom et auto-signé
  sont refusés (essayé avec badssl.com). `AmiSSL (HTTPS) true / false` à l'accueil ;
  si `false`, une adresse `https` donne un avertissement, à l'écran et au modèle.
- `long __stack` était sans effet jusqu'au 27/12/2026 : il faut relier
  `___stkinit` (`-Wl,-u,___stkinit` dans le `Makefile`). Avec les 4 Ko du Shell,
  AmiSSL faisait tomber toute la machine (8000 0004). Besoin mesuré : 5,4 Ko de pile
  avec AmiSSL ; 64 Ko sont donnés, et `tls_open` refuse une pile trop petite.
- Mesuré le 27/12/2026 : programme 65 Ko, mémoire rendue après HTTPS, 39 cas sur 39
  de `model_tools.py` avec gemma 4 12B sans réflexion.
- Kit AmiSSL du compilateur croisé : 5.26 remplacé par 6.2 (OpenSSL 4.1.1) le
  27/12/2026, à la demande de l'utilisateur, MicroPython compris. Deux endroits
  seulement dans `/opt/amiga/m68k-amigaos` : `ndk-include` (sous-dossiers `amissl`,
  `openssl`, `clib`, `defines`, `inline`, `libraries`, `proto`) et `lib`
  (`libamisslauto.a`, `libamisslstubs.a`, version AmigaOS3). Un programme ouvre la
  bibliothèque de la génération de son kit : les deux ne se remplacent pas.
- OpenSSL 4 : `SSL_set1_host` n'existe plus, remplacé par `SSL_set1_dnsname` et
  `SSL_set1_ipaddr`.
- Durée d'une ouverture HTTPS sous WinUAE (68040), mesurée avec MicroPython : 2,6 s
  pour aminet.net, 5,2 s pour api.anthropic.com, 7,7 s pour example.com. À prévoir
  pour les modèles distants : GuruCode ouvre une connexion à chaque requête, il
  faudra la garder ouverte ou reprendre la session TLS.
- Pendant ce calcul, le processeur est pris et l'écran n'est plus transmis par VNC. Le
  relais peut alors rejouer toute sa commande : écrire les résultats dans un fichier
  et le lire depuis le Mac.
- Fuite de 96 octets par connexion HTTPS, mesurée sous WinUAE le 30/12/2026, identique avec GCC 6.5
  et GCC 16 : rien en HTTP, 192 octets pour deux sites dans le même lancement, rien non plus sans
  `SSL_CTX_set_default_verify_paths` ni contrôle du certificat. Elle vient donc de la recherche des
  certificats par AmiSSL. D'après l'utilisateur, qui a ouvert un ticket chez eux, le verrou (`Lock`)
  pris sur leur répertoire n'est pas rendu. Rien à corriger dans GuruCode.
- `sprintf` ajoute 7 Ko au programme : l'éviter.
- Recherche sur le Web : pas encore d'outil. Aminet se consulte par
  `http://m68k.aminet.net/search?query=mot+mot`, sans chiffrement.

## Réglages

Fichier `GuruCode.conf`, à côté du programme (`PROGDIR:`), une ligne
`NOM = valeur` par réglage, commenté en anglais ; `CONFIG fichier` en désigne un
autre. Priorité : valeurs par défaut, fichier, options, puis commandes `/`
(valables pour la session, jamais réécrites dans le fichier). Une erreur dans le
fichier arrête le programme avec le numéro de ligne.

- Le contexte est demandé au serveur (`CONTEXT = AUTO`).
- Réponse limitée à un quart du contexte (`config_answer_limit`) : avec 8k,
  `ANSWERTOKENS` ne laissait qu'environ 1 200 tokens à la conversation.
- Vérifié le 24/12/2026 : le `reasoning_effort` de la requête n'a aucun effet
  sur gemma 4. Les niveaux (`/thinking`, `/effort`) règlent donc une limite en
  tokens, `reasoning_budget_tokens` : `low` = un quart de `THINKTOKENS`,
  `medium` = `THINKTOKENS`, `high` = quatre fois, au plus un quart du contexte.
- Niveaux nommés avec llama.cpp (31/12/2026, demandé par l'utilisateur) : certains modèles en ont
  (Qwen4, Qwen3.8, Muse), pas gemma 4. Le serveur les annonce dans `/props`
  (`reasoning_effort_levels`) ; le plus proche du réglage est envoyé avec chaque demande
  (`config_effort`, au-dessus d'abord) et remplace celui du lancement du serveur. `none` coupe la
  réflexion, là où `enable_thinking: false` seul donne une erreur 500 si le serveur a un niveau.
  Essayé sous WinUAE avec Qwen4 lancé en `low` : `medium` envoyé en `high`, `off` et `low` justes,
  mémoire rendue. Changer de niveau change les consignes : tout est relu.
- Conséquence pour Muse : son modèle de conversation prend `xhigh` sans niveau demandé
  (valeurs 8, 32, 256, 512), donc ses essais jusqu'au 30/12/2026 étaient sans doute en `xhigh`.
  `THINKING = MEDIUM` lui envoie maintenant `medium`, bien plus faible (non essayé) : préférer `XHIGH`.
- `XHIGH` ajouté le même jour (accord de l'utilisateur), même limite en tokens que `HIGH`, surtout pour
  garder à Muse ses conditions d'avant. D'après la documentation de Claude, accepté à partir de la
  génération 4.7 ; non essayé avec les services distants, qui le reçoivent tel quel.
- `THINKTOKENS = AUTO` par défaut (30/12/2026, l'utilisateur : « une limite basse nous pénalise ») :
  un huitième du contexte, de 2 048 à 8 192. Avec 2 048, Muse était coupé en plein raisonnement ;
  laissé libre sur `mandel.c`, il réfléchit 2 257 à 4 643 tokens.
- Modèle qui annonce une action et s'arrête (30/12/2026) : la phrase ajoutée quand la limite est
  atteinte, « Final answer now », l'y poussait. Rejoué hors de l'Amiga avec Muse et une limite de
  256 : 5 arrêts sur 15, contre 0 sur 15 avec « If work remains, I call the next tool now; otherwise
  I answer ». Relance automatique abandonnée : elle relancerait un modèle qui a vraiment fini.
  Vérifié sous WinUAE avec la limite de 2 048 : même demande que le matin, terminée et compilée en
  16 min 30 sans relance. `model_tools.py` ce jour-là, 512 tokens de réflexion : 50 cas sur 56 en 869 s.
- Constat de l'utilisateur (30/12/2026), après beaucoup d'essais : sous 32k de contexte, un modèle
  n'est pas utilisable pour du code.
- `reasoning_budget_message` est nécessaire : sans lui, gemma, arrêté net avec
  une limite très basse, continuait sa réflexion dans la réponse.
- `SHOWTHINKING` et `/showthinking on|off` : texte de la réflexion affiché en
  italique gris foncé (`3;34m`), coupé par défaut (décision de l'utilisateur,
  25/12/2026) ; sinon « Thinking... » s'affiche puis s'efface. Jamais écrit dans
  un fichier.
- Pendant l'attente, une mention en italique gris dit ce que fait le modèle, puis
  s'efface (`show_note`) : « Prefilling... » (lecture de la demande, 40 s et plus
  avec un gros modèle ; mot choisi avec l'utilisateur), « Thinking... », puis
  « Calling a tool... » pendant qu'il écrit l'appel, long pour un fichier, y compris quand une phrase
  précède l'appel (28/12/2026).
- Appel d'outil en bleu (`CALL_STYLE`), son résultat en gris foncé
  (`RESULT_STYLE`), puis une ligne vide avant la réponse du modèle (demande de
  l'utilisateur, 26/12/2026). Le gras est illisible avec sa police étroite.
- Ce que tape l'utilisateur est en blanc (32), réponses aux confirmations comprises, et une
  ligne vide sépare question et réponse (demande de l'utilisateur, 28/12/2026).
- Échap efface la ligne tapée, comme dans OpenCode (`src/typed.c`, 28/12/2026). C'est la console
  qui édite la ligne et l'efface par Ctrl-X : un filtre d'`input.device` (priorité 51) change donc
  Échap en Ctrl-X, seulement quand la fenêtre de GuruCode est active ; retiré à la sortie.
  Vérifié sous WinUAE avec KingCON et la console standard : ligne sur deux rangées, saisie
  pendant une réponse, confirmation, mémoire rendue.
- Longueur d'une ligne tapée, mesurée sous WinUAE le 29/12/2026 : 511 caractères avec KingCON
  (`KCON:`), 1 022 avec la console standard (`CON:`) ; au-delà, la console ne prend plus rien.
  Un `\` en fin de ligne continue donc la demande sur la ligne suivante, marquée `>>`
  (`read_request`, `goes_on`), avec un saut de ligne entre les deux. Une ligne de fichier peut
  avoir n'importe quelle longueur. Échap n'efface que la ligne en cours, pas les précédentes.
- Aperçu des fichiers : lignes
  retirées en bleu (33), ajoutées en blanc (32), couleurs présentes même sur un
  Workbench à 4 couleurs ; vérifié dans KingCON.
- Console : chaque écriture rogne le bord penché du dernier caractère en
  italique. Le texte est donc envoyé par mots entiers, coupé après une espace.
  Les couleurs 30 à 37 sont celles du Workbench (30 et 35 illisibles sur son fond
  gris) ; 90 à 97 et `38;5;n` ne donnent rien d'utile.
- Pas de copies `.bak` (décision de l'utilisateur, 24/12/2026).

## Compilation

Depuis le 30/12/2026, à la demande de l'utilisateur, GuruCode est compilé avec GCC 16 (voir plus bas).
Ancienne chaîne, toujours sur le Mac : `/opt/amiga/bin/m68k-amigaos-gcc`
(GCC 6.5.0b de bebbo, construite en mars 2026), avec libnix, le NDK, les
en-têtes AmiSSL et `bsdsocket`. Options éprouvées sur le portage MicroPython
de l'utilisateur : `-noixemul -m68020 -O2 -fdata-sections -ffunction-sections`
et `-Wl,--gc-sections` ; réseau par `-lsocket`. Le kit de développement MUI
n'est pas dans `/opt/amiga` : à ajouter pour la phase interface.

Défaut du compilateur (trouvé le 24/12/2026) : en `-O2`, la passe `peephole2`
peut fusionner deux mises à zéro voisines (`clr.w` puis `clr.l`) en un seul
`clr.l` et laisser 2 octets non effacés : une variable locale mise à zéro
démarre alors avec une valeur au hasard. `-fno-peephole2` est donc obligatoire
(dans le `Makefile`). Le portage MicroPython pourrait être touché aussi.

GCC 16.2.1 installé par l'utilisateur dans `/opt/amiga16` (30/12/2026) : c'est celui du `Makefile`, pour
l'éprouver en même temps que GuruCode. Retour à l'ancien : `make CC=/opt/amiga/bin/m68k-amigaos-gcc`,
après avoir vidé `build`. GuruCode compile sans avertissement avec les deux ;
essayé sous WinUAE avec GCC 16 (outils, HTTPS, Échap, mémoire rendue), programme plus gros de 6,6 %.
Pas essayés : THEA1200, services distants, nécessité de `-fno-peephole2`.

`make` produit `build/GuruCode` ; `make test` lance les vérifications sur le Mac.

Référence à lire avant d'écrire du code réseau ou système :
`/Users/fabrice/git-repository/micropython-amiga-port/ports/amiga/CLAUDE.md`.
Leçons qui s'appliquent ici :

- Conversion UTF-8 (modèle) vers ISO 8859-1 (Amiga) dans les deux sens, pour
  l'affichage comme pour les noms de fichiers.
- Pas de POSIX : ni `select`, ni signaux, ni fils d'exécution.
- Ctrl-C réveille un appel réseau bloquant sans consommer le signal : le
  traiter explicitement.
- Sous WinUAE, `accept()` interrompu renvoie un faux descripteur.
- AmiSSL : ouverture et fermeture à la main, sans `-lamisslauto` (plantage à
  la sortie) ; fonctions de rappel marquées `saveds`.
- Taille de pile à fixer (`long __stack`).

## Langage : C (décidé le 24/12/2026)

MicroPython a été écarté malgré ses modules tout prêts. Raisons données par
l'utilisateur, d'après son expérience du portage : le tas est de taille fixe,
réglé au lancement, et son insuffisance ne se voit qu'en cours d'exécution ;
il a déjà provoqué des plantages et de la mémoire non rendue. Un harnais
d'agent est le pire cas : historique qui grandit sans limite prévisible et
très longues chaînes, donc fragmentation.

En C : mémoire demandée au système selon le besoin, par les réserves
d'AmigaOS (`CreatePool`, `AllocPooled`), libérées d'un seul appel à la
sortie. Le portage MicroPython reste une source de solutions éprouvées
(encodage, sockets, AmiSSL), pas le socle.

## Budget mémoire

Exigence de l'utilisateur : code compact et sobre. Les 156 Mo de sa machine
viennent d'un réglage non standard ; THEA1200 d'origine plafonne à 40 Mo et
la plupart des Amiga ont bien moins. GuruCode doit tenir largement sous
40 Mo.

Règles de conception qui en découlent :

- Une seule copie de l'historique en mémoire. La requête JSON est émise vers
  la connexion morceau par morceau, sans construire le bloc entier.
- La réponse du modèle est lue et affichée au fil de l'eau, puis rangée une
  fois dans l'historique.
- Résultats d'outils plafonnés (fichier lu, sortie de commande) : tronquer et
  le signaler au modèle plutôt que tout charger.
- Limite d'historique réglable. Quand elle est atteinte (décidé le
  24/12/2026) : oublier les échanges les plus anciens en le signalant à
  l'écran, mais toujours conserver les consignes de départ et la première
  demande ; seul ce qui se trouve entre elles et le présent est oublié.
- Tout échec d'allocation est traité : message clair, pas de plantage.
- Mesurer la mémoire réellement utilisée à chaque étape (`Avail` avant et
  après) et noter les chiffres ici.

Ordre de grandeur : un contexte de modèle bien rempli représente quelques
centaines de Ko de texte. L'objectif réaliste est donc de quelques Mo, pas de
dizaines.

Cible (24/12/2026) : une machine à 8 Mo de Fast, par exemple un A1200 avec une
carte accélératrice ordinaire. C'est une ambition, pas une promesse : à
vérifier au fur et à mesure.

Mesures sous WinUAE le 24/12/2026 (option `MESURE`, devenue `STATS`), première étape :
exécutable 13 Ko, 17 à 18 Ko pris pendant l'exécution, pile 32 Ko en plus ;
mémoire libre identique avant et après (`Avail TOTAL`).
Version 0.7 : exécutable 38 Ko, 20 Ko pris au plus en lisant la sortie de
`List C:` ; mémoire libre identique avant et après.
Version 0.3 : exécutable 22 Ko ; 24 Ko pris au plus pour l'historique et les
tampons en lisant un fichier de 13 Ko en trois fois (contexte de 6 000).
Version 0.9 (31/12/2026, `Avail FLUSH` lancé par GuruCode, faux serveur local, contexte 64k) :
221 Ko pris en HTTP, 4,28 Mo après une première adresse HTTPS, dont 4,07 pour AmiSSL 6.2, gardé
jusqu'à la sortie ; historique et tampons, 101 Ko au plus dans un long essai avec Qwen4. Non
mesuré : pendant vbcc ou MicroPython, ni sur une machine à 8 Mo.

## Points d'attention

- Affichage de la réponse au fil de l'eau.
- Outils décrits pour AmigaOS (volumes `SYS:`, `RAM:`, commandes AmigaDOS),
  et ARexx pour piloter les autres applications.
- Confirmation (décidé le 24/12/2026) : demandée par défaut avant toute
  commande et toute écriture de fichier, avec un choix « oui pour toute la
  session ». Pas de tri entre commandes sûres et destructrices, impossible à
  faire de façon fiable. Ni corbeille ni droits d'accès sur cette machine.
- Requête HTTP : calculer la taille par un premier passage sans rien stocker,
  ou utiliser l'envoi fragmenté.
- Caractères absents de l'ISO 8859-1 : règle de remplacement à définir. L'outil
  de modification ne doit jamais altérer les parties du fichier qu'il ne
  touche pas.
- Prévoir un port ARexx dans la version MUI, pour les tests automatiques.

## Suite prévue (idées de l'utilisateur, 24/12/2026)

- À reprendre (30/12/2026) : les mêmes essais (horloge, Mandelbrot) avec Gemma 4, quand il
  aura relancé llama.cpp avec ce modèle ; la recherche avec clef ; GCC 16 sur THEA1200. L'utilisateur réfléchit à la suite et dira
  laquelle prendre : ne rien commencer avant.
- Fiche ARexx pour MicroPython : attendre, l'utilisateur consulte d'abord sa
  documentation et dira s'il faut une consigne.
- Premier essai sur THEA1200, fait par l'utilisateur le 28/12/2026 (capture d'écran) :
  GuruCode dans `System:Utils/Dev/GuruCode`, Muse-Glimmer Q3_K_S sur le Mac Mini, réflexion
  `medium`. AmiSSL, MicroPython, vbcc et Autodocs trouvés ; ensemble de Mandelbrot en fenêtre
  de 320x256 écrit, compilé du premier coup et lancé par `Run`. Mémoire non mesurée.
  Demander l'accord avant de déposer quoi que ce soit sur `USB-Fab`.
- Version compilée avec GCC 16 essayée sur THEA1200 le 01/01/2027, contexte 128k : outils, `AUTOCOMPACT`
  (301 582 octets réduits à 3 158, travail repris), plus d'une heure sans plantage.
- Mandelbrot adapté à la profondeur de l'écran, sur THEA1200 (01/01/2027) : réussi en 20 min environ en vraies
  couleurs, après un refus de Claude (`CyberGfxBase` restait à NULL). À 8 bits ou moins : non essayé.
- Blocage après une coupure réseau (01/01/2027, correction mise de côté par l'utilisateur, cas rare) : le lien Ethernet du Mac tombait 15 à 40 s ;
  le Mac fermait la connexion sans que l'Amiga le sache, et `recv` attendait sans fin (`Prefilling...`
  ou `Thinking...`, llama.cpp au repos). Ctrl-C rend la main. Repères : journal `configd` du Mac
  (« link status inactive ») et `/proc/net/tcp` de THEA1200. Il faudrait reconnaître une connexion morte.
- Vitesse de Muse selon la conversation, mesurée à 128k : 20 tokens/s à 3 000 tokens, 18 à 10 000, 11 à 70 000.
- Vision de Muse (01/01/2027, depuis le Mac seulement, `mmproj` INT4 dans `llama/models/vision`, lu par le
  processeur ; option ajoutée à `run_llama.sh` à la demande de l'utilisateur). À 128k, 2 Go libres sur la carte ; par image, environ
  130 s de lecture et 1 100 tokens ; écriture inchangée (19 tokens/s). Il décrit bien une image, mais son
  verdict suit la question : sur un Mandelbrot réussi, défauts inventés avec « décris ce qui est faux »,
  réponse juste avec une question neutre (un essai chacune). Image à rayures : défauts vus, cause fausse. Texte à
  l'écran : 6 tailles de fichiers justes sur 9. Avis de Claude : ne pas l'ajouter à GuruCode pour l'instant.
- Cas qui ont fait modifier les consignes, réunis pour l'équipe de l'utilisateur : `RETOUR_EXPERIENCE.md`.
- Pas encore essayé : disque plein, touche Ctrl-C elle-même (seulement
  `Break`).
- Mandelbrot terminé par Muse (30/12/2026, `HDWine/GuruCode/essai-ecran5`), vérifié sous WinUAE :
  dégradé entier à chaque zoom, bas de l'image visible, palettes Rouge et Gris justes. Un zoom sur
  une grande zone noire prend encore plusieurs minutes. Mémoire : 808 octets de moins après un seul
  lancement, non concluant.
  Première demande, qui décrivait seulement les défauts : 37 min et deux relances, car Muse annonçait
  ses corrections puis s'arrêtait sans appeler d'outil ; fichier entier réécrit, avec une erreur
  nouvelle (une couleur retirée d'un tableau). Seconde demande, avec la méthode à suivre et la consigne
  de passer par `edit` : tout juste du premier coup en 12 min 30. Cause des arrêts trouvée
  depuis : voir la phrase de fin de réflexion dans « Réglages ».
- Même test avec gemma 4 12B (llama.cpp, contexte 64k, réflexion `medium` et `AUTO`), 30/12/2026, en
  partant d'un tiroir vide : échec dès la première étape (écran, menus, palettes), en 28 min, un seul
  essai. Fiche `screen.c` lue, mais ligne `proto/gadtools.h` non recopiée ; trois compilations ratées,
  fichier réécrit entier à chaque fois, structures d'Intuition redéfinies à la main, puis 14 min de
  texte répété jusqu'à la limite de réponse. Avec la ligne ajoutée, il reste une erreur : le menu
  « Mandelbrot » n'a pas de nom. Zoom non essayé.
  Second essai, réflexion coupée (`HDWine/GuruCode/essai-gemma2`) : fiche lue d'abord, étape 1 réussie
  en 2 min, compilée du premier coup ; menus, palettes, `Quit` et mémoire rendue vérifiés sous WinUAE.
  Défauts : image très sombre, « Bleu » donne du bleu-vert. Étape 2 (zoom, `Reset`) ratée en 10 min :
  fiche `mouse.c` non ouverte, fonctions inventées (`GetMouse`), raisonnement écrit en commentaires dans
  le programme, jamais compilé, puis limite de réponse atteinte.
- Même test avec Qwen, 31/12/2026, un seul essai chacun, étape 1 non réussie :
  Qwen3.8 27B (Q3_K_S, contexte 32k, `medium`, environ 17 t/s) : arrêté après 50 min sans aucune
  compilation ; Autodocs bien lues, mais résumé du contexte à 28 min puis relectures ; formule fausse
  et tampon trop petit. Qwen4 35B-A3B (Q3_K_S, 64k, serveur en `low`, écriture 16 à 20 t/s, lecture
  environ 17 t/s, experts de 12 couches en mémoire vive) : compilé en 10 min, mais `TRUE` oublié après
  `WA_Borderless` (fenêtre sans messages, `WaitPort` sur un pointeur nul) et palette fausse ; 13 min de
  correction n'ont pas trouvé la première cause et ont inversé l'image. Défauts vus en relisant,
  programme non lancé.
- Qwen4 en `high`, même test, 31/12/2026 (`HDWine/GuruCode/essai-qwen4h`), un seul essai, vérifié sous
  WinUAE. Étape 1 réussie du premier coup en 14 min ; intérieur gris au lieu de noir, palettes unies.
  Étape 2 : 57 min sans résultat (12 min dans les en-têtes avant d'ouvrir `mouse.c`, puis un seul appel
  `edit` de 28 672 tokens, jusqu'à la limite) ; terminée en 7 min après une relance qui nommait la cause
  (fonctions utilisées avant leur déclaration). Zooms successifs, `Reset` et `Quit` justes. Restent :
  cadre aux proportions libres et gris, zoom retourné et très lent si le cadre est tiré vers la gauche.
  Pour ce modèle, mettre `THINKING = HIGH`.
- Muse-Glimmer Q3_K_S en `xhigh`, même test, 31/12/2026 (`HDWine/GuruCode/essai-muse-xhigh`, contexte
  64k, llama.cpp b2443 lancé avec `--jinja`), un seul essai, vérifié sous WinUAE : les deux étapes
  réussies sans aucune relance, compilées du premier coup, en 11 min 30 puis 38 min. Cadre blanc aux
  bonnes proportions dans tous les sens, simple clic ignoré, menus actifs pendant le dessin.
  Mémoire : 8 octets d'écart à l'étape 1 ; 1 048 à l'étape 2, GuruCode compris, non concluant. Limites vues en relisant : 235 itérations au plus, image un peu écrasée à chaque zoom (cadre
  en 320x256, dessin en 320x237). Réflexion très longue à l'étape 2 : 16 384 tokens d'un trait, soit la
  limite. Le meilleur des modèles locaux, à utiliser avec `THINKING = XHIGH`.
- Cache de contexte en Q8 (`-ctk`/`-ctv q8_0`) à éviter sur ce Mac (31/12/2026) : le Vulkan de
  llama.cpp y coupe `subgroup_shuffle` pour les cartes AMD, donc `flash-attn`, et refuse sans lui un
  cache K compressé ; l'attention passe sur le processeur : 4 t/s (K et V) ou 7 (K seul), contre 17.
  À 64k, le cache pèse 4,3 Go pour Qwen3.8, 1 Go pour Muse.
- « Compute error » de llama.cpp à chaque demande (30/12/2026 ; revu le 31/12/2026 avec Qwen4) : macOS coupe un calcul trop long
  (« GPU Timeout »), la carte graphique est perdue jusqu'au redémarrage du serveur, alors que `/health`
  répond toujours `ok`. À demander à l'utilisateur ; refaire alors l'essai interrompu.
- Gardés dans `HDWine/GuruCode` : `essai-ecran3` et `essai-ecran4` (versions précédentes du
  Mandelbrot), `essai-ecran5` (version finale) et `GuruCode16` (compilé avec GCC 16). Les autres
  essais de Claude ont été retirés.

## Tests

- Écran de l'Amiga piloté depuis le Mac par VNC :
  `../outils-dev/vnc/vnc.py` (voir le `CLAUDE.md` parent). Règle de
  l'utilisateur : regarder l'écran après chaque action, jamais d'enchaînement
  à l'aveugle, aucune pause ajoutée.
  Si l'utilisateur se sert aussi de l'Amiga, regarder l'écran avant de taper :
  les frappes se mêlent aux siennes dans le Shell actif (arrivé le 25/12/2026).
- Pendant un long dessin sur un autre écran, ScreenSharing ne rend aucune image et WinUAE occupe
  100 % d'un cœur : ce n'est pas un blocage (erreur de Claude le 29/12/2026). Attendre et
  redemander une image. Au changement de taille d'écran, le relais peut rejouer une commande :
  envoyer seule celle qui lance le programme. Un clic envoyé pendant ce dessin peut se perdre :
  `ChangeTaskPri -1` avant de lancer le programme garde l'écran et la souris utilisables.
- Jamais de boucle sans fin ni de long calcul sans pause sur l'Amiga :
  ScreenSharing n'obtient plus le processeur et l'écran est perdu (arrivé le
  26/12/2026, l'utilisateur a dû faire `Break`). Borner chaque essai dans le temps.
- L'historique de KingCON consomme de la mémoire à chaque texte affiché : pour
  mesurer, envoyer la sortie des programmes vers `NIL:`.
- Mise en route du relais VNC :
  1. Conditions : WinUAE lancé sur la configuration `A4000` (ScreenSharing
     démarre seul depuis `WBStartup`) et partage d'écran de macOS coupé, car
     il occupe le port 5900.
  2. Vérifier si un relais tourne déjà :
     `lsof -nP -iTCP:5999 -sTCP:LISTEN`. S'il répond, s'en servir tel quel.
  3. Sinon le lancer en tâche de fond :
     `/usr/bin/python3 -I "/Volumes/Gros disque/THEA1200/outils-dev/vnc/vnc.py" serveur`
     Il affiche « relais prêt » quand la connexion à l'Amiga est établie.
  4. Utilisation : `vnc.py stable /chemin/image.png`, `vnc.py clic X Y capture
     /chemin/image.png`, etc. ; lire l'image produite pour voir l'écran.
  5. Arrêt : `vnc.py arret`. N'arrêter que le relais lancé par la session.
  Si WinUAE est redémarré, le relais rouvre la connexion à la commande
  suivante.
- Le disque `DH0:` de WinUAE est le dossier `/Volumes/Gros disque/Amiga/HDWine` :
  y déposer un exécutable le rend visible aussitôt dans l'Amiga.
- Sur THEA1200 : dépôt par SFTP sur la clef (voir le `CLAUDE.md` parent).
