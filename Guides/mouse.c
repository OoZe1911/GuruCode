/* Follow the mouse in a window: buttons, movements, a frame drawn with the left button. */

/* Compile: vc mouse.c -o mouse -lmieee -lauto -lamiga */
#include <stdio.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>

/* In COMPLEMENT mode, drawing the same frame again erases it: the picture below
   comes back. For a frame of a given colour, keep the pixels below it with
   ReadPixel before drawing, and put them back with WritePixel. Colour 1 is black,
   colour 2 is white. */
static void draw_frame(struct RastPort *rp, int x1, int y1, int x2, int y2)
{
    SetDrMd(rp, COMPLEMENT);
    Move(rp, x1, y1);
    Draw(rp, x2, y1);
    Draw(rp, x2, y2);
    Draw(rp, x1, y2);
    Draw(rp, x1, y1);
    SetDrMd(rp, JAM1);                      /* back to normal drawing */
}

/* Keeps the mouse position inside the borders of the window. */
static int limit(int n, int min, int max)
{
    return n < min ? min : n > max ? max : n;
}

int main(void)
{
    struct Window *w;
    struct IntuiMessage *m;
    BOOL quit = FALSE, dragging = FALSE;
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;

    w = OpenWindowTags(NULL,
        WA_Title, (ULONG)"Draw frames", WA_Width, 320, WA_Height, 200,
        WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
        WA_Activate, TRUE,
        /* Without WA_ReportMouse, IDCMP_MOUSEMOVE never arrives. */
        WA_ReportMouse, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE,
        TAG_DONE);
    if (!w) return 20;

    while (!quit) {
        WaitPort(w->UserPort);
        while ((m = (struct IntuiMessage *)GetMsg(w->UserPort))) {
            ULONG class = m->Class;         /* read all this before ReplyMsg */
            UWORD code = m->Code;
            int x = limit(m->MouseX, w->BorderLeft, w->Width - w->BorderRight - 1);
            int y = limit(m->MouseY, w->BorderTop, w->Height - w->BorderBottom - 1);

            ReplyMsg((struct Message *)m);
            if (class == IDCMP_CLOSEWINDOW) quit = TRUE;
            else if (class == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                dragging = TRUE;            /* left button pressed */
                x1 = x2 = x;
                y1 = y2 = y;
                draw_frame(w->RPort, x1, y1, x2, y2);
            } else if (class == IDCMP_MOUSEMOVE && dragging) {
                draw_frame(w->RPort, x1, y1, x2, y2);       /* erase the old one */
                x2 = x;
                y2 = y;
                draw_frame(w->RPort, x1, y1, x2, y2);
            } else if (class == IDCMP_MOUSEBUTTONS && code == SELECTUP && dragging) {
                dragging = FALSE;           /* left button released */
                draw_frame(w->RPort, x1, y1, x2, y2);
                printf("From %d,%d to %d,%d\n", x1, y1, x2, y2);
            }
        }
    }
    CloseWindow(w);
    return 0;
}
