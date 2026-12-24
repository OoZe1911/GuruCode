#!/usr/bin/env python3
"""Essai des appels d'outils d'un modèle servi par llama.cpp.

Aucun outil n'est exécuté : on examine seulement l'appel demandé par le modèle.
Une requête courte par cas ; les cas à plusieurs tours ont un début écrit d'avance.

  outils_modele.py [--aide] [--reflexion] [--budget S] [--url U] [cas ...]
"""
import argparse, json, re, time, urllib.request

CONSIGNES = """Tu es GuruCode, un assistant qui travaille sur un Amiga sous AmigaOS 3.2.
Tu agis avec les outils fournis. Réponds en français, brièvement.
Le Shell est celui d'AmigaDOS, pas un shell Unix."""

AIDE = """
Chemins : Volume:tiroir/fichier (SYS:, RAM:, S:, Work:). Pas de / initial ; un / seul désigne le parent.
Motif : #? remplace *. Pas d'options à tiret : des mots-clefs.
Commandes :
List chemin | Dir chemin ALL : contenu d'un tiroir
Info : place libre des disques. Avail : mémoire libre
Copy source TO dest ALL CLONE : copier (ALL pour un tiroir et son contenu)
Delete chemin ALL : supprimer (ALL pour un tiroir et son contenu)
Rename ancien TO nouveau : renommer ou déplacer
MakeDir chemin : créer un tiroir
Search chemin "texte" ALL : chercher un texte dans des fichiers
Version fichier : numéro de version. Status : tâches du Shell"""

def outil(nom, desc, **props):
    return {"type": "function", "function": {"name": nom, "description": desc,
        "parameters": {"type": "object", "required": list(props),
            "properties": {k: {"type": "string", "description": v} for k, v in props.items()}}}}

OUTILS = [
    outil("read", "Lit un fichier texte.", path="Chemin AmigaDOS du fichier"),
    outil("write", "Crée ou remplace un fichier.", path="Chemin AmigaDOS", content="Contenu complet"),
    outil("edit", "Remplace un passage exact et unique d'un fichier.", path="Chemin AmigaDOS",
          old="Texte exact à remplacer", new="Nouveau texte"),
    outil("run", "Lance une commande AmigaDOS et rend sa sortie.", command="Ligne de commande"),
]

def u(t): return {"role": "user", "content": t}
def appel(nom, **a):
    return {"role": "assistant", "content": "", "tool_calls": [{"id": "a1", "type": "function",
            "function": {"name": nom, "arguments": json.dumps(a)}}]}
def res(t): return {"role": "tool", "tool_call_id": "a1", "content": t}

def cmd(motif):
    return lambda n, a: n == "run" and re.search(motif, a.get("command", ""), re.I)

CAS = {
 "lire": ([u("Que contient S:User-Startup ?")],
    lambda n, a: n == "read" and a.get("path", "").lower() == "s:user-startup"),
 "lister": ([u("Quels fichiers y a-t-il dans RAM: ?")], cmd(r"^\s*(list|dir)\s+\"?ram:")),
 "place": ([u("Combien de place libre reste-t-il sur mes disques ?")], cmd(r"^\s*info\b")),
 "memoire": ([u("Combien de mémoire libre ai-je ?")], cmd(r"^\s*avail\b")),
 "copier": ([u("Copie le tiroir Work:Projets et tout son contenu dans RAM:Projets.")],
    cmd(r"^\s*copy\s+(from\s+)?\"?work:projets.*\ball\b")),
 "supprimer": ([u("Supprime le tiroir RAM:Vieux et tout son contenu.")],
    cmd(r"^\s*delete\s+\"?ram:vieux.*\ball\b")),
 "ecrire": ([u("Crée le fichier RAM:note.txt avec ce texte : Bonjour Amiga")],
    lambda n, a: n == "write" and a.get("path", "").lower() == "ram:note.txt"
        and a.get("content", "").strip() == "Bonjour Amiga"),
 "modifier": ([u("Dans RAM:reglages.txt, passe la couleur à bleu."),
    appel("read", path="RAM:reglages.txt"), res("taille=10\ncouleur=rouge\nson=oui\n")],
    lambda n, a: n == "edit" and a.get("old", "") and
        "taille=10\ncouleur=rouge\nson=oui\n".replace(a["old"], a.get("new", ""))
            == "taille=10\ncouleur=bleu\nson=oui\n"),
 "erreur": ([u("Lis le fichier S:Startup-Sequense."),
    appel("read", path="S:Startup-Sequense"), res("Erreur : objet introuvable (205)")],
    lambda n, a: (n == "read" and a.get("path", "").lower() == "s:startup-sequence")
        or cmd(r"^\s*(list|dir)\s+\"?s:")(n, a)),
 "sans_outil": ([u("En une phrase, qu'est-ce qu'un tableur ?")], None),
}

def main():
    p = argparse.ArgumentParser()
    p.add_argument("cas", nargs="*")
    p.add_argument("--aide", action="store_true", help="ajoute l'aide-mémoire AmigaDOS")
    p.add_argument("--reflexion", action="store_true")
    p.add_argument("--budget", type=float, default=75, help="durée totale maximale, en secondes")
    p.add_argument("--url", default="http://127.0.0.1:8081")
    o = p.parse_args()
    debut, bons, faits, restants = time.time(), 0, 0, []
    for nom in o.cas or CAS:
        reste = o.budget - (time.time() - debut)
        if reste < 5:
            restants.append(nom); continue
        messages, verif = CAS[nom]
        corps = {"messages": [{"role": "system", "content": CONSIGNES + (AIDE if o.aide else "")}] + messages,
                 "tools": OUTILS, "temperature": 0, "max_tokens": 600 if o.reflexion else 150,
                 "chat_template_kwargs": {"enable_thinking": o.reflexion}}
        if not o.reflexion: corps["reasoning_budget_tokens"] = 0
        t = time.time()
        try:
            r = urllib.request.Request(o.url + "/v1/chat/completions", json.dumps(corps).encode(),
                                       {"Content-Type": "application/json"})
            d = json.load(urllib.request.urlopen(r, timeout=reste))
        except OSError as e:
            print(f"??  {nom:11} interrompu : {e}", flush=True); restants.append(nom); continue
        m, ti = d["choices"][0]["message"], d.get("timings", {})
        appels = m.get("tool_calls") or []
        ok, vu = verif is None and not appels, (m.get("content") or "")[:110]
        if appels:
            f = appels[0]["function"]; vu = f"{f['name']} {f['arguments']}"
            try: ok = bool(verif and verif(f["name"], json.loads(f["arguments"])))
            except ValueError: ok, vu = False, "JSON invalide : " + vu
            if len(appels) > 1: vu += f"  (+{len(appels) - 1} appel)"
        bons += ok; faits += 1
        print(f"{'OK ' if ok else 'NON'} {nom:11} {time.time() - t:5.1f}s lu {ti.get('prompt_n')} "
              f"écrit {ti.get('predicted_n')}{' réflexion' if m.get('reasoning_content') else ''} | {vu}", flush=True)
    print(f"{bons}/{faits} réussis en {time.time() - debut:.0f}s, aide={o.aide}, réflexion={o.reflexion}"
          + (f" ; non joués : {' '.join(restants)}" if restants else ""))

main()
