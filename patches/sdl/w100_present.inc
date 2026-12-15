/* SDL owns the authoritative
 * pixels in RAM. Never read back the framebuffer to identify a copy. */
#include "bench.h"
#include <errno.h>
static struct {
    int enabled, fd, x, y, w, h;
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
    accel.fd = fd;
    accel.enabled = 1;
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
    if (ioctl(accel.fd,W100IO_RECT,&r)) {
        int error=errno;
        accel.enabled=0;
        debug("W100 disabled after rectangle error");
        if (error==ETIMEDOUT || error==EIO || error==EBUSY) {
            z.state=-1;
            return 1;
        }
        return 0;
    }
    for (j=0;j<h;j++)
        memcpy(dst+j*(z.w/2),src+j*z.pitch,w*2);
    if (solid) accel.fills++; else accel.copies++;
    return 1;
}
