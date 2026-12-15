/*
 * SDL_zaurusfb.h — direct frame-buffer output for the X11 video drivers of
 * SDL 1.2 and SDL2 (zaurus_os, patches/sdl; see SDL_zaurusfb.c).
 */
#ifndef SDL_zaurusfb_h_
#define SDL_zaurusfb_h_

#include <X11/Xlib.h>

typedef Bool (*SDL_ZaurusFB_Translate)(Display *, Window, Window, int, int,
    int *, int *, Window *);	/* XTranslateCoordinates */

#define SDL_ZAURUSFB_HIDDEN __attribute__((visibility("hidden")))

/* The window's image (pixels, pitch, w x h, bits per pixel) was created */
SDL_ZAURUSFB_HIDDEN void SDL_ZaurusFB_Window(Display *dpy, Window win,
    SDL_ZaurusFB_Translate translate, const void *pixels, int pitch,
    int w, int h, int bpp, int fullscreen);
/* ... and is about to be destroyed */
SDL_ZAURUSFB_HIDDEN void SDL_ZaurusFB_Forget(Window win);
/* Every X event the driver reads */
SDL_ZAURUSFB_HIDDEN void SDL_ZaurusFB_Event(const XEvent *ev);
/* 1: show the update with SDL_ZaurusFB_Rect() instead of XPutImage */
SDL_ZAURUSFB_HIDDEN int SDL_ZaurusFB_Usable(void);
SDL_ZAURUSFB_HIDDEN void SDL_ZaurusFB_Rect(int x, int y, int w, int h);
/* XSync(dpy, True) that keeps the VisibilityNotify events: SDL 1.2 throws
 * the queued events away after creating the image and around fullscreen */
SDL_ZAURUSFB_HIDDEN void SDL_ZaurusFB_SyncDiscard(Display *dpy);

#endif
