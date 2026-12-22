/*
 * pda_settings — settings of the Sharp Zaurus desktop (pda_home, card 5).
 *
 *   Date and time    shown as changed, set 1.5 s after the last change or on
 *                    leaving (settimeofday once: the kernel writes the
 *                    hardware clock too, which keeps UTC as Linux does, so
 *                    the Sharp ROM shows the same time). Not at every step:
 *                    the SL-C860 froze (03.11.2026) while its hour was
 *                    changed quickly back and forth, a clock step each time.
 *   Time zone        /etc/localtime
 *   Brightness, volume
 *   Dim screen after, screen off after, power off after
 *                    /etc/pda_idle.conf; pda_idle reads it again (SIGHUP)
 *
 * Keys: Up/Down = choose, Left/Right = change, Esc (Cancel) or Q = back.
 * Touch: the arrows above and below the date and time, - and + of the rows.
 * Folded with the screen up (tablet) it is turned upright like pda_home:
 * jog = choose, OK = up, Cancel = back.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/time.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "ui.h"
#include "display_power.h"
#include "pda_dev.h"

#define IDLE_CONF  "/etc/pda_idle.conf"
#define LOCALTIME  "/etc/localtime"
#define ZONEINFO   "/usr/share/zoneinfo/"
#define BAR_H      48

enum { IT_YEAR, IT_MON, IT_DAY, IT_HOUR, IT_MIN,      /* the date and time spinners */
       IT_ZONE, IT_LIGHT, IT_VOL, IT_DIM, IT_OFF, IT_POWER, IT_ECO, IT_SLEEP, IT_LID, N_ITEMS };
static int items = IT_SLEEP; /* ordinary kernels have display timers only */
#define N_SPIN 5
#define N_IDLE (N_ITEMS - IT_DIM)
#define N_ROWS (N_ITEMS - N_SPIN)

static const char *row_label[N_ROWS] = {
    "Time zone", "Brightness", "Volume", "Dim screen after", "Screen off after", "Power off after", "Battery Eco", "Sleep after", "Lid sleep after",
};

/* pda_idle.conf: the choices of each timeout, seconds (0 never) */
static const char *idle_key[N_IDLE] = { "dim_after", "backlight_off_after", "poweroff_after", "battery_eco", "sleep_after", "lid_sleep" };
static const long idle_choice[N_IDLE][7] = {
    { 0, 15, 30, 60, 120, 300, -1 },
    { 0, 60, 120, 300, 600, 1800, -1 },
    { 0, 300, 600, 900, 1800, 3600, -1 },
    { 0, 1, 2, -1 },
    { 0, 60, 120, 300, 600, 1800, -1 },
    { 0, 3, 10, 30, 60, -1 },
};
static long idle_val[N_IDLE] = { 30, 120, 900, 0, 300, 3 };             /* pda_idle's defaults */

/* time zones offered (those not in zoneinfo are left out) */
static const char *zone_list[] = {
    "UTC", "Europe/London", "Europe/Paris", "Europe/Berlin", "Europe/Kaliningrad",
    "Europe/Kyiv", "Europe/Minsk", "Europe/Moscow", "Europe/Istanbul", "Europe/Samara",
    "Asia/Tbilisi", "Asia/Yerevan", "Asia/Yekaterinburg", "Asia/Tashkent", "Asia/Almaty",
    "Asia/Omsk", "Asia/Novosibirsk", "Asia/Krasnoyarsk", "Asia/Irkutsk", "Asia/Yakutsk",
    "Asia/Vladivostok", "Asia/Magadan", "Asia/Kamchatka", "Asia/Dubai", "Asia/Kolkata",
    "Asia/Shanghai", "Asia/Tokyo", "Australia/Sydney", "America/New_York",
    "America/Chicago", "America/Denver", "America/Los_Angeles",
};
#define N_ZONES_MAX ((int)(sizeof(zone_list) / sizeof(zone_list[0])) + 1)
static const char *zones[N_ZONES_MAX];
static int n_zones, zone;
static char zone_now[128];                              /* /etc/localtime's zone */

static int selected = IT_HOUR;
static int vol, light, light_min, light_max;
static char message[96];
static time_t edit_delta;       /* the time being set minus the system's */
static int edit_pending;        /* edit_delta not set yet */
static struct timespec edit_at; /* the last change (CLOCK_MONOTONIC) */

static Display *g_dpy;
static Window g_win;
static GC g_gc;
static XImage *g_ximg;

/* ---- layout: landscape 640x480 or portrait 480x640 ---- */

#define SPIN_W 84                       /* a spinner: up arrow, value, down arrow */
#define SPIN_GAP 8
#define ARROW_H 26
#define CTRL_W 260                      /* - value + at the right of a row */
#define BTN 34

static int spin_x0, spin_y, rows_y, row_h, ctrl_x, bar_y;

static void layout(void) {
    spin_x0 = (ui_w - (N_SPIN * SPIN_W + (N_SPIN - 1) * SPIN_GAP)) / 2;
    spin_y = 78;
    rows_y = portrait ? 214 : 196;
    row_h = (ui_h - BAR_H - rows_y) / (items - N_SPIN);
    ctrl_x = ui_w - 16 - CTRL_W;
    bar_y = ui_h - BAR_H;
}

static int spin_x(int i) { return spin_x0 + i * (SPIN_W + SPIN_GAP); }
static int row_y(int r)  { return rows_y + r * row_h; }

/* ---- the settings ---- */

static void read_zone(void) {
    char link[256];
    ssize_t n = readlink(LOCALTIME, link, sizeof(link) - 1);

    zone_now[0] = '\0';
    if (n > 0) {
        link[n] = '\0';
        if (strncmp(link, ZONEINFO, strlen(ZONEINFO)) == 0)
            strlcpy(zone_now, link + strlen(ZONEINFO), sizeof(zone_now));
    }
    n_zones = 0;
    zone = -1;
    for (size_t i = 0; i < sizeof(zone_list) / sizeof(zone_list[0]); i++) {
        char path[256];
        snprintf(path, sizeof(path), ZONEINFO "%s", zone_list[i]);
        if (access(path, R_OK) != 0)
            continue;
        if (strcmp(zone_list[i], zone_now) == 0)
            zone = n_zones;
        zones[n_zones++] = zone_list[i];
    }
    if (zone < 0) {                     /* a zone not in the list: offered first */
        memmove(&zones[1], &zones[0], (size_t)n_zones * sizeof(zones[0]));
        zones[0] = zone_now[0] ? zone_now : "UTC";
        n_zones++;
        zone = 0;
    }
    /* this program's time in that zone (localtime caches /etc/localtime) */
    setenv("TZ", zones[zone], 1);
    tzset();
}

static void set_zone(int z) {
    char path[256];

    snprintf(path, sizeof(path), ZONEINFO "%s", zones[z]);
    if (unlink(LOCALTIME) == -1 && errno != ENOENT) {
        snprintf(message, sizeof(message), "Cannot change " LOCALTIME ": %s", strerror(errno));
        return;
    }
    if (symlink(path, LOCALTIME) == -1) {
        snprintf(message, sizeof(message), "Cannot change " LOCALTIME ": %s", strerror(errno));
        return;
    }
    zone = z;
    strlcpy(zone_now, zones[z], sizeof(zone_now));
    setenv("TZ", zones[z], 1);
    tzset();
    message[0] = '\0';
}

static int days_in(int year, int mon) {
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return d[mon] + (mon == 1 && leap);
}

/* the time shown: the system's, or the one being set */
static time_t shown_time(void) {
    return time(NULL) + (edit_pending ? edit_delta : 0);
}

/* the time being set, into the system (and the hardware clock) */
static void apply_time(void) {
    struct timeval tv;

    if (!edit_pending)
        return;
    edit_pending = 0;
    if (edit_delta == 0)
        return;
    tv.tv_sec = time(NULL) + edit_delta;
    tv.tv_usec = 0;
    if (settimeofday(&tv, NULL) == -1)
        snprintf(message, sizeof(message), "Cannot set the time: %s", strerror(errno));
}

/* seconds since the last change of the date or time */
static double since_edit(void) {
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)(now.tv_sec - edit_at.tv_sec) + (now.tv_nsec - edit_at.tv_nsec) / 1e9;
}

/* one step of a date or time field; it wraps round within its own range */
static void change_time(int item, int d) {
    time_t base = time(NULL), now = base + (edit_pending ? edit_delta : 0), t;
    struct tm tm = *localtime(&now);
    int year = tm.tm_year + 1900;

    switch (item) {
    case IT_YEAR: year += d; year = year < 2000 ? 2099 : year > 2099 ? 2000 : year;
                  tm.tm_year = year - 1900; break;
    case IT_MON:  tm.tm_mon = (tm.tm_mon + 12 + d) % 12; break;
    case IT_DAY:  tm.tm_mday = (tm.tm_mday - 1 + days_in(year, tm.tm_mon) + d) %
                      days_in(year, tm.tm_mon) + 1; break;
    case IT_HOUR: tm.tm_hour = (tm.tm_hour + 24 + d) % 24; tm.tm_sec = 0; break;
    case IT_MIN:  tm.tm_min = (tm.tm_min + 60 + d) % 60; tm.tm_sec = 0; break;
    }
    if (tm.tm_mday > days_in(tm.tm_year + 1900, tm.tm_mon))
        tm.tm_mday = days_in(tm.tm_year + 1900, tm.tm_mon);
    tm.tm_isdst = -1;
    if ((t = mktime(&tm)) == (time_t)-1)
        return;
    edit_delta = t - base;
    edit_pending = 1;
    clock_gettime(CLOCK_MONOTONIC, &edit_at);
    message[0] = '\0';
}

static void read_idle(void) {
    FILE *f = fopen(IDLE_CONF, "r");
    char line[256], key[64];
    long v;

    if (f == NULL)
        return;
    while (fgets(line, sizeof(line), f) != NULL)
        if (sscanf(line, " %63[a-z_] = %ld", key, &v) == 2)
            for (int i = 0; i < items - IT_DIM; i++)
                if (strcmp(key, idle_key[i]) == 0)
                    idle_val[i] = v;
    fclose(f);
}

/* pda_idle.conf with the idle settings replaced (other lines kept), then
 * pda_idle reads it again */
static void write_idle(void) {
    FILE *in = fopen(IDLE_CONF, "r"), *out = fopen(IDLE_CONF ".new", "w");
    char line[256], key[64];
    int done[N_IDLE] = { 0 };

    if (out == NULL) {
        snprintf(message, sizeof(message), "Cannot write " IDLE_CONF ": %s", strerror(errno));
        if (in)
            fclose(in);
        return;
    }
    while (in != NULL && fgets(line, sizeof(line), in) != NULL) {
        int i = N_IDLE;
        if (sscanf(line, " %63[a-z_] =", key) == 1)
            for (i = 0; i < items - IT_DIM && strcmp(key, idle_key[i]) != 0; i++)
                ;
        if (i < items - IT_DIM) {
            fprintf(out, "%-19s = %ld\n", idle_key[i], idle_val[i]);
            done[i] = 1;
        } else {
            fputs(line, out);
        }
    }
    for (int i = 0; i < items - IT_DIM; i++)
        if (!done[i])
            fprintf(out, "%-19s = %ld\n", idle_key[i], idle_val[i]);
    if (in)
        fclose(in);
    if (fclose(out) != 0 || rename(IDLE_CONF ".new", IDLE_CONF) != 0) {
        snprintf(message, sizeof(message), "Cannot write " IDLE_CONF ": %s", strerror(errno));
        return;
    }
    system("pkill -HUP -x '(.*/)?pda_idle'");     /* argv[0]: /usr/bin/pda_idle */
    message[0] = '\0';
}

/* the next timeout choice up or down from the present value */
static void change_idle(int i, int d) {
    const long *c = idle_choice[i];
    int n = 0, k;

    while (c[n] >= 0)
        n++;
    if (d > 0) {
        for (k = 0; k < n && c[k] <= idle_val[i]; k++)
            ;
        if (k == n)
            return;
    } else {
        for (k = n - 1; k >= 0 && c[k] >= idle_val[i]; k--)
            ;
        if (k < 0)
            return;
    }
    idle_val[i] = c[k];
    write_idle();
}

static void change(int item, int d) {
    if (item < N_SPIN)
        change_time(item, d);
    else if (item == IT_ZONE)
        set_zone((zone + n_zones + d) % n_zones);
    else if (item == IT_LIGHT)
        light = pda_light(d, &light_min, &light_max);
    else if (item == IT_VOL)
        vol = pda_volume(d * 16);
    else
        change_idle(item - IT_DIM, d);
}

static const char *idle_text(long s, char *buf, size_t len) {
    if (s <= 0)
        snprintf(buf, len, "Never");
    else if (s < 60)
        snprintf(buf, len, "%ld s", s);
    else if (s < 3600 || s % 3600)
        snprintf(buf, len, "%ld min", s / 60);
    else
        snprintf(buf, len, "%ld h", s / 3600);
    return buf;
}

/* ---- drawing ---- */

static void center(int x, int w, int y, const char *s, uint16_t col, int scale) {
    draw_string(x + (w - 8 * scale * (int)strlen(s)) / 2, y, s, col, scale);
}

static void arrow(int x, int y, int up, uint16_t col) {
    for (int i = 0; i < 8; i++)                 /* a small triangle */
        fill_rect(x - i, up ? y + i : y + 7 - i, 2 * i + 1, 1, col);
}

static void render(void) {
    uint16_t c_bg     = UI_BG;
    uint16_t c_row    = UI_PANEL;
    uint16_t c_sel    = UI_FOCUS;
    uint16_t c_border = UI_BORDER;
    uint16_t c_text   = UI_TEXT;
    uint16_t c_dim    = UI_MUTED;
    uint16_t c_accent = UI_MINT;
    time_t now = shown_time();
    struct tm tm = *localtime(&now);
    int val[N_SPIN] = { tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min };
    char buf[96];

    fill_rect(0, 0, ui_w, ui_h, c_bg);

    /* header */
    ui_header("Settings");
    strftime(buf, sizeof(buf), "%a %d %b, %H:%M:%S %Z", &tm);
    if (portrait) strftime(buf,sizeof(buf),"%H:%M:%S",&tm);
    draw_string(ui_w-202-8*(int)strlen(buf),15,buf,UI_MINT,1);
    window_buttons(WIN_WIDTH);


    /* date and time: year - month - day   hour : minute */
    draw_string(16, 56, "Date and time", c_dim, 1);
    for (int i = 0; i < N_SPIN; i++) {
        int x = spin_x(i), sel = selected == i;
        uint16_t acc = sel ? c_accent : c_border;

        fill_rect(x, spin_y, SPIN_W, ARROW_H, sel ? c_sel : c_row);
        draw_rect(x, spin_y, SPIN_W, ARROW_H, 1, acc);
        arrow(x + SPIN_W / 2, spin_y + 9, 1, sel ? c_accent : c_dim);
        fill_rect(x, spin_y + ARROW_H + 4, SPIN_W, 40, sel ? c_sel : c_row);
        draw_rect(x, spin_y + ARROW_H + 4, SPIN_W, 40, sel ? 2 : 1, acc);
        snprintf(buf, sizeof(buf), i == 0 ? "%04d" : "%02d", val[i]);
        center(x, SPIN_W, spin_y + ARROW_H + 8, buf, c_text, 2);
        fill_rect(x, spin_y + ARROW_H + 48, SPIN_W, ARROW_H, sel ? c_sel : c_row);
        draw_rect(x, spin_y + ARROW_H + 48, SPIN_W, ARROW_H, 1, acc);
        arrow(x + SPIN_W / 2, spin_y + ARROW_H + 57, 0, sel ? c_accent : c_dim);
        if (i > 0)
            center(x - SPIN_GAP, SPIN_GAP, spin_y + ARROW_H + 16, i == 3 ? " " : i == 4 ? ":" : "-",
                   c_dim, 1);
    }

    /* the rows: label at the left, - value + at the right */
    for (int r = 0; r < items - N_SPIN; r++) {
        int item = N_SPIN + r, y = row_y(r), sel = selected == item, h = row_h - 4;
        uint16_t acc = sel ? c_accent : c_border;
        int bh = h < 28 ? h : 28;
        int bw = CTRL_W - 2 * (BTN + 6), bx = ctrl_x + BTN + 6;

        fill_rect(8, y, ui_w - 16, h, sel ? c_sel : c_bg);
        if (sel)
            draw_rect(8, y, ui_w - 16, h, 1, c_accent);
        draw_string(16, y + (h - 16) / 2, row_label[r], sel ? c_text : c_dim, 1);
        draw_rect(ctrl_x, y + (h - bh) / 2, BTN, bh, 1, acc);
        center(ctrl_x, BTN, y + (h - 16) / 2, "-", c_text, 1);
        draw_rect(ctrl_x + CTRL_W - BTN, y + (h - bh) / 2, BTN, bh, 1, acc);
        center(ctrl_x + CTRL_W - BTN, BTN, y + (h - 16) / 2, "+", c_text, 1);
        if (item == IT_LIGHT || item == IT_VOL) {
            int v = item == IT_VOL ? vol : light, lo = item == IT_VOL ? 0 : light_min,
                hi = item == IT_VOL ? 255 : light_max;
            draw_rect(bx, y + (h - 20) / 2, bw, 20, 1, c_dim);
            if (v >= lo && hi > lo)
                fill_rect(bx + 2, y + (h - 16) / 2, (bw - 4) * (v - lo) / (hi - lo), 16, c_accent);
            else
                center(bx, bw, y + (h - 16) / 2, "--", c_dim, 1);
            continue;
        }
        if (item == IT_ZONE)
            snprintf(buf, sizeof(buf), "%.22s", zones[zone]);
        else if (item == IT_ECO)
            snprintf(buf, sizeof(buf), "%s", idle_val[IT_ECO - IT_DIM] == 2 ? "Max (10s / 30s)" :
                     idle_val[IT_ECO - IT_DIM] == 1 ? "Eco (15s / 60s)" : "Off");
        else
            idle_text(idle_val[item - IT_DIM], buf, sizeof(buf));
        center(bx, bw, y + (h - 16) / 2, buf, c_text, 1);
    }

    /* bottom bar: BACK and a hint, or what went wrong */
    fill_rect(0, bar_y - 1, ui_w, 1, c_border);
    ui_footer(bar_y);
    ui_button(0, bar_y, 160, BAR_H, portrait ? "Back" : "Back [Q]", 0);
    if (message[0])
        snprintf(buf, sizeof(buf), "%.*s", (ui_w - 178) / 8, message);
    else
        snprintf(buf, sizeof(buf), "%s", portrait ? "Jog: choose  OK: +" :
                 "Up/Down: choose  Left/Right: change");
    draw_string(170, bar_y + 16, buf, message[0] ? rgb(244, 63, 94) : rgb(56, 189, 248), 1);
}

static void show(void) {
    render();
    if (portrait)
        turn_rect(0, 0, SCREEN_W, SCREEN_H);
    ui_present(g_dpy, g_win, g_gc, g_ximg, 0, 0, SCREEN_W, SCREEN_H);
    XFlush(g_dpy);
}

/* only the clock in the header: once a second */
static void show_clock(void) {
    int x=224,y=0,w=ui_w-2*WIN_WIDTH-x,h=46;

    render();
    if (portrait) {
        to_window_rect(&x, &y, &w, &h);
        turn_rect(x, y, w, h);
    }
    ui_present(g_dpy, g_win, g_gc, g_ximg, x, y, w, h);
    XFlush(g_dpy);
}

static int check_position(void) {
    int on = read_position() == POS_TABLET;

    if (on == portrait)
        return 0;
    load_flip();                        /* pda_home's 180 button */
    ui_set_portrait(on);
    layout();
    return 1;
}

/* a tap: select what is under it and change it if it is an arrow or - / + */
static int tap(int x, int y) {
    int cmd=window_hit(x,y,WIN_WIDTH);
    if (cmd==WIN_CLOSE) return -1;
    if (cmd==WIN_MIN) { minimize_window(g_dpy,g_win); return 0; }
    if (y >= bar_y)
        return x < 160 ? -1 : 0;        /* BACK */
    for (int i = 0; i < N_SPIN; i++) {
        int sx = spin_x(i);
        if (x < sx || x >= sx + SPIN_W || y < spin_y || y >= spin_y + 2 * ARROW_H + 52)
            continue;
        selected = i;
        if (y < spin_y + ARROW_H + 2)
            change(i, 1);
        else if (y >= spin_y + ARROW_H + 46)
            change(i, -1);
        return 0;
    }
    for (int r = 0; r < items - N_SPIN; r++) {
        if (y < row_y(r) || y >= row_y(r) + row_h)
            continue;
        selected = N_SPIN + r;
        if (x >= ctrl_x && x < ctrl_x + BTN + 6)
            change(selected, -1);
        else if (x >= ctrl_x + CTRL_W - BTN - 6 && x < ctrl_x + CTRL_W + 8)
            change(selected, 1);
        return 0;
    }
    return 0;
}

int main(void) {
    ui_preferences();
    int scr, running = 1, dirty = 0;
    XSetWindowAttributes attr;
    XClassHint class_hint = { "pda_settings", "pda_settings" };
    time_t shown = 0;

    if ((g_dpy = XOpenDisplay(NULL)) == NULL) {
        fprintf(stderr, "pda_settings: cannot open X display\n");
        return 1;
    }
    ui_font(g_dpy);
    int count;
    size_t size=sizeof(count);
    if (!sysctlbyname("hw.str.button",&count,&size,NULL,0)) items=N_ITEMS;
    read_zone();
    read_idle();
    vol = pda_volume(0);
    light = pda_light(0, &light_min, &light_max);
    layout();
    check_position();

    scr = DefaultScreen(g_dpy);
    g_win = XCreateSimpleWindow(g_dpy, RootWindow(g_dpy, scr), 0, 0, SCREEN_W, SCREEN_H, 0,
                                BlackPixel(g_dpy, scr), BlackPixel(g_dpy, scr));
    XStoreName(g_dpy, g_win, "pda_settings");
    XSetClassHint(g_dpy, g_win, &class_hint);
    memset(&attr, 0, sizeof(attr));
    attr.override_redirect = True;      /* full screen, no window manager frame */
    XChangeWindowAttributes(g_dpy, g_win, CWOverrideRedirect, &attr);
    struct display_power power;
    watch_display_power(g_dpy, &power);
    XSelectInput(g_dpy, g_win, KeyPressMask | ButtonPressMask | ExposureMask);
    XMapRaised(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, RevertToParent, CurrentTime);

    g_gc = XCreateGC(g_dpy, g_win, 0, NULL);
    g_ximg = XCreateImage(g_dpy, DefaultVisual(g_dpy, scr), DefaultDepth(g_dpy, scr), ZPixmap, 0,
                          (char *)fb, SCREEN_W, SCREEN_H, 16, 0);
    if (g_ximg == NULL) {
        fprintf(stderr, "pda_settings: cannot create XImage\n");
        return 1;
    }
    show();

    while (running) {
        XEvent ev;

        /* all the queued keys first (a held key repeats), then one redraw:
         * a whole screen takes ~0.1 s on the SL-C860 */
        if (dirty && !XPending(g_dpy)) {
            show();
            dirty = 0;
        }
        /* no event: the time once changes stop, the clock once a second,
         * the position of the screen */
        if (!XPending(g_dpy)) {
            fd_set fds;
            struct timeval tv = { 0, 250000 };
            if (!edit_pending && power.dark) tv = (struct timeval){ 15, 0 };

            FD_ZERO(&fds);
            FD_SET(ConnectionNumber(g_dpy), &fds);
            if (select(ConnectionNumber(g_dpy) + 1, &fds, NULL, NULL, &tv) == 0) {
                if (edit_pending && since_edit() >= 1.5) {
                    apply_time();
                    show();
                } else if (power.dark || read_position() == POS_CLOSED) continue;
                else if (check_position())
                    show();
                else if (time(NULL) != shown) {
                    shown = time(NULL);
                    show_clock();
                }
                continue;
            }
        }
        XNextEvent(g_dpy, &ev);
        if (display_changed(g_dpy, &power, &ev)) {
            if (!power.dark) { check_position(); dirty = 1; }
            continue;
        }

        if (ev.type == Expose) {
            read_idle(); /* Control center can change the profile while hidden. */
            show();
        } else if (ev.type == ButtonPress) {
            int x = ev.xbutton.x, y = ev.xbutton.y;
            if (portrait)
                to_portrait(x, y, &x, &y);
            if (tap(x, y) < 0)
                running = 0;
            else
                dirty = 1;
        } else if (ev.type == KeyPress) {
            KeySym k = XLookupKeysym(&ev.xkey, 0);
            /* Accept W33 Enter/Escape and the original Right/Left pair. */
            if (portrait && k == XK_Left)
                k = XK_Escape;
            switch (k) {
            case XK_Up:    selected = (selected + items - 1) % items; break;
            case XK_Down:  selected = (selected + 1) % items; break;
            case XK_Left:  change(selected, -1); break;
            case XK_Return: case XK_KP_Enter:
            case XK_Right: change(selected, 1); break;
            case XK_Escape: case XK_q: case XK_BackSpace:
                running = 0;
                break;
            default:
                continue;
            }
            if (running)
                dirty = 1;
        }
    }
    apply_time();
    XCloseDisplay(g_dpy);
    return 0;
}
