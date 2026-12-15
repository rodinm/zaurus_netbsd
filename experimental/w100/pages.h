/* RGB565 presentation prototype. No mmap, ioctl or register writes.
 * The caller supplies two independent destinations and a zeroed state.
 * After lost acknowledgement, do not reuse either page until display reset. */
#ifndef W100_PAGES_H
#define W100_PAGES_H
#include <stdint.h>
#include "bench.h"

enum {
    Q_WORDS=WB_PITCH*WB_LINES/2, Q_BYTES=Q_WORDS*4,
    Q_SPAN=(Q_BYTES+4095)&~4095, Q_SECOND=WB_OFFSET+Q_SPAN,
    Q_LAST_ROW=(WB_LINES-1)*WB_PITCH*2
};
enum q_phase { Q_IDLE, Q_READY, Q_PENDING, Q_STOPPED };
struct q_pages {
    enum q_phase phase;
    unsigned front, valid, bytes;
    uint32_t history[2][Q_WORDS];
};

/* Generate one row in RAM. Preserve aspect by centering, or stretch
 * with nearest-neighbour sampling before the panel's fixed 2x expansion. */
static inline void
q_row(uint32_t *out, const uint16_t *src, unsigned w, unsigned h,
    unsigned stride, unsigned y, int stretch)
{
    unsigned top=stretch ? 0 : (WB_LINES-h)/2;
    unsigned left=stretch ? 0 : (WB_PITCH-w)/2;
    unsigned sy=stretch ? y*h/WB_LINES : y-top;
    if (sy<h) src+=sy*stride;
    for (unsigned x=0;x<WB_PITCH;x+=2) {
        unsigned a=stretch ? x*w/WB_PITCH : x-left;
        unsigned b=stretch ? (x+1)*w/WB_PITCH : x+1-left;
        uint32_t lo=(sy<h && a<w) ? src[a] : 0;
        uint32_t hi=(sy<h && b<w) ? src[b] : 0;
        out[x/2]=lo|(hi<<16);
    }
}

static inline int
q_render(struct q_pages *s, volatile uint32_t *dst, const uint16_t *src,
    unsigned w, unsigned h, unsigned stride, int stretch)
{
    unsigned next=s->front^1;
    if (s->phase!=Q_IDLE || !w || !h || w>WB_PITCH || h>WB_LINES ||
        !src || stride<w || stride>65535 || !dst) return 0;
    s->bytes=0;
    for (unsigned y=0;y<WB_LINES;y++) {
        uint32_t row[WB_PITCH/2];
        unsigned first=0, end=WB_PITCH/2, pos=y*end;
        uint32_t *prev=s->history[next]+pos;
        q_row(row,src,w,h,stride,y,stretch);
        if (s->valid & (1U<<next)) {
            while (first<end && prev[first]==row[first]) first++;
            while (first<end && prev[end-1]==row[end-1]) end--;
        }
        for (unsigned i=first;i<end;i++) dst[pos+i]=prev[i]=row[i];
        s->bytes+=(end-first)*4;
    }
    s->valid|=1U<<next;
    s->phase=Q_READY;
    return 1;
}

static inline int
q_prepare(struct q_pages *s, volatile uint32_t *pages[2], const uint16_t *src,
    unsigned w, unsigned h, unsigned stride, int stretch)
{
    if (!pages[0] || !pages[1] || pages[0]==pages[1]) return 0;
    return q_render(s,pages[s->front^1],src,w,h,stride,stretch);
}

/* Return a proposed rotated offset only at a frame boundary. The old
 * page stays busy until the display has acknowledged the new one. */
static inline int
q_submit(struct q_pages *s, int boundary, uint32_t *offset)
{
    if (!boundary || s->phase!=Q_READY) return 0;
    *offset=0x800000U+(s->front ? WB_OFFSET : Q_SECOND)+Q_LAST_ROW;
    s->phase=Q_PENDING;
    return 1;
}
static inline int
q_confirm(struct q_pages *s, int accepted)
{
    if (s->phase!=Q_PENDING) return 0;
    if (!accepted) { s->phase=Q_STOPPED; return 0; }
    s->front^=1;
    s->phase=Q_IDLE;
    return 1;
}
#endif
