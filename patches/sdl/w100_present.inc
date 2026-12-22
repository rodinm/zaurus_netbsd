/* SDL owns the authoritative
 * pixels in RAM. Never read back the framebuffer to identify a copy. */
#include "bench.h"
#include <errno.h>
static struct {
    int enabled, scroll, fd, x, y, w, h;
    unsigned long fills, copies;
} accel;

static void
w100_open(int fd)
{
    const char *mode = getenv("SDL_ZAURUS_W100");
    struct wb_cmd probe = {0};
    if (!mode || strcmp(mode,"1") || z.force || z.fb_w != 640 ||
        z.fb_h != 480 || z.stride != 1280) return;
    if (ioctl(fd,W100IO_BENCH,&probe) || probe.chip != 0x57411002 ||
        probe.pitch != 1280 || (probe.status >> 31)) return;
    mode=getenv("RETTYX_FALLOUT_SCROLL");
    accel.scroll=mode && !strcmp(mode,"1");
    accel.fd = fd;
    accel.enabled = 1;
}

/* 1 completed, 0 safe software fallback, -1 uncertain completion. */
static int
w100_submit(struct wb_rect r)
{
    if (ioctl(accel.fd,W100IO_RECT,&r)) {
        int error=errno;
        accel.enabled=0;
        debug("W100 disabled after rectangle error");
        if (error==ETIMEDOUT || error==EIO || error==EBUSY) {
            z.state=-1;
            return -1;
        }
        return 0;
    }
    return 1;
}

/* Fallout scrolls the map under stationary UI. Test translations against
 * the RAM mirror, then issue disjoint strips in memmove order. No guessed
 * pixel is ever displayed. The normal dirty pass handles edges and sprites. */
static void
w100_scroll(int x,int y,int w,int h)
{
    static const int shifts[][2]={{32,0},{-32,0},{0,12},{0,-12},{0,24},{0,-24}};
    unsigned k;
    if (!accel.scroll || ((x|w)&1) || w<128 || h<64) return;
    for (k=0;k<sizeof(shifts)/sizeof(shifts[0]);k++) {
        int dx=shifts[k][0],dy=shifts[k][1];
        int step=abs(dx+dy), span=(dx ? w : h)-step;
        int n,started=0;
        for (n=0;n<span;n+=step) {
            int size=span-n<step ? span-n : step;
            int at=dx+dy>0 ? span-n-size : n;
            int sx=x+(dx ? at+(dx<0 ? step : 0) : 0);
            int sy=y+(dy ? at+(dy<0 ? step : 0) : 0);
            int tx=sx+dx,ty=sy+dy,cols=dx ? size : w,rows=dy ? size : h;
            int pitch=z.w/2,j;
            uint32_t *src=z.shown+sy*pitch+sx/2;
            uint32_t *dst=z.shown+ty*pitch+tx/2;
            const uint8_t *target=z.pixels+ty*z.pitch+2*tx;
            struct wb_rect r={0};
            if (cols*rows<2048) continue;
            /* Reject static areas before scanning an entire strip. */
            j=rows/2;
            if (!memcmp(src+j*pitch,dst+j*pitch,cols*2) ||
                memcmp(src+j*pitch,target+j*z.pitch,cols*2)) continue;
            for (j=0;j<rows;j++)
                if (memcmp(src+j*pitch,target+j*z.pitch,cols*2)) break;
            if (j!=rows) continue;
            r.op=WB_COPY; r.surface=WB_SCREEN;
            r.sx=z.x+sx; r.sy=z.y+sy; r.dx=z.x+tx; r.dy=z.y+ty;
            r.w=cols; r.h=rows;
            if (!started) (void)*(volatile uint32_t *)(z.mem+r.sy*z.stride+2*r.sx);
            if (w100_submit(r)!=1) return;
            for (j=0;j<rows;j++) memcpy(dst+j*pitch,src+j*pitch,cols*2);
            accel.copies++;
            started=1;
        }
        if (started) return;
    }
}

static int
w100_present(int x, int y, int w, int h, int all)
{
    int sx=accel.x, sy=accel.y, i, j, solid;
    int copy=!all && accel.w==w && accel.h==h &&
        (x+w<=sx || sx+w<=x || y+h<=sy || sy+h<=y);
    const uint8_t *src=z.pixels+(size_t)y*z.pitch+2*x;
    uint32_t *dst=z.shown+(size_t)y*(z.w/2)+x/2;
    uint32_t word;
    struct wb_rect r={0};

    if (all) accel.w=0;
    if (((x|w)&1) || w*h<4096) return 0;
    accel.x=x; accel.y=y; accel.w=w; accel.h=h;
    word=*(const uint32_t *)src;
    /* Reject textured frames cheaply. Only submit after exhaustive checks. */
    solid=(word>>16)==(word&65535);
    if (solid && ((const uint32_t *)src)[w/2-1]!=word) solid=0;
    if (copy && word!=z.shown[sy*(z.w/2)+sx/2]) copy=0;
    if (!solid && !copy) return 0;
    if (!all && !memcmp(src,dst,w*2) &&
        !memcmp(src+(h-1)*z.pitch,dst+(h-1)*(z.w/2),w*2)) return 0;
    for (j=0;j<h;j++) {
        const uint32_t *row=(const uint32_t *)(src+j*z.pitch);
        if (solid) for (i=0;i<w/2;i++) {
            if (row[i]!=word) { solid=0; break; }
        }
        if (copy && memcmp(row,z.shown+(sy+j)*(z.w/2)+sx/2,w*2)) copy=0;
        if (!solid && !copy) return 0;
    }
    r.surface=WB_SCREEN;
    r.dx=z.x+x; r.dy=z.y+y; r.w=w; r.h=h;
    if (solid) {
        r.op=WB_FILL; r.color=word&65535;
    } else {
        r.op=WB_COPY; r.sx=z.x+sx; r.sy=z.y+sy;
        (void)*(volatile uint32_t *)(z.mem+r.sy*z.stride+2*r.sx);
    }
    i=w100_submit(r);
    if (i<=0) return i<0;
    for (j=0;j<h;j++)
        memcpy(dst+j*(z.w/2),src+j*z.pitch,w*2);
    if (solid) accel.fills++; else accel.copies++;
    return 1;
}
