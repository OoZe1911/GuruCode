# make : programme Amiga ; make essai : vérifications sur le Mac
CC     = /opt/amiga/bin/m68k-amigaos-gcc
# -fno-peephole2 est indispensable : sans lui, GCC 6.5.0b fusionne à tort les
# mises à zéro voisines (clr.w puis clr.l) et laisse 2 octets non effacés.
CFLAGS = -noixemul -m68020 -O2 -fno-peephole2 -Wall -Wextra -Wno-pointer-sign \
         -fdata-sections -ffunction-sections
SOURCES = src/gurucode.c src/commun.c src/outils.c src/reseau.c src/json.c src/texte.c src/historique.c
OBJETS  = $(SOURCES:src/%.c=construction/%.o)

construction/GuruCode: $(OBJETS)
	$(CC) -noixemul -m68020 -Wl,--gc-sections -s -o $@ $(OBJETS)

construction/%.o: src/%.c $(wildcard src/*.h) Makefile
	@mkdir -p construction
	$(CC) $(CFLAGS) -c -o $@ $<

essai:
	@mkdir -p construction
	cc -Wall -Wextra -fsanitize=address,undefined -g -o construction/essai \
		essais/essai_texte.c src/json.c src/texte.c src/historique.c
	construction/essai

.PHONY: essai
