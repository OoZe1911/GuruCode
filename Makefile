# make: Amiga program; make test: checks on the Mac
# GCC 6.5 works too: make CC=/opt/amiga/bin/m68k-amigaos-gcc
CC     = /opt/amiga16/bin/m68k-amigaos-gcc
# -fno-peephole2 is required by GCC 6.5.0b, not checked with 16: it wrongly merges
# neighbouring clears (clr.w then clr.l) and leaves 2 bytes uncleared.
CFLAGS = -noixemul -m68020 -O2 -fno-peephole2 -Wall -Wextra -Wno-pointer-sign \
         -fdata-sections -ffunction-sections
SOURCES = src/gurucode.c src/config.c src/common.c src/tools.c src/guides.c src/network.c src/json.c src/text.c src/history.c src/url.c src/html.c src/tls.c src/key.c src/typed.c
OBJECTS = $(SOURCES:src/%.c=build/%.o)

build/GuruCode: $(OBJECTS)
	$(CC) -noixemul -m68020 -Wl,--gc-sections -Wl,-u,___stkinit -s -o $@ $(OBJECTS) -lamisslstubs

build/%.o: src/%.c $(wildcard src/*.h) Makefile
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

# The build date is shown at start: compile this file again after any change.
build/gurucode.o: CFLAGS += -DBUILD_DATE='"$(shell date +%-d.%-m.%Y)"'
build/gurucode.o: $(SOURCES)

test:
	@mkdir -p build
	cc -Wall -Wextra -fsanitize=address,undefined -g -o build/tests \
		tests/test_text.c src/json.c src/text.c src/history.c src/config.c src/url.c src/html.c
	build/tests

.PHONY: test
