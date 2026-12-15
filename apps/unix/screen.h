#ifndef POCKET_SCREEN_H
#define POCKET_SCREEN_H
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <X11/keysym.h>
#include "../pda/ui.h"

static Display *display;
static Window window,launcher;
static XImage *image;

static int screen_open(const char *name,const char *parent) {
    if (parent) launcher=strtoul(parent,NULL,10);
    display=XOpenDisplay(NULL);
    if (!display) return 0;
    ui_preferences(); ui_font(display); load_flip();
    ui_set_portrait(read_position()==POS_TABLET);
    int screen=DefaultScreen(display);
    XSetWindowAttributes attr={.override_redirect=True};
    window=XCreateWindow(display,DefaultRootWindow(display),0,0,SCREEN_W,SCREEN_H,0,
        CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect,&attr);
    XStoreName(display,window,name);
    image=XCreateImage(display,DefaultVisual(display,screen),DefaultDepth(display,screen),
                       ZPixmap,0,(char*)fb,SCREEN_W,SCREEN_H,16,0);
    if (!image || image->bits_per_pixel!=16) return 0;
    XSelectInput(display,window,ExposureMask|KeyPressMask|ButtonPressMask|
                 Button1MotionMask|ButtonReleaseMask|VisibilityChangeMask);
    XMapRaised(display,window);
    XSetInputFocus(display,window,RevertToParent,CurrentTime);
    return 1;
}
static void screen_show(void) {
    if (portrait) turn_rect(0,0,SCREEN_W,SCREEN_H);
    XPutImage(display,window,DefaultGC(display,DefaultScreen(display)),image,
              0,0,0,0,SCREEN_W,SCREEN_H);
    XFlush(display);
}
static void screen_home(void) {
    if (!launcher) return;
    XEvent e={0};
    e.xclient.type=ClientMessage; e.xclient.window=launcher;
    e.xclient.message_type=XInternAtom(display,"PDA_HOME",False); e.xclient.format=32;
    XSendEvent(display,launcher,False,NoEventMask,&e);
    XFlush(display);
}
static void label(int x,int y,int width,const char *s,uint16_t color) {
    char part[192];
    int n=0;
    while (*s && width>=8 && n<184) {
        int len=(*s & 0xe0)==0xc0 && (s[1]&192)==128?2:1;
        memcpy(part+n,s,len); n+=len; s+=len; width-=8;
    }
    part[n]=0;
    draw_string(x,y,part,color,1);
}
#endif
