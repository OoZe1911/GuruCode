/* What the user types. The console edits the line, with its history, and clears
   it with Ctrl-X. It knows nothing of Esc, so an input handler turns Esc into
   Ctrl-X, for our window only; also for what is typed before we read it. */
#include <exec/interrupts.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/dosextens.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "common.h"
#include "typed.h"

#define TYPED_STYLE "\x9B" "32m"

#define ESC_KEY 0x45
#define X_KEY 0x32                          /* the same place on QWERTY, AZERTY and QWERTZ */

static struct IntuitionBase *intuition;
static struct Window *volatile window;      /* of our console */
static struct MsgPort *port;
static struct IOStdReq *request;
static BOOL installed;

/* Runs in the task of input.device. */
static struct InputEvent *handle_input(register struct InputEvent *list __asm("a0"))
{
    struct Window *w = window;
    struct InputEvent *e;

    if (w && intuition->ActiveWindow == w)
        for (e = list; e; e = e->ie_NextEvent)
            if (e->ie_Class == IECLASS_RAWKEY && (e->ie_Code & ~IECODE_UP_PREFIX) == ESC_KEY) {
                e->ie_Code = (e->ie_Code & IECODE_UP_PREFIX) | X_KEY;
                e->ie_Qualifier |= IEQUALIFIER_CONTROL;
            }
    return list;
}

/* After the commodities (53), before Intuition (50). */
static struct Interrupt handler = {
    { NULL, NULL, NT_INTERRUPT, 51, "GuruCode" }, NULL, (void (*)())handle_input
};

static BOOL send(UWORD command)
{
    request->io_Command = command;
    request->io_Data = &handler;
    return DoIO((struct IORequest *)request) == 0;
}

void typed_open(void)
{
    if (IsInteractive(Input())
        && (intuition = (struct IntuitionBase *)OpenLibrary("intuition.library", 37))
        && (port = CreateMsgPort())
        && (request = (struct IOStdReq *)CreateIORequest(port, sizeof *request))) {
        if (!OpenDevice("input.device", 0, (struct IORequest *)request, 0)) {
            if (!(installed = send(IND_ADDHANDLER))) CloseDevice((struct IORequest *)request);
        }
    }
}

void typed_close(void)
{
    if (installed) {
        send(IND_REMHANDLER);
        CloseDevice((struct IORequest *)request);
        installed = FALSE;
    }
    DeleteIORequest((struct IORequest *)request);   /* these two accept NULL */
    DeleteMsgPort(port);
    if (intuition) CloseLibrary((struct Library *)intuition);
    request = NULL;
    port = NULL;
    intuition = NULL;
}

/* The window of our console. It is only compared, never used: it may close. */
static struct Window *console_window(void)
{
    static struct InfoData info __attribute__((aligned(4)));
    struct MsgPort *console_port = ((struct FileHandle *)BADDR(Input()))->fh_Type;

    if (!console_port || !DoPkt(console_port, ACTION_DISK_INFO, MKBADDR(&info), 0, 0, 0, 0))
        return NULL;
    /* Without this, AmigaOS 3.2 could no longer iconify the window. */
    DoPkt(console_port, ACTION_UNDISK_INFO, 0, 0, 0, 0, 0);
    return (struct Window *)info.id_VolumeNode;
}

BOOL read_typed(const char *mark, char *line, LONG size)
{
    BOOL read;

    print_escape(TYPED_STYLE);
    print(mark);
    Flush(Output());
    if (installed) window = console_window();   /* a new one if it was iconified */
    read = FGets(Input(), (STRPTR)line, size - 1) != NULL;
    print_escape(PLAIN_STYLE);
    return read;
}
