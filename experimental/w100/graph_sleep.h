/* W100 GRAPHIC_CTRL fields per Linux w100fb.h, graphic_ctrl_t_w100.
 * Leave the display timing, clocks and external memory refresh intact. */
#define STR_FETCH (1U << 11)
#define STR_LOW_POWER (1U << 5)
#define STR_GRAPH_MASK (STR_FETCH | STR_LOW_POWER)
static uint32_t
str_graph_sleep(uint32_t original)
{
    return (original & ~STR_FETCH) | STR_LOW_POWER;
}

int
wb_sleep_graph(struct w100_softc *sc, int *original, int *observed, int restore)
{
    if (w100_reg_read(sc,WB_ID)!=0x57411002U || sc->qvga) return ENXIO;
    if (!restore) {
        *original = w100_reg_read(sc,W100_REG_GRAPHIC_CTRL);
        if (*original == -1 || !(*original & STR_FETCH)) {
            *original = -1;
            return EINVAL;
        }
    }
    uint32_t target = restore ? (uint32_t)*original :
        str_graph_sleep(*original);
    w100_reg_write(sc,W100_REG_DISP_DB_BUF_CTRL,0x78);
    w100_reg_write(sc,W100_REG_GRAPHIC_CTRL,target);
    w100_reg_write(sc,W100_REG_DISP_DB_BUF_CTRL,0x7b);
    for (unsigned i=0; i<250; i++) {
        *observed = w100_reg_read(sc,W100_REG_GRAPHIC_CTRL);
        if (((target ^ *observed) & STR_GRAPH_MASK) == 0) return 0;
        delay(100);
    }
    return EIO;
}
