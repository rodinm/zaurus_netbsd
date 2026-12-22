#ifndef RETTYX_WINDOW_H
#define RETTYX_WINDOW_H
#include <stdlib.h>
#include <X11/Xlib.h>

/* Both RGB565 canvases and the X11 terminal use the same glyphs. */
enum { WIN_WIDTH=64, GLYPH_PLUS=0, GLYPH_MIN, GLYPH_CLOSE };
#define WIN_DARK rgb(25,45,62)
#define WIN_MINT rgb(109,228,204)
#define WIN_ORANGE rgb(255,128,24)
typedef void (*glyph_rect)(int,int,int,int);
static inline void window_glyph(int x,int y,int glyph,glyph_rect rect) {
    if (glyph==GLYPH_CLOSE) {
        for (int j=-4;j<=4;j++) {
            rect(x+j-1,y+j,3,2);
            rect(x+j-1,y-j,3,2);
        }
    } else {
        rect(x-6,y-1,12,2);
        if (glyph==GLYPH_PLUS) rect(x-1,y-6,2,12);
    }
}

/* Only the desktop sets this. A standalone client must not hide itself. */
static inline Window desktop_id(void) {
    const char *s=getenv("RETTYX_DESKTOP");
    return s ? strtoul(s,NULL,10) : None;
}
static inline void minimize_window(Display *d,Window win) {
    Window desktop=desktop_id();
    if (!desktop) return;
    XEvent e={0};
    e.xclient.type=ClientMessage;
    e.xclient.window=desktop;
    e.xclient.message_type=XInternAtom(d,"PDA_MINIMIZE",False);
    e.xclient.format=32;
    e.xclient.data.l[0]=win;
    XSendEvent(d,desktop,False,NoEventMask,&e);
    XFlush(d);
}
/* Editors handle this request in their event loop and can veto the close. */
static inline int close_requested(Display *d,Window win,const XEvent *e) {
    return e->type==ClientMessage && e->xclient.window==win &&
        e->xclient.format==32 &&
        e->xclient.message_type==XInternAtom(d,"RETTYX_CLOSE",False);
}
#endif
