/*
 * sdl12_selftest [full] [WxH] — checks SDL 1.2 video and audio on the Zaurus:
 * sets a 640x480x16 mode or WxH (wscons framebuffer without X, or X11 with
 * DISPLAY; "full": fullscreen), draws colour bars, plays a 0.5 s tone, moves a square for 1 s
 * (under X: drawn straight into the frame buffer once the window is visible,
 * patches/sdl), reports the drivers in use.
 * Exit status 0 when video and audio worked.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>

static int phase;

static void
tone(void *userdata, Uint8 *stream, int len)
{
	Sint16 *s = (Sint16 *)stream;
	int i;

	(void)userdata;
	for (i = 0; i < len / 2; i++, phase++)
		s[i] = ((phase / 25) & 1) ? 6000 : -6000;
}

int
main(int argc, char *argv[])
{
	static const Uint32 bars[] = { 0xff0000, 0x00ff00, 0x0000ff, 0xffffff, 0xff8000, 0x000000 };
	SDL_Surface *scr;
	SDL_AudioSpec want;
	SDL_Rect r;
	char vdrv[32] = "?", adrv[32] = "?";
	int i, w = 640, h = 480, full = 0, audio_ok = 0;

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
		printf("SDL1.2 FAIL init: %s\n", SDL_GetError());
		return 1;
	}
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "full") == 0)
			full = 1;
		else if (sscanf(argv[i], "%dx%d", &w, &h) != 2)
			w = 640, h = 480;
	}
	scr = SDL_SetVideoMode(w, h, 16, SDL_SWSURFACE | (full ? SDL_FULLSCREEN : 0));
	if (scr == NULL) {
		printf("SDL1.2 FAIL video: %s\n", SDL_GetError());
		return 1;
	}
	SDL_VideoDriverName(vdrv, sizeof(vdrv));
	for (i = 0; i < 6; i++) {
		r.x = i * scr->w / 6; r.y = 0; r.w = scr->w / 6 + 1; r.h = scr->h;
		SDL_FillRect(scr, &r, SDL_MapRGB(scr->format, bars[i] >> 16, (bars[i] >> 8) & 0xff, bars[i] & 0xff));
	}
	SDL_UpdateRect(scr, 0, 0, 0, 0);

	want.freq = 22050; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
	want.callback = tone; want.userdata = NULL;
	if (SDL_OpenAudio(&want, NULL) == 0) {
		SDL_AudioDriverName(adrv, sizeof(adrv));
		SDL_PauseAudio(0);
		SDL_Delay(500);
		SDL_CloseAudio();
		audio_ok = 1;
	}
	for (i = 0; i < 20; i++) {
		SDL_PumpEvents();
		r.x = i * (scr->w - 32) / 20; r.y = scr->h / 2; r.w = 32; r.h = 32;
		SDL_FillRect(scr, &r, SDL_MapRGB(scr->format, 255, 255, 0));
		SDL_UpdateRect(scr, r.x, r.y, r.w, r.h);
		SDL_Delay(50);
	}
	SDL_Delay(500);
	printf("SDL1.2 %s video=%s %dx%dx%d audio=%s\n", audio_ok ? "OK" : "FAIL",
	    vdrv, scr->w, scr->h, scr->format->BitsPerPixel, audio_ok ? adrv : SDL_GetError());
	SDL_Quit();
	return audio_ok ? 0 : 1;
}
