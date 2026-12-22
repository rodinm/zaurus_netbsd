#ifndef PDA_LOCALE_UI_H
#define PDA_LOCALE_UI_H

#include <stdio.h>
#include <stdlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <string.h>

#define DESKTOP_PREFS "/var/db/pda-desktop"
static int russian, paper;
static unsigned pinned;
#define TR(en, ru) (russian ? (ru) : (en))

static inline void ui_preferences(void) {
    FILE *f = fopen(DESKTOP_PREFS, "r");
    int r, l;
    unsigned mask;
    if (!f) return;
    if (fscanf(f, "%d%d%u", &r, &l, &mask) == 3) {
        russian = !!r;
        paper = !!l;
        pinned = mask;
    }
    fclose(f);
}

/* Share the 1536-byte pda7 Cyrillic atlas for the lifetime of this X server. */
static uint8_t cyr[96][16];
static inline void ui_font(Display *d) {
    Atom cache = XInternAtom(d, "_RETTYX_PDA7_CYR_8X16_V1", False), type;
    unsigned long count, left;
    unsigned char *data = NULL;
    int format;
    if (XGetWindowProperty(d, DefaultRootWindow(d), cache, 0, sizeof(cyr)/4,
            False, XA_STRING, &type, &format, &count, &left, &data) == Success && data) {
        int valid = type == XA_STRING && format == 8 && count == sizeof(cyr) && !left;
        if (valid) memcpy(cyr, data, sizeof(cyr));
        XFree(data);
        if (valid) return;
    }
    XFontStruct *font = XLoadQueryFont(d, "pda7");
    if (!font) return;
    Pixmap pm = XCreatePixmap(d, DefaultRootWindow(d), 96*8, 16, 1);
    GC gc = XCreateGC(d, pm, 0, NULL);
    XSetForeground(d, gc, 0);
    XFillRectangle(d, pm, gc, 0, 0, 96*8, 16);
    XSetForeground(d, gc, 1);
    XSetFont(d, gc, font->fid);
    for (int i = 0; i < 96; i++) {
        XChar2b ch = {4, i};
        XDrawString16(d, pm, gc, i*8, font->ascent+1, &ch, 1);
    }
    XImage *im = XGetImage(d, pm, 0, 0, 96*8, 16, 1, ZPixmap);
    if (im) {
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 96*8; x++)
                if (XGetPixel(im, x, y)) cyr[x/8][y] |= 128 >> (x%8);
        XDestroyImage(im);
        XChangeProperty(d, DefaultRootWindow(d), cache, XA_STRING, 8,
            PropModeReplace, &cyr[0][0], sizeof(cyr));
    }
    XFreeGC(d, gc);
    XFreePixmap(d, pm);
    XFreeFont(d, font);
}

static inline int cells(const char *s) {
    int n = 0;
    while (*s) if ((*s++ & 0xc0) != 0x80) n++;
    return n;
}
#endif
