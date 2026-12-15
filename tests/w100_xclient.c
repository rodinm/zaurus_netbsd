#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>
static unsigned short ref[160][240];
int main(void) {
    Display *d=XOpenDisplay(NULL);
    if (!d) return 2;
    Window w=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,240,160,0,0,0);
    XMapRaised(d,w);
    GC gc=XCreateGC(d,w,0,NULL);
    XSetGraphicsExposures(d,gc,False);
    XSetForeground(d,gc,0);
    XFillRectangle(d,w,gc,0,0,240,160);
    for (int i=0;i<24;i++) {
        unsigned c=(i+1)*2311;
        XSetForeground(d,gc,c);
        XFillRectangle(d,w,gc,8,4+i*3,96,3);
        for (int y=4+i*3;y<7+i*3;y++) for(int x=8;x<104;x++) ref[y][x]=c;
    }
    XCopyArea(d,w,w,gc,8,4,96,72,128,80);
    for(int y=0;y<72;y++) memcpy(&ref[y+80][128],&ref[y+4][8],192);
    XCopyArea(d,w,w,gc,8,4,96,72,11,13);
    for(int y=71;y>=0;y--) memmove(&ref[y+13][11],&ref[y+4][8],192);
    XRectangle clip={130,10,52,30};
    XSetClipRectangles(d,gc,0,0,&clip,1,Unsorted);
    XSetForeground(d,gc,0xb327);
    XFillRectangle(d,w,gc,110,0,120,80);
    for(int y=10;y<40;y++) for(int x=130;x<182;x++) ref[y][x]=0xb327;
    XSetClipMask(d,gc,None);
    XSetFunction(d,gc,GXxor);
    XSetForeground(d,gc,0x1234);
    XFillRectangle(d,w,gc,17,17,62,51);
    for(int y=17;y<68;y++) for(int x=17;x<79;x++) ref[y][x]^=0x1234;
    XImage *im=XGetImage(d,w,0,0,240,160,AllPlanes,ZPixmap);
    if (!im) return 3;
    for(int y=0;y<160;y++) for(int x=0;x<240;x++)
        if (XGetPixel(im,x,y)!=ref[y][x]) {
            fprintf(stderr,"Mismatch %d,%d %lx vs %x\n",x,y,XGetPixel(im,x,y),ref[y][x]);
            return 1;
        }
    XDestroyImage(im); XCloseDisplay(d);
    puts("PIXELS_OK");
    return 0;
}
