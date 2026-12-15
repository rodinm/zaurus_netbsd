/* Private to the diagnostic kernel. Register layout cross-checked against
 * Linux v5.10 drivers/video/fbdev/w100fb.h. No display or clock writes. */
#include "bench.h"
enum {
    WB_ID=0, WB_STATUS=0x140, WB_MEMORY=0x190,
    WB_DST_BASE=0x1004, WB_DST_PITCH=0x1008, WB_SRC_XY=0x1034,
    WB_DST_XY=0x1038, WB_MASTER=0x106c, WB_COLOR_REG=0x107c,
    WB_START=0x1198, WB_SRC_BASE=0x11ac, WB_SRC_PITCH=0x11b0,
    WB_CLIP_MIN=0x11bc, WB_CLIP_MAX=0x11c0, WB_SRC_MAX=0x11c4,
    WB_DIR=0x11c8, WB_TYPE=0x12c4, WB_MIX=0x12c8
};

static int
wb_wait(struct w100_softc *sc, unsigned slots)
{
    for (unsigned i=0; i<20000; i++) {
        uint32_t status=w100_reg_read(sc,WB_STATUS);
        if (status==0xffffffffU) return EIO;
        if (slots ? ((status & 127) >= slots) : !(status >> 31)) return 0;
        delay(1);
    }
    return ETIMEDOUT;
}

static int
wb_execute(struct w100_softc *sc, struct wb_cmd *c, struct wb_rect *r)
{
    static bool failed;
    const uint32_t pitch=r->surface==WB_SCREEN ? 640 : WB_PITCH;
    const uint32_t lines=r->surface==WB_SCREEN ? 480 : WB_LINES;
    const uint32_t offset=r->surface==WB_SCREEN ? 0 : WB_OFFSET;
    const uint32_t base=W100_EXTMEM_OFFSET+offset;
    const uint32_t limit=base+pitch*lines*2-1;
    int error;
    if (c->op>WB_COPY || c->pattern>1) return EINVAL;
    c->chip=w100_reg_read(sc,WB_ID);
    if (c->chip!=0x57411002U) return ENODEV;
    c->memory=w100_reg_read(sc,WB_MEMORY);
    c->status=w100_reg_read(sc,WB_STATUS);
    c->pitch=w100_reg_read(sc,W100_REG_GRAPHIC_PITCH);
    if (!c->op) return 0;
    if (r->surface>WB_SCREEN || !r->w || !r->h || r->w>pitch ||
        r->h>lines || r->dx>pitch-r->w || r->dy>lines-r->h ||
        r->sx>pitch-r->w || r->sy>lines-r->h || r->color>65535)
        return EINVAL;
    if (failed) return EIO;
    if (sc->qvga || !sc->active || sc->active->depth!=16 || c->pitch!=1280)
        return EBUSY;
    if ((c->memory & 65535)!=W100_EXTMEM_OFFSET/256 ||
        (c->memory >> 16)<(limit >> 8)) return ENXIO;

    /* Only aligned, disjoint rectangles use the validated forward blit.
     * Never race the engine with a CPU retry after a timeout. */
    bool overlap=c->op==WB_COPY && r->sx<r->dx+r->w && r->dx<r->sx+r->w &&
        r->sy<r->dy+r->h && r->dy<r->sy+r->h;
    error=wb_wait(sc,0);
    if (error) { failed=true; return error; }
    if (overlap || ((r->dx|r->sx|r->w)&1)) {
        if (!sc->active->buf_va) return ENXIO;
        volatile uint16_t *fb=(volatile uint16_t *)sc->active->buf_va+offset/2;
        for (unsigned j=0;j<r->h;j++) {
            unsigned y=r->dy>r->sy ? r->h-1-j : j;
            for (unsigned i=0;i<r->w;i++) {
                unsigned x=r->dx>r->sx ? r->w-1-i : i;
                fb[(r->dy+y)*pitch+r->dx+x]=c->op==WB_FILL ? r->color :
                    fb[(r->sy+y)*pitch+r->sx+x];
            }
        }
        (void)fb[r->dy*pitch+r->dx];
        r->backend=WB_CPU;
        return 0;
    }
    r->backend=WB_HW;
    /* Master fields: independent pitches and scissors, 16-bit destination,
     * source matches destination, memory rectangle, no compare/write mask. */
    const uint32_t master=15U | (3U<<8) | (3U<<12) | (1U<<15) |
        (2U<<25) | (1U<<28) | (1U<<30);
    const uint32_t copy=master | (15U<<4) | (0xccU<<17);
    const uint32_t fill=master | (13U<<4) | (0xf0U<<17);
    const uint32_t setup[][2]={
        {WB_DST_BASE,base}, {WB_SRC_BASE,base},
        {WB_DST_PITCH,pitch}, {WB_SRC_PITCH,pitch},
        {WB_CLIP_MIN,0}, {WB_CLIP_MAX,(lines<<16)|pitch},
        {WB_SRC_MAX,(lines<<16)|pitch}, {WB_DIR,63},
        {WB_MASTER,copy}, {WB_TYPE,3|(15<<8)|(3<<13)|(3<<16)|(1U<<30)},
        {WB_MIX,(2<<8)|(1<<11)|(0xcc<<16)},
        {WB_MASTER,c->op==WB_FILL ? fill : copy},
        {c->op==WB_FILL ? WB_COLOR_REG : WB_SRC_XY,
            c->op==WB_FILL ? r->color : (r->sy<<16)|r->sx},
        {WB_DST_XY,(r->dy<<16)|r->dx}, {WB_START,(r->w<<16)|r->h}
    };
    for (unsigned i=0; !error && i<sizeof(setup)/sizeof(setup[0]); i++) {
        error=wb_wait(sc,1);
        if (!error) w100_reg_write(sc,setup[i][0],setup[i][1]);
    }
    if (!error) error=wb_wait(sc,0);
    if (error) failed=true; /* no further commands until reboot */
    return error;
}

static int
wb_run(struct w100_softc *sc, struct wb_cmd *c)
{
    struct wb_rect r={c->op,WB_SCRATCH,WB_X,WB_SOURCE(c->pattern),
        WB_X,WB_Y,WB_W,WB_H,WB_COLOR(c->pattern),0};
    return wb_execute(sc,c,&r);
}
