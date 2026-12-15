/* Included in wsfb_driver.c. One integrated screen, no VRAM allocator. */
#include "exa.h"
#include "../bench.h"
#include <stdlib.h>

static struct {
    ExaDriverPtr driver;
    ScrnInfoPtr scrn;
    WsfbPtr ws;
    unsigned color, fills, copies, software;
    Bool disabled;
} wx;

static Bool
wx_screen(PixmapPtr p, int alu, Pixel mask)
{
    ScreenPtr s=p->drawable.pScreen;
    return !wx.disabled && wx.scrn->vtSema && p==s->GetScreenPixmap(s) &&
        p->drawable.bitsPerPixel==16 && p->devKind==wx.scrn->virtualX*2 &&
        alu==GXcopy && (mask&65535)==65535;
}

static Bool
wx_solid_prepare(PixmapPtr p, int alu, Pixel mask, Pixel color)
{
    wx.color=color&65535;
    return wx_screen(p,alu,mask);
}

static Bool
wx_copy_prepare(PixmapPtr src, PixmapPtr dst, int dx, int dy, int alu, Pixel mask)
{
    return src==dst && wx_screen(dst,alu,mask);
}

static void
wx_draw(struct wb_rect r)
{
    unsigned pitch=wx.scrn->virtualX, lines=wx.scrn->virtualY;
    if (!r.w || !r.h || r.w>pitch || r.h>lines || r.dx>pitch-r.w ||
        r.dy>lines-r.h || r.sx>pitch-r.w || r.sy>lines-r.h) return;
    if (r.op==WB_FILL) wx.fills++; else wx.copies++;
#if !defined(W100_X_MOCK) || defined(W100_X_REJECT)
    if (!wx.disabled && r.w*r.h>=512 && !((r.dx|r.sx|r.w)&1)) {
        /* Drain CPU writes to the write-combined mapping first. */
        (void)*(volatile CARD16 *)wx.ws->fbstart;
#ifdef W100_X_REJECT
        /* Simulate a kernel with the probe but no rectangle ABI. */
        int err=ENOTTY;
#else
        if (ioctl(wx.ws->fd,W100IO_RECT,&r)==0) {
            if (r.backend==WB_CPU) wx.software++;
            return;
        }
        int err=errno;
#endif
        wx.disabled=TRUE;
        xf86Msg(X_WARNING,"W100 EXA disabled after ioctl error %d\n",err);
        /* Never replay a possibly submitted command over live VRAM. */
        if (err==ETIMEDOUT || err==EIO || err==EBUSY) return;
    }
#endif
    wx.software++;
    volatile CARD16 *fb=(volatile CARD16 *)wx.ws->fbstart;
    for (unsigned j=0;j<r.h;j++) {
        unsigned y=r.dy>r.sy ? r.h-1-j : j;
        for (unsigned i=0;i<r.w;i++) {
            unsigned x=r.dx>r.sx ? r.w-1-i : i;
            fb[(r.dy+y)*pitch+r.dx+x]=r.op==WB_FILL ? r.color :
                fb[(r.sy+y)*pitch+r.sx+x];
        }
    }
}

static void
wx_solid(PixmapPtr p,int x,int y,int x2,int y2)
{
    wx_draw((struct wb_rect){WB_FILL,WB_SCREEN,0,0,x,y,x2-x,y2-y,wx.color,0});
}

static void
wx_copy(PixmapPtr p,int sx,int sy,int dx,int dy,int w,int h)
{
    wx_draw((struct wb_rect){WB_COPY,WB_SCREEN,sx,sy,dx,dy,w,h,0,0});
}

static void wx_done(PixmapPtr p) {}
static void wx_wait(ScreenPtr s,int marker) {}

static void
wx_init(ScreenPtr screen, ScrnInfoPtr scrn, WsfbPtr ws)
{
    if (wx.driver || ws->rotate || ws->shadowFB || scrn->depth!=16 ||
        scrn->bitsPerPixel!=16 || ws->fbi.fbi_stride!=scrn->virtualX*2 ||
        ws->fbi.fbi_fboffset || !ws->fbstart) return;
#ifndef W100_X_MOCK
    struct wb_cmd probe={0};
    if (scrn->virtualX!=640 || scrn->virtualY!=480 ||
        ioctl(ws->fd,W100IO_BENCH,&probe) || probe.chip!=0x57411002 ||
        probe.pitch!=1280 || (probe.status>>31)) {
        xf86Msg(X_INFO,"W100 unavailable, keeping software wsfb\n");
        return;
    }
#endif
    if (!xf86LoadSubModule(scrn,"exa")) return;
    ExaDriverPtr e=exaDriverAlloc();
    if (!e) return;
    memset(&wx,0,sizeof(wx));
    wx.ws=ws; wx.scrn=scrn;
    e->exa_major=EXA_VERSION_MAJOR; e->exa_minor=EXA_VERSION_MINOR;
    /* EXA requires this flag to recognize even the screen pixmap.
     * A zero-sized pool reserves all non-visible VRAM for QVGA. */
    e->flags=EXA_OFFSCREEN_PIXMAPS;
    e->memoryBase=ws->fbstart;
    e->memorySize=e->offScreenBase=ws->fbi.fbi_stride*scrn->virtualY;
    e->pixmapOffsetAlign=4; e->pixmapPitchAlign=4;
    e->maxX=2047; e->maxY=2047;
    e->PrepareSolid=wx_solid_prepare; e->Solid=wx_solid; e->DoneSolid=wx_done;
    e->PrepareCopy=wx_copy_prepare; e->Copy=wx_copy; e->DoneCopy=wx_done;
    e->WaitMarker=wx_wait;
    if (!exaDriverInit(screen,e)) { free(e); return; }
    wx.driver=e;
#ifdef W100_X_MOCK
    xf86Msg(X_INFO,"W100 EXA mock active\n");
#else
    xf86Msg(X_INFO,"W100 EXA hardware trial active\n");
#endif
}

static void
wx_fini(ScreenPtr screen, WsfbPtr ws)
{
    if (!wx.driver || wx.ws!=ws) return;
    xf86Msg(X_INFO,"W100 EXA fills=%u copies=%u software=%u\n",
        wx.fills,wx.copies,wx.software);
    exaDriverFini(screen);
    free(wx.driver);
    wx.driver=NULL;
}
