#ifndef PDA_DISPLAY_POWER_H
#define PDA_DISPLAY_POWER_H
#include <X11/Xlib.h>
#include <X11/Xatom.h>

/* Only pda_idle knows about both the lid and the idle timeout. Notify clients
 * on transitions so a dark screen needs no polling for graphics updates. */
#define PDA_DARK "_PDA_BACKLIGHT_OFF"
static inline void publish_dark(Display *d, int dark) {
    unsigned long value = dark != 0;
    XChangeProperty(d, DefaultRootWindow(d), XInternAtom(d, PDA_DARK, False),
                    XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&value, 1);
    XFlush(d);
}

struct display_power {
    Atom atom;
    int dark;
};
static inline void read_display_power(Display *d, struct display_power *p) {
    Atom type;
    int format;
    unsigned long n, after;
    unsigned char *data = NULL;
    p->dark = XGetWindowProperty(d, DefaultRootWindow(d), p->atom, 0, 1, False,
        XA_CARDINAL, &type, &format, &n, &after, &data) == Success &&
        type == XA_CARDINAL && format == 32 && n == 1 && *(unsigned long *)data != 0;
    if (data) XFree(data);
}
static inline void watch_display_power(Display *d, struct display_power *p) {
    p->atom = XInternAtom(d, PDA_DARK, False);
    XSelectInput(d, DefaultRootWindow(d), PropertyChangeMask);
    read_display_power(d, p);
}
static inline int display_changed(Display *d, struct display_power *p, XEvent *e) {
    if (e->type != PropertyNotify || e->xproperty.atom != p->atom) return 0;
    read_display_power(d, p);
    return 1;
}
#endif
