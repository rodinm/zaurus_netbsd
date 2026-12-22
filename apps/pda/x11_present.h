#ifndef RETTYX_X11_PRESENT_H
#define RETTYX_X11_PRESENT_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>

/* Turn solid runs of tiles into X fills. Mixed rows between fills are sent
 * together, so a photograph still costs a single XPutImage. The server
 * handles clipping and visibility, including on software wsfb. */
static inline int
ui_solid_cell(const XImage *im,int x,int y,uint16_t color)
{
    for (int j=0;j<16;j++) {
        const uint16_t *p=(const uint16_t *)(im->data+(y+j)*im->bytes_per_line)+x;
        for (int i=0;i<32;i++) if (p[i]!=color) return 0;
    }
    return 1;
}

static inline unsigned
ui_present(Display *d,Drawable win,GC gc,XImage *im,int x,int y,int w,int h)
{
    static int enabled=-1;
    if (enabled<0) {
        const char *s=getenv("RETTYX_EXA");
        enabled=s && !strcmp(s,"1");
    }
    int pending=y;
    unsigned fills=0;
    XGCValues old;
    if (enabled && w>=64 && h>=16 && x>=0 && y>=0 && !(x&1) &&
        x+w<=im->width && y+h<=im->height && im->format==ZPixmap &&
        im->depth==16 && im->bits_per_pixel==16 && im->byte_order==LSBFirst &&
        !im->xoffset && XGetGCValues(d,gc,GCForeground,&old)) {
        for (int top=y;top+16<=y+h && fills<96;top+=16) {
            int left=x;
            for (int i=x;i+64<=x+w;) {
                const uint16_t *row=(const uint16_t *)(im->data+top*im->bytes_per_line);
                uint16_t color=row[i];
                int end=i;
                while (end+32<=x+w && ui_solid_cell(im,end,top,color)) end+=32;
                if (end-i<64) { i+=32; continue; }
                if (pending<top)
                    XPutImage(d,win,gc,im,x,pending,x,pending,w,top-pending);
                pending=top+16;
                if (left<i) XPutImage(d,win,gc,im,left,top,left,top,i-left,16);
                XSetForeground(d,gc,color);
                XFillRectangle(d,win,gc,i,top,end-i,16);
                fills++;
                left=i=end;
            }
            if (left>x && left<x+w)
                XPutImage(d,win,gc,im,left,top,left,top,x+w-left,16);
        }
        if (fills) XSetForeground(d,gc,old.foreground);
    }
    if (pending<y+h)
        XPutImage(d,win,gc,im,x,pending,x,pending,w,y+h-pending);
    return fills;
}
#endif
