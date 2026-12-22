/*
 * ui.h — drawing primitives shared by pda_home and pda_games: a 640x480 RGB565
 * frame buffer in memory (shown with XPutImage) and the built-in 8x16 font.
 * They draw into ui_buf (ui_w x ui_h): fb, or in the tablet position the
 * portrait canvas, turned into fb to be shown (below).
 */
#ifndef PDA_UI_H
#define PDA_UI_H

#include <stdint.h>
#include "locale_ui.h"
#include "window.h"
#include "x11_present.h"
#include <string.h>

#define SCREEN_W 640
#define SCREEN_H 480
#ifdef PDA_RELEASE_CANVAS
static uint16_t *fb, *ui_buf;
#else
static uint16_t fb[SCREEN_W * SCREEN_H];

static uint16_t *ui_buf = fb;
#endif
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

static void draw_char(int x, int y, int c, uint16_t fg, int scale) {
    unsigned char ch = (unsigned char)c;
    const unsigned char *bitmap = c >= 1024 && c < 1120 ? cyr[c-1024] : &fontdata_8x16[ch * 16];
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
        unsigned ch = (unsigned char)*s;
        if ((ch == 0xd0 || ch == 0xd1) && (s[1] & 0xc0) == 0x80) {
            ch = (ch & 31)*64 + (s[1] & 63);
            s++;
        }
        draw_char(x, y, ch, fg, scale);
        x += 8 * scale;
        s++;
    }
}

/* Common chrome for the launcher and the full-screen applications. */
#define UI_BG      (paper ? rgb(235,240,245) : rgb(9, 20, 40))
#define UI_PANEL   (paper ? rgb(255,255,255) : rgb(24, 40, 57))
#define UI_FOCUS   (paper ? rgb(214,234,244) : rgb(30, 57, 73))
#define UI_BORDER  (paper ? rgb(164,183,205) : rgb(51, 65, 85))
#define UI_TEXT    (paper ? rgb(18,39,62) : rgb(248, 250, 252))
#define UI_MUTED   (paper ? rgb(59,83,104) : rgb(164, 183, 205))
#define UI_MINT    (paper ? rgb(0,110,100) : rgb(80, 228, 205))
#define UI_ACCENT  (paper ? rgb(183,65,10) : rgb(255, 128, 24))
#define UI_BAR     (paper ? rgb(219,230,241) : rgb(12, 31, 47))

#include "rettyx.h"

static inline void ui_header(const char *title) {
    fill_rect(0, 0, ui_w, 46, UI_BAR);
    rettyx_logo(12, 16, 2);
    fill_rect(90,12,40,22,UI_MINT);
    draw_string(94,15,"Z860",UI_BG,1);
    fill_rect(137, 12, 1, 22, UI_BORDER);
    draw_string(150, 16, title, UI_TEXT, 1);
    fill_rect(0, 46, ui_w, 2, UI_PANEL);
}

enum { WIN_NONE, WIN_MIN, WIN_CLOSE };
static inline int window_hit(int x,int y,int width) {
    if (y<0 || y>=46 || x>=ui_w) return WIN_NONE;
    if (x>=ui_w-width) return WIN_CLOSE;
    if (x>=ui_w-2*width && desktop_id()) return WIN_MIN;
    return WIN_NONE;
}

static inline void mint_rect(int x,int y,int w,int h) {
    fill_rect(x,y,w,h,paper ? UI_MINT : WIN_MINT);
}
static inline void orange_rect(int x,int y,int w,int h) {
    fill_rect(x,y,w,h,paper ? UI_ACCENT : WIN_ORANGE);
}
static inline void window_control(int x,int y,int width,int glyph) {
    fill_rect(x,y-12,width-1,24,paper ? UI_PANEL : WIN_DARK);
    window_glyph(x+width/2,y,glyph,glyph==GLYPH_CLOSE ? orange_rect : mint_rect);
}
/* The complete header height stays tappable even above and below the icon. */
static inline void window_buttons(int width) {
    if (desktop_id()) window_control(ui_w-2*width,23,width,GLYPH_MIN);
    window_control(ui_w-width,23,width,GLYPH_CLOSE);
}

static inline void ui_footer(int y) {
    fill_rect(0, y, ui_w, ui_h - y, UI_BAR);
    fill_rect(0, y, ui_w, 1, UI_BORDER);
}

static inline void ui_button(int x, int y, int w, int h, const char *label, int primary) {
    fill_rect(x + 4, y + 6, w - 8, h - 12, primary ? UI_MINT : UI_PANEL);
    draw_string(x + (w - 8 * cells(label)) / 2, y + (h - 16) / 2,
                label, primary ? UI_BG : UI_TEXT, 1);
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
#include "position.h"

#ifdef PDA_RELEASE_CANVAS
static uint16_t *pfb;
#else
static uint16_t pfb[PW * PH];
#endif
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

enum { SAVE_WAIT, SAVE_WRITE, SAVE_DISCARD, SAVE_CANCEL };
static inline void save_dialog(void) {
    int x=ui_w/2-222,y=ui_h/2-64;
    fill_rect(x,y,444,128,UI_BAR);
    draw_rect(x,y,444,128,2,UI_ACCENT);
    draw_string(x+16,y+24,TR("Save changes before closing?","Сохранить изменения перед выходом?"),UI_TEXT,1);
    ui_button(x+8,y+60,140,54,TR("S  Save","S  Сохранить"),1);
    ui_button(x+152,y+60,140,54,TR("D  Discard","D  Не сохранять"),0);
    ui_button(x+296,y+60,140,54,TR("N  Cancel","N  Отмена"),0);
}
static inline int save_choice(XEvent *e) {
    if (e->type==KeyPress) {
        KeySym k=XLookupKeysym(&e->xkey,0);
        if (k=='s') return SAVE_WRITE;
        if (k=='d') return SAVE_DISCARD;
        if (k=='n' || k==0xff1b) return SAVE_CANCEL;
    } else if (e->type==ButtonPress) {
        int x=e->xbutton.x,y=e->xbutton.y;
        if (portrait) to_portrait(x,y,&x,&y);
        x-=ui_w/2-222; y-=ui_h/2-64;
        if (y>=60 && y<114 && x>=8 && x<436 && (x-8)%144<140)
            return SAVE_WRITE+(x-8)/144;
    }
    return SAVE_WAIT;
}
#endif
