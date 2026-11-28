/*
 * ui.h — drawing primitives shared by pda_home and pda_games: a 640x480 RGB565
 * frame buffer in memory (shown with XPutImage) and the built-in 8x16 font.
 * They draw into ui_buf (ui_w x ui_h): fb, or in the tablet position the
 * portrait canvas, turned into fb to be shown (below).
 */
#ifndef PDA_UI_H
#define PDA_UI_H

#include <stdint.h>

#define SCREEN_W 640
#define SCREEN_H 480
static uint16_t fb[SCREEN_W * SCREEN_H];

static uint16_t *ui_buf = fb;
static int ui_w = SCREEN_W, ui_h = SCREEN_H;

/* Embed standard 8x16 font data */
#include "font_8x16.h"

/* Color helper: RGB888 to RGB565 */
static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
}

static void fill_rect(int x, int y, int w, int h, uint16_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > ui_w) w = ui_w - x;
    if (y + h > ui_h) h = ui_h - y;
    if (w <= 0 || h <= 0) return;

    for (int r = y; r < y + h; r++) {
        uint16_t *line = &ui_buf[r * ui_w + x];
        for (int c = 0; c < w; c++) line[c] = col;
    }
}

static void draw_rect(int x, int y, int w, int h, int border_w, uint16_t col) {
    fill_rect(x, y, w, border_w, col);
    fill_rect(x, y + h - border_w, w, border_w, col);
    fill_rect(x, y, border_w, h, col);
    fill_rect(x + w - border_w, y, border_w, h, col);
}

static void draw_char(int x, int y, char c, uint16_t fg, int scale) {
    unsigned char ch = (unsigned char)c;
    const unsigned char *bitmap = &fontdata_8x16[ch * 16];
    for (int row = 0; row < 16; row++) {
        unsigned char bits = bitmap[row];
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80 >> col)) {
                fill_rect(x + col * scale, y + row * scale, scale, scale, fg);
            }
        }
    }
}

static void draw_string(int x, int y, const char *s, uint16_t fg, int scale) {
    while (*s) {
        draw_char(x, y, *s, fg, scale);
        x += 8 * scale;
        s++;
    }
}

/*
 * Portrait: the SL-C860 folded with the screen up (tablet position, sysctl
 * hw.zkbd.position 2). A program draws on a 480x640 canvas that is turned
 * by 90 degrees into the window: X and the W100 stay 640x480. Which way it
 * is turned depends on how the Zaurus is held; pda_home's 180 button turns
 * it round for all programs (kept in ~/.pda_portrait).
 */
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/sysctl.h>

#define PW SCREEN_H                     /* portrait canvas 480 x 640 */
#define PH SCREEN_W
#define POS_TABLET 2                    /* hw.zkbd.position */
#define POS_FILE "/var/run/pda_position"

static uint16_t pfb[PW * PH];
static int portrait;
static int flip;                        /* turned the other way (180 button) */

/* draw on the portrait canvas or straight into the window's image */
static inline void ui_set_portrait(int on) {
    portrait = on;
    ui_buf = on ? pfb : fb;
    ui_w = on ? PW : SCREEN_W;
    ui_h = on ? PH : SCREEN_H;
}

/*
 * The landscape picture's top lies away from the hinge: folded screen up,
 * it is turned by 90 degrees, one way or the other as the Zaurus is held.
 * Without flip the portrait canvas point (s, t) is shown at (t, PW-1-s) of
 * the window, with flip at (PH-1-t, s).
 */
static inline void to_portrait(int x, int y, int *s, int *t) {
    if (!flip) { *s = PW - 1 - y; *t = x; }
    else       { *s = y; *t = PH - 1 - x; }
}

/* the window rectangle that shows canvas rectangle x, y, w, h (in place) */
static inline void to_window_rect(int *x, int *y, int *w, int *h) {
    int s = *x, t = *y, sw = *w, th = *h;

    if (!flip) { *x = t; *y = PW - s - sw; }
    else       { *x = PH - t - th; *y = s; }
    *w = th;
    *h = sw;
}

/* turn a window rectangle's worth of the canvas into fb */
static inline void turn_rect(int x, int y, int w, int h) {
    for (int r = y; r < y + h; r++) {
        uint16_t *d = &fb[r * SCREEN_W + x];
        const uint16_t *s;
        if (!flip)
            for (s = &pfb[x * PW + PW - 1 - r]; d < &fb[r * SCREEN_W + x + w]; s += PW)
                *d++ = *s;
        else
            for (s = &pfb[(PH - 1 - x) * PW + r]; d < &fb[r * SCREEN_W + x + w]; s -= PW)
                *d++ = *s;
    }
}

static inline const char *flip_file(void) {
    static char path[256];
    const char *home = getenv("HOME");

    snprintf(path, sizeof(path), "%s/.pda_portrait", home && *home ? home : "/root");
    return path;
}

static inline void load_flip(void) {
    FILE *f = fopen(flip_file(), "r");
    int deg = 0;

    if (f) {
        if (fscanf(f, "%d", &deg) != 1)
            deg = 0;
        fclose(f);
    }
    flip = deg == 180;
}

static inline void save_flip(void) {
    FILE *f = fopen(flip_file(), "w");

    if (f) {
        fprintf(f, "%d\n", flip ? 180 : 0);
        fclose(f);
    }
}

/* hw.zkbd.position of the SL-C860's kernel: 0 open, 2 tablet, 3 closed.
 * POS_FILE, while it exists, instead (tests: QEMU has no hinge switches). */
static inline int read_position(void) {
    FILE *f = fopen(POS_FILE, "r");
    size_t len;
    int pos = 0;

    if (f) {
        if (fscanf(f, "%d", &pos) != 1)
            pos = 0;
        fclose(f);
        return pos;
    }
    len = sizeof(pos);
    if (sysctlbyname("hw.zkbd.position", &pos, &len, NULL, 0) == -1)
        return 0;
    return pos;
}

#endif
