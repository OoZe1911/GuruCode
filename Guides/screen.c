/* Open a screen (Intuition) with its own palette of 256 colours, and menus (GadTools). */

/* Compile: vc screen.c -o screen -lmieee -lauto -lamiga */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>
#include <graphics/modeid.h>

#define WIDTH   320
#define HEIGHT  256
/* Never change colours 0 to 19: 0 to 3 draw the menus, 17 to 19 the mouse pointer.
   They can be used in the drawing: 1 is black, 2 is white. */
#define FIRST   20
#define COLOURS (256 - FIRST)       /* the drawing uses FIRST to 255 */

/* One list for all the menus, with a single NM_END. */
static struct NewMenu menu_list[] = {
    { NM_TITLE, "Project", NULL, 0, 0, NULL },      /* menu 0 */
    { NM_ITEM,  "Quit",    "Q",  0, 0, NULL },      /* item 0 */
    { NM_TITLE, "Colours", NULL, 0, 0, NULL },      /* menu 1 */
    { NM_ITEM,  "Grey",    NULL, 0, 0, NULL },      /* item 0 */
    { NM_ITEM,  "Green",   NULL, 0, 0, NULL },      /* item 1 */
    { NM_END,   NULL,      NULL, 0, 0, NULL }
};

/* Changes the palette: the pixels already drawn change colour at once. */
static void set_palette(struct Screen *s, int choice)
{
    static ULONG table[1 + COLOURS * 3 + 1];
    ULONG *t = table;
    int i;

    *t++ = (ULONG)COLOURS << 16 | FIRST;    /* how many, from which one */
    for (i = 0; i < COLOURS; i++) {
        /* 0 to 255, then on the 32 bits that LoadRGB32 wants */
        ULONG light = i * 255UL / (COLOURS - 1) * 0x01010101UL;

        *t++ = choice == 0 ? light : 0;     /* red */
        *t++ = light;                       /* green */
        *t++ = choice == 0 ? light : 0;     /* blue */
    }
    *t = 0;                                 /* end */
    LoadRGB32(&s->ViewPort, table);
}

/* Answers the messages received. TRUE to quit. */
static BOOL handle_messages(struct Screen *s, struct Window *w, struct Menu *menus)
{
    struct IntuiMessage *m;
    BOOL quit = FALSE;

    while ((m = (struct IntuiMessage *)GetMsg(w->UserPort))) {
        ULONG class = m->Class;
        UWORD code = m->Code;               /* read it before ReplyMsg */

        ReplyMsg((struct Message *)m);
        if (class != IDCMP_MENUPICK) continue;
        while (code != MENUNULL) {          /* several items can be picked at once */
            struct MenuItem *item = ItemAddress(menus, code);

            if (MENUNUM(code) == 0 && ITEMNUM(code) == 0) quit = TRUE;
            if (MENUNUM(code) == 1) set_palette(s, ITEMNUM(code));
            code = item->NextSelect;
        }
    }
    return quit;
}

int main(void)
{
    struct Screen *s = NULL;
    struct Window *w = NULL;
    struct Menu *menus = NULL;
    APTR vi = NULL;
    BOOL quit = FALSE;
    int x, y, top, height, result = 20;

    /* A mode of this size with 256 colours, AGA or graphics card */
    ULONG mode = BestModeID(BIDTAG_NominalWidth, WIDTH, BIDTAG_NominalHeight, HEIGHT,
                            BIDTAG_Depth, 8, TAG_DONE);

    if (mode == INVALID_ID) return 20;
    s = OpenScreenTags(NULL,
        SA_DisplayID, mode, SA_Width, WIDTH, SA_Height, HEIGHT, SA_Depth, 8,
        SA_Title, (ULONG)"Example",
        TAG_DONE);
    if (!s) return 20;
    set_palette(s, 0);

    /* Always leave the title bar of the screen visible: its depth gadget is how the
       user goes to the other screens. The drawing begins just below. */
    top = s->BarHeight + 1;
    height = s->Height - top;

    /* Menus and messages need a window: this one fills the rest, unseen. */
    w = OpenWindowTags(NULL,
        WA_CustomScreen, (ULONG)s,
        WA_Left, 0, WA_Top, top, WA_Width, WIDTH, WA_Height, height,
        WA_Backdrop, TRUE, WA_Borderless, TRUE, WA_Activate, TRUE,
        WA_NewLookMenus, TRUE, WA_IDCMP, IDCMP_MENUPICK,
        TAG_DONE);
    vi = GetVisualInfo(s, TAG_DONE);
    menus = CreateMenus(menu_list, TAG_DONE);

    if (w && vi && menus && LayoutMenus(menus, vi, GTMN_NewLookMenus, TRUE, TAG_DONE)
        && SetMenuStrip(w, menus)) {
        result = 0;
        /* During a long drawing, answer the messages at each line. */
        for (y = 0; y < height && !quit; y++) {
            for (x = 0; x < WIDTH; x++) {
                SetAPen(w->RPort, FIRST + (x + y) % COLOURS);
                WritePixel(w->RPort, x, y);
            }
            quit = handle_messages(s, w, menus);
        }
        while (!quit) {                     /* sleep until something happens */
            WaitPort(w->UserPort);
            quit = handle_messages(s, w, menus);
        }
        ClearMenuStrip(w);
    }

    /* Free everything, in this order. */
    if (w) CloseWindow(w);
    if (menus) FreeMenus(menus);
    if (vi) FreeVisualInfo(vi);
    CloseScreen(s);
    return result;
}
