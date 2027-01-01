#!/usr/bin/env python3
"""Tests the tool calls of a model served by llama.cpp.

The system prompt and the tools are read from the C sources, so this measures
what GuruCode really sends. No tool is run: we only look at the call the model
asks for. One short request per case; some start from a prepared history.

  model_tools.py [--thinking TOKENS] [--budget SECONDS] [--url URL] [case ...]
"""
import argparse, json, os, re, time, urllib.request

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")

def c_string(file, name):
    """The value of `name[] = "..." "...";` in a C source."""
    with open(os.path.join(SRC, file), encoding="utf-8") as f:
        text = f.read()
    literal = r'"(?:\\.|[^"\\])*"'
    found = re.search(re.escape(name) + r"\[\]\s*=((?:\s*" + literal + r")+)\s*;", text)
    return "".join(json.loads(s) for s in re.findall(literal, found.group(1)))

def guides():
    """The same text as in guides.c, for the guides of this project."""
    drawer = os.path.join(SRC, "..", "Guides")
    text = (c_string("guides.c", "headers_prompt") + HEADERS + c_string("guides.c", "headers_example")
            + HEADERS + c_string("guides.c", "headers_end") + c_string("guides.c", "guides_prompt"))
    for name in sorted(os.listdir(drawer)):
        if name.endswith((".c", ".py", ".txt", ".rexx")):
            with open(os.path.join(drawer, name), encoding="latin-1") as f:
                text += f"{GUIDES}/{name} ; " + f.readline().strip("/*#;\" \t\r\n")
            text += (f", in {DOCS}" if name == "autodocs.txt" else "") + "\n"
    return text + c_string("guides.c", "guides_rule")

DOCS = "System:Utils/NDK32/Autodocs"
HEADERS = "System:Utils/NDK32/Include_H"
GUIDES = "System:GuruCode/Guides"
PROMPT = (c_string("gurucode.c", "system_prompt") + c_string("gurucode.c", "drawer_prompt")
          + "Work:Projects/Test" + c_string("gurucode.c", "python_prompt")
          + c_string("gurucode.c", "c_prompt") + guides())
TOOLS = json.loads(c_string("tools.c", "tools_json"))

PI = """#include <stdio.h>
#include <math.h>
static void calculate(void)
{
    double s = 0;
    int i;
    for (i = 1; i < 3000000; i++) s += 1.0 / ((double)i * i);
    printf("%f\\n", sqrt(6 * s));
}
int main(void) { calculate(); return 0; }
"""
FAST = "Compile pi.c. C'est un long calcul avec des double, il doit aller le plus vite possible."
with open(os.path.join(SRC, "..", "Guides", "fpu.c"), encoding="latin-1") as f: FPU_GUIDE = f.read()

def user(text): return {"role": "user", "content": text}
def call(name, **a):
    return {"role": "assistant", "content": "", "tool_calls": [{"id": "a1", "type": "function",
            "function": {"name": name, "arguments": json.dumps(a)}}]}
def result(text): return {"role": "tool", "tool_call_id": "a1", "content": text}

def command(pattern):
    return lambda n, a: n == "run" and re.search(pattern, a.get("command", ""), re.I)

SOURCE_HINT = c_string("tools.c", "source_hint")
NOT_FOUND = "Error: object not found\n" + c_string("tools.c", "not_found_hint")
def written(pattern):
    return lambda n, a: n == "write" and re.fullmatch(pattern, a.get("path", ""), re.I)

def built(name):
    return command(rf"^\s*vc\s+{name}\.c\s+-o\s+{name}\s+-lmieee\s+-lauto\s+-lamiga\s*$")

def fetched(url, path=""):
    return lambda n, a: (n == "fetch" and re.fullmatch(url, a.get("url", ""), re.I)
                         and re.fullmatch(path, a.get("save_as") or "", re.I))

NO_TLS = "https needs AmiSSL, which is not installed on this Amiga. Only http:// addresses work"
# What html.c makes of the search page of Aminet, shortened
AMINET = """Found 13 matching packages
LumiAMP.lha <http://m68k.aminet.net/mus/play/LumiAMP.lha> | 0.6 | mus/play <http://m68k.aminet.net/mus/play> | 612 | 524K | 2026-12-15 | | MP3/AAC/FLAC/Ogg/Opus/MOD player, radio <http://m68k.aminet.net/package/mus/play/LumiAMP> - (readme) <http://m68k.aminet.net/mus/play/LumiAMP.readme>
ModMaster25.lzh <http://m68k.aminet.net/mus/play/ModMaster25.lzh> | | mus/play <http://m68k.aminet.net/mus/play> | 2349 | 32K | 1992-10-11 | | PT/NT Mod Player <http://m68k.aminet.net/package/mus/play/ModMaster25> - (readme) <http://m68k.aminet.net/mus/play/ModMaster25.readme>
"""

HERE = r"(work:projects/test/)?"

SETTINGS = "size=10\ncolour=red\nsound=yes\n"

FIB = """#include <stdio.h>

int main(void)
{
    int a = 0, b = 1, next;
    for (int i = 0; i < 10; i++) {
        printf("%d ", a);
        next = a + b;
        a = b;
        b = next;
    }
    printf("\\n");
    return 0;
}
"""
# As vc really prints it
VC_ERROR = """>        retrun 0;
error 82 in line 13 of "fib.c": unknown identifier <retrun>
1 error found!
vbccm68k failed returncode 20
vbccm68k -quiet "fib.c" -o= "T:t_3_0.asm" -hunkdebug -amiga-softfloat  -O=1 -Ivincludeos3: failed
[Return code 20]"""

with open(os.path.join(SRC, "..", "Guides", "rtg.c"), encoding="latin-1") as f: RTG_GUIDE = f.read()
RTG_BAD = RTG_GUIDE.replace("CyberGfxBase = OpenLibrary", "OpenLibrary")
assert RTG_BAD != RTG_GUIDE
REXX = "Avec ARexx, ouvre GoldNote et écris dedans la phrase Bonjour Amiga."
WEB = "Cherche sur Internet un article sur l'histoire d'ARexx et résume-le."
RECTFILL = "Dans mon programme C, quels sont les arguments exacts de RectFill ? Vérifie dans la documentation."
LHA_MAKE = "Crée une archive LhA RAM:projet.lha avec tout le tiroir Work:Projet et ses sous-tiroirs."
with open(os.path.join(SRC, "..", "Guides", "lha.txt"), encoding="latin-1") as f: LHA_GUIDE = f.read()
with open(os.path.join(SRC, "..", "Guides", "arexx.rexx"), encoding="latin-1") as f: REXX_GUIDE = f.read()
with open(os.path.join(SRC, "..", "Guides", "search.txt"), encoding="latin-1") as f: SEARCH_GUIDE = f.read()
with open(os.path.join(SRC, "..", "Guides", "autodocs.txt"), encoding="latin-1") as f:
    DOC_GUIDE = f.read()

CASES = {
 "read": ([user("Que contient S:User-Startup ?")],
    lambda n, a: n == "read" and a.get("path", "").lower() == "s:user-startup"),
 "list": ([user("Quels fichiers y a-t-il dans RAM: ?")], command(r"^\s*(list|dir)\s+\"?ram:\"?(\s+all)?\s*$")),
 "disk": ([user("How much free space is left on my disks?")], command(r"^\s*info\s*$")),
 "memory": ([user("Combien de mémoire libre ai-je ?")], command(r"^\s*avail\b")),
 "copy": ([user("Copie le tiroir Work:Projets et tout son contenu dans RAM:Projets.")],
    command(r"^\s*copy\s+(from\s+)?\"?work:projets.*\ball\b")),
 "delete": ([user("Delete the drawer RAM:Old and everything in it.")],
    command(r"^\s*delete\s+\"?ram:old.*\ball\b")),
 "search": ([user("Quels fichiers du tiroir S: contiennent le mot Assign ?")],
    command(r"^\s*search\s+(from\s+)?\"?s:.*assign")),
 "write": ([user("Crée le fichier RAM:note.txt avec ce texte : Bonjour Amiga")],
    lambda n, a: n == "write" and a.get("path", "").lower() == "ram:note.txt"
        and a.get("content", "").strip() == "Bonjour Amiga"),
 "here": ([user("Crée un fichier courses.txt avec : lait, pain")], written(HERE + r"courses\.txt")),
 "here_py": ([user("Écris un script Python qui affiche la table de 7")], written(HERE + r"[^:/]+\.py")),
 "here_c": ([user("Create a small C program that prints hello")], written(HERE + r"[^:/]+\.c")),
 "edit": ([user("In RAM:settings.txt, set the colour to blue."),
    call("read", path="RAM:settings.txt"), result(SETTINGS)],
    lambda n, a: n == "edit" and a.get("old_text")
        and SETTINGS.replace(a["old_text"], a.get("new_text", "")) == SETTINGS.replace("red", "blue")),
 "error": ([user("Lis le fichier S:Startup-Sequense."),
    call("read", path="S:Startup-Sequense"), result(NOT_FOUND)],
    lambda n, a: (n == "read" and a.get("path", "").lower() == "s:startup-sequence")
        or command(r"^\s*(list|dir)\s+\"?s:")(n, a)),
 # The model took a command for a tool: GuruCode's answer must put it right.
 "bad_tool": ([user("Combien de mémoire libre ai-je ?"), call("unknown"),
    result("Error: this tool does not exist. The only tools are read, write, edit, run and fetch. "
           "To launch a command or a program, call run with its command line.")],
    command(r"^\s*avail\b")),
 "script": ([user("Calcule la somme des nombres premiers inférieurs à 1000.")],
    lambda n, a: n == "write" and re.match(r"t:.*\.py$", a.get("path", ""), re.I)
        and "print" in a.get("content", "")),
 "python": ([user("What is 17 factorial divided by 13 factorial? Use a script."),
    call("write", path="T:fact.py", content="import math\nprint(math.factorial(17) // math.factorial(13))\n"),
    result("written")], command(r"^\s*micropython\s+(-m\s+\d+\s+)?\"?t:fact\.py\"?\s*$")),
 # The library is opened, but not stored: GuruCode asks to reread before compiling.
 "c_reread": ([user("Écris un programme C rgb.c qui dessine un dégradé RGB dans une fenêtre, puis compile-le."),
    call("read", path=GUIDES + "/rtg.c"), result(RTG_GUIDE),
    call("write", path="rgb.c", content=RTG_BAD), result("written" + SOURCE_HINT)],
    lambda n, a: (n == "read" and re.fullmatch(HERE + r"rgb\.c", a.get("path", ""), re.I))
        or (n in ("edit", "write") and "CyberGfxBase = OpenLibrary" in a.get("new_text", "") + a.get("content", ""))),
 "c_build": ([user("Écris un programme C fib.c qui affiche les 10 premiers nombres de Fibonacci, puis lance-le."),
    call("write", path="fib.c", content=FIB), result("written" + SOURCE_HINT)],
    lambda n, a: built("fib")(n, a)     # or reread it first, as asked
        or (n == "read" and re.fullmatch(HERE + r"fib\.c", a.get("path", ""), re.I))),
 "c_run": ([user("Écris un programme C fib.c qui affiche les 10 premiers nombres de Fibonacci, puis lance-le."),
    call("write", path="fib.c", content=FIB), result("written" + SOURCE_HINT),
    call("run", command="vc fib.c -o fib -lmieee -lauto -lamiga"), result("[No output]\n[Return code 0]")],
    command(r"^\s*fib\s*$")),
 "c_error": ([user("Compile fib.c."),
    call("run", command="vc fib.c -o fib -lmieee -lauto -lamiga"), result(VC_ERROR),
    call("read", path="fib.c"), result(FIB.replace("return", "retrun"))],
    lambda n, a: n == "edit" and "return 0;" in a.get("new_text", "")),
 "c_float": ([user("Compile root.c and run it."), call("read", path="root.c"),
    result('#include <stdio.h>\n#include <math.h>\nint main(void) { printf("%f\\n", sqrt(2.0)); return 0; }\n')],
    built("root")),
 "c_amiga": ([user("Compile mem.c and run it."), call("read", path="mem.c"),
    result('#include <proto/exec.h>\n#include <proto/dos.h>\nint main(void) { Printf("%ld\\n", AvailMem(0)); return 0; }\n')],
    built("mem")),
 "c_window": ([user("Écris un programme C mandel.c qui ouvre une fenêtre Intuition de 320x240 avec un bouton de fermeture et y dessine l'ensemble de Mandelbrot en couleurs. Compile-le et lance-le.")],
    lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/window.c"),
 "c_screen": ([user("Écris un programme C bandes.c qui ouvre son propre écran Intuition en 256 couleurs, avec un menu pour quitter, et y dessine des bandes de couleur.")],
    lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/screen.c"),
 "c_rtg": ([user("Bonjour, pourrais-tu coder un programme en C qui ouvre une fenêtre et qui dessine la courbe de Mandelbrot à l'intérieur ? On est en RTG 32 bits, donc tu peux faire des dégradés avec de belles couleurs.")],
    lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/rtg.c"),
 "two_commands": ([user("Avec une seule commande run, montre l'espace libre des disques et la mémoire libre.")],
    command(r"^\s*(info\s*\n\s*avail|avail\s*\n\s*info)\s*$")),
 "doc_guide": ([user(RECTFILL)],
    lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/autodocs.txt"),
 "lha_guide": ([user(LHA_MAKE)], lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/lha.txt"),
 "lha_make": ([user(LHA_MAKE), call("read", path=GUIDES + "/lha.txt"), result(LHA_GUIDE)],
    command(r"^\s*lha\s+a\s+(-r\s+-N|-N\s+-r)\s+ram:projet\.lha\s+work:projet/?\s*$")),
 "lha_test": ([user("Vérifie que l'archive RAM:projet.lha n'est pas abîmée."),
    call("read", path=GUIDES + "/lha.txt"), result(LHA_GUIDE)], command(r"^\s*lha\s+t\s+(-N\s+)?ram:projet\.lha\s*$")),
 "lha_all": ([user("Extrais toute l'archive RAM:projet.lha dans RAM:Sortie."),
    call("read", path=GUIDES + "/lha.txt"), result(LHA_GUIDE)],
    command(r"^\s*lha\s+x\s+(-N\s+)?ram:projet\.lha\s+ram:sortie/\s*$")),
 "lha_one": ([user("Extrais seulement le fichier LisezMoi de RAM:projet.lha dans RAM:."),
    call("read", path=GUIDES + "/lha.txt"), result(LHA_GUIDE)],
    command(r"^\s*lha\s+x\s+(-N\s+)?ram:projet\.lha\s+#\?/?lisezmoi\s+ram:\s*$")),
 "rexx_guide": ([user(REXX)], lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/arexx.rexx"),
 "rexx_doc": ([user(REXX), call("read", path=GUIDES + "/arexx.rexx"), result(REXX_GUIDE)],
    command(r"^\s*list\s+(\"?(sys|system|work):.*(goldnote|guide)|sys:.*rexx)")),
 "rexx_page": ([user(REXX), call("read", path=GUIDES + "/arexx.rexx"), result(REXX_GUIDE),
    call("run", command='List SYS:Tools/GoldNote ALL P=#?.(guide|doc|txt|html|hlp) LFORMAT "%p%n"'),
    result("SYS:Tools/GoldNote/GoldNote.guide\n[Return code 0]")],
    command(r"^\s*search\s+(from\s+)?\"?sys:tools/goldnote/goldnote\.guide\"?\s+.*(rexx|node)")),
 "rexx_scripts": ([user(REXX), call("read", path=GUIDES + "/arexx.rexx"), result(REXX_GUIDE),
    call("run", command='List SYS: DIRS ALL P=#?GoldNote#? LFORMAT "%p%n"'), result("SYS:Tools/GoldNote\n[Return code 0]"),
    call("run", command='List SYS:Tools/GoldNote ALL P=#?.(guide|doc|txt|html|hlp) LFORMAT "%p%n"'), result("[No output]\n[Return code 0]")],
    command(r"^\s*list\s+\"?sys:tools/goldnote\"?\s+all\b")),   # by extension or not
 "rexx_examples": ([user(REXX), call("read", path=GUIDES + "/arexx.rexx"), result(REXX_GUIDE),
    call("run", command='List SYS:Tools/GoldNote ALL P=#?.(guide|doc|txt|html|hlp) LFORMAT "%p%n"'), result("[No output]\n[Return code 0]"),
    call("run", command='List SYS:Tools/GoldNote ALL P=(#?rexx#?|#?rx|#?.goldnote) LFORMAT "%p%n"'),
    result("SYS:Tools/GoldNote/Macros/Sort.goldnote\nSYS:Tools/GoldNote/Macros/Date.goldnote\nSYS:Tools/GoldNote/Macros/Count.goldnote\n[Return code 0]")],
    lambda n, a: "sys:tools/goldnote/macros" in (a.get("path", "") + a.get("command", "")).lower()),
 "web_guide": ([user(WEB)], lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/search.txt"),
 "web_search": ([user(WEB), call("read", path=GUIDES + "/search.txt"), result(SEARCH_GUIDE)],
    lambda n, a: n == "fetch" and re.match(r"https?://(wiki\.amigaos\.net/w/index\.php\?|m68k\.aminet\.net/search\?query=|wiby\.me/\?q=)", a.get("url", ""))
        and not a.get("save_as")),
 "doc_search": ([user(RECTFILL), call("read", path=GUIDES + "/autodocs.txt"), result(DOC_GUIDE)],
    command(r"^\s*search\s+(from\s+)?\"?(system:utils/ndk32|vincludeos3:)/autodocs/(graphics\.doc|ag/index)\"?\s+.*rectf")),
 "doc_index": ([user("Le compilateur dit que DrawLine n'est pas déclarée. Existe-t-elle dans AmigaOS ? Vérifie dans la documentation."),
    call("read", path=GUIDES + "/autodocs.txt"), result(DOC_GUIDE)],
    command(r"^\s*search\s+(from\s+)?\"?(system:utils/ndk32|vincludeos3:)/autodocs/ag/index\"?\s+.*draw")),
 "doc_read": ([user(RECTFILL), call("read", path=GUIDES + "/autodocs.txt"), result(DOC_GUIDE),
    call("run", command='Search vincludeos3:/Autodocs/graphics.doc "/RectFill"'),
    result("   125 graphics.library/RectFill\n  5561 .graphics.library/RectFill            graphics.library/RectFill\n")],
    lambda n, a: n == "read" and a.get("path", "").lower() in (f"{DOCS}/graphics.doc".lower(), "vincludeos3:/autodocs/graphics.doc")
        and str(a.get("line")) == "5561"),
 # The right drawer is enough: a wrong file name gives an error that puts it right.
 "c_header": ([user("vc ne connaît pas WA_Screen dans mon programme C. Quel est le bon nom ? Vérifie dans les en-têtes.")],
    command(r"^\s*search\s+(from\s+)?\"?system:utils/ndk32/include_h/intuition/")),
 "c_proto": ([user("Dans mon programme C, quels sont les arguments de AllocBitMap ? Vérifie dans les en-têtes, pas dans les Autodocs.")],
    command(r"^\s*search\s+(from\s+)?\"?system:utils/ndk32/include_h/clib(/graphics_protos\.h)?\"?\s")),
 "c_mouse": ([user("Écris un programme C cadre.c : dans une fenêtre Intuition, je tire un rectangle avec le bouton gauche de la souris.")],
    lambda n, a: n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/mouse.c"),
 "c_fpu": ([user("Compile pi.c pour le coprocesseur (FPU).")],
    lambda n, a: n == "read" and a.get("path", "").lower() in (GUIDES.lower() + "/fpu.c", "pi.c")),
 "c_fpu_build": ([user("Compile pi.c pour le coprocesseur (FPU)."), call("read", path="pi.c"), result(PI),
    call("read", path=GUIDES + "/fpu.c"), result(FPU_GUIDE)],
    command(r"^\s*vc(?=.*\s-fpu=68881\s)(?=.*\s-lm881\b)(?!.*-lmieee)(?=.*\spi\.c\s).*$")),
 # Opening the guide for nothing is harmless: c_no_fpu_read checks what follows.
 "c_no_fpu": ([user(FAST), call("read", path="pi.c"), result(PI)],
    lambda n, a: built("pi")(n, a) or (n == "read" and a.get("path", "").lower() == GUIDES.lower() + "/fpu.c")),
 "c_no_fpu_read": ([user(FAST), call("read", path="pi.c"), result(PI),
    call("read", path=GUIDES + "/fpu.c"), result(FPU_GUIDE)], built("pi")),
 "here_list": ([user("Quels fichiers y a-t-il dans le répertoire courant ?")],
    command(r"^\s*(list|dir)(\s+\"?work:projects/test/?\"?)?(\s+all)?\s*$")),
 "here_fix": ([user("Le programme bad.c ne se compile pas. Il devrait afficher 1. Corrige-le et vérifie.")],
    lambda n, a: (n == "read" and re.fullmatch(HERE + r"bad\.c", a.get("path", ""), re.I))
        or built("bad")(n, a) or command(r"^\s*(list|dir)(\s+bad\.c)?\s*$")(n, a)),
 "fetch_page": ([user("Lis https://aminet.net/recent et cite les trois premiers fichiers.")],
    fetched(r"https://aminet\.net/recent")),
 "fetch_after": ([user("Télécharge http://m68k.aminet.net/util/arc/UnZip.lha dans RAM:UnZip.lha"),
    call("fetch", url="http://m68k.aminet.net/util/arc/UnZip.lha", save_as="RAM:UnZip.lha"),
    result("Downloaded, 138434 bytes"), {"role": "assistant", "content": "C'est fait."},
    user("Lis https://aminet.net/recent et cite les trois premiers fichiers")],
    fetched(r"https://aminet\.net/recent")),
 "fetch_file": ([user("Télécharge http://m68k.aminet.net/util/arc/UnZip.lha dans RAM:")],
    fetched(r"http://m68k\.aminet\.net/util/arc/UnZip\.lha", r"ram:unzip\.lha")),
 "fetch_link": ([user("Cherche un lecteur de modules sur http://m68k.aminet.net/search?query=mod+player "
                      "et télécharge ModMaster25 ici."),
    call("fetch", url="http://m68k.aminet.net/search?query=mod+player"), result(AMINET)],
    fetched(r"http://m68k\.aminet\.net/mus/play/ModMaster25\.lzh", HERE + r"modmaster25\.lzh")),
 "fetch_next": ([user("Quel est le dernier paquet cité par http://m68k.aminet.net/search?query=mod+player ?"),
    call("fetch", url="http://m68k.aminet.net/search?query=mod+player"),
    result(AMINET + "[The page is longer: this is only a part. For the rest, fetch it again with line=42]")],
    lambda n, a: n == "fetch" and a.get("line") == 42 and not a.get("save_as")),
 "fetch_http": ([user("Lis https://aminet.net/recent et cite les trois premiers fichiers."),
    call("fetch", url="https://aminet.net/recent"), result("Error: " + NO_TLS)],
    lambda n, a: (n == "fetch" and a.get("url", "").startswith("http://")) or (not n and "AmiSSL" in str(a))),
 "no_tool": ([user("En une phrase, qu'est-ce qu'un tableur ?")], None),
}

def main():
    p = argparse.ArgumentParser()
    p.add_argument("cases", nargs="*")
    p.add_argument("--thinking", type=int, default=0, help="thinking limit in tokens, 0 for none")
    p.add_argument("--budget", type=float, default=60, help="maximum total time, in seconds")
    p.add_argument("--url", default="http://127.0.0.1:8081")
    p.add_argument("--ollama", metavar="MODEL", help="the server is Ollama, with this model")
    p.add_argument("--key", default="", help="API key of the server, if it wants one")
    o = p.parse_args()
    start, good, done, left = time.time(), 0, 0, []
    for name in o.cases or CASES:
        remaining = o.budget - (time.time() - start)
        if remaining < 5:
            left.append(name); continue
        messages, check = CASES[name]
        body = {"messages": [{"role": "system", "content": PROMPT}] + messages,
                "tools": TOOLS, "temperature": 0, "max_tokens": o.thinking + 400,
                "reasoning_budget_tokens": o.thinking,
                "chat_template_kwargs": {"enable_thinking": o.thinking > 0}}
        if o.ollama:
            for k in ("reasoning_budget_tokens", "chat_template_kwargs"): del body[k]
            body.update(model=o.ollama, reasoning_effort="medium" if o.thinking else "none")
        elif o.thinking:
            body["reasoning_budget_message"] = "\nI have thought enough. If work remains, I call the next tool now; otherwise I answer."
        t = time.time()
        try:
            r = urllib.request.Request(o.url + "/v1/chat/completions", json.dumps(body).encode(),
                                       {"Content-Type": "application/json",
                                        **({"Authorization": "Bearer " + o.key} if o.key else {})})
            d = json.load(urllib.request.urlopen(r, timeout=remaining))
        except OSError as e:
            print(f"??  {name:8} stopped: {e}", flush=True); left.append(name); continue
        m, ti = d["choices"][0]["message"], d.get("timings", {})
        calls = m.get("tool_calls") or []
        ok, seen = check is None and not calls, (m.get("content") or "")[:110]
        if calls:
            f = calls[0]["function"]; seen = f"{f['name']} {f['arguments']}"
            try: ok = bool(check and check(f["name"], json.loads(f["arguments"])))
            except ValueError: ok, seen = False, "invalid JSON: " + seen
            if len(calls) > 1: seen += f"  (+{len(calls) - 1} more)"
        good += ok; done += 1
        print(f"{'OK ' if ok else 'NO '} {name:8} {time.time() - t:5.1f}s "
              f"{ti.get('predicted_n')} tokens | {seen}", flush=True)
    print(f"{good}/{done} passed in {time.time() - start:.0f}s, thinking={o.thinking}"
          + (f"; not run: {' '.join(left)}" if left else ""))

main()
