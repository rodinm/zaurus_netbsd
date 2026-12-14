/* Deliver window coordinates from the guest's serial test on X without XTEST.
 * Each triple is x, y, action (0 move, 1 down, 2 up, 3 tap). */
#include <X11/Xlib.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    Display *d = XOpenDisplay(":0");
    if (!d || (argc - 1) % 3) return 1;
    for (int i = 1; i < argc; i += 3) {
        int a = atoi(argv[i+2]), revert;
        XEvent e = {0};
        XGetInputFocus(d, &e.xbutton.window, &revert);
        e.xbutton.root = DefaultRootWindow(d);
        e.xbutton.display = d;
        e.xbutton.same_screen = True;
        e.xbutton.x = atoi(argv[i]);
        e.xbutton.y = atoi(argv[i+1]);
        e.xbutton.button = Button1;
        if (a & 1) {
            e.type = ButtonPress;
            XSendEvent(d, e.xbutton.window, False, ButtonPressMask, &e);
        }
        if (a & 2) {
            e.type = ButtonRelease;
            XSendEvent(d, e.xbutton.window, False, ButtonReleaseMask, &e);
        }
        if (!a) {
            e.type = MotionNotify;
            e.xmotion.state = Button1Mask;
            XSendEvent(d, e.xmotion.window, False, Button1MotionMask, &e);
        }
        XSync(d, False);
        usleep(250000);
    }
    XCloseDisplay(d);
    return 0;
}
