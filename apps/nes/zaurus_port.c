/*
 * zaurus_port.c — SDL 1.2 front-end for the PeakRacing/nes core (third_party/nes)
 * on the Sharp Zaurus: works under X11 and directly on the wscons framebuffer
 * (SDL_VIDEODRIVER=wscons), RGB565 output scaled 2x (512x480) and centred on
 * the 640x480 screen, 22050 Hz mono sound, battery saves and save states in
 * /games/saves (NES_SAVE_DIR) as <game>.sav and <game>.nessave.
 *
 * Keys: arrows = D-pad, X = A, Z = B, Enter = Start, Space = Select,
 *       F5 or 5 = save state, F8 or 8 = load state, Esc (Cancel) or Q = quit.
 *
 * On the SL-C860 the window stays an X window (keyboard, focus), but frames
 * are written straight into the W100 frame buffer under it: the W100 takes
 * only ~14 MB/s, and going through X (shadow frame buffer) doubled the cost
 * of a frame to ~70 ms. Only lines that changed since the last frame are
 * written. NES_SCALE=2 (default), 2s (every other line, like a CRT: half
 * the data) or 1; NES_DIRECTFB=0 draws through X as on other screens.
 */
#include "../../experimental/w100/game_video.h"
#include "nes.h"

#include <SDL.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <dev/wscons/wsconsio.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SCREEN_W	640
#define SCREEN_H	480
/* NES_SCALE=1: 256x240 in the middle, a quarter of the pixels to push to the screen */
static int scale = 2;
#define OFF_X		((SCREEN_W - NES_WIDTH * scale) / 2)
#define OFF_Y		((SCREEN_H - NES_HEIGHT * scale) / 2)
#define SAVE_DIR	"/games/saves"

static SDL_Surface *screen;
static Uint32 next_frame_ms, start_ms;
static unsigned long frames, drawn, exit_after;
static Uint32 update_ms, delay_ms;	/* time spent showing frames and waiting */	/* NES_EXIT_AFTER=<frames>: quit by itself (tests) */
static int quit_requested;

/* direct frame buffer output (see above) */
static Uint8 *fbmem;
static unsigned fbstride;
static int scanlines;			/* NES_SCALE=2s */
static Uint16 prevframe[NES_WIDTH * NES_HEIGHT];
static int prev_valid;			/* 0: write every line next frame */
static unsigned long lines_written;

/* Map the LCD frame buffer when it is 640x480x16 and not rotated (SL-C860). */
static void
open_directfb(void)
{
	struct wsdisplay_fbinfo info;
	const char *env = getenv("NES_DIRECTFB");
	char drv[16];
	int fd, mode = WSDISPLAYIO_MODE_DUMBFB;
	void *mem;

	if (env != NULL && strcmp(env, "0") == 0)
		return;
	if (SDL_VideoDriverName(drv, sizeof(drv)) == NULL || strcmp(drv, "x11") != 0)
		return;
	if ((fd = open("/dev/ttyE0", O_RDWR)) == -1)
		return;
	if (ioctl(fd, WSDISPLAYIO_GINFO, &info) == -1 ||
	    ioctl(fd, WSDISPLAYIO_LINEBYTES, &fbstride) == -1 || info.depth != 16 ||
	    ((info.width != SCREEN_W || info.height != SCREEN_H) &&
	    (env == NULL || strcmp(env, "force") != 0))) {	/* force: tests on other screens */
		close(fd);
		return;
	}
	(void)ioctl(fd, WSDISPLAYIO_SMODE, &mode);	/* X has set it already */
	mem = mmap(NULL, (size_t)fbstride * info.height, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED) {
		close(fd);
		return;
	}
	fbmem = mem;
	fprintf(stderr, "nes: drawing straight into the frame buffer (%ux%u)\n",
	    info.width, info.height);
}

/* One NES line into the frame buffer: 32-bit stores only, never a read of it. */
static void
fb_line(int y, const Uint16 *src, int w)
{
	volatile Uint32 *dst = (volatile Uint32 *)(fbmem + (OFF_Y + y * scale) * fbstride + OFF_X * 2);
	static Uint32 wide[NES_WIDTH];
	int x;

	if (scale == 1) {
		const Uint32 *s2 = (const Uint32 *)src;
		for (x = 0; x < w / 2; x++)
			dst[x] = s2[x];
		return;
	}
	for (x = 0; x < w; x++)
		dst[x] = wide[x] = (Uint32)src[x] * 0x00010001u;	/* pixel, pixel */
	if (!scanlines) {
		dst = (volatile Uint32 *)((volatile Uint8 *)dst + fbstride);
		for (x = 0; x < w; x++)
			dst[x] = wide[x];
	}
}

void *nes_malloc(int num) { return malloc(num); }
void nes_free(void *address) { free(address); }
void *nes_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
void *nes_memset(void *s, int c, size_t n) { return memset(s, c, n); }
int nes_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }

FILE *nes_fopen(const char *filename, const char *mode) { return fopen(filename, mode); }
size_t nes_fread(void *p, size_t s, size_t n, FILE *f) { return fread(p, s, n, f); }
size_t nes_fwrite(const void *p, size_t s, size_t n, FILE *f) { return fwrite(p, s, n, f); }
int nes_fseek(FILE *f, long int off, int whence) { return fseek(f, off, whence); }
int nes_fclose(FILE *f) { return fclose(f); }
long nes_ftell(FILE *f) { return ftell(f); }
int nes_remove(const char *filename) { return remove(filename); }

/*
 * ---- sound: the core pushes one frame of U8 samples, SDL 1.2 pulls ----
 * Single-producer/single-consumer ring without SDL_LockAudio: with the BSD
 * audio driver of SDL 1.2 on NetBSD, locking from the emulation thread hung
 * the game after ~0.5 s. Only the emulation thread moves ring_wr, only the
 * audio callback moves ring_rd; when the ring is full new samples are dropped.
 */
#define RING_SIZE	8192			/* power of two, ~0.37 s at 22050 Hz */
static Uint8 ring[RING_SIZE];
static volatile unsigned ring_rd, ring_wr;
static int audio_open;

static void
audio_cb(void *userdata, Uint8 *stream, int len)
{
	static Uint8 last = 0x80;
	unsigned rd = ring_rd, wr = ring_wr;
	int i;

	(void)userdata;
	/* When emulation falls behind, hold the last level instead of jumping
	 * to silence: a short gap then sounds like a dull blip, not a click. */
	for (i = 0; i < len; i++)
		stream[i] = last = (rd != wr) ? ring[rd++ & (RING_SIZE - 1)] : last;
	ring_rd = rd;
}

int
nes_sound_output(uint8_t *buffer, size_t len)
{
	size_t i;

	unsigned wr = ring_wr;

	if (!audio_open || wr - ring_rd + len > RING_SIZE)	/* full: drop this frame */
		return 0;
	for (i = 0; i < len; i++)
		ring[wr++ & (RING_SIZE - 1)] = buffer[i];
	__sync_synchronize();				/* samples before the index */
	ring_wr = wr;
	return 0;
}

int
nes_initex(nes_t *nes)
{
	SDL_AudioSpec want;

	nes->nes_rom.sram_persist = 1;		/* keep battery saves (<game>.sav) */
	/* Window name and class before the window exists, so ctwm maps it without a title bar. */
	setenv("SDL_VIDEO_X11_WMCLASS", "nes", 0);
	if (getenv("NES_SCALE") != NULL) {
		if (strcmp(getenv("NES_SCALE"), "1") == 0)
			scale = 1;
		else if (strcmp(getenv("NES_SCALE"), "2s") == 0)
			scanlines = 1;
	}
	if (getenv("NES_EXIT_AFTER") != NULL)
		exit_after = strtoul(getenv("NES_EXIT_AFTER"), NULL, 10);
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
		fprintf(stderr, "nes: SDL_Init: %s\n", SDL_GetError());
		return -1;
	}
	SDL_WM_SetCaption("NES", "NES");
	screen = SDL_SetVideoMode(SCREEN_W, SCREEN_H, 16, SDL_SWSURFACE);
	if (screen == NULL || screen->format->BitsPerPixel != 16) {
		fprintf(stderr, "nes: need a 640x480 16-bit display: %s\n", SDL_GetError());
		return -1;
	}
	SDL_ShowCursor(SDL_DISABLE);
	/* Under X the window manager may not give the new window the focus: take the keyboard. */
	SDL_WM_GrabInput(SDL_GRAB_ON);
	SDL_FillRect(screen, NULL, 0);
	SDL_UpdateRect(screen, 0, 0, 0, 0);
	open_directfb();

	memset(&want, 0, sizeof(want));
	want.freq = NES_APU_SAMPLE_RATE;
	want.format = AUDIO_U8;
	want.channels = 1;
	/* 1024 samples = 46 ms: room for a frame that has to rewrite the whole screen
	 * (~35 ms on the W100) without the sound running dry; NES_AUDIO_SAMPLES overrides */
	want.samples = getenv("NES_AUDIO_SAMPLES") ? (Uint16)atoi(getenv("NES_AUDIO_SAMPLES")) : 1024;
	want.callback = audio_cb;
	if (SDL_OpenAudio(&want, NULL) == 0) {
		audio_open = 1;
		SDL_PauseAudio(0);
	} else
		fprintf(stderr, "nes: no sound: %s\n", SDL_GetError());
	return 0;
}

int
nes_deinitex(nes_t *nes)
{
	Uint32 ms = SDL_GetTicks() - start_ms;

	(void)nes;
	fprintf(stderr, "nes: %lu frames in %.1f s (%.1f fps), %lu drawn; "
	    "screen updates %.1f s, waiting %.1f s, emulation %.1f s (scale %d%s, %s, %lu lines written)\n",
	    frames, ms / 1000.0, ms ? frames * 1000.0 / ms : 0.0, drawn,
	    update_ms / 1000.0, delay_ms / 1000.0,
	    (ms - update_ms - delay_ms) / 1000.0, scale, scanlines ? "s" : "",
	    fbmem ? "frame buffer" : "X", lines_written);
	if (audio_open)
		SDL_CloseAudio();
	SDL_Quit();
	return 0;
}

/* Copy rows y1..y2 of the frame into the screen, each pixel doubled both ways. */
int
nes_draw(int x1, int y1, int x2, int y2, nes_color_t *color_data)
{
	int w = x2 - x1 + 1, x, y;
	Uint16 *row, *src = color_data;
	Uint32 *dst;

	if (fbmem != NULL) {
		Uint32 t0 = SDL_GetTicks();

		/* The core may submit several strips per frame. */
		if (scale == 2 && gv_start()) {
			for (y = y1; y <= y2; y++, src += w)
				memcpy(prevframe + y * NES_WIDTH + x1, src, (size_t)w * 2);
			update_ms += SDL_GetTicks() - t0;
			return 0;
		}
		for (y = y1; y <= y2; y++, src += w) {
			Uint16 *prev = prevframe + y * NES_WIDTH + x1;

			if (prev_valid && memcmp(prev, src, (size_t)w * 2) == 0)
				continue;		/* unchanged: not worth the slow bus */
			memcpy(prev, src, (size_t)w * 2);
			fb_line(y, src, w);
			lines_written++;
		}
		prev_valid = 1;
		update_ms += SDL_GetTicks() - t0;
		return 0;
	}
	if (SDL_MUSTLOCK(screen) && SDL_LockSurface(screen) != 0)
		return -1;
	for (y = y1; y <= y2; y++, src += w) {
		row = (Uint16 *)((Uint8 *)screen->pixels + (OFF_Y + y * scale) * screen->pitch) + OFF_X + x1 * scale;
		if (scale == 1) {
			memcpy(row, src, (size_t)w * 2);
			continue;
		}
		dst = (Uint32 *)row;			/* OFF_X is even: 32-bit aligned */
		for (x = 0; x < w; x++)
			dst[x] = (Uint32)src[x] * 0x00010001u;	/* pixel, pixel */
		memcpy((Uint8 *)row + screen->pitch, row, (size_t)w * 2 * 2);
	}
	if (SDL_MUSTLOCK(screen))
		SDL_UnlockSurface(screen);
	return 0;
}

static void
state(nes_t *nes, int save)
{
	char path[NES_PATH_MAX];
	int ok;

	if (nes_state_default_path(nes, path, sizeof(path)) != NES_OK)
		return;
	ok = (save ? nes_state_save(nes, path) : nes_state_load(nes, path)) == NES_OK;
	fprintf(stderr, "nes: state %s %s: %s\n", save ? "save" : "load", ok ? "ok" : "FAILED", path);
}

static void
key(nes_t *nes, SDLKey sym, int down)
{
	switch (sym) {
	case SDLK_UP:		nes->nes_cpu.joypad.U1 = down; break;
	case SDLK_DOWN:		nes->nes_cpu.joypad.D1 = down; break;
	case SDLK_LEFT:		nes->nes_cpu.joypad.L1 = down; break;
	case SDLK_RIGHT:	nes->nes_cpu.joypad.R1 = down; break;
	case SDLK_x:		nes->nes_cpu.joypad.A1 = down; break;
	case SDLK_z:		nes->nes_cpu.joypad.B1 = down; break;
	case SDLK_RETURN:	nes->nes_cpu.joypad.ST1 = down; break;
	case SDLK_SPACE:	nes->nes_cpu.joypad.SE1 = down; break;
	case SDLK_F5: case SDLK_5:	if (down) state(nes, 1); break;
	case SDLK_F8: case SDLK_8:	if (down) state(nes, 0); break;
	case SDLK_ESCAPE: case SDLK_q:	if (down) quit_requested = 1; break;
	default:		break;
	}
}

void
nes_frame(nes_t *nes)
{
	SDL_Event ev;
	Uint32 now, frame_ms = 1000u / (Uint32)nes->timing.frame_rate;
	Sint32 late;
	static unsigned skipped;

	/* The core drew this frame only when the skip counter is 0. */
	if (nes->nes_frame_skip_count == 0) {
		if (gv) {
			Uint32 t0 = SDL_GetTicks();
			if (!gv_present(prevframe, NES_WIDTH, NES_HEIGHT, NES_WIDTH, 0)) {
				for (int y = 0; y < NES_HEIGHT; y++)
					fb_line(y, prevframe + y * NES_WIDTH, NES_WIDTH);
				prev_valid = 1;
			}
			update_ms += SDL_GetTicks() - t0;
		} else if (fbmem == NULL) {
			Uint32 t0 = SDL_GetTicks();
			SDL_UpdateRect(screen, OFF_X, OFF_Y, NES_WIDTH * scale, NES_HEIGHT * scale);
			update_ms += SDL_GetTicks() - t0;
		}
		drawn++;
		gv_frame(fbmem ? "VGA" : "X11");
	}
	/* Something may have drawn over the window (X repaints it from SDL's black
	 * surface): rewrite every line now and then. */
	if (frames % 60 == 0)
		prev_valid = 0;
	if (frames++ == 0)
		start_ms = SDL_GetTicks();
	if (exit_after != 0 && frames >= exit_after)
		quit_requested = 1;
	while (SDL_PollEvent(&ev)) {
		if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP)
			key(nes, ev.key.keysym.sym, ev.type == SDL_KEYDOWN);
		else if (ev.type == SDL_QUIT)
			quit_requested = 1;
		else if (ev.type == SDL_VIDEOEXPOSE || ev.type == SDL_ACTIVEEVENT)
			prev_valid = 0;
	}
	if (quit_requested)
		nes->nes_quit = 1;

	/*
	 * 60 (or 50) frames per second. When emulation is late, do not wait and
	 * do not draw the next frame (the game logic and the sound still run
	 * every frame), at most NES_FRAME_SKIP in a row; when it is hopelessly
	 * late (more than 4 frames) restart the schedule instead of catching up.
	 * The core increments the skip counter after this call and draws when
	 * it wraps to 0.
	 */
	now = SDL_GetTicks();
	if (next_frame_ms == 0)
		next_frame_ms = now;
	next_frame_ms += frame_ms;
	late = (Sint32)(now - next_frame_ms);
	if (late > 4 * (Sint32)frame_ms)
		next_frame_ms = now;
	else if (late < -1) {
		SDL_Delay((Uint32)(-late - 1));
		delay_ms += (Uint32)(-late - 1);
	}
	if (late > (Sint32)(frame_ms / 2) && skipped < NES_FRAME_SKIP) {
		nes->nes_frame_skip_count = 0;		/* -> 1: skip */
		skipped++;
	} else {
		nes->nes_frame_skip_count = NES_FRAME_SKIP;	/* -> 0: draw */
		skipped = 0;
	}
}

/*
 * The core keeps <game>.sav and <game>.nessave next to the ROM (it derives them from
 * rom_path). Point rom_path into the save directory instead and load the battery RAM
 * from there; a .sav next to the ROM, already loaded by nes_load_file(), stays in use
 * until the first save in the new place.
 */
static void
use_save_dir(nes_t *nes, const char *rom)
{
	const char *dir = getenv("NES_SAVE_DIR"), *base = strrchr(rom, '/');
	char path[NES_PATH_MAX];

	if (dir == NULL || *dir == '\0')
		dir = SAVE_DIR;
	base = base ? base + 1 : rom;
	if (mkdir(dir, 0755) != 0 && access(dir, W_OK) != 0) {
		fprintf(stderr, "nes: cannot use %s, saves stay next to the ROM\n", dir);
		return;
	}
	if ((size_t)snprintf(path, sizeof(path), "%s/%s", dir, base) >= sizeof(path))
		return;
	strcpy(nes->nes_rom.rom_path, path);
	(void)nes_sram_load(nes);
}

int
main(int argc, char **argv)
{
	nes_t *nes;
	int ret;

	if (argc != 2) {
		fprintf(stderr, "usage: nes game.nes\n");
		return 2;
	}
	if ((nes = nes_init()) == NULL)
		return 1;
	if ((ret = nes_load_file(nes, argv[1])) != 0) {
		fprintf(stderr, "nes: cannot load %s\n", argv[1]);
		nes_deinit(nes);
		return 1;
	}
	use_save_dir(nes, argv[1]);
	nes_run(nes);
	nes_unload_file(nes);
	nes_deinit(nes);
	return 0;
}
