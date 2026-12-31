# GuruCode

A small coding agent for the Amiga, in the spirit of
[Pi](https://pi.dev): a minimal loop that connects a language model to a few
tools. You ask for something in the AmigaDOS Shell, and the model reads and
writes files, runs commands, checks the result and answers.

The name comes from the Guru Meditation.

```
  ____                   ____          _
 / ___|_   _ _ __ _   _ / ___|___   __| | ___
| |  _| | | | '__| | | | |   / _ \ / _` |/ _ \
| |_| | |_| | |  | |_| | |__| (_) | (_| |  __/
 \____|\__,_|_|   \__,_|\____\___/ \__,_|\___|

> How much free memory do I have?
* run Avail
  Type  Available    In-Use   Maximum   Largest
  chip    2061632     31424   2093056   2061304
  fast   50819408  16289456  67108864  44860840
  total  52881040  16320880  69201920  44860840

You have about 50 MB of free memory.
```

The model itself does not run on the Amiga. It runs on another computer of your
network, or on an internet service.

GuruCode is written in C. The program is about 85 KB, and the longest work
measured so far took less than 60 KB for the conversation and its buffers, not
counting a 64 KB stack and AmiSSL.

**Status:** young project, version 0.9. It is tested under WinUAE (68040,
AmigaOS 3.2.3), and a first try on THEA1200 went well. It has not been tried yet on a
real Amiga.

## What you need

Required:

- AmigaOS 3.2 and a 68020 or better
- a TCP/IP stack that provides `bsdsocket.library`
- a model that can call tools, on one of these:
  - [llama.cpp](https://github.com/ggml-org/llama.cpp) (`llama-server`)
  - [Ollama](https://ollama.com)
  - the API of Anthropic (Claude), OpenAI or [OpenRouter](https://openrouter.ai), with
    your own key (these also need AmiSSL)

Recommended, **but not required**. GuruCode looks for them when it starts, shows
what it found, and works without them:

| Software | What it adds |
|---|---|
| [AmiSSL](https://github.com/jens-maus/amissl) 6.1 or later | HTTPS: Claude, OpenAI, OpenRouter, and secure internet pages and downloads |
| [MicroPython](https://github.com/OoZe1911/micropython-amiga-port) | The model can write and run small scripts, for example to calculate |
| [vbcc](http://www.compilers.de/vbcc.html) | The model can write, compile and correct C programs |

With vbcc, the NDK 3.2 is useful too: the model looks up its Autodocs.
`micropython` and `vc` must be in the path of the Shell. `micropython` may also be in the
drawer of GuruCode; the one in the path comes first.

### Memory

Used by GuruCode, on top of the Workbench and the TCP/IP stack (measured under WinUAE):

| Use | Free memory needed |
|---|---|
| A local model (llama.cpp or Ollama) over plain HTTP | about 350 KB, long conversation included |
| Claude, OpenAI, OpenRouter, or any `https` address | about 4.5 MB, nearly all of it for AmiSSL |

So 8 MB of Fast RAM is a realistic minimum with HTTPS. AmiSSL is loaded at the first
`https` address and stays in memory until you leave GuruCode. The commands that the model
runs, such as vbcc or MicroPython, need their own memory in addition: this has not been
measured, 16 MB is more comfortable.

## Installation

There is no ready-made archive yet: see [Building](#building). Then copy these to
one drawer of the Amiga:

- `build/GuruCode`
- `GuruCode.conf`, and `claude.conf`, `openai.conf` or `openrouter.conf` if you use these
  services
- the `Guides` drawer

## Settings

GuruCode reads `GuruCode.conf`, beside the program. `CONFIG` names another file,
which is then read **instead** of it, not in addition:

```
GuruCode CONFIG claude.conf
```

Four files are provided as a start: `GuruCode.conf` (llama.cpp and Ollama),
`claude.conf`, `openai.conf` and `openrouter.conf`. For example, for llama.cpp on another computer:

```
# A comment has a line of its own.
PROVIDER = LLAMACPP
ENDPOINT = http://192.168.1.20:8081/v1
THINKING = MEDIUM
```

One `NAME = value` per line, in capitals or not. Lines starting with `#` or `;`
are ignored. A setting left out keeps its default value. A mistake stops the
program and shows the number of the line.

### All the settings

**Model**

| Setting | Values | Default | Meaning |
|---|---|---|---|
| `PROVIDER` | `LLAMACPP`, `OLLAMA`, `OPENAI`, `OPENROUTER`, `CLAUDE` | `LLAMACPP` | What runs the model |
| `ENDPOINT` | `http://host:port/path` or `https://...` | `http://127.0.0.1:8081/v1` | Its address, see below. Without a port: 80, or 443 for https |
| `MODEL` | a name | none | Name of the model. Required, except with llama.cpp |
| `KEYFILE` | a path | none | File holding your key, alone on its first line. Required by `OPENAI`, `OPENROUTER` and `CLAUDE`, unused by the others |
| `CONTEXT` | `AUTO`, or tokens (256 at least) | `AUTO` | Size of the conversation. Beyond it, the oldest messages are forgotten. `AUTO` asks llama.cpp or Ollama, and means 65536 with `OPENAI`, `OPENROUTER` and `CLAUDE` (less if the model of OpenRouter has less) |
| `AUTOCOMPACT` | `OFF`, or a percentage from `30` to `95` | `OFF` | When the conversation fills this part of the context, the model replaces it with a summary, as `/compact` does. It comes earlier if the thinking and the answer would no longer fit. If there is no room left for a summary, or if it fails, the oldest messages are forgotten, as with `OFF` |

Usual addresses:

| `PROVIDER` | `ENDPOINT` |
|---|---|
| `LLAMACPP` | `http://192.168.1.20:8081/v1` (address and port of your server) |
| `OLLAMA` | `http://192.168.1.20:11434/v1` |
| `OPENAI` | `https://api.openai.com/v1` |
| `OPENROUTER` | `https://openrouter.ai/api/v1` |
| `CLAUDE` | `https://api.anthropic.com/v1` |

**Thinking and answers**

| Setting | Values | Default | Meaning |
|---|---|---|---|
| `THINKING` | `OFF`, `LOW`, `MEDIUM`, `HIGH`, `XHIGH` | `MEDIUM` | How much the model thinks before it answers. Some models do not accept `OFF` or `XHIGH`. With llama.cpp, a model with its own levels gets the nearest one, whatever level the server was started with |
| `THINKTOKENS` | `AUTO` or tokens (64 at least) | `AUTO` (an eighth of the context, from 2048 to 8192) | Longest thinking at `MEDIUM`; a quarter of it at `LOW`, four times as much at `HIGH` and `XHIGH`, never more than a quarter of the context. An exact limit with llama.cpp only: `OPENAI`, `OPENROUTER` and `CLAUDE` just get more room for the whole answer, and Ollama follows the level alone |
| `ANSWERTOKENS` | tokens (64 at least) | `4096` | Longest answer, never more than a quarter of the context. Raise it if long files are cut short |
| `TEMPERATURE` | `AUTO`, or a number such as `0.7` | `AUTO` | `0` for steady answers, `1` for more variety. `AUTO` leaves it to the server. Keep `AUTO` with `CLAUDE`, which refuses any other value |

**Safety**

| Setting | Values | Default | Meaning |
|---|---|---|---|
| `CONFIRM` | `ON`, `OFF` | `ON` | Show every change to a file and ask first. There is no undo |
| `CONFIRMRUN` | `ON`, `OFF` | `ON` | Show every AmigaDOS command and ask first |
| `CONFIRMFETCH` | `ON`, `OFF` | `ON` | Show every internet address and ask first |

**Display and documentation**

| Setting | Values | Default | Meaning |
|---|---|---|---|
| `SHOWTHINKING` | `ON`, `OFF` | `OFF` | Show what the model thinks, in grey italics |
| `STATS` | `ON`, `OFF` | `OFF` | Show time, tokens and memory after each step |
| `AUTODOCS` | `AUTO`, or a path | `AUTO` | Drawer of the NDK Autodocs, used with vbcc. `AUTO` finds it through vbcc |

### Notes on each service

**llama.cpp:** start `llama-server` with `--host 0.0.0.0` so that the Amiga can
reach it, and with `--jinja` if your version needs it for tool calls. The name of
the model and the size of its context are read from the server.

**Ollama:** `MODEL` is required, and the default context of Ollama is often too
small. At least 16384 tokens (`num_ctx`) are advised.

**Claude, OpenAI and OpenRouter:** put your key alone on the first line of a file, with any
name you like. Write its path after `KEYFILE` in the settings of that service,
then use them:

```
GuruCode CONFIG claude.conf
GuruCode CONFIG openai.conf
GuruCode CONFIG openrouter.conf
```

OpenRouter gives access to the models of many companies with a single key. Their names
start with the company, such as `openai/gpt-6-luna`. Your requests go through
OpenRouter, then to the company that runs the model.

`/model list` shows the models you can use. Every request is paid for, so set a
spending limit on your account. The list of OpenRouter is long: ask for a part of it,
such as `/model list glm`.

The key is only sent over HTTPS, with the certificate of the server checked. The
file tools refuse to open the file of `KEYFILE` and any `.key` file, and the key
is masked in the results of the other tools. This lowers the risk but cannot
remove it: use a key made for GuruCode only.

## Use

```
GuruCode                          start a conversation
GuruCode PROMPT What is in S: ?   ask one question and leave
```

These options go before `PROMPT`, and win over the settings file: `ENDPOINT`,
`MODEL`, `CONTEXT` and `THINKING`, each followed by its value, and `STATS` alone.
`CONFIG` chooses the settings file.

```
GuruCode CONFIG claude.conf MODEL claude-haiku-5-5 THINKING LOW STATS
```

Commands, during a conversation. They last until you leave and never change the
settings file:

| Command | Effect |
|---|---|
| `/new` | start a new conversation |
| `/compact [advice]` | replace the conversation with a summary written by the model, to free the context. You can say what to keep: `/compact keep the file names` |
| `/thinking [off\|low\|medium\|high\|xhigh]` | show or set thinking |
| `/showthinking [on\|off]` | show or hide what the model thinks |
| `/model [name]` | show or set the model |
| `/model list [text]` | list the models of the server |
| `/confirm [on\|off]` | ask, or not, before files, commands and internet |
| `/settings` | show the current settings |
| `/help` | show the commands |
| `/quit` | leave |

Esc clears the line you are typing. Ctrl-C interrupts an answer.

The console limits a line to about 1000 characters, or 500 with KingCON. For a longer
request, or one with several lines, end the line with `\`: GuruCode shows `>>` and
waits for the next line.

## Tools and safety

The model has five tools: `read`, `write`, `edit`, `run` (an AmigaDOS command) and
`fetch` (an internet page or a download).

By default GuruCode shows every change to a file, every command and every
internet address, and asks before going on. You can answer for one time or for
the whole session.

**Read before you accept.** A model can be wrong, AmigaOS has no protection
between programs or users, and there is no undo. Keep a backup of what matters.
What the model reads is sent to the server you chose.

## Guides

The `Guides` drawer holds short notes and examples that the model reads when it
needs them, such as how to open a window or a screen in C, how to use LhA, how to search the
internet, or how to control another application through ARexx: the model looks for the
documentation of the application on your disk, whatever the application. Add your own:
the first line tells the subject. `.txt` and `.rexx` files are always offered,
`.c` files if vbcc is there, `.py` files if MicroPython is there.

## Building

GuruCode is cross-compiled with GCC 16.2 for `m68k-amigaos`, libnix, the NDK
and the AmiSSL 6.2 SDK. The `Makefile` expects it in `/opt/amiga16`. GCC 6.5
(bebbo's) works too: `make CC=/path/to/m68k-amigaos-gcc`.

```
make         builds build/GuruCode
make test    checks, on the host, the parts that do not depend on the Amiga
```

`-fno-peephole2` must stay in the `Makefile`: without it, GCC 6.5 can
produce wrong code (not checked with GCC 16).

`tests/model_tools.py` measures how well a model uses the tools:

```
python3 tests/model_tools.py --url http://127.0.0.1:8081
python3 tests/model_tools.py --url http://127.0.0.1:11434 --ollama MODEL
```

`CLAUDE.md` holds the working notes of the project, in French. GuruCode was
written with the help of Claude Code.

## License

MIT, see [LICENSE](LICENSE).
