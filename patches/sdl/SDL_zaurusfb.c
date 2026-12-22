/*
 * SDL_zaurusfb.c — zaurus_os addition to the X11 video drivers of SDL 1.2 and
 * SDL2 (patches/sdl, copied into src/video/x11 by scripts/04_build_libs.sh):
 * the window of an SDL program is shown by writing its changed lines straight
 * into the frame buffer instead of XPutImage.
 *
 * On the SL-C860 the X server (wsfb) draws into a shadow copy of the screen
 * and copies changed areas into the memory of the ATI W100, which takes
 * writes at ~14 MB/s: a 640x480 frame costs 44 ms there, after the X server's
 * own copy. Here each line of the update is compared with what the frame
 * buffer shows and only the part that differs is stored, once, as 32-bit
 * words (never read back: reads are slower still).
 *
 * Used while the window is mapped and not covered by another one (X reports
 * it with VisibilityNotify), lies inside the screen at an even x, has an even
 * width, and window and screen have 16 bits per pixel; the X screen must have
 * the frame buffer's size (not rotated: the W100 of the SL-C860 rotates in
 * hardware, the PXA LCD in QEMU does not). Otherwise the driver uses X as
 * before. X does not know what the screen shows there: after an Expose, a
 * move or a change of visibility the whole window is written again. X should
 * run without a cursor (-nocursor), its sprite puts back stale shadow pixels.
 *
 * SDL_ZAURUS_DIRECTFB=0 turns it off; =force also uses it when the screen
 * sizes differ, clipped to the frame buffer (tests in QEMU; the picture is
 * then wrong). SDL_ZAURUS_DIRECTFB_DEBUG=1 tells on stderr why it is not used.
 */
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <dev/wscons/wsconsio.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "SDL_zaurusfb.h"
#include "game_video.h"

static struct {
	int state;		/* 0 not tried yet, 1 frame buffer mapped, -1 not usable */
	int force;
	uint8_t *mem;
	int stride, fb_w, fb_h;
	Display *dpy;
	Window win;		/* the window shown directly (one), None if none */
	SDL_ZaurusFB_Translate translate;
	const uint8_t *pixels;	/* its image */
	int pitch, w, h, fullscreen;
	uint32_t *shown;	/* what the frame buffer shows of it, w / 2 words a line */
	int x, y, placed;	/* place on the screen; placed: x, y are known */
	int full;		/* the X server drew over it: write all of it */
	Window vis_win;		/* last VisibilityNotify */
	int unobscured;
	unsigned long updates, lines, words;
} z;

static int
debugging(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("SDL_ZAURUS_DIRECTFB_DEBUG") != NULL;
	return on;
}

static void
debug(const char *why)
{
	static const char *last;

	if (debugging() && why != last)
		fprintf(stderr, "SDL: frame buffer: %s\n", why);
	last = why;
}

#ifdef ZAURUS_W100_SDL
#include "w100_present.inc"
#endif

static void
report(void)
{
#ifdef ZAURUS_W100_SDL
    if (accel.enabled || accel.fills || accel.copies)
        fprintf(stderr,"SDL W100 fills=%lu copies=%lu\n",accel.fills,accel.copies);
#endif
	if (z.updates > 0)
		fprintf(stderr, "SDL: %lu updates straight into the frame buffer "
		    "(%lu lines, %lu KB)\n", z.updates, z.lines, z.words / 256);
}

static int
open_fb(void)
{
	struct wsdisplay_fbinfo info;
	const char *env = getenv("SDL_ZAURUS_DIRECTFB");
	int fd, mode = WSDISPLAYIO_MODE_DUMBFB;
	u_int stride;
	void *mem;

	if (z.state != 0)
		return z.state > 0;
	z.state = -1;
	if (env != NULL && strcmp(env, "0") == 0)
		return 0;
	z.force = env != NULL && strcmp(env, "force") == 0;
	if ((fd = open("/dev/ttyE0", O_RDWR)) == -1)
		return 0;
	if (ioctl(fd, WSDISPLAYIO_GINFO, &info) == -1 ||
	    ioctl(fd, WSDISPLAYIO_LINEBYTES, &stride) == -1 ||
	    info.depth != 16 || (stride & 3) != 0) {
		close(fd);
		return 0;
	}
	(void)ioctl(fd, WSDISPLAYIO_SMODE, &mode);	/* X has set it already */
	mem = mmap(NULL, (size_t)stride * info.height, PROT_READ | PROT_WRITE,
	    MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED) {
		close(fd);
		return 0;
	}
	z.mem = mem;
	z.stride = stride;
	z.fb_w = info.width;
	z.fb_h = info.height;
	z.state = 1;
#ifdef ZAURUS_W100_SDL
    w100_open(fd);
#endif
	atexit(report);
	return 1;
}

void
SDL_ZaurusFB_Window(Display *dpy, Window win, SDL_ZaurusFB_Translate translate,
    const void *pixels, int pitch, int w, int h, int bpp, int fullscreen)
{
	int scr = DefaultScreen(dpy);

	if (z.win != None && z.win != win) {
		debug("another window has it");
		return;
	}
	SDL_ZaurusFB_Forget(z.win);
	z.fullscreen = fullscreen;
	if (bpp != 16 || (pitch & 3) != 0 || (w & 1) != 0) {
		debug("window not 16 bits per pixel or odd width");
		return;
	}
	if (!open_fb()) {
		debug("no 16-bit frame buffer");
		return;
	}
	if (!z.force && (DisplayWidth(dpy, scr) != z.fb_w ||
	    DisplayHeight(dpy, scr) != z.fb_h || w > z.fb_w || h > z.fb_h)) {
		debug("the X screen is not the frame buffer (rotated)");
		return;
	}
	if ((z.shown = malloc((size_t)w * 2 * h)) == NULL)
		return;
	z.dpy = dpy;
	z.win = win;
	z.translate = translate;
	z.pixels = pixels;
	z.pitch = pitch;
	z.w = w;
	z.h = h;
	z.placed = 0;
	z.full = 1;
	if (debugging())
		fprintf(stderr, "SDL: frame buffer: window 0x%lx %dx%d ready\n",
		    (unsigned long)win, w, h);
}

void
SDL_ZaurusFB_Forget(Window win)
{
	if (win == None || win != z.win)
		return;
	gv_stop();
	free(z.shown);
	z.shown = NULL;
	z.pixels = NULL;
	z.win = None;
}

/* Lines ry..ry+rh-1, pixels rx..rx+rw-1 (whole words) of the window: only
 * the words that differ from z.shown, or all of them */
static void
write_rect(int rx, int ry, int rw, int rh, int all)
{
	int y, f, l, i, w0, w1;

	if (rx < 0) {
		rw += rx;
		rx = 0;
	}
	if (ry < 0) {
		rh += ry;
		ry = 0;
	}
	if (rx + rw > z.w)
		rw = z.w - rx;
	if (ry + rh > z.h)
		rh = z.h - ry;
	if (z.x + rx + rw > z.fb_w)	/* force: clipped to the frame buffer */
		rw = z.fb_w - z.x - rx;
	if (z.y + ry + rh > z.fb_h)
		rh = z.fb_h - z.y - ry;
	if (rw <= 0 || rh <= 0)
		return;
#ifdef ZAURUS_W100_SDL
	if (z.state < 0 || (accel.enabled && w100_present(rx,ry,rw,rh,all)))
		return;
	if (!all && accel.enabled) w100_scroll(rx,ry,rw,rh);
	if (z.state < 0) return;
#endif
	w0 = rx / 2;
	w1 = (rx + rw - 1) / 2;
	for (y = ry; y < ry + rh; y++) {
		const uint32_t *src = (const uint32_t *)(z.pixels + (size_t)y * z.pitch);
		uint32_t *shown = z.shown + (size_t)y * (z.w / 2);
		volatile uint32_t *dst = (volatile uint32_t *)(z.mem +
		    (size_t)(z.y + y) * z.stride + z.x * 2);

		f = w0;
		l = w1;
		if (!all) {
			while (f <= l && src[f] == shown[f])
				f++;
			if (f > l)
				continue;
			while (src[l] == shown[l])
				l--;
		}
		for (i = f; i <= l; i++)
			dst[i] = shown[i] = src[i];
		z.lines++;
		z.words += l - f + 1;
	}
}

int
SDL_ZaurusFB_Usable(void)
{
	Window child;
	int x, y;

	if (z.win == None || z.state < 0)
		return 0;
	if (z.vis_win != z.win || !z.unobscured) {
		debug(z.vis_win != z.win ? "no VisibilityNotify for the window yet" :
		    "window covered");
		return 0;
	}
	if (!z.placed) {
		if (!z.translate(z.dpy, z.win, DefaultRootWindow(z.dpy), 0, 0,
		    &x, &y, &child))
			return 0;
		z.x = x;
		z.y = y;
		z.placed = 1;
		if (debugging())
			fprintf(stderr, "SDL: frame buffer: window at %d,%d\n", x, y);
	}
	if (z.x < 0 || z.y < 0 || (z.x & 1) != 0 ||
	    (!z.force && (z.x + z.w > z.fb_w || z.y + z.h > z.fb_h))) {
		debug("window partly off the screen or at an odd x");
		return 0;
	}
	if (z.fullscreen && !z.force && z.w <= WB_PITCH && z.h <= WB_LINES &&
	    gv_present((const uint16_t *)z.pixels, z.w, z.h, z.pitch / 2, 0)) {
		z.full = 1;
		gv_frame("VGA");
		z.updates++;
		return 1;
	}
	if (z.full) {
		debug("writing the window straight into the frame buffer");
		write_rect(0, 0, z.w, z.h, 1);
		z.full = 0;
		if (z.state < 0)
			return 0;
	}
	gv_frame(accel.enabled ? "VGA 2D" : "VGA");
	z.updates++;
	return 1;
}

void
SDL_ZaurusFB_Rect(int x, int y, int w, int h)
{
	if (!gv) write_rect(x, y, w, h, 0);
}

void
SDL_ZaurusFB_SyncDiscard(Display *dpy)
{
	XEvent ev;

	XSync(dpy, False);
	while (XCheckTypedEvent(dpy, VisibilityNotify, &ev))
		SDL_ZaurusFB_Event(&ev);
	XSync(dpy, True);
}

void
SDL_ZaurusFB_Event(const XEvent *ev)
{
	switch (ev->type) {
	case VisibilityNotify:
		z.vis_win = ev->xvisibility.window;
		z.unobscured = ev->xvisibility.state == VisibilityUnobscured;
		if (!z.unobscured || z.vis_win != z.win) gv_stop();
		z.full = 1;
		if (debugging())
			fprintf(stderr, "SDL: frame buffer: window 0x%lx %s\n",
			    (unsigned long)z.vis_win, z.unobscured ? "unobscured" :
			    ev->xvisibility.state == VisibilityPartiallyObscured ?
			    "partly covered or off the screen" : "covered");
		break;
	case UnmapNotify:
		if (ev->xunmap.window == z.vis_win)
			z.unobscured = 0;
		if (!z.unobscured) gv_stop();
		break;
	case ConfigureNotify:		/* moved or resized (SDL 1.2: its parent) */
		gv_stop();
		z.placed = 0;
		z.full = 1;
		break;
	case Expose:
		if (ev->xexpose.window == z.win && z.win != None) {
			z.full = 1;
			if (ev->xexpose.count == 0)
				(void)SDL_ZaurusFB_Usable();	/* rewrite it now */
		}
		break;
	}
}
