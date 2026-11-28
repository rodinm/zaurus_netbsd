/*
 * sdl2_selftest — checks SDL2 video and audio on the Zaurus: opens a 640x480
 * window, draws colour bars, plays a 0.5 s tone, reports the drivers in use.
 * Exit status 0 when video and audio worked.
 */
#include <SDL.h>
#include <stdio.h>

static int phase;

static void
tone(void *userdata, Uint8 *stream, int len)
{
	Sint16 *s = (Sint16 *)stream;
	int i;

	(void)userdata;
	for (i = 0; i < len / 2; i++, phase++)
		s[i] = ((phase / 25) & 1) ? 6000 : -6000;	/* ~440 Hz square at 22050 Hz */
}

int
main(int argc, char *argv[])
{
	static const Uint32 bars[] = { 0xff0000, 0x00ff00, 0x0000ff, 0xffffff, 0xff8000, 0x000000 };
	SDL_Window *win;
	SDL_Surface *scr;
	SDL_AudioSpec want, have;
	SDL_Rect r;
	int i, audio_ok = 0;

	(void)argc; (void)argv;
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
		printf("SDL2 FAIL init: %s\n", SDL_GetError());
		return 1;
	}
	win = SDL_CreateWindow("sdl2_selftest", 0, 0, 640, 480, SDL_WINDOW_FULLSCREEN_DESKTOP);
	if (win == NULL || (scr = SDL_GetWindowSurface(win)) == NULL) {
		printf("SDL2 FAIL video: %s\n", SDL_GetError());
		return 1;
	}
	for (i = 0; i < 6; i++) {
		r.x = i * scr->w / 6; r.y = 0; r.w = scr->w / 6 + 1; r.h = scr->h;
		SDL_FillRect(scr, &r, SDL_MapRGB(scr->format, bars[i] >> 16, (bars[i] >> 8) & 0xff, bars[i] & 0xff));
	}
	SDL_UpdateWindowSurface(win);

	SDL_zero(want);
	want.freq = 22050; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
	want.callback = tone;
	if (SDL_OpenAudio(&want, &have) == 0) {
		SDL_PauseAudio(0);
		SDL_Delay(500);
		SDL_CloseAudio();
		audio_ok = 1;
	}
	/* a moving square for 1 s: drawn straight into the frame buffer once
	 * X has reported the window visible (patches/sdl) */
	for (i = 0; i < 20; i++) {
		SDL_PumpEvents();
		r.x = i * 16; r.y = scr->h / 2; r.w = 32; r.h = 32;
		SDL_FillRect(scr, &r, SDL_MapRGB(scr->format, 255, 255, 0));
		SDL_UpdateWindowSurface(win);
		SDL_Delay(50);
	}
	SDL_Delay(500);
	printf("SDL2 %s video=%s %dx%d audio=%s\n", audio_ok ? "OK" : "FAIL",
	    SDL_GetCurrentVideoDriver(), scr->w, scr->h,
	    audio_ok ? SDL_GetCurrentAudioDriver() : SDL_GetError());
	SDL_DestroyWindow(win);
	SDL_Quit();
	return audio_ok ? 0 : 1;
}
