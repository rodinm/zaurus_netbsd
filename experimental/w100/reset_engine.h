/* Only linked into diskless W29/30. Caller owns the display throughout. */
int w29_pattern(struct w100_softc *);
int
w29_pattern(struct w100_softc *sc)
{
    volatile uint16_t *p=sc->active->buf_va;
    for (unsigned n=0;n<2;n++) {
        struct wb_cmd c={.op=WB_FILL,.pattern=n};
        if (wb_run(sc,&c)) return EIO;
        for (unsigned y=WB_Y;y<WB_Y+WB_H;y++)
            for (unsigned x=WB_X;x<WB_X+WB_W;x++)
                if (p[WB_OFFSET/2+y*WB_PITCH+x]!=WB_COLOR(n)) return EIO;
    }
    return 0;
}
