/* True colours (RGB, 24 or 32 bits) in a window, on an RTG screen: smooth gradients, images. */

/* Compile: vc rtg.c -o rtg -lmieee -lauto -lamiga

   SetAPen takes a pen number, never an RGB colour. For RGB, use WritePixelArray
   of cybergraphics.library, which Picasso96 provides too. Never write in
   BitMap->Planes yourself: it can crash the Amiga. */

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>

/* vbcc has no complete headers for this library: these three lines replace them.
   Do not include proto/cybergraphics.h, it needs a missing file. */
struct Library *CyberGfxBase;
#include <inline/cybergraphics_protos.h>
#define RECTFMT_RGB 0                       /* 3 bytes for each pixel: red, green, blue */

#define WIDTH  320
#define HEIGHT 200

static UBYTE line[WIDTH * 3];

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
    int x, y;
    BOOL done = FALSE;

    /* -lauto does not open this one */
    if (!(CyberGfxBase = OpenLibrary("cybergraphics.library", 41))) return 20;

    w = OpenWindowTags(NULL,
        WA_Title, (ULONG)"Example",
        WA_InnerWidth, WIDTH, WA_InnerHeight, HEIGHT,
        WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
        WA_Activate, TRUE, WA_SmartRefresh, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW,
        TAG_DONE);
    if (!w) {
        CloseLibrary(CyberGfxBase);
        return 20;
    }

    /* With 256 colours or less, there is no RGB: use pens, as in window.c */
    if (GetBitMapAttr(w->WScreen->RastPort.BitMap, BMA_DEPTH) <= 8) {
        CloseWindow(w);
        CloseLibrary(CyberGfxBase);
        return 20;
    }

    /* Calculate one line, then draw it. */
    for (y = 0; y < HEIGHT && !done; y++) {
        for (x = 0; x < WIDTH; x++) {
            line[x * 3]     = x * 255 / (WIDTH - 1);        /* red, 0 to 255 */
            line[x * 3 + 1] = y * 255 / (HEIGHT - 1);       /* green */
            line[x * 3 + 2] = 255 - line[x * 3];            /* blue */
        }
        /* source, its x, its y, its bytes per line, where: x, y, width, height */
        WritePixelArray(line, 0, 0, WIDTH * 3, w->RPort,
                        w->BorderLeft, w->BorderTop + y, WIDTH, 1, RECTFMT_RGB);
        done = closed(w);
    }

    while (!done) {                         /* sleep until something happens */
        WaitPort(w->UserPort);
        done = closed(w);
    }

    CloseWindow(w);
    CloseLibrary(CyberGfxBase);
    return 0;
}
