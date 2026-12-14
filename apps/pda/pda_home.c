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
#include "session.h"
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
    uint16_t accent_col;
} Card;

static Card cards[N_CARDS] = {
    { 0, 0, 0, 0, "1", "Games", "Library & saves", 0 },
    { 0, 0, 0, 0, "2", "Files", "Storage & folders", 0 },
    { 0, 0, 0, 0, "3", "Terminal", "", 0 },
    { 0, 0, 0, 0, "4", "Music", "Tracks & playback", 0 },
    { 0, 0, 0, 0, "5", "Settings", "", 0 },
    { 0, 0, 0, 0, "6", "Power", "Shut down safely", 0 },
};

static int confirm_power;
static int term_size = 1;
#define TERM_SIZE_FILE "/var/db/pda_term_size"

static void set_term_size(int size) {
    FILE *f = fopen(TERM_SIZE_FILE ".new", "w");
    term_size = size;
    if (f) {
        int ok = fprintf(f, "%d\n", size) > 0;
        if (fclose(f) == 0 && ok)
            rename(TERM_SIZE_FILE ".new", TERM_SIZE_FILE);
    }
}

/* 16 x 12 pixel icons, drawn at 3x on both layouts. */
static const uint16_t icons[N_CARDS][12] = {
    {0,0x3c3c,0x7ffe,0xeff7,0xc7eb,0x83df,0xc7bf,0xeff7,0xf81f,0xf00f,0x6006},
    {0,0x7c00,0xfe00,0xffff,0x8001,0xbffd,0xffff,0xffff,0xffff,0xffff,0x7ffe},
    {0xffff,0x8001,0x8001,0x9001,0x8801,0x8401,0x8801,0x91f1,0x8001,0x8001,0x8001,0xffff},
    {0x003e,0x03fe,0x0ffe,0x0fc6,0x0c06,0x0c06,0x0c3e,0x0c7e,0x7c3c,0xfc00,0xfc00,0x7800},
    {0},
    {0x0180,0x0180,0x0990,0x1998,0x318c,0x318c,0x300c,0x300c,0x1818,0x0c30,0x07e0}
};

static int selected = 0;
static int resume_action = -1, restoring;

/* A saved session is a card number, not a command to run at boot. */
static void load_session(void) {
    FILE *f = fopen(SAVED_SESSION, "r");
    int app, tabs;
    if (!f) return;
    if (fscanf(f, "%d %d", &app, &tabs) == 2 && app >= 0 && app < 5 &&
        tabs >= 1 && tabs <= 8)
        selected = resume_action = app;
    fclose(f);
}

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
    snprintf(buf, len, "Bat %s%s   Vol %s", b,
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
    uint16_t c_bg      = UI_BG;    /* Slate-900 */
    uint16_t c_card_bg = UI_PANEL;    /* Slate-800 */
    uint16_t c_card_sel= UI_FOCUS;    /* Lighter slate for selected */
    uint16_t c_border  = UI_BORDER;    /* Slate-700 */
    uint16_t c_text    = UI_TEXT; /* Bright white */
    uint16_t c_dim     = UI_MUTED; /* Dim text */
    char buf[48];

    for (int i = 0; i < N_CARDS - 1; i++)
        cards[i].accent_col = i < 2 ? UI_ACCENT : UI_MINT;
    cards[5].accent_col = rgb(244, 63, 94);   /* Rose Red */

    /* 1. Background */
    fill_rect(0, 0, ui_w, ui_h, c_bg);

    /* 2. Top Header (portrait: no room for the system line) */
    ui_header(portrait ? "" : "Home  /  SL-C860");
    status_text(buf, sizeof(buf));
    draw_string(ui_w - 120 - 8 * (int)strlen(buf), 16, buf, UI_MINT, 1);
    snprintf(buf, sizeof(buf), "%02d:%02d", st.min / 60, st.min % 60);
    draw_string(ui_w - 100, 8, buf, c_text, 2);


    /* 3. Cards */
    for (int i = 0; i < N_CARDS; i++) {
        Card *c = &cards[i];
        int is_sel = (i == selected);

        fill_rect(c->x, c->y, c->w, c->h, is_sel ? c_card_sel : c_card_bg);
        draw_rect(c->x, c->y, c->w, c->h, is_sel ? 3 : 1, is_sel ? UI_ACCENT : c_border);
        fill_rect(c->x + 12, c->y + 12, 22, 22, is_sel ? UI_ACCENT : c_bg);
        draw_string(c->x + 19, c->y + 15, c->num, is_sel ? c_bg : c->accent_col, 1);

        if (i == SETTINGS_CARD) {
            draw_string(c->x + 44, c->y + 8, c->title, c_text, 2);
            if (st.batt >= 0)
                snprintf(buf, sizeof(buf), "Battery %d%%%s", st.batt, power_text());
            else
                snprintf(buf, sizeof(buf), "Battery: no data");
            draw_string(c->x + 12, c->y + 44, buf, c_text, 1);
            draw_level(c, 0, "Volume", st.vol, 0, 255, c->accent_col, c_dim);
            draw_level(c, 1, "Light", st.light, st.light_min, st.light_max, c->accent_col, c_dim);
            continue;
        }

        int mid = c->x + c->w / 2;
        for (int y = 0; y < 12; y++)
            for (int x = 0; x < 16; x++)
                if (icons[i][y] & (0x8000 >> x))
                    fill_rect(mid - 24 + x * 3, c->y + 31 + y * 3, 3, 3, c->accent_col);
        draw_string(mid - 8 * (int)strlen(c->title), c->y + 79, c->title, c_text, 2);
        if (i == 2) {
            const char *sizes[] = {"7x14", "9x18", "10x20"};
            for (int j = 0; j < 3; j++) {
                int x = mid - 81 + j * 54;
                fill_rect(x, c->y + 124, 52, 32, j == term_size ? c->accent_col : c_bg);
                draw_string(x + 26 - 4 * (int)strlen(sizes[j]), c->y + 132,
                            sizes[j], j == term_size ? c_bg : c_text, 1);
            }
        } else {
            draw_string(mid - 4 * (int)strlen(c->desc), c->y + 132, c->desc, c_dim, 1);
        }
    }

    /* 4. Bottom Navigation Bar */
    ui_footer(ui_h - 36);
    int sketch_x = portrait ? 210 : 300;
    draw_rect(sketch_x, ui_h - 33, 108, 30, 1, UI_MINT);
    draw_string(sketch_x + 18, ui_h - 25, "D  Sketch", UI_MINT, 1);
    if (portrait) {
        draw_string(16, ui_h - 25, "Jog: choose  OK: open", UI_MUTED, 1);
        draw_rect(FLIP_X, FLIP_Y, FLIP_W, FLIP_H, 1, UI_MUTED);
        draw_string(FLIP_X + 12, FLIP_Y + 5, "TURN 180", UI_MUTED, 1);
    } else {
        draw_string(16, ui_h - 25, "1-6  Open    T  Font    B  Battery", UI_MUTED, 1);
        if (resume_action >= 0) {
            snprintf(buf, sizeof(buf), "R  Restore %s", cards[resume_action].title);
            draw_string(ui_w - 204, ui_h - 25, buf, UI_MINT, 1);
        }
    }
    if (confirm_power) {
        int x = ui_w / 2, y = ui_h / 2;
        fill_rect(x - 192, y - 76, 384, 152, c_bg);
        draw_rect(x - 192, y - 76, 384, 152, 2, cards[5].accent_col);
        draw_string(x - 136, y - 52, "Shut down Zaurus?", c_text, 2);
        fill_rect(x - 168, y + 8, 156, 44, c_card_sel);
        draw_string(x - 130, y + 22, "Q   Cancel", c_text, 1);
        fill_rect(x + 12, y + 8, 156, 44, cards[5].accent_col);
        draw_string(x + 38, y + 22, "Y   Shut down", c_bg, 1);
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

    if (action == 5 && !confirm_power) {
        confirm_power = 1;
        return;
    }
    confirm_power = 0;
    if (action < 5) {
        char key[2] = { '0' + action, 0 };
        session_put("app", key);
    }
    pid = fork();
    if (pid == 0) {
        if (restoring) setenv("PDA_RESTORE", "1", 1);
        if (action == 7) {
            execl("/usr/bin/pda_draw", "pda_draw", (char *)NULL);
        } else if (action == 6) {
            execl("/usr/bin/pda-term", "pda-term", "-title", "Battery", "-e",
                  "/bin/sh", "-c", "pda-power; echo; echo 'Enter  Back'; read answer", NULL);
        } else if (action == 0) {
            /* Game catalog: Doom, NES ROMs from /games/roms */
            execl("/usr/bin/pda_games", "pda_games", (char *)NULL);
        } else if (action == 1) {
            setenv("NNN_BMS", "g:/games;r:/games/roms;s:/games/saves;e:/exchange;d:/sd;h:/root", 1);
            execl("/usr/bin/pda_files", "pda_files", NULL);
        } else if (action == 2) {
            execl("/usr/bin/pda-term", "pda-term", NULL);
        } else if (action == 3) {
            execl("/usr/bin/pda-term", "pda-term", "-title", "Audio & Media",
                  "-e", "sh", "/usr/bin/media_menu.sh", NULL);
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
    FILE *prefs = fopen(TERM_SIZE_FILE, "r");
    if (prefs) {
        int size = fgetc(prefs);
        if (size >= '0' && size <= '2')
            term_size = size - '0';
        fclose(prefs);
    }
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
    load_session();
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
            if (read_position() == POS_CLOSED) tv = (struct timeval){ 1, 0 };

            FD_ZERO(&fds);
            FD_SET(ConnectionNumber(g_dpy), &fds);
            if (select(ConnectionNumber(g_dpy) + 1, &fds, NULL, NULL, &tv) == 0) {
                PdaStatus old = st;

                if (read_position() == POS_CLOSED) continue;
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
        } else if (confirm_power) {
            if (ev.type == KeyPress) {
                KeySym k = XLookupKeysym(&ev.xkey, 0);
                if (k == XK_y)
                    launch_app(5);
                else if (k == XK_q || k == XK_Escape || k == XK_Left || k == XK_n)
                    confirm_power = 0;
            } else if (ev.type == ButtonPress) {
                int x = ev.xbutton.x, y = ev.xbutton.y;
                if (portrait)
                    to_portrait(x, y, &x, &y);
                x -= ui_w / 2;
                y -= ui_h / 2;
                if (y >= 8 && y < 52) {
                    if (x >= 12 && x < 168)
                        launch_app(5);
                    else if (x >= -168 && x < -12)
                        confirm_power = 0;
                }
            }
            need_redraw = !confirm_power;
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
            int sketch_x = portrait ? 210 : 300;
            if (by >= ui_h - 36 && bx >= sketch_x && bx < sketch_x + 108) {
                launch_app(7);
                need_redraw = 1;
            } else if (portrait && bx >= FLIP_X && bx < FLIP_X + FLIP_W &&
                by >= FLIP_Y && by < FLIP_Y + FLIP_H) {
                flip = !flip;
                save_flip();
                need_redraw = 1;
            } else if (i == 2 && by >= cards[i].y + 120) {
                int x = bx - cards[i].x - cards[i].w / 2 + 81;
                if (x >= 0 && x < 162 && by < cards[i].y + 160)
                    set_term_size(x / 54);
                selected = i;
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
            if (k == XK_d) {
                launch_app(7);
                need_redraw = 1;
            } else if (k == XK_b) {
                launch_app(6);
                need_redraw = 1;
            } else if (k == XK_r && resume_action >= 0) {
                selected = resume_action;
                restoring = 1;
                launch_app(selected);
                restoring = 0;
                need_redraw = 1;
            } else if (k == XK_t) {
                selected = 2;
                set_term_size((term_size + 1) % 3);
                need_redraw = 1;
            } else if (k >= XK_1 && k <= XK_6) {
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
