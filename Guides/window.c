/* Open a window (Intuition) with a close gadget, draw in it, use colours. */

/* Compile: vc window.c -o window -lmieee -lauto -lamiga */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>

#define WIDTH  320
#define HEIGHT 200
#define COLOURS 16

/* TRUE when the user has clicked on the close gadget. */
static BOOL closed(struct Window *w)
{
    struct IntuiMessage *m;
    BOOL done = FALSE;

    while ((m = (struct IntuiMessage *)GetMsg(w->UserPort))) {
        if (m->Class == IDCMP_CLOSEWINDOW) done = TRUE;
        ReplyMsg((struct Message *)m);
    }
    return done;
}

int main(void)
{
    struct Window *w;
    struct ColorMap *cm;
    LONG pen[COLOURS];
    int x, y, i;
    BOOL done = FALSE;

    /* InnerWidth and InnerHeight: size of the drawing area, without borders */
    w = OpenWindowTags(NULL,
        WA_Title, (ULONG)"Example",
        WA_InnerWidth, WIDTH, WA_InnerHeight, HEIGHT,
        WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
        WA_Activate, TRUE, WA_SmartRefresh, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW,
        TAG_DONE);
    if (!w) return 20;

    /* Ask the screen for colours: red, green, blue, each on 32 bits */
    cm = w->WScreen->ViewPort.ColorMap;
    for (i = 0; i < COLOURS; i++)
        pen[i] = ObtainBestPen(cm, i * 0x11111111UL, 0x40000000UL,
                               (15 - i) * 0x11111111UL, TAG_DONE);

    /* Draw. The area starts at BorderLeft, BorderTop. During a long drawing,
       check the close gadget at each line. */
    for (y = 0; y < HEIGHT && !done; y++) {
        for (x = 0; x < WIDTH; x++) {
            SetAPen(w->RPort, pen[(x + y) / 8 % COLOURS]);
            WritePixel(w->RPort, w->BorderLeft + x, w->BorderTop + y);
        }
        done = closed(w);
    }

    while (!done) {                         /* sleep until something happens */
        WaitPort(w->UserPort);
        done = closed(w);
    }

    for (i = 0; i < COLOURS; i++)
        if (pen[i] >= 0) ReleasePen(cm, pen[i]);
    CloseWindow(w);
    return 0;
}
