/*
 * doomgeneric_zaurus.c — doomgeneric backend for the Sharp Zaurus (NetBSD, X11).
 *
 * Doom draws its native 320x200 with 256 colours (CMAP256; built with
 * -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200). On the SL-C860 the
 * window stays an X window (keyboard, touch) but frames are written straight
 * into the W100 frame buffer under it, doubled to 640x400 in the middle of the
 * 640x480 screen, and only the part of a line that changed since the last
 * frame: the W100 takes only ~14 MB/s, a whole 640x400 frame through X (no
 * shared memory, then X's shadow frame buffer) cost far more. DOOM_SCALE=2i
 * (default) rewrites one of the two screen copies of a changed line per frame,
 * in turn (half the data); DOOM_SCALE=2 both; DOOM_SCALE=full fills the whole
 * 640x480, each line 2 or 3 rows high (12 rows per 5 lines: 4:3, as Doom looked
 * on the monitors of 1993; 20% more data than 2). DOOM_DIRECTFB=0, or a screen
 * that is not 640x480x16 unrotated (QEMU), goes through X. At exit a line with
 * the frame rate goes to stderr (/var/log/games.log). Sound: i_sound_zaurus.c.
 */

#include "../../experimental/w100/game_video.h"
#include "doomkeys.h"
#include "doomgeneric.h"
#include "i_video.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <dev/wscons/wsconsio.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#define ZAURUS_SCREEN_W 640
#define ZAURUS_SCREEN_H 480
#define DOOM_W          DOOMGENERIC_RESX                    /* 320 */
#define DOOM_H          DOOMGENERIC_RESY                    /* 200 */
#define DOOM_OFFSET_Y   ((ZAURUS_SCREEN_H - 2 * DOOM_H) / 2) /* 640x400 centred */

static Display *s_Display = NULL;
static Window s_Window = 0;
static int s_Screen = 0;
static GC s_Gc = 0;
static XImage *s_Image = NULL;

/* X path: the doubled picture as an RGB565 640x480 image */
static uint16_t s_ZaurusFB[ZAURUS_SCREEN_W * ZAURUS_SCREEN_H];

/* direct path */
static uint8_t *s_fb;                       /* mmap'ed frame buffer, or NULL */
static unsigned s_stride;
static int s_interlace = 1, s_field;
static int s_full;                          /* DOOM_SCALE=full: 640x480 */
static uint8_t s_prev[2][DOOM_W * DOOM_H];  /* what each screen copy of a line shows */
static int s_prev_valid;                    /* 0: rewrite every line next frame */
static uint32_t s_lut[256];                 /* palette index -> RGB565 pixel, twice */

static unsigned long s_frames, s_lines, s_words;
static uint32_t s_start_ms, s_draw_ms;

#define KEYQUEUE_SIZE 32
static unsigned short s_KeyQueue[KEYQUEUE_SIZE];
static unsigned int s_KeyQueueWriteIndex = 0;
static unsigned int s_KeyQueueReadIndex = 0;

static unsigned char convertToDoomKey(KeySym sym)
{
    switch (sym)
    {
    case XK_Return:
    case XK_KP_Enter:
        return KEY_ENTER;
    case XK_Escape:
        return KEY_ESCAPE;
    case XK_Left:
        return KEY_LEFTARROW;
    case XK_Right:
        return KEY_RIGHTARROW;
    case XK_Up:
        return KEY_UPARROW;
    case XK_Down:
        return KEY_DOWNARROW;
    case XK_Control_L:
    case XK_Control_R:
    case XK_x: case XK_X:       /* easier to reach on the Zaurus than Ctrl */
        return KEY_FIRE;
    case XK_space:
        return KEY_USE;
    case XK_Shift_L:
    case XK_Shift_R:
        return KEY_RSHIFT;
    case XK_Tab:
        return KEY_TAB;
    case XK_1: case XK_KP_1: return '1';
    case XK_2: case XK_KP_2: return '2';
    case XK_3: case XK_KP_3: return '3';
    case XK_4: case XK_KP_4: return '4';
    case XK_5: return '5';
    case XK_6: return '6';
    case XK_7: return '7';
    case XK_y: case XK_Y: return 'y';
    case XK_n: case XK_N: return 'n';
    case XK_w: case XK_W: return KEY_UPARROW;
    case XK_s: case XK_S: return KEY_DOWNARROW;
    case XK_a: case XK_A: return KEY_LEFTARROW;
    case XK_d: case XK_D: return KEY_RIGHTARROW;
    default:
        return (unsigned char)tolower((int)(sym & 0x7f));
    }
}

static void addKeyToQueue(int pressed, KeySym sym)
{
    unsigned char key = convertToDoomKey(sym);
    if (!key) return;

    unsigned short keyData = (pressed << 8) | key;
    s_KeyQueue[s_KeyQueueWriteIndex] = keyData;
    s_KeyQueueWriteIndex = (s_KeyQueueWriteIndex + 1) % KEYQUEUE_SIZE;
}

/* Map the LCD frame buffer when it is 640x480x16 and not rotated (SL-C860). */
static void open_directfb(void)
{
    struct wsdisplay_fbinfo info;
    const char *env = getenv("DOOM_DIRECTFB");
    int fd, mode = WSDISPLAYIO_MODE_DUMBFB;
    void *mem;

    if (env != NULL && strcmp(env, "0") == 0)
        return;
    if ((fd = open("/dev/ttyE0", O_RDWR)) == -1)
        return;
    if (ioctl(fd, WSDISPLAYIO_GINFO, &info) == -1 ||
        ioctl(fd, WSDISPLAYIO_LINEBYTES, &s_stride) == -1 || info.depth != 16 ||
        ((info.width != ZAURUS_SCREEN_W || info.height != ZAURUS_SCREEN_H) &&
         (env == NULL || strcmp(env, "force") != 0))) {    /* force: tests on other screens */
        close(fd);
        return;
    }
    (void)ioctl(fd, WSDISPLAYIO_SMODE, &mode);   /* X has set it already */
    mem = mmap(NULL, (size_t)s_stride * info.height, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        close(fd);
        return;
    }
    s_fb = mem;
    printf("[Doom] drawing straight into the frame buffer (%ux%u)\n", info.width, info.height);
}

static uint32_t now_ms(void)
{
    struct timeval tp;
    gettimeofday(&tp, NULL);
    return (uint32_t)(tp.tv_sec * 1000 + tp.tv_usec / 1000);
}

static void report(void)
{
    uint32_t ms = now_ms() - s_start_ms;
    fprintf(stderr, "doom: %lu frames in %.1f s (%.1f fps); screen updates %.1f s (%s%s, "
            "%lu lines, %lu words written)\n", s_frames, ms / 1000.0,
            ms ? s_frames * 1000.0 / ms : 0.0, s_draw_ms / 1000.0,
            s_fb ? "frame buffer" : "X", s_full ? ", full" : s_fb && s_interlace ? ", 2i" : "",
            s_lines, s_words);
}

void DG_Init(void)
{
    const char *scale = getenv("DOOM_SCALE");

    memset(s_KeyQueue, 0, sizeof(s_KeyQueue));
    memset(s_ZaurusFB, 0, sizeof(s_ZaurusFB));

    s_Display = XOpenDisplay(NULL);
    if (!s_Display) {
        fprintf(stderr, "Error: Doom cannot connect to X11 display. Start X first.\n");
        exit(1);
    }

    s_Screen = XDefaultScreen(s_Display);
    Window root = XDefaultRootWindow(s_Display);
    int depth = XDefaultDepth(s_Display, s_Screen);

    s_Window = XCreateSimpleWindow(s_Display, root, 0, 0,
                                   ZAURUS_SCREEN_W, ZAURUS_SCREEN_H, 0,
                                   XBlackPixel(s_Display, s_Screen),
                                   XBlackPixel(s_Display, s_Screen));

    /* Full screen hint */
    XSetWindowAttributes win_attr;
    memset(&win_attr, 0, sizeof(win_attr));
    win_attr.override_redirect = 1;
    XChangeWindowAttributes(s_Display, s_Window, CWOverrideRedirect, &win_attr);

    XSelectInput(s_Display, s_Window, KeyPressMask | KeyReleaseMask | ButtonPressMask |
                 ExposureMask | FocusChangeMask);
    XMapWindow(s_Display, s_Window);
    XRaiseWindow(s_Display, s_Window);
    XSetInputFocus(s_Display, s_Window, 2 /* RevertToParent */, 0 /* CurrentTime */);

    s_Gc = XCreateGC(s_Display, s_Window, 0, NULL);

    s_Image = XCreateImage(s_Display, XDefaultVisual(s_Display, s_Screen),
                           depth, 2 /* ZPixmap */, 0, (char *)s_ZaurusFB,
                           ZAURUS_SCREEN_W, ZAURUS_SCREEN_H, 16, 0);
    XSync(s_Display, False);       /* the window is black on the screen before we draw */

    if (scale != NULL && strcmp(scale, "2") == 0)
        s_interlace = 0;
    if (scale != NULL && strcmp(scale, "full") == 0)
        s_full = 1, s_interlace = 0;
    open_directfb();
    s_start_ms = now_ms();
    atexit(report);
    printf("[Doom] Initialized Doom on Sharp Zaurus (%dx%d 16bpp, Doom %dx%d)\n",
           ZAURUS_SCREEN_W, ZAURUS_SCREEN_H, DOOM_W, DOOM_H);
}

/* First and last 32-bit word (4 pixels) where a line differs, or -1. */
static int diff_span(const uint32_t *now, const uint32_t *shown, int *last)
{
    int f = 0, l = DOOM_W / 4 - 1;

    while (f <= l && now[f] == shown[f])
        f++;
    if (f > l)
        return -1;
    while (now[l] == shown[l])
        l--;
    *last = l;
    return f;
}

/* First screen row of Doom line y, and how many rows it has */
static int row_of(int y)
{
    return s_full ? y * 12 / 5 : DOOM_OFFSET_Y + 2 * y;
}

static int rows_of(int y)
{
    return s_full ? (y + 1) * 12 / 5 - y * 12 / 5 : 2;
}

/* Doom pixels p0..p1 of line y into the frame buffer, doubled; 32-bit stores
 * only. copy: 0 all screen rows of the line, 1 the upper, 2 the lower. */
static void fb_line(int y, const uint8_t *src, int copy, int p0, int p1)
{
    volatile uint8_t *row = s_fb + (row_of(y) + (copy == 2)) * s_stride;
    volatile uint32_t *dst = (volatile uint32_t *)row;
    static uint32_t wide[DOOM_W];
    int x, r, n = copy ? 1 : rows_of(y);

    for (x = p0; x <= p1; x++)
        dst[x] = wide[x] = s_lut[src[x]];
    for (r = 1; r < n; r++) {
        dst = (volatile uint32_t *)(row + r * s_stride);
        for (x = p0; x <= p1; x++)
            dst[x] = wide[x];
    }
}

static void draw_direct(void)
{
    const uint8_t *src = (const uint8_t *)DG_ScreenBuffer;
    int full = !s_prev_valid, y;

    if (s_interlace)
        s_field ^= 1;
    for (y = 0; y < DOOM_H; y++, src += DOOM_W) {
        uint8_t *prev = s_prev[s_interlace ? s_field : 0] + y * DOOM_W;
        int f = 0, l = DOOM_W / 4 - 1;

        if (!full && (f = diff_span((const uint32_t *)src, (const uint32_t *)prev, &l)) < 0)
            continue;               /* unchanged: not worth the slow bus */
        memcpy(prev + 4 * f, src + 4 * f, (size_t)(l - f + 1) * 4);
        if (s_interlace && !full) {
            fb_line(y, src, s_field + 1, 4 * f, 4 * l + 3);
        } else {
            fb_line(y, src, 0, 4 * f, 4 * l + 3);
            if (s_interlace)        /* both copies show this line now */
                memcpy(s_prev[s_field ^ 1] + y * DOOM_W, src, DOOM_W);
        }
        s_lines++;
        s_words += (unsigned long)(l - f + 1) * 4;
    }
    s_prev_valid = 1;
}

static void draw_x11(void)
{
    const uint8_t *src = (const uint8_t *)DG_ScreenBuffer;

    for (int y = 0; y < DOOM_H; y++, src += DOOM_W) {
        uint32_t *row = (uint32_t *)(s_ZaurusFB + row_of(y) * ZAURUS_SCREEN_W);
        for (int x = 0; x < DOOM_W; x++)
            row[x] = s_lut[src[x]];
        for (int r = 1; r < rows_of(y); r++)
            memcpy(row + r * ZAURUS_SCREEN_W / 2, row, ZAURUS_SCREEN_W * 2);
    }
    XPutImage(s_Display, s_Window, s_Gc, s_Image, 0, 0, 0, 0, ZAURUS_SCREEN_W, ZAURUS_SCREEN_H);
    XFlush(s_Display);
}

void DG_DrawFrame(void)
{
    uint32_t t0;

    if (!s_Display) return;

    while (XPending(s_Display) > 0) {
        XEvent e;
        XNextEvent(s_Display, &e);
        if (e.type == KeyPress) {
            KeySym sym = XLookupKeysym(&e.xkey, 0);
            addKeyToQueue(1, sym);
        } else if (e.type == KeyRelease) {
            KeySym sym = XLookupKeysym(&e.xkey, 0);
            addKeyToQueue(0, sym);
        } else if (e.type == ButtonPress) {
            /* Touchscreen / Stylus tap: Fire weapon */
            addKeyToQueue(1, XK_Control_L);
            addKeyToQueue(0, XK_Control_L);
        } else if (e.type == Expose || e.type == FocusIn) {
            s_prev_valid = 0;       /* X repainted the window black: redraw it all */
        }
    }

    /* palette changes (damage, pick-ups): new colours for every pixel */
    if (palette_changed) {
        for (int i = 0; i < 256; i++) {
            uint32_t c = ((colors[i].r & 0xf8) << 8) | ((colors[i].g & 0xfc) << 3) | (colors[i].b >> 3);
            s_lut[i] = c * 0x00010001u;
        }
        palette_changed = false;
        s_prev_valid = 0;
    }

    t0 = now_ms();
    int presented = 0;
    if (s_fb && gv_start()) {
        static uint16_t pixels[320 * 200];
        const uint8_t *indices = (const uint8_t *)DG_ScreenBuffer;
        for (int i = 0; i < 320 * 200; i++)
            pixels[i] = (uint16_t)s_lut[indices[i]];
        presented = gv_present(pixels, 320, 200, 320, s_full);
        s_prev_valid = 0;
    }
    if (s_fb) {
        if (!presented) draw_direct();
    }
    else
        draw_x11();
    s_draw_ms += now_ms() - t0;
    s_frames++;
    gv_frame(s_fb ? "VGA" : "X11");
}

void DG_SleepMs(uint32_t ms)
{
    usleep(ms * 1000);
}

uint32_t DG_GetTicksMs(void)
{
    return now_ms();
}

int DG_GetKey(int *pressed, unsigned char *doomKey)
{
    if (s_KeyQueueReadIndex == s_KeyQueueWriteIndex) {
        return 0;
    }
    unsigned short keyData = s_KeyQueue[s_KeyQueueReadIndex];
    s_KeyQueueReadIndex = (s_KeyQueueReadIndex + 1) % KEYQUEUE_SIZE;
    *pressed = keyData >> 8;
    *doomKey = keyData & 0xFF;
    return 1;
}

void DG_SetWindowTitle(const char *title)
{
    if (s_Window && s_Display) {
        XStoreName(s_Display, s_Window, title);
    }
}

int main(int argc, char **argv)
{
    char *disp = getenv("DISPLAY");
    if (!disp || !*disp) {
        fprintf(stderr, "Error: DISPLAY environment variable not set. Run 'startx' first.\n");
        return 1;
    }

    doomgeneric_Create(argc, argv);
    while (1) {
        doomgeneric_Tick();
    }
    return 0;
}
