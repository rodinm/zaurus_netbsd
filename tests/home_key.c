/* Exercise window controls with a synthetic stylus tap on the focused window. */
#include <X11/Xlib.h>
#include <stdio.h>
#include "../apps/pda/display_power.h"
#include <string.h>

int main(int argc, char **argv) {
    Display *d=XOpenDisplay(NULL);
    Window w;
    int revert;
    if (!d || argc!=2) return 1;
    XGetInputFocus(d,&w,&revert);
    if (!strcmp(argv[1],"white")) {
        GC gc=DefaultGC(d,DefaultScreen(d));
        XSetForeground(d,gc,WhitePixel(d,DefaultScreen(d)));
        XFillRectangle(d,w,gc,0,0,640,480);
    } else if (!strcmp(argv[1],"wake")) {
        publish_dark(d,0);
    } else if (strcmp(argv[1],"focus")) {
        XEvent e={0};
        e.xbutton.type=ButtonPress;
        e.xbutton.window=w;
        e.xbutton.button=Button1;
        e.xbutton.x=!strcmp(argv[1],"tap")?544:608;
        e.xbutton.y=22;
        if (!strcmp(argv[1],"card")) {
            e.xbutton.x=165;
            e.xbutton.y=80;
        }
        if (sscanf(argv[1],"%d,%d",&e.xbutton.x,&e.xbutton.y)==2) {
            XSendEvent(d,w,False,ButtonPressMask,&e);
            e.xbutton.type=ButtonRelease;
            XSendEvent(d,w,False,ButtonReleaseMask,&e);
        } else XSendEvent(d,w,False,ButtonPressMask,&e);
    }
    printf("focus=%lu\n",w);
    XCloseDisplay(d);
    return 0;
}
