/*
 * infones_zaurus.cpp — SDL 1.2 front-end for the InfoNES core (third_party/infones,
 * Apache-2.0) on the Sharp Zaurus. InfoNES replaced the PeakRacing/nes core: on
 * the SL-C860 that one needed ~13 ms of the 16.7 ms of a frame for emulation
 * alone, leaving too little for drawing.
 *
 * Output: RGB565, 2x (512x480) in the middle of the 640x480 screen. On the
 * SL-C860 the window stays an X window (keyboard, focus) but frames are written
 * straight into the W100 frame buffer under it (the W100 takes only ~14 MB/s;
 * through X a frame cost ~70 ms), and only lines that changed since the last
 * frame are written (and of a line only the part from its first to its last
 * changed word). NES_SCALE=2, 2i (default: each frame rewrites only one of
 * the two copies of a line, in turn: half the data, no black lines), 2s (every
 * other line) or 1; NES_WIDE=1 (default) stretches 2x to the full 640 width
 * (2.5x across, close to how the NES looked on a TV; 25% more data, on the
 * C860 ~2% fewer frames shown), NES_WIDE=0 keeps 512 with borders;
 * NES_DIRECTFB=0 draws through X as on other screens.
 * Timing: NTSC 60.0988 or PAL 50.007 frames a second (PAL for "(Europe)" and
 * similar ROM names or a PAL header; NES_REGION=pal|ntsc overrides), on a
 * microsecond clock, nudged by at most 3% to keep about three frames of sound
 * queued in the kernel: the sound neither runs dry nor lags behind.
 * Sound: the five InfoNES channels mixed to 22050 Hz mono and written straight
 * to /dev/audio, one frame at a time, without blocking (not through SDL, whose
 * BSD audio kept up to 5 x 1024 samples queued out of sight); AUDIO_WSEEK says
 * how much is still waiting. NES_NOSOUND=1 or SDL_AUDIODRIVER=dummy: silent.
 * Frame skip: when emulation is late the next
 * frame is not drawn (logic and sound still run), at most MAX_SKIP in a row.
 * Battery saves: /games/saves/<game>.sav (NES_SAVE_DIR), raw 8 KB; save states
 * (F5 or 5 save, F8 or 8 load): /games/saves/<game>.state, a snapshot of the
 * core's globals (between the markers of infones_mark.cpp) with the pointers
 * into ROM/VROM moved to where this run has them.
 * Settings: /etc/nes.conf (key = value: scale, wide, region, sound_frames,
 * max_skip); the environment (NES_SCALE, NES_WIDE, NES_REGION, ...) wins.
 * Tests and measurements: NES_EXIT_AFTER=<frames> quits by itself;
 * NES_RECORD=<file> writes the pad of every frame, NES_REPLAY=<file> plays
 * it back instead of the keyboard (same frames, so runs can be compared;
 * no battery save then); NES_PROFILE=<file> samples the program counter
 * (SIGPROF) for an offline profile with nm. Exit status 3: unsupported mapper
 * (pda_games then starts nes-accurate).
 *
 * Keys: arrows = D-pad, X = A, Z = B, S = turbo A, A = turbo B (as on the Dendy
 *       pad), Enter = Start, Space = Select, F5/5 save state, F8/8 load state,
 *       Esc (Cancel) or Q = quit.
 */
#include "../../experimental/w100/game_video.h"
#include "InfoNES.h"
#include "InfoNES_System.h"
#include "InfoNES_pAPU.h"

#include <SDL.h>
#include <sys/audioio.h>
#include <sys/time.h>
#include <ctype.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <dev/wscons/wsconsio.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_W	640
#define SCREEN_H	480
#define SAVE_DIR	"/games/saves"
#define CONF_FILE	"/etc/nes.conf"
static int max_skip = 8;		/* frames in a row that may stay undrawn */
static int sound_frames = 3;		/* frames of sound kept queued in the kernel */

static int scale = 2;
static int scanlines;			/* NES_SCALE=2s */
static int interlace;			/* NES_SCALE=2i */
static int widescreen;			/* NES_WIDE=1: 640 wide (frame buffer only) */
#define OFF_X		(widescreen ? 0 : (SCREEN_W - NES_DISP_WIDTH * scale) / 2)
#define OFF_Y		((SCREEN_H - NES_DISP_HEIGHT * scale) / 2)

static SDL_Surface *screen;
static Uint32 start_ms, update_ms, delay_ms;
static long long next_us;		/* when the next frame is due (microseconds) */
static double frame_us = 1e6 / 60.0988;	/* NTSC; PAL 1e6 / 50.007 */
static unsigned long frames, drawn, exit_after, lines_written, words_written;
static int quit_requested;
static DWORD pad1, turbo;		/* turbo: buttons that fire on their own while held */
static char rom_path[1024], sav_path[1024], state_path[1024];
static int unsupported;			/* the core could not run this mapper */
static int state_request;		/* 1 save, 2 load, at the next V-blank */
static FILE *record_fp, *replay_fp;
static void state_io(int save);

/* The core works in RGB555: it marks the backdrop colour with bit 15
 * (PalTable[] | 0x8000) for sprite priority, a bit RGB565 would read as red.
 * Pixels are turned into RGB565 on the way to the screen, dropping that bit. */
WORD NesPalette[64];
#define TO565(p)	((Uint16)((((p) & 0x7fe0) << 1) | ((p) & 0x001f)))

static const BYTE NesPaletteRGB[64][3] = {
	{112,112,112}, { 32, 24,136}, {  0,  0,168}, { 64,  0,152},
	{136,  0,112}, {168,  0, 16}, {160,  0,  0}, {120,  8,  0},
	{ 64, 40,  0}, {  0, 64,  0}, {  0, 80,  0}, {  0, 56, 16},
	{ 24, 56, 88}, {  0,  0,  0}, {  0,  0,  0}, {  0,  0,  0},
	{184,184,184}, {  0,112,232}, { 32, 56,232}, {128,  0,240},
	{184,  0,184}, {224,  0, 88}, {216, 40,  0}, {200, 72,  8},
	{136,112,  0}, {  0,144,  0}, {  0,168,  0}, {  0,144, 56},
	{  0,128,136}, {  0,  0,  0}, {  0,  0,  0}, {  0,  0,  0},
	{248,248,248}, { 56,184,248}, { 88,144,248}, { 64,136,248},
	{240,120,248}, {248,112,176}, {248,112, 96}, {248,152, 56},
	{240,184, 56}, {128,208, 16}, { 72,216, 72}, { 88,248,152},
	{  0,232,216}, {  0,  0,  0}, {  0,  0,  0}, {  0,  0,  0},
	{248,248,248}, {168,224,248}, {192,208,248}, {208,200,248},
	{248,192,248}, {248,192,216}, {248,184,176}, {248,216,168},
	{248,224,160}, {224,248,160}, {168,240,184}, {176,248,200},
	{152,248,240}, {  0,  0,  0}, {  0,  0,  0}, {  0,  0,  0},
};

/* ---- settings: /etc/nes.conf, overridden by the environment ---- */
static char conf_keys[16][32], conf_vals[16][64];
static int conf_n;

static void
load_conf(void)
{
	FILE *f = fopen(CONF_FILE, "r");
	char line[160], *k, *v, *e;

	if (f == NULL)
		return;
	while (conf_n < 16 && fgets(line, sizeof(line), f) != NULL) {
		for (k = line; isspace((unsigned char)*k); k++)
			continue;
		if (*k == '#' || (v = strchr(k, '=')) == NULL)
			continue;
		*v++ = '\0';
		for (e = k + strlen(k); e > k && isspace((unsigned char)e[-1]); )
			*--e = '\0';
		while (isspace((unsigned char)*v))
			v++;
		for (e = v + strlen(v); e > v && isspace((unsigned char)e[-1]); )
			*--e = '\0';
		strlcpy(conf_keys[conf_n], k, sizeof(conf_keys[0]));
		strlcpy(conf_vals[conf_n++], v, sizeof(conf_vals[0]));
	}
	fclose(f);
}

/* Setting `key` of nes.conf, unless the environment has `env`; else `def`. */
static const char *
opt(const char *env, const char *key, const char *def)
{
	const char *e = getenv(env);
	int i;

	if (e != NULL && *e != '\0')
		return e;
	for (i = 0; i < conf_n; i++)
		if (strcmp(conf_keys[i], key) == 0)
			return conf_vals[i];
	return def;
}

/* ---- sound: one frame of samples at a time to /dev/audio ---- */
static int audio_fd = -1;
static unsigned frame_samples = 367;	/* samples the core makes per frame (PAL 441) */
static unsigned long audio_empty, audio_dropped, queued_sum, queued_n;

/* Samples still waiting in the kernel (8-bit mono: one byte each). */
static unsigned
audio_queued(void)
{
	u_long n;

	if (audio_fd < 0 || ioctl(audio_fd, AUDIO_WSEEK, &n) == -1)
		return 0;
	return (unsigned)n;
}

void
InfoNES_SoundInit(void)
{
}

int
InfoNES_SoundOpen(int samples_per_sync, int sample_rate)
{
	const char *drv = getenv("SDL_AUDIODRIVER");
	audio_info_t info;
	static BYTE silence[3 * 441];	/* up to 3 PAL frames */

	frame_samples = (unsigned)samples_per_sync;
	if (getenv("NES_NOSOUND") != NULL || (drv != NULL && strcmp(drv, "dummy") == 0))
		return 0;
	if ((audio_fd = open("/dev/audio", O_WRONLY | O_NONBLOCK)) == -1) {
		perror("nes: /dev/audio");
		return 0;
	}
	AUDIO_INITINFO(&info);
	info.mode = AUMODE_PLAY_ALL;		/* play every sample, no real-time skipping */
	info.play.sample_rate = (u_int)sample_rate;
	info.play.channels = 1;
	info.play.precision = 8;
	info.play.encoding = AUDIO_ENCODING_ULINEAR;
	if (ioctl(audio_fd, AUDIO_SETINFO, &info) == -1) {
		perror("nes: AUDIO_SETINFO");
		close(audio_fd);
		audio_fd = -1;
		return 0;
	}
	/* start with the target amount queued, so the first frames have a cushion */
	memset(silence, 0x80, sizeof(silence));
	(void)write(audio_fd, silence, (size_t)(sound_frames < 3 ? sound_frames : 3) * frame_samples);
	return 1;
}

void
InfoNES_SoundClose(void)
{
	if (audio_fd >= 0)
		close(audio_fd);
	audio_fd = -1;
}

/* 2 pulse, triangle, noise, DPCM: unsigned levels around 0x80 */
void
InfoNES_SoundOutput(int samples, BYTE *wave1, BYTE *wave2, BYTE *wave3, BYTE *wave4, BYTE *wave5)
{
	static BYTE mix[735];
	ssize_t n;
	int i;

	if (audio_fd < 0 || samples > (int)sizeof(mix))
		return;
	for (i = 0; i < samples; i++)
		mix[i] = (BYTE)((wave1[i] + wave2[i] + wave3[i] + wave4[i] + wave5[i]) / 5);
	if ((n = write(audio_fd, mix, (size_t)samples)) < samples)
		audio_dropped += (unsigned long)(samples - (n > 0 ? n : 0));	/* kernel buffer full */
}

/* ---- direct frame buffer output (SL-C860) ---- */
static Uint8 *fbmem;
static unsigned fbstride;
/* what each copy of a line on the screen shows (2i: the two copies differ) */
static Uint16 prevframe[2][NES_DISP_WIDTH * NES_DISP_HEIGHT] __attribute__((aligned(4)));
static int prev_valid;			/* 0: write every line next frame */
static int field;			/* 2i: copy of the lines written this frame */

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
	fbmem = (Uint8 *)mem;
	fprintf(stderr, "nes: drawing straight into the frame buffer (%ux%u)\n",
	    info.width, info.height);
}

/* Pixels p0..p1 (p0 even, p1 odd) of one NES line into the frame buffer: 32-bit
 * stores only, never a read of it. copy: 0 both screen lines (or the only one),
 * 1 the upper, 2 the lower. */
static void
fb_line(int y, const Uint16 *src, int copy, int p0, int p1)
{
	volatile Uint32 *dst = (volatile Uint32 *)(fbmem + (OFF_Y + y * scale + (copy == 2)) * fbstride + OFF_X * 2);
	static Uint32 wide[SCREEN_W / 2];
	int x, w0, w1;

	if (scale == 1) {
		for (x = p0 / 2; x <= p1 / 2; x++)
			dst[x] = TO565(src[2 * x]) | (Uint32)TO565(src[2 * x + 1]) << 16;
		return;
	}
	if (widescreen) {
		/* 4 pixels a b c d -> 10: a a a b b c c c d d = 5 words */
		for (x = p0 & ~3; x <= p1; x += 4) {
			Uint32 a = TO565(src[x]), b = TO565(src[x + 1]);
			Uint32 c = TO565(src[x + 2]), d = TO565(src[x + 3]);
			Uint32 *w = wide + x / 4 * 5;
			w[0] = a * 0x00010001u;
			w[1] = a | b << 16;
			w[2] = b | c << 16;
			w[3] = c * 0x00010001u;
			w[4] = d * 0x00010001u;
		}
		w0 = (p0 & ~3) / 4 * 5;
		w1 = (p1 | 3) / 4 * 5 + 4;
	} else {
		for (x = p0; x <= p1; x++)
			wide[x] = (Uint32)TO565(src[x]) * 0x00010001u;	/* pixel, pixel */
		w0 = p0;
		w1 = p1;
	}
	for (x = w0; x <= w1; x++)
		dst[x] = wide[x];
	if (!scanlines && copy == 0) {
		dst = (volatile Uint32 *)((volatile Uint8 *)dst + fbstride);
		for (x = w0; x <= w1; x++)
			dst[x] = wide[x];
	}
}

/* First and last 32-bit word (two pixels each) where a line differs from what
 * the screen shows, or -1 when it does not differ. */
static int
diff_span(const Uint32 *now, const Uint32 *shown, int *last)
{
	int f = 0, l = NES_DISP_WIDTH / 2 - 1;

	while (f <= l && now[f] == shown[f])
		f++;
	if (f > l)
		return -1;
	while (now[l] == shown[l])
		l--;
	*last = l;
	return f;
}

/* Show WorkFrame (called by the core only for frames that are drawn). */
void
InfoNES_LoadFrame()
{
	Uint32 t0 = SDL_GetTicks();
	const WORD *src = WorkFrame;
	int y, x;

	drawn++;
	gv_frame(fbmem ? "VGA" : "X11");
	if (fbmem != NULL) {
		if (scale == 2 && gv_start()) {
			for (int i = 0; i < NES_DISP_WIDTH * NES_DISP_HEIGHT; i++)
				prevframe[0][i] = TO565(src[i]);
			prev_valid = 0;
			if (gv_present(prevframe[0], NES_DISP_WIDTH, NES_DISP_HEIGHT,
			    NES_DISP_WIDTH, widescreen)) {
				update_ms += SDL_GetTicks() - t0;
				return;
			}
		}
		int full = !prev_valid;

		if (interlace)
			field ^= 1;
		for (y = 0; y < NES_DISP_HEIGHT; y++, src += NES_DISP_WIDTH) {
			Uint16 *prev = prevframe[interlace ? field : 0] + y * NES_DISP_WIDTH;
			int f = 0, l = NES_DISP_WIDTH / 2 - 1;

			/* unchanged parts are not worth the slow bus */
			if (!full && (f = diff_span((const Uint32 *)src, (const Uint32 *)prev, &l)) < 0)
				continue;
			memcpy(prev + 2 * f, src + 2 * f, (size_t)(l - f + 1) * 4);
			if (interlace && !full) {
				fb_line(y, src, field + 1, 2 * f, 2 * l + 1);
			} else {
				fb_line(y, src, 0, 2 * f, 2 * l + 1);
				if (interlace)		/* both copies show this line now */
					memcpy(prevframe[field ^ 1] + y * NES_DISP_WIDTH, src, NES_DISP_WIDTH * 2);
			}
			lines_written++;
			words_written += (unsigned long)(l - f + 1);
		}
		prev_valid = 1;
		update_ms += SDL_GetTicks() - t0;
		return;
	}
	if (SDL_MUSTLOCK(screen) && SDL_LockSurface(screen) != 0)
		return;
	for (y = 0; y < NES_DISP_HEIGHT; y++, src += NES_DISP_WIDTH) {
		Uint16 *row = (Uint16 *)((Uint8 *)screen->pixels + (OFF_Y + y * scale) * screen->pitch) + OFF_X;
		if (scale == 1) {
			for (x = 0; x < NES_DISP_WIDTH; x++)
				row[x] = TO565(src[x]);
			continue;
		}
		Uint32 *dst = (Uint32 *)row;
		for (x = 0; x < NES_DISP_WIDTH; x++)
			dst[x] = (Uint32)TO565(src[x]) * 0x00010001u;
		if (!scanlines)
			memcpy((Uint8 *)row + screen->pitch, row, NES_DISP_WIDTH * 2 * 2);
	}
	if (SDL_MUSTLOCK(screen))
		SDL_UnlockSurface(screen);
	SDL_UpdateRect(screen, OFF_X, OFF_Y, NES_DISP_WIDTH * scale, NES_DISP_HEIGHT * scale);
	update_ms += SDL_GetTicks() - t0;
}

/* ---- input, frame pacing and frame skip: called once per frame (V-blank) ---- */
static long long
now_us(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static void
key(SDLKey sym, int down)
{
	DWORD bit = 0;

	switch (sym) {
	case SDLK_x:		bit = 0x01; break;	/* A */
	case SDLK_z:		bit = 0x02; break;	/* B */
	case SDLK_SPACE:	bit = 0x04; break;	/* Select */
	case SDLK_RETURN:	bit = 0x08; break;	/* Start */
	case SDLK_UP:		bit = 0x10; break;
	case SDLK_DOWN:		bit = 0x20; break;
	case SDLK_LEFT:		bit = 0x40; break;
	case SDLK_RIGHT:	bit = 0x80; break;
	case SDLK_s:		/* turbo A */
	case SDLK_a:		/* turbo B */
		bit = sym == SDLK_s ? 0x01 : 0x02;
		if (down)
			turbo |= bit;
		else
			turbo &= ~bit;
		return;
	case SDLK_F5: case SDLK_5:
		if (down && replay_fp == NULL)
			state_request = 1;
		return;
	case SDLK_F8: case SDLK_8:
		if (down && replay_fp == NULL)
			state_request = 2;
		return;
	case SDLK_ESCAPE: case SDLK_q:
		if (down)
			quit_requested = 1;
		return;
	default:
		return;
	}
	if (down)
		pad1 |= bit;
	else
		pad1 &= ~bit;
}

void
InfoNES_PadState(DWORD *pdwPad1, DWORD *pdwPad2, DWORD *pdwSystem)
{
	SDL_Event ev;
	long long now, late;
	double period;
	int dry;
	static unsigned skipped;

	if (frames++ == 0)
		start_ms = SDL_GetTicks();
	if (exit_after != 0 && frames >= exit_after)
		quit_requested = 1;
	while (SDL_PollEvent(&ev)) {
		if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP)
			key(ev.key.keysym.sym, ev.type == SDL_KEYDOWN);
		else if (ev.type == SDL_QUIT)
			quit_requested = 1;
		else if (ev.type == SDL_VIDEOEXPOSE || ev.type == SDL_ACTIVEEVENT)
			prev_valid = 0;
	}
	/* turbo: pressed 2 frames, released 2 frames (15 presses a second) */
	*pdwPad1 = pad1 | ((frames & 2) ? turbo : 0);
	if (replay_fp != NULL) {
		int c = getc(replay_fp);
		if (c == EOF)
			quit_requested = 1;
		else
			*pdwPad1 = (DWORD)c;
	} else if (record_fp != NULL)
		(void)putc((int)(*pdwPad1 & 0xff), record_fp);
	if (state_request != 0) {
		state_io(state_request == 1);
		state_request = 0;
	}
	*pdwPad2 = 0;
	*pdwSystem = quit_requested ? PAD_SYS_QUIT : 0;

	/* The NTSC or PAL frame rate on a microsecond clock. Sound decides the
	 * fine tuning: the frame period is nudged by at most 3% so that about
	 * three frames of sound stay queued in the kernel. When ahead, sleep only
	 * from 12 ms on: with hz=100 a sleep lasts up to 10 ms longer than asked.
	 * When late, or when the sound is about to run dry, do not draw the next
	 * frame; when hopelessly late (4 frames), restart the schedule. */
	now = now_us();
	period = frame_us;
	dry = 0;
	if (audio_fd >= 0) {
		unsigned q = audio_queued();
		double target = (double)sound_frames * frame_samples, err = (q - target) / target;

		queued_sum += q;
		queued_n++;
		if (q == 0)
			audio_empty++;
		dry = q < frame_samples;
		if (err > 1)
			err = 1;
		else if (err < -1)
			err = -1;
		period *= 1 + 0.03 * err;	/* too much sound queued: slow down a little */
	}
	if (next_us == 0)
		next_us = now;
	next_us += (long long)period;
	late = now - next_us;
	if (late > 4 * (long long)period)
		next_us = now;
	else if (-late >= 12000) {
		Uint32 ms = (Uint32)((-late - 10000) / 1000);
		SDL_Delay(ms);
		delay_ms += ms;
	}
	/* The core has just advanced FrameCnt for the next frame, which is drawn
	 * only when FrameCnt is 0 (FrameSkip is set high so it never wraps). */
	if ((late > (long long)(period / 2) || dry) && skipped < (unsigned)max_skip) {
		FrameCnt = 1;
		skipped++;
	} else {
		FrameCnt = 0;
		skipped = 0;
	}
}

/* ---- the rest of the system interface ---- */
int
InfoNES_Menu()
{
	static int started;

	if (started)
		return -1;		/* the emulation has ended: quit */
	started = 1;
	return 0;
}

int
InfoNES_ReadRom(const char *pszFileName)
{
	FILE *fp = fopen(pszFileName, "rb");

	if (fp == NULL)
		return -1;
	if (fread(&NesHeader, sizeof NesHeader, 1, fp) != 1 ||
	    memcmp(NesHeader.byID, "NES\x1a", 4) != 0) {
		fclose(fp);
		return -1;
	}
	memset(SRAM, 0, SRAM_SIZE);
	if (NesHeader.byInfo1 & 4)		/* trainer at 0x7000-0x71ff */
		(void)fread(&SRAM[0x1000], 512, 1, fp);
	ROM = (BYTE *)malloc(NesHeader.byRomSize * 0x4000);
	if (ROM == NULL || fread(ROM, 0x4000, NesHeader.byRomSize, fp) != NesHeader.byRomSize) {
		fclose(fp);
		return -1;
	}
	if (NesHeader.byVRomSize > 0) {
		VROM = (BYTE *)malloc(NesHeader.byVRomSize * 0x2000);
		if (VROM == NULL || fread(VROM, 0x2000, NesHeader.byVRomSize, fp) != NesHeader.byVRomSize) {
			fclose(fp);
			return -1;
		}
	}
	fclose(fp);
	return 0;
}

void
InfoNES_ReleaseRom()
{
	free(ROM);
	ROM = NULL;
	free(VROM);
	VROM = NULL;
}

void *
InfoNES_MemoryCopy(void *dest, const void *src, int count)
{
	return memcpy(dest, src, (size_t)count);
}

void *
InfoNES_MemorySet(void *dest, int c, int count)
{
	return memset(dest, c, (size_t)count);
}

void
InfoNES_DebugPrint(char *pszMsg)
{
	fprintf(stderr, "nes: %s\n", pszMsg);
}

void
InfoNES_Wait()
{
}

void
InfoNES_MessageBox(char *pszMsg, ...)
{
	va_list ap;

	if (strstr(pszMsg, "unsupported") != NULL)
		unsupported = 1;
	va_start(ap, pszMsg);
	fprintf(stderr, "nes: ");
	vfprintf(stderr, pszMsg, ap);
	va_end(ap);
}

/* ---- region: PAL (50 Hz) or NTSC (60 Hz) ----
 * NES_REGION=pal|ntsc, else the NES 2.0 header, else byte 9 of an iNES header
 * whose unused tail is clean, else the ROM name: "(Europe)", "(E)", "(PAL)" or a
 * European country without USA/Japan/World. */
static int
rom_is_pal(const char *path)
{
	static const char *pal[] = { "(Europe", "(E)", "(EU)", "(PAL)", "Europe)", "(Germany",
	    "(France", "(Spain", "(Italy", "(Sweden", "(UK", "(Australia", "(Scandinavia",
	    "(Netherlands", NULL };
	static const char *ntsc[] = { "USA", "Japan", "World", "(U)", "(J)", NULL };
	const char *env = getenv("NES_REGION"), *name = strrchr(path, '/');
	unsigned char h[16];
	FILE *fp;
	int i, clean;

	if (env != NULL && strcmp(env, "pal") == 0)
		return 1;
	if (env != NULL && strcmp(env, "ntsc") == 0)
		return 0;
	if ((fp = fopen(path, "rb")) != NULL) {
		size_t n = fread(h, 1, sizeof(h), fp);
		fclose(fp);
		if (n == sizeof(h) && memcmp(h, "NES\x1a", 4) == 0) {
			if ((h[7] & 0x0c) == 0x08)		/* NES 2.0: 1 PAL, 3 Dendy */
				return (h[12] & 3) == 1 || (h[12] & 3) == 3;
			for (clean = 1, i = 11; i < 16; i++)
				clean &= h[i] == 0;
			if (clean && (h[9] & 1))
				return 1;
		}
	}
	name = name ? name + 1 : path;
	for (i = 0; ntsc[i] != NULL; i++)
		if (strstr(name, ntsc[i]) != NULL)
			return 0;
	for (i = 0; pal[i] != NULL; i++)
		if (strstr(name, pal[i]) != NULL)
			return 1;
	return 0;
}

/* ---- battery saves: <save dir>/<rom name without .nes>.sav, raw 8 KB ---- */
static void
sav_name(void)
{
	const char *dir = getenv("NES_SAVE_DIR"), *base = strrchr(rom_path, '/');
	char *dot;

	if (dir == NULL || *dir == '\0')
		dir = SAVE_DIR;
	base = base ? base + 1 : rom_path;
	(void)mkdir(dir, 0755);
	snprintf(sav_path, sizeof(sav_path), "%s/%s", dir, base);
	if ((dot = strrchr(sav_path, '.')) != NULL && strrchr(sav_path, '/') < dot)
		*dot = '\0';
	strlcpy(state_path, sav_path, sizeof(state_path));
	strlcat(sav_path, ".sav", sizeof(sav_path));
	strlcat(state_path, ".state", sizeof(state_path));
}

static void
sram_io(int save)
{
	FILE *fp;

	if (!ROM_SRAM)
		return;
	if ((fp = fopen(sav_path, save ? "wb" : "rb")) == NULL) {
		if (save)
			fprintf(stderr, "nes: cannot write %s\n", sav_path);
		return;
	}
	if (save)
		(void)fwrite(SRAM, SRAM_SIZE, 1, fp);
	else
		(void)fread(SRAM, SRAM_SIZE, 1, fp);
	fclose(fp);
}

/* ---- save states: the core's globals, ROM/VROM pointers moved on load ---- */
extern "C" int nes_core_data_begin[], nes_core_data_end[], nes_core_bss_begin[], nes_core_bss_end[];

struct state_header {
	char magic[8];			/* "ZNESST1" */
	unsigned long data_begin, data_size, bss_begin, bss_size, build;	/* this build */
	unsigned long rom, rom_size, vrom, vrom_size, rom_sum;	/* where ROM/VROM were */
};

static unsigned long
rom_checksum(void)
{
	unsigned long sum = 0, i, n = (unsigned long)NesHeader.byRomSize * 0x4000;

	for (i = 0; i < n; i += 61)
		sum = sum * 31 + ROM[i];
	return sum ^ n;
}

/* Is the address range [p, p+n) the frame the core draws into (not state)? */
static int
not_state(const char *p)
{
	return p >= (const char *)WorkFrame && p < (const char *)WorkFrame + sizeof(WorkFrame);
}

static void
state_io(int save)
{
	struct state_header h, cur;
	char *db = (char *)nes_core_data_begin, *de = (char *)nes_core_data_end;
	char *bb = (char *)nes_core_bss_begin, *be = (char *)nes_core_bss_end;
	char *keep_rom = (char *)ROM, *keep_vrom = (char *)VROM;
	FILE *fp;
	char *p;
	int ok;

	memset(&cur, 0, sizeof(cur));
	memcpy(cur.magic, "ZNESST1", 8);
	cur.data_begin = (unsigned long)db;
	cur.data_size = (unsigned long)(de - db);
	cur.bss_begin = (unsigned long)bb;
	cur.bss_size = (unsigned long)(be - bb);
	cur.build = (unsigned long)&InfoNES_Main;
	cur.rom = (unsigned long)ROM;
	cur.rom_size = (unsigned long)NesHeader.byRomSize * 0x4000;
	cur.vrom = (unsigned long)VROM;
	cur.vrom_size = (unsigned long)NesHeader.byVRomSize * 0x2000;
	cur.rom_sum = rom_checksum();
	if (de <= db || be <= bb || (char *)RAM < bb || (char *)RAM >= be) {
		fprintf(stderr, "nes: save states unavailable (core data not between the markers)\n");
		return;
	}
	if (save) {
		if ((fp = fopen(state_path, "wb")) == NULL) {
			fprintf(stderr, "nes: cannot write %s\n", state_path);
			return;
		}
		ok = fwrite(&cur, sizeof(cur), 1, fp) == 1 &&
		    fwrite(db, 1, cur.data_size, fp) == cur.data_size &&
		    fwrite(bb, 1, cur.bss_size, fp) == cur.bss_size;
		ok &= fclose(fp) == 0;
		fprintf(stderr, "nes: state save %s: %s\n", ok ? "ok" : "FAILED", state_path);
		return;
	}
	if ((fp = fopen(state_path, "rb")) == NULL) {
		fprintf(stderr, "nes: no state %s\n", state_path);
		return;
	}
	if (fread(&h, sizeof(h), 1, fp) != 1 || memcmp(h.magic, cur.magic, 8) != 0 ||
	    h.data_begin != cur.data_begin || h.data_size != cur.data_size ||
	    h.bss_begin != cur.bss_begin || h.bss_size != cur.bss_size || h.build != cur.build ||
	    h.rom_size != cur.rom_size || h.vrom_size != cur.vrom_size || h.rom_sum != cur.rom_sum) {
		fclose(fp);
		fprintf(stderr, "nes: %s is from another game or another build of nes\n", state_path);
		return;
	}
	/* read into place, but keep the frame being drawn */
	{
		static char buf[64 * 1024];
		char *regions[2] = { db, bb };
		unsigned long sizes[2] = { h.data_size, h.bss_size }, off, n;
		int r;

		ok = 1;
		for (r = 0; r < 2 && ok; r++)
			for (off = 0; off < sizes[r] && ok; off += n) {
				n = sizes[r] - off < sizeof(buf) ? sizes[r] - off : sizeof(buf);
				ok = fread(buf, 1, n, fp) == n;
				for (unsigned long i = 0; ok && i < n; i++)
					if (!not_state(regions[r] + off + i))
						regions[r][off + i] = buf[i];
			}
	}
	fclose(fp);
	if (!ok) {
		fprintf(stderr, "nes: %s is cut short; the game may be broken now\n", state_path);
		return;
	}
	/* pointers into the ROM and VROM of the run that saved: to this run's
	 * (the saved ROM/VROM variables themselves included) */
	for (int r = 0; r < 2; r++) {
		char *b = r ? bb : db, *e = r ? be : de;
		for (p = (char *)(((unsigned long)b + 3) & ~3UL); p + 4 <= e; p += 4) {
			unsigned long v = *(unsigned long *)p;
			if (not_state(p))
				continue;
			if (h.rom_size && v >= h.rom && v < h.rom + h.rom_size)
				*(unsigned long *)p = v - h.rom + cur.rom;
			else if (h.vrom_size && v >= h.vrom && v < h.vrom + h.vrom_size)
				*(unsigned long *)p = v - h.vrom + cur.vrom;
		}
	}
	ROM = (BYTE *)keep_rom;			/* already right; also when ranges overlapped */
	VROM = (BYTE *)keep_vrom;
	prev_valid = 0;				/* redraw everything */
	fprintf(stderr, "nes: state load ok: %s\n", state_path);
}

/* ---- profiler: program counter samples on SIGPROF ---- */
#define PROF_MAX	(1 << 17)
static unsigned long *prof_pc;
static volatile unsigned prof_n;

static void
prof_handler(int sig, siginfo_t *si, void *ctx)
{
	(void)sig;
	(void)si;
	if (prof_n < PROF_MAX)
		prof_pc[prof_n++] = (unsigned long)((ucontext_t *)ctx)->uc_mcontext.__gregs[_REG_PC];
}

static void
prof_start(void)
{
	struct sigaction sa;
	struct itimerval it = { { 0, 1000 }, { 0, 1000 } };	/* as fast as profhz allows */

	if ((prof_pc = (unsigned long *)malloc(PROF_MAX * sizeof(*prof_pc))) == NULL)
		return;
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = prof_handler;
	sa.sa_flags = SA_SIGINFO | SA_RESTART;
	sigaction(SIGPROF, &sa, NULL);
	setitimer(ITIMER_PROF, &it, NULL);
}

static void
prof_stop(const char *path)
{
	struct itimerval off = { { 0, 0 }, { 0, 0 } };
	FILE *fp;
	unsigned i;

	setitimer(ITIMER_PROF, &off, NULL);
	if ((fp = fopen(path, "w")) == NULL) {
		perror(path);
		return;
	}
	/* InfoNES_Main tells where the code was loaded, for nm on the unstripped binary */
	fprintf(fp, "# nes profile: InfoNES_Main %#lx, %u samples\n", (unsigned long)&InfoNES_Main, prof_n);
	for (i = 0; i < prof_n; i++)
		fprintf(fp, "%#lx\n", prof_pc[i]);
	fclose(fp);
	fprintf(stderr, "nes: %u profile samples in %s\n", prof_n, path);
}

int
main(int argc, char **argv)
{
	Uint32 ms;
	int i;

	if (argc != 2) {
		fprintf(stderr, "usage: nes game.nes\n");
		return 2;
	}
	strlcpy(rom_path, argv[1], sizeof(rom_path));
	load_conf();
	{
		const char *m = opt("NES_SCALE", "scale", "2i");
		if (strcmp(m, "1") == 0)
			scale = 1;
		else if (strcmp(m, "2s") == 0)
			scanlines = 1;
		else if (strcmp(m, "2i") == 0)
			interlace = 1;
	}
	widescreen = strcmp(opt("NES_WIDE", "wide", "1"), "1") == 0;	/* full screen: ~2% fewer frames shown */
	max_skip = atoi(opt("NES_MAX_SKIP", "max_skip", "8"));
	sound_frames = atoi(opt("NES_SOUND_FRAMES", "sound_frames", "3"));
	if (max_skip < 0)
		max_skip = 0;
	if (sound_frames < 1)
		sound_frames = 1;
	if (getenv("NES_EXIT_AFTER") != NULL)
		exit_after = strtoul(getenv("NES_EXIT_AFTER"), NULL, 10);
	if (getenv("NES_REPLAY") != NULL && (replay_fp = fopen(getenv("NES_REPLAY"), "rb")) == NULL)
		perror(getenv("NES_REPLAY"));
	else if (getenv("NES_RECORD") != NULL && (record_fp = fopen(getenv("NES_RECORD"), "wb")) == NULL)
		perror(getenv("NES_RECORD"));

	/* Window name and class before the window exists, so ctwm maps it without a title bar. */
	setenv("SDL_VIDEO_X11_WMCLASS", "nes", 0);
	/* We write the frame buffer ourselves: SDL's own direct output (patches/sdl)
	 * would put its black window back over the picture after an Expose. */
	setenv("SDL_ZAURUS_DIRECTFB", "0", 1);
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {	/* sound: /dev/audio */
		fprintf(stderr, "nes: SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	SDL_WM_SetCaption("NES", "NES");
	screen = SDL_SetVideoMode(SCREEN_W, SCREEN_H, 16, SDL_SWSURFACE);
	if (screen == NULL || screen->format->BitsPerPixel != 16) {
		fprintf(stderr, "nes: need a 640x480 16-bit display: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}
	SDL_ShowCursor(SDL_DISABLE);
	/* Under X the window manager may not give the new window the focus: take the keyboard. */
	SDL_WM_GrabInput(SDL_GRAB_ON);
	SDL_FillRect(screen, NULL, 0);
	SDL_UpdateRect(screen, 0, 0, 0, 0);
	open_directfb();
	if (fbmem == NULL || scale != 2)
		widescreen = 0;			/* only drawn straight into the frame buffer */
	if (screen->format->Rmask != 0xf800 || screen->format->Gmask != 0x07e0)
		fprintf(stderr, "nes: screen is not RGB565, colours will be wrong\n");
	for (i = 0; i < 64; i++)
		NesPalette[i] = (WORD)((NesPaletteRGB[i][0] >> 3) << 10 |
		    (NesPaletteRGB[i][1] >> 3) << 5 | NesPaletteRGB[i][2] >> 3);	/* RGB555 */

	{
		const char *r = opt("NES_REGION", "region", "auto");
		if (strcmp(r, "pal") == 0 || strcmp(r, "ntsc") == 0)
			setenv("NES_REGION", r, 1);	/* rom_is_pal() reads it */
	}
	InfoNES_SetPAL(rom_is_pal(rom_path));	/* before InfoNES_Load: sets up the APU */
	frame_us = InfoNES_PAL ? 1e6 / 50.007 : 1e6 / 60.0988;
	fprintf(stderr, "nes: %s timing, %.3f frames a second\n", InfoNES_PAL ? "PAL" : "NTSC",
	    1e6 / frame_us);
	if (((unsigned long)WorkFrame & 3) != 0) {
		fprintf(stderr, "nes: frame buffer of the core is not word aligned\n");
		return 1;
	}
	if (InfoNES_Load(rom_path) != 0) {
		fprintf(stderr, "nes: cannot load %s\n", rom_path);
		SDL_Quit();
		return unsupported ? 3 : 1;
	}
	FrameSkip = max_skip + 1;		/* the counter is driven by InfoNES_PadState */
	sav_name();
	if (replay_fp == NULL)			/* a replay starts from a clean cartridge */
		sram_io(0);
	if (getenv("NES_PROFILE") != NULL)
		prof_start();
	InfoNES_Main();				/* returns when the game is quit */
	if (getenv("NES_PROFILE") != NULL)
		prof_stop(getenv("NES_PROFILE"));
	if (replay_fp == NULL)
		sram_io(1);
	if (record_fp != NULL)
		fclose(record_fp);

	ms = SDL_GetTicks() - start_ms;
	{
		/* checksum of the last frame: two replays of one recording must match */
		unsigned long sum = 0;
		for (i = 0; i < NES_DISP_WIDTH * NES_DISP_HEIGHT; i++)
			sum = sum * 33 + WorkFrame[i];
		fprintf(stderr, "nes: last frame checksum %08lx\n", sum & 0xffffffffUL);
	}
	fprintf(stderr, "nes: %lu frames in %.1f s (%.1f fps), %lu drawn; "
	    "screen updates %.1f s, waiting %.1f s, emulation %.1f s (scale %d%s, %s, %s, %lu lines, "
	    "%lu words written); sound: %.0f ms queued, ran dry %lu times, %lu samples dropped\n",
	    frames, ms / 1000.0, ms ? frames * 1000.0 / ms : 0.0, drawn,
	    update_ms / 1000.0, delay_ms / 1000.0,
	    (ms - update_ms - delay_ms) / 1000.0, scale, scanlines ? "s" : interlace ? "i" : widescreen ? "w" : "",
	    InfoNES_PAL ? "PAL" : "NTSC", fbmem ? "frame buffer" : "X", lines_written, words_written,
	    queued_n ? (double)queued_sum / queued_n * 1000.0 / 22050 : 0.0, audio_empty, audio_dropped);
	SDL_Quit();
	return 0;
}
