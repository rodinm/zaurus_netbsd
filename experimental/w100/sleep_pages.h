/* The STR request holds the same display gate as QVGA and EXA ioctls.
 * Keep the two pages separate: their alignment padding is not image data. */
#define WB_PAGE_WORDS (WB_PITCH*WB_LINES/2)
struct wb_snapshot {
    unsigned front;
    uint32_t pixels[2][WB_PAGE_WORDS];
};

int wb_sleep_save(struct w100_softc *,struct wb_snapshot *);
int wb_sleep_restore(struct w100_softc *,const struct wb_snapshot *);

int wb_sleep_idle(struct w100_softc *);

#ifdef WB_SLEEP_DRIVER
int
wb_sleep_idle(struct w100_softc *sc)
{
    return wb_wait(sc, 0);
}


static volatile uint32_t *
wb_pixels(struct w100_softc *sc,unsigned page)
{
    return (volatile uint32_t *)sc->active->buf_va +
        (page ? WB_SECOND : WB_OFFSET)/4;
}

int
wb_sleep_save(struct w100_softc *sc,struct wb_snapshot *saved)
{
    if (!sc->qvga || !sc->active || !sc->active->buf_va ||
        sc->active->depth!=16 || w100_reg_read(sc,WB_ID)!=0x57411002U ||
        w100_reg_read(sc,W100_REG_GRAPHIC_PITCH)!=WB_PITCH*2) return EBUSY;
    uint32_t mem=w100_reg_read(sc,WB_MEMORY);
    if ((mem&65535)!=0x8000 || (mem>>16)<0x94b7) return ENXIO;
    int error=wb_wait(sc,0);
    if (error) return error;
    uint32_t base=w100_reg_read(sc,W100_REG_GRAPHIC_OFFSET)-
        W100_EXTMEM_OFFSET-WB_PITCH*(WB_LINES-1)*2;
    if (base!=WB_OFFSET && base!=WB_SECOND) return EINVAL;
    saved->front=base==WB_SECOND;
    cpu_drain_writebuf();
    for (unsigned p=0;p<2;p++) {
        volatile uint32_t *v=wb_pixels(sc,p);
        for (unsigned i=0;i<WB_PAGE_WORDS;i++) saved->pixels[p][i]=v[i];
    }
    /* Return the panel to its original timings before PMF reinitializes it. */
    return w100_set_qvga(sc,0);
}

int
wb_sleep_restore(struct w100_softc *sc,const struct wb_snapshot *saved)
{
    if (sc->qvga || !sc->active || !sc->active->buf_va ||
        sc->active->depth!=16 || saved->front>1) return EIO;
    int error=wb_flip(sc,WB_QUERY);
    if (error) return error;
    for (unsigned p=0;p<2;p++) {
        volatile uint32_t *v=wb_pixels(sc,p);
        for (unsigned i=0;i<WB_PAGE_WORDS;i++) v[i]=saved->pixels[p][i];
    }
    cpu_drain_writebuf();
    error=w100_set_qvga(sc,1);
    if (!error && saved->front) {
        error=wb_flip(sc,1);
        if (error) (void)w100_set_qvga(sc,0);
    }
    return error;
}
#endif

int wb_sleep_graph(struct w100_softc *, int *, int *, int);
#ifdef WB_SLEEP_DRIVER
#include "graph_sleep.h"
#endif
