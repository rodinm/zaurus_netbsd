/* Fixed QVGA scanout targets only. No arbitrary offset or register access.
 * Caller holds the STR display gate. Do not mask interrupts while polling. */
static int
wb_boundary(struct w100_softc *sc)
{
    uint32_t mask=w100_reg_read(sc,W100_REG_GEN_INT_CNTL);
    uint32_t pos=w100_reg_read(sc,W100_REG_DISP_INT_CNTL);
    if (mask&2) return EBUSY;
    uint32_t end=(w100_reg_read(sc,W100_REG_ACTIVE_V_DISP)>>16)&1023;
    if (end!=321) return EIO;
    w100_reg_write(sc,W100_REG_DISP_INT_CNTL,end);
    w100_reg_write(sc,W100_REG_GEN_INT_STATUS,2);
    w100_reg_write(sc,W100_REG_GEN_INT_CNTL,mask|2);
    w100_reg_write(sc,W100_REG_GEN_INT_STATUS,2);
    int error=ETIMEDOUT;
    for (unsigned i=0;i<6000;i++) {
        uint32_t status=w100_reg_read(sc,W100_REG_GEN_INT_STATUS);
        if (status==0xffffffffU) { error=EIO; break; }
        if (status&2) { error=0; break; }
        delay(5);
    }
    w100_reg_write(sc,W100_REG_GEN_INT_CNTL,mask);
    w100_reg_write(sc,W100_REG_GEN_INT_STATUS,2);
    w100_reg_write(sc,W100_REG_DISP_INT_CNTL,pos);
    return error;
}

static int
wb_flip(struct w100_softc *sc, unsigned page)
{
    if (page>WB_QUERY) return EINVAL;
    if (!sc->active || sc->active->depth!=16 ||
        w100_reg_read(sc,WB_ID)!=0x57411002U) return ENODEV;
    uint32_t mem=w100_reg_read(sc,WB_MEMORY);
    if ((mem&65535)!=0x8000 || (mem>>16)<0x94b7) return ENXIO;
    if (page==WB_QUERY) return sc->qvga ? EBUSY : 0;
    if (!sc->qvga || w100_reg_read(sc,W100_REG_GRAPHIC_PITCH)!=640) return EBUSY;
    uint32_t base=W100_EXTMEM_OFFSET+(page ? WB_SECOND : WB_OFFSET);
    uint32_t target=base+WB_PITCH*(WB_LINES-1)*2;
    int error=wb_wait(sc,0);
    if (error) return error;
    cpu_drain_writebuf();
    /* Stage the new base, then wait for a fresh scanout boundary before
     * releasing the previous page. Readback is not proof of panel timing. */
    w100_reg_write(sc,W100_REG_DISP_DB_BUF_CTRL,0x78);
    w100_reg_write(sc,W100_REG_GRAPHIC_OFFSET,target);
    w100_reg_write(sc,W100_REG_DISP_DB_BUF_CTRL,0x7b);
    error=wb_boundary(sc);
    if (error) return error;
    return w100_reg_read(sc,W100_REG_GRAPHIC_OFFSET)==target ? 0 : EIO;
}

static int
wb_flip_ioctl(struct w100_softc *sc, unsigned page)
{
    int error=str_display_enter();
    if (error) return error;
    error=wb_flip(sc,page);
    str_display_leave();
    return error;
}
