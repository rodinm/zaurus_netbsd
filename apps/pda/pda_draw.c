/* Stylus sketchpad. Keep the page orientation fixed until the user exits. */
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "ui.h"

enum { TOP = 48, BOTTOM = 26, COLORS = 5 };
static const uint8_t palette[COLORS][3] = {
    {255,255,255}, {20,32,52}, {31,95,205}, {208,49,62}, {0,128,94}
};
static uint16_t ink[COLORS];
static uint8_t page[SCREEN_W * SCREEN_H], previous[sizeof(page)];
static int color = 1, thick, dirty, undoable, previous_dirty, closing;
static char note[60] = "Draw with the pen";
static Display *display;
static Window win;
static GC gc;
static XImage *image;

static void present(int x, int y, int w, int h) {
    if (portrait) {
        to_window_rect(&x, &y, &w, &h);
        turn_rect(x, y, w, h);
    }
    XPutImage(display, win, gc, image, x, y, x, y, w, h);
    XFlush(display);
}

static void controls(void) {
    const char *labels[] = {"", "", "", "", thick ? "Wide" : "Fine",
                            "Erase", "Undo", "Clear", "Save", "Back"};
    int w = ui_w / 10;
    fill_rect(0, 0, ui_w, TOP, UI_BG);
    for (int i = 0; i < 10; i++) {
        if (i < 4) {
            fill_rect(i*w+7, 8, w-14, 32, ink[i+1]);
            draw_rect(i*w+5, 6, w-10, 36, 2, color == i+1 ? UI_MINT : UI_BORDER);
        } else {
            ui_button(i*w, 0, w, TOP, labels[i], (i == 5 && !color) || (i == 4 && thick));
        }
    }
    ui_footer(ui_h - BOTTOM);
    draw_string(10, ui_h-21, closing ? "Unsaved! Back again to discard, or Save" : note,
                closing ? UI_ACCENT : UI_MINT, 1);
    draw_string(ui_w-88, ui_h-21, dirty ? "Sketch  *" : "Sketch", UI_MUTED, 1);
    present(0, 0, ui_w, TOP);
    present(0, ui_h-BOTTOM, ui_w, BOTTOM);
}

static void repaint(void) {
    for (int i = TOP*ui_w; i < (ui_h-BOTTOM)*ui_w; i++)
        ui_buf[i] = ink[page[i]];
    present(0, TOP, ui_w, ui_h-TOP-BOTTOM);
    controls();
}

static void checkpoint(void) {
    memcpy(previous, page, sizeof(page));
    previous_dirty = dirty;
    undoable = dirty = 1;
    strcpy(note, "Undo reverses the last stroke or clear");
}

/* Join sparse touch samples. Only send the affected rectangle to X. */
static void stroke(int x, int y, int tx, int ty) {
    int r = !color ? 8 : thick ? 3 : 1;
    int x0 = (x < tx ? x : tx) - r, x1 = (x > tx ? x : tx) + r;
    int y0 = (y < ty ? y : ty) - r, y1 = (y > ty ? y : ty) + r;
    if (x0 < 0) x0 = 0;
    if (y0 < TOP) y0 = TOP;
    if (x1 >= ui_w) x1 = ui_w-1;
    if (y1 >= ui_h-BOTTOM) y1 = ui_h-BOTTOM-1;
    int dx = abs(tx-x), dy = -abs(ty-y), err = dx+dy;
    for (;;) {
        for (int j = -r; j <= r; j++)
            for (int i = -r; i <= r; i++) {
                if (i*i+j*j > r*r || x+i < x0 || x+i > x1 || y+j < y0 || y+j > y1)
                    continue;
                int n = (y+j)*ui_w + x+i;
                page[n] = color;
                ui_buf[n] = ink[color];
            }
        if (x == tx && y == ty) break;
        int e = 2*err;
        if (e >= dy) { err += dy; x += x < tx ? 1 : -1; }
        if (e <= dx) { err += dx; y += y < ty ? 1 : -1; }
    }
    present(x0, y0, x1-x0+1, y1-y0+1);
}

static void little(uint8_t *p, unsigned v) {
    for (int i = 0; i < 4; i++) p[i] = v >> (8*i);
}

/* 8-bit BMP, both supported widths are multiples of four. */
static int save(void) {
    uint8_t header[54+4*COLORS] = {'B','M'};
    int h = ui_h-TOP-BOTTOM;
    little(header+2, sizeof(header)+ui_w*h);
    little(header+10, sizeof(header));
    little(header+14, 40);
    little(header+18, ui_w);
    little(header+22, h);
    header[26] = 1;
    header[28] = 8;
    little(header+46, COLORS);
    for (int i = 0; i < COLORS; i++)
        for (int j = 0; j < 3; j++)
            header[54+4*i+j] = palette[i][2-j];
    if (access("/exchange/inbox", F_OK) ||
        (mkdir("/exchange/Sketches", 0755) && errno != EEXIST)) return 0;
    char path[64];
    for (int i = 1; i <= 9999; i++) {
        snprintf(path, sizeof(path), "/exchange/Sketches/INK%04d.BMP", i);
        int fd = open(path, O_WRONLY|O_CREAT|O_EXCL, 0644);
        if (fd < 0 && errno == EEXIST) continue;
        if (fd < 0) return 0;
        FILE *f = fdopen(fd, "wb");
        if (!f) { close(fd); unlink(path); return 0; }
        int ok = fwrite(header, sizeof(header), 1, f) == 1;
        for (int y = TOP+h-1; ok && y >= TOP; y--)
            ok = fwrite(page+y*ui_w, ui_w, 1, f) == 1;
        if (fflush(f) || fsync(fd)) ok = 0;
        if (fclose(f)) ok = 0;
        if (!ok) { unlink(path); return 0; }
        snprintf(note, sizeof(note), "Saved  Sketches/INK%04d.BMP", i);
        dirty = 0;
        previous_dirty = 1;
        return 1;
    }
    return 0;
}

int main(void) {
    display = XOpenDisplay(NULL);
    if (!display) return 1;
    int screen = DefaultScreen(display);
    load_flip();
    ui_set_portrait(read_position() == POS_TABLET);
    for (int i = 0; i < COLORS; i++)
        ink[i] = rgb(palette[i][0], palette[i][1], palette[i][2]);
    XSetWindowAttributes attr = { .override_redirect = True };
    win = XCreateWindow(display, DefaultRootWindow(display), 0, 0, SCREEN_W, SCREEN_H,
                        0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect, &attr);
    XStoreName(display, win, "Sketch");
    gc = XCreateGC(display, win, 0, NULL);
    image = XCreateImage(display, DefaultVisual(display, screen), DefaultDepth(display, screen),
                         ZPixmap, 0, (char *)fb, SCREEN_W, SCREEN_H, 16, 0);
    if (!image || image->bits_per_pixel != 16) return 1;
    XSelectInput(display, win, ExposureMask|KeyPressMask|ButtonPressMask|
                 ButtonReleaseMask|Button1MotionMask);
    XMapRaised(display, win);
    XSetInputFocus(display, win, RevertToParent, CurrentTime);
    int down = 0, px = 0, py = 0;
    for (;;) {
        XEvent e;
        XNextEvent(display, &e);
        int action = -1;
        if (e.type == Expose) { repaint(); continue; }
        if (e.type == KeyPress) {
            KeySym k = XLookupKeysym(&e.xkey, 0);
            if (k >= XK_1 && k <= XK_4) action = k-XK_1;
            else if (k == XK_w) action = 4;
            else if (k == XK_e) action = 5;
            else if (k == XK_u) action = 6;
            else if (k == XK_c) action = 7;
            else if (k == XK_s) action = 8;
            else if (k == XK_q || k == XK_Escape) action = 9;
            else continue;
        } else {
            int motion = e.type == MotionNotify;
            if (!motion && e.xbutton.button != Button1) continue;
            int x = motion ? e.xmotion.x : e.xbutton.x;
            int y = motion ? e.xmotion.y : e.xbutton.y;
            if (portrait) to_portrait(x, y, &x, &y);
            if (x < 0 || x >= ui_w || y < 0 || y >= ui_h-BOTTOM) { down = 0; continue; }
            if (y < TOP) {
                down = 0;
                if (e.type != ButtonPress) continue;
                action = x/(ui_w/10);
            } else {
                if (e.type == ButtonPress) {
                    closing = 0;
                    checkpoint();
                    controls();
                    down = 1; px = x; py = y;
                }
                if (down) stroke(px, py, x, y);
                px = x; py = y;
                if (e.type == ButtonRelease) down = 0;
                continue;
            }
        }
        down = 0;
        if (action != 9) closing = 0;
        if (action < 4) color = action+1;
        else if (action == 4) thick = !thick;
        else if (action == 5) color = 0;
        else if (action == 6 && undoable) {
            memcpy(page, previous, sizeof(page));
            dirty = previous_dirty; undoable = 0;
            strcpy(note, "Undone");
            repaint();
        } else if (action == 7) {
            checkpoint();
            memset(page, 0, sizeof(page));
            repaint();
        } else if (action == 8) {
            if (!save()) strcpy(note, "Save failed. Check CF space");
        } else if (action == 9) {
            if (!dirty || closing) break;
            closing = 1;
        }
        controls();
    }
    XCloseDisplay(display);
    return 0;
}
