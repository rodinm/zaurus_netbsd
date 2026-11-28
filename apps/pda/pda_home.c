/*
 * Sharp Zaurus SL-C860 PDA Home Dashboard for NetBSD 10.2
 * Touch & keyboard friendly desktop (640x480 RGB565): six cards in a 3x2 grid
 * (games, files, terminal, audio, settings, power off) and a status line with
 * the time, battery, A/C and volume, read every 2 s.
 *
 * The SETTINGS card has -/+ buttons for the volume (mixer outputs.speaker) and
 * the backlight (wsdisplay brightness) for the stylus; on the keyboard the
 * kernel handles Fn+1/Fn+2 (volume) and Fn+3/Fn+4 (brightness) everywhere.
 * Key 5 or a tap elsewhere on the card opens pda_settings (date and time,
 * time zone, when the screen dims and goes off, power off).
 *
 * Folded with the screen up (tablet, sysctl hw.zkbd.position 2) the cards
 * are 2x3 on a 480x640 portrait canvas, turned by 90 degrees into the
 * window: X and the W100 stay 640x480, so nothing restarts and games are
 * not affected. The keys beside the screen: jog up/down (Up/Down in X)
 * choose, OK (Right) opens. Which way the picture is turned depends on how
 * the Zaurus is held; the 180 button turns it round (kept in ~/.pda_portrait).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/audioio.h>
#include <dev/apm/apmbios.h>
#include <dev/apm/apmio.h>
#include <dev/wscons/wsconsio.h>
#include <time.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "ui.h"
#include "pda_dev.h"

static Display *g_dpy = NULL;
static Window g_win = 0;
static GC g_gc = NULL;
static XImage *g_ximg = NULL;

/* 6 cards, 3x2 in landscape, 2x3 in portrait (positions from layout()) */
#define CARD_W 190
#define CARD_H 170
#define CARD_W_PORTRAIT 217
#define N_CARDS 6
#define SETTINGS_CARD 4

typedef struct {
    int x, y, w, h;
    const char *num;
    const char *title;
    const char *desc;
    const char *sub;
    uint16_t accent_col;
} Card;

static Card cards[N_CARDS] = {
    { 0, 0, 0, 0, "[1]", "GAMES", "Doom, Fallout, NES", "Saves: /games/saves", 0 },
    { 0, 0, 0, 0, "[2]", "FILES", "nnn file manager", "? help, q quit", 0 },
    { 0, 0, 0, 0, "[3]", "TERMINAL", "Root shell (xterm)", "exit closes it", 0 },
    { 0, 0, 0, 0, "[4]", "AUDIO & MEDIA", "Music and chiptunes", "WAV/MP3 player", 0 },
    { 0, 0, 0, 0, "[5]", "SETTINGS", "", "", 0 },
    { 0, 0, 0, 0, "[6]", "POWER OFF", "Safe shutdown", "Or hold power 1 s", 0 },
};

static int selected = 0;

/* ---- portrait (tablet position, canvas and turning in ui.h) ---- */

/* the 180 button in the portrait bottom bar */
#define FLIP_W 88
#define FLIP_H 26
#define FLIP_X (PW - 16 - FLIP_W)
#define FLIP_Y (PH - 31)

static void layout(void) {
    for (int i = 0; i < N_CARDS; i++) {
        Card *c = &cards[i];
        if (portrait) {
            c->x = 16 + (i % 2) * (CARD_W_PORTRAIT + 14);
            c->y = 58 + (i / 2) * (CARD_H + 12);
            c->w = CARD_W_PORTRAIT;
        } else {
            c->x = 20 + (i % 3) * (CARD_W + 15);
            c->y = 60 + (i / 3) * (CARD_H + 15);
            c->w = CARD_W;
        }
        c->h = CARD_H;
    }
}

static void set_portrait(int on) {
    ui_set_portrait(on);
    layout();
}

/* 1 if the desktop has to turn (folded or opened since it was drawn). The
 * start and every turn go to pdagui.log with the time since boot and the
 * hinge switches' reading at that moment (hw.zkbd.hinge, -1 without). */
static int check_position(int start) {
    int pos = read_position(), on = pos == POS_TABLET, hinge = -1;
    size_t len = sizeof(hinge);
    struct timespec ts;

    if (on == portrait && !start)
        return 0;
    sysctlbyname("hw.zkbd.hinge", &hinge, &len, NULL, 0);
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(stderr, "pda_home: %lld.%ld s: position %d, hinge %d: %s\n",
            (long long)ts.tv_sec, ts.tv_nsec / 100000000, pos, hinge,
            on ? "tablet, portrait" : "landscape");
    set_portrait(on);
    return 1;
}

/* ---- time, battery, A/C, volume, backlight ---- */

typedef struct {
    int min;            /* minute of the day, for the clock */
    int batt;           /* %, -1 unknown */
    int ac;             /* 1 on, 0 off, -1 unknown */
    int chg;            /* SL-C860 charger (hw.zapm.charge): -1 error, 0 off,
                           1 charging, 2 full; -2 unknown */
    int vol;            /* 0..255, -1 no mixer */
    int light, light_min, light_max;   /* -1 unknown */
} PdaStatus;     /* not "Status": an Xlib macro */

static PdaStatus st;

/* delta 0: read the volume into st.vol; else change it by delta */
static void volume(int delta) {
    st.vol = pda_volume(delta);
}

/* delta 0: read the backlight brightness; else change it by delta steps */
static void light(int delta) {
    st.light = pda_light(delta, &st.light_min, &st.light_max);
}

/* The time zone of /etc/localtime (pda_settings changes it) by name in TZ:
 * without TZ the C library reads /etc/localtime only once. */
static void read_zone(void) {
    static const char zi[] = "/usr/share/zoneinfo/";
    char link[256];
    ssize_t n = readlink("/etc/localtime", link, sizeof(link) - 1);

    if (n > 0) {
        link[n] = '\0';
        if (strncmp(link, zi, sizeof(zi) - 1) == 0) {
            setenv("TZ", link + sizeof(zi) - 1, 1);
            tzset();
            return;
        }
    }
    unsetenv("TZ");
    tzset();
}

static void read_status(void) {
    struct apm_power_info pi;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    size_t len;
    int fd;

    st.min = tm->tm_hour * 60 + tm->tm_min;
    st.batt = st.ac = -1;
    if ((fd = open("/dev/apm", O_RDONLY)) >= 0) {
        memset(&pi, 0, sizeof(pi));
        if (ioctl(fd, APM_IOC_GETPOWER, &pi) == 0) {
            if (pi.battery_life <= 100)
                st.batt = pi.battery_life;
            if (pi.ac_state == APM_AC_ON || pi.ac_state == APM_AC_OFF)
                st.ac = pi.ac_state == APM_AC_ON;
        }
        close(fd);
    }
    len = sizeof(st.chg);
    if (sysctlbyname("hw.zapm.charge", &st.chg, &len, NULL, 0) == -1)
        st.chg = -2;
    volume(0);
    light(0);
}

/* ", charging", ", A/C" ... after the battery level */
static const char *power_text(void) {
    if (st.ac != 1)
        return "";
    switch (st.chg) {
    case 1:  return ", charging";
    case 2:  return ", full";
    case -1: return ", error";
    default: return ", A/C";
    }
}

static void status_text(char *buf, size_t len) {
    char b[16] = "--", v[16] = "--";

    if (st.batt >= 0) snprintf(b, sizeof(b), "%d%%", st.batt);
    if (st.vol >= 0) snprintf(v, sizeof(v), "%d%%", st.vol * 100 / 255);
    snprintf(buf, len, "%02d:%02d  Bat %s%s  Vol %s", st.min / 60, st.min % 60, b,
        st.ac != 1 ? "" : st.chg == 1 ? " chg" : " AC", v);
}

/* SETTINGS card: -/+ buttons of the volume (row 0) and backlight (row 1) */
#define ROW_Y(c, r) ((c)->y + 86 + (r) * 46)
#define BTN 26

static void draw_level(const Card *c, int row, const char *label, int val, int lo, int hi,
                       uint16_t fg, uint16_t dim) {
    int y = ROW_Y(c, row), bx = c->x + 12 + BTN + 6, bw = c->w - 24 - 2 * (BTN + 6);

    draw_string(c->x + 12, y - 20, label, dim, 1);
    draw_rect(c->x + 12, y, BTN, BTN, 1, fg);
    draw_string(c->x + 12 + 9, y + 5, "-", fg, 1);
    draw_rect(c->x + c->w - 12 - BTN, y, BTN, BTN, 1, fg);
    draw_string(c->x + c->w - 12 - BTN + 9, y + 5, "+", fg, 1);
    draw_rect(bx, y + 4, bw, BTN - 8, 1, dim);
    if (val >= lo && hi > lo)
        fill_rect(bx + 2, y + 6, (bw - 4) * (val - lo) / (hi - lo), BTN - 12, fg);
}

/* -1 / +1 for a tap on a -/+ button of the SETTINGS card, row in *row; 0 otherwise */
static int status_button(int x, int y, int *row) {
    const Card *c = &cards[SETTINGS_CARD];

    for (int r = 0; r < 2; r++) {
        if (y < ROW_Y(c, r) || y >= ROW_Y(c, r) + BTN)
            continue;
        *row = r;
        if (x >= c->x + 12 && x < c->x + 12 + BTN)
            return -1;
        if (x >= c->x + c->w - 12 - BTN && x < c->x + c->w - 12)
            return 1;
    }
    return 0;
}

static void render_dashboard(void) {
    /* Palette */
    uint16_t c_bg      = rgb(15, 23, 42);    /* Slate-900 */
    uint16_t c_card_bg = rgb(30, 41, 59);    /* Slate-800 */
    uint16_t c_card_sel= rgb(45, 60, 85);    /* Lighter slate for selected */
    uint16_t c_border  = rgb(51, 65, 85);    /* Slate-700 */
    uint16_t c_text    = rgb(248, 250, 252); /* Bright white */
    uint16_t c_dim     = rgb(148, 163, 184); /* Dim text */
    char buf[48];

    cards[0].accent_col = rgb(249, 115, 22);  /* Vibrant Orange */
    cards[1].accent_col = rgb(234, 179, 8);   /* Amber */
    cards[2].accent_col = rgb(56, 189, 248);  /* Cyan */
    cards[3].accent_col = rgb(16, 185, 129);  /* Emerald */
    cards[4].accent_col = rgb(167, 139, 250); /* Violet */
    cards[5].accent_col = rgb(244, 63, 94);   /* Rose Red */

    /* 1. Background */
    fill_rect(0, 0, ui_w, ui_h, c_bg);

    /* 2. Top Header (portrait: no room for the system line) */
    fill_rect(0, 0, ui_w, 46, rgb(20, 28, 48));
    fill_rect(16, 10, 180, 26, rgb(194, 65, 12)); /* Orange Badge */
    draw_string(24, 15, "SHARP ZAURUS SL-C860", rgb(255, 255, 255), 1);

    if (!portrait) {
        draw_string(210, 12, "NetBSD 10.2", rgb(56, 189, 248), 1);
        draw_string(210, 26, "XScale PXA255 / 64MB", c_dim, 1);
    }

    status_text(buf, sizeof(buf));
    draw_string(ui_w - 16 - 8 * (int)strlen(buf), 15, buf, rgb(16, 185, 129), 1);
    fill_rect(0, 46, ui_w, 2, rgb(30, 41, 59));

    /* 3. Cards */
    for (int i = 0; i < N_CARDS; i++) {
        Card *c = &cards[i];
        int is_sel = (i == selected);

        fill_rect(c->x, c->y, c->w, c->h, is_sel ? c_card_sel : c_card_bg);
        fill_rect(c->x, c->y, c->w, 6, is_sel ? c->accent_col : rgb(70, 85, 110));
        draw_rect(c->x, c->y, c->w, c->h, is_sel ? 2 : 1, is_sel ? c->accent_col : c_border);

        /* number tag and title */
        fill_rect(c->x + 12, c->y + 16, 32, 20, is_sel ? c->accent_col : rgb(51, 65, 85));
        draw_string(c->x + 16, c->y + 18, c->num, is_sel ? rgb(0, 0, 0) : c_text, 1);
        draw_string(c->x + 54, c->y + 18, c->title, is_sel ? rgb(255, 255, 255) : rgb(226, 232, 240), 1);

        if (i == SETTINGS_CARD) {
            if (st.batt >= 0)
                snprintf(buf, sizeof(buf), "Battery %d%%%s", st.batt, power_text());
            else
                snprintf(buf, sizeof(buf), "Battery: no data");
            draw_string(c->x + 12, c->y + 44, buf, c_text, 1);
            draw_level(c, 0, "Volume", st.vol, 0, 255, c->accent_col, c_dim);
            draw_level(c, 1, "Light", st.light, st.light_min, st.light_max, c->accent_col, c_dim);
            continue;
        }

        draw_string(c->x + 12, c->y + 56, c->desc, c_text, 1);
        draw_string(c->x + 12, c->y + 80, c->sub, c_dim, 1);

        /* Action indicator (portrait: the OK key beside the screen) */
        if (is_sel) {
            fill_rect(c->x + 12, c->y + c->h - 36, c->w - 24, 22, c->accent_col);
            draw_string(c->x + 26, c->y + c->h - 33, portrait ? ">>  OK / TAP  <<" : ">> ENTER / TAP <<",
                        rgb(0, 0, 0), 1);
        } else {
            draw_rect(c->x + 12, c->y + c->h - 36, c->w - 24, 22, 1, rgb(70, 85, 110));
            if (portrait)
                snprintf(buf, sizeof(buf), "Tap to open");
            else
                snprintf(buf, sizeof(buf), "Key %c or tap", c->num[1]);
            draw_string(c->x + 18, c->y + c->h - 33, buf, c_dim, 1);
        }
    }

    /* 4. Bottom Navigation Bar */
    fill_rect(0, ui_h - 35, ui_w, 35, rgb(20, 28, 48));
    fill_rect(0, ui_h - 36, ui_w, 1, rgb(51, 65, 85));
    if (portrait) {
        draw_string(16, ui_h - 25, "Jog: choose  OK: open", rgb(56, 189, 248), 1);
        draw_rect(FLIP_X, FLIP_Y, FLIP_W, FLIP_H, 1, rgb(56, 189, 248));
        draw_string(FLIP_X + 12, FLIP_Y + 5, "TURN 180", rgb(56, 189, 248), 1);
    } else {
        draw_string(16, ui_h - 25, "[1-6] Open  Fn+1/2 Volume  Fn+3/4 Light  Power key: screen off",
                    rgb(56, 189, 248), 1);
    }
}

/* draw and show a rectangle of the canvas (in portrait turned into the window) */
static void show(int x, int y, int w, int h) {
    render_dashboard();
    if (portrait) {
        to_window_rect(&x, &y, &w, &h);
        turn_rect(x, y, w, h);
    }
    XPutImage(g_dpy, g_win, g_gc, g_ximg, x, y, x, y, w, h);
    XFlush(g_dpy);
}

static void launch_app(int action) {
    pid_t pid;

    pid = fork();
    if (pid == 0) {
        if (action == 0) {
            /* Game catalog: Doom, NES ROMs from /games/roms */
            execl("/usr/bin/pda_games", "pda_games", (char *)NULL);
        } else if (action == 1) {
            /* File manager: bookmarks with b, then the letter */
            setenv("NNN_BMS", "g:/games;r:/games/roms;s:/games/saves;e:/exchange;h:/root", 1);
            execlp("xterm", "xterm", "-fn", "8x16", "-geometry", "80x28+0+0", "-title", "Files",
                   "-bg", "black", "-fg", "white", "-e", "/usr/pkg/bin/nnn", "/games", NULL);
        } else if (action == 2) {
            execlp("xterm", "xterm", "-fn", "8x16", "-geometry", "80x28+0+0", "-title", "Zaurus Shell",
                   "-bg", "black", "-fg", "white", NULL);
        } else if (action == 3) {
            execlp("xterm", "xterm", "-fn", "8x16", "-geometry", "80x28+0+0", "-title", "Audio & Media",
                   "-bg", "black", "-fg", "white", "-e", "sh", "/usr/bin/media_menu.sh", NULL);
        } else if (action == SETTINGS_CARD) {
            execl("/usr/bin/pda_settings", "pda_settings", (char *)NULL);
        } else if (action == 5) {
            system("/sbin/shutdown -p now");  /* runs rc stop scripts: logs to the FAT */
            exit(0);
        }
        exit(1);
    } else if (pid > 0) {
        if (g_dpy && g_win) {
            XUnmapWindow(g_dpy, g_win);
            XFlush(g_dpy);
        }
        int status;
        waitpid(pid, &status, 0);
        if (g_dpy && g_win && g_gc && g_ximg) {
            XMapWindow(g_dpy, g_win);
            XRaiseWindow(g_dpy, g_win);
            XSetInputFocus(g_dpy, g_win, 2 /* RevertToParent */, 0 /* CurrentTime */);
            read_zone();                /* changed in pda_settings */
            read_status();
            check_position(0);          /* folded or opened meanwhile */
            show(0, 0, ui_w, ui_h);
        }
    }
}

/* boot measurement (apps/boottime): the desktop is on the screen */
static void boot_mark(void) {
    struct timespec ts;
    FILE *f = fopen("/var/run/boottime.txt", "a");
    if (!f) return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(f, "%lld.%03ld pda_home drawn\n", (long long)ts.tv_sec, ts.tv_nsec / 1000000);
    fclose(f);
}

static int card_at(int x, int y) {
    for (int i = 0; i < N_CARDS; i++)
        if (x >= cards[i].x && x < cards[i].x + cards[i].w &&
            y >= cards[i].y && y < cards[i].y + cards[i].h)
            return i;
    return -1;
}

int main(void) {
    char *disp_env = getenv("DISPLAY");
    if (!disp_env || !*disp_env) {
        fprintf(stderr, "Error: DISPLAY environment variable not set. Run startx first.\n");
        return 1;
    }

    /* Retry connecting to X11 in case the display server is finishing startup */
    for (int retry = 0; retry < 15; retry++) {
        g_dpy = XOpenDisplay(NULL);
        if (g_dpy) break;
        usleep(200000);
    }
    if (!g_dpy) {
        fprintf(stderr, "Error: Cannot open X11 display. Run startx first.\n");
        return 1;
    }

    int scr = XDefaultScreen(g_dpy);
    Window root = XDefaultRootWindow(g_dpy);
    Visual *vis = XDefaultVisual(g_dpy, scr);
    int depth = XDefaultDepth(g_dpy, scr);

    g_win = XCreateSimpleWindow(g_dpy, root, 0, 0, SCREEN_W, SCREEN_H, 0,
                                XBlackPixel(g_dpy, scr), XBlackPixel(g_dpy, scr));

    XStoreName(g_dpy, g_win, "pda_home");
    XClassHint class_hint = { "pda_home", "pda_home" };
    XSetClassHint(g_dpy, g_win, &class_hint);

    XSizeHints size_hints;
    memset(&size_hints, 0, sizeof(size_hints));
    size_hints.flags = 0x0c; /* PPosition | PSize */
    size_hints.x = 0;
    size_hints.y = 0;
    size_hints.width = SCREEN_W;
    size_hints.height = SCREEN_H;
    XSetWMNormalHints(g_dpy, g_win, &size_hints);

    /* Tell window manager to not intercept mapping - display full-screen immediately */
    XSetWindowAttributes win_attr;
    memset(&win_attr, 0, sizeof(win_attr));
    win_attr.override_redirect = 1;
    XChangeWindowAttributes(g_dpy, g_win, CWOverrideRedirect, &win_attr);

    XSelectInput(g_dpy, g_win, KeyPressMask | ButtonPressMask | PointerMotionMask | ExposureMask);
    XMapWindow(g_dpy, g_win);
    XRaiseWindow(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, 2 /* RevertToParent */, 0 /* CurrentTime */);

    g_gc = XCreateGC(g_dpy, g_win, 0, NULL);
    g_ximg = XCreateImage(g_dpy, vis, depth, 2, 0, (char *)fb, SCREEN_W, SCREEN_H, 16, 0);
    if (!g_ximg) {
        fprintf(stderr, "Error: Failed to create XImage.\n");
        return 1;
    }

    read_zone();
    read_status();
    load_flip();
    set_portrait(0);
    check_position(1);
    show(0, 0, ui_w, ui_h);
    XSync(g_dpy, False);
    boot_mark();

    struct timespec last_status, now;
    clock_gettime(CLOCK_MONOTONIC, &last_status);

    int running = 1;
    while (running) {
        XEvent ev;
        int need_redraw = 0;

        /* no event: every 0.5 s the position of the screen, every 2 s the
         * status line and card (battery, Fn+1..4 in the kernel) */
        if (!XPending(g_dpy)) {
            fd_set fds;
            struct timeval tv = { 0, 500000 };

            FD_ZERO(&fds);
            FD_SET(ConnectionNumber(g_dpy), &fds);
            if (select(ConnectionNumber(g_dpy) + 1, &fds, NULL, NULL, &tv) == 0) {
                PdaStatus old = st;

                if (check_position(0)) {
                    show(0, 0, ui_w, ui_h);
                    continue;
                }
                clock_gettime(CLOCK_MONOTONIC, &now);
                if (now.tv_sec - last_status.tv_sec < 2)
                    continue;
                last_status = now;
                read_status();
                if (memcmp(&old, &st, sizeof(st)) != 0) {
                    const Card *c = &cards[SETTINGS_CARD];
                    show(0, 0, ui_w, 46);
                    show(c->x, c->y, c->w, c->h);
                }
                continue;
            }
        }
        XNextEvent(g_dpy, &ev);

        if (ev.type == Expose) {
            need_redraw = 1;
        } else if (ev.type == MotionNotify) {
            int mx = ev.xmotion.x, my = ev.xmotion.y, i;
            if (portrait)
                to_portrait(mx, my, &mx, &my);
            i = card_at(mx, my);
            if (i >= 0 && selected != i) {
                selected = i;
                need_redraw = 1;
            }
        } else if (ev.type == ButtonPress) {
            int bx = ev.xbutton.x, by = ev.xbutton.y, i, row, d;
            if (portrait)
                to_portrait(bx, by, &bx, &by);
            i = card_at(bx, by);
            if (portrait && bx >= FLIP_X && bx < FLIP_X + FLIP_W &&
                by >= FLIP_Y && by < FLIP_Y + FLIP_H) {
                flip = !flip;
                save_flip();
                need_redraw = 1;
            } else if (i == SETTINGS_CARD && (d = status_button(bx, by, &row)) != 0) {
                if (row == 0)
                    volume(d * 16);
                else
                    light(d);
                selected = i;
                need_redraw = 1;
            } else if (i >= 0) {
                selected = i;
                show(0, 0, ui_w, ui_h);
                launch_app(i);
                need_redraw = 1;
            }
        } else if (ev.type == KeyPress && portrait) {
            /* the keys beside the screen: jog Up/Down, OK Right (Cancel Left) */
            KeySym k = XLookupKeysym(&ev.xkey, 0);
            if (k == XK_Up) {
                selected = (selected + N_CARDS - 1) % N_CARDS;
                need_redraw = 1;
            } else if (k == XK_Down) {
                selected = (selected + 1) % N_CARDS;
                need_redraw = 1;
            } else if (k == XK_Right || k == XK_Return || k == XK_KP_Enter) {
                launch_app(selected);
                need_redraw = 1;
            }
        } else if (ev.type == KeyPress) {
            KeySym k = XLookupKeysym(&ev.xkey, 0);
            if (k >= XK_1 && k <= XK_6) {
                selected = (int)(k - XK_1);
                launch_app(selected);
                need_redraw = 1;
            } else if (k >= XK_KP_1 && k <= XK_KP_6) {
                selected = (int)(k - XK_KP_1);
                launch_app(selected);
                need_redraw = 1;
            } else if (k == XK_Left) {
                selected = (selected + N_CARDS - 1) % N_CARDS;
                need_redraw = 1;
            } else if (k == XK_Right) {
                selected = (selected + 1) % N_CARDS;
                need_redraw = 1;
            } else if (k == XK_Up || k == XK_Down) {
                selected = (selected + 3) % N_CARDS;
                need_redraw = 1;
            } else if (k == XK_Return || k == XK_KP_Enter || k == XK_space) {
                launch_app(selected);
                need_redraw = 1;
            }
        }

        if (need_redraw)
            show(0, 0, ui_w, ui_h);
    }

    XCloseDisplay(g_dpy);
    return 0;
}
