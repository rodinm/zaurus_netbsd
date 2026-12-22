/* W29/W30, C860 VGA only. Register groups follow w100fb.h. Never
 * replay interrupt status, FIFO data, test counters or start commands. */
static const uint16_t w29_regs[]={
    0x20,0x28,0x24,0x18,0x1c,0x14,0x10,0x144,
    0x4b8,0x4bc,0x4c0,0x528,0x52c,0x530,
    0x180,0x184,0x188,
    0x410,0x418,0x41c,0x420,0x424,0x428,0x42c,0x430,
    0x48c,0x490,0x494,0x49c,0x4a0,0x4a4,0x4a8,0x4ac,
    0x4b0,0x4b4,0x4e0,0x4e4,0x4e8,0x4ec,0x4f0,0x4f4,
    0x4f8,0x4fc,0x500,0x504,0x508,0x50c,0x510,0x514,0x51c,
    0x520,0x538,0x540,0x544,0x548,0x4c4,0x4c8,0x4cc,0x4d0,0x524,0x414
};
enum { DISPLAY_FIRST=17 };
struct w29_state {
    uint32_t value[__arraycount(w29_regs)], pin, io, perf, bist;
    uint8_t intf, cpu;
};
static int w29_stage, w29_resets, w29_defaults, w29_reset_pitch;
static int w29_base, w29_pin, w29_pitch, w29_map, w29_graph;
static int w29_intf, w29_cpu, w29_io, w29_perf, w29_bist;
int w29_pattern(struct w100_softc *);

static void
w30_off(struct w100_softc *lcd,int path)
{
    uint32_t quiet=(ext_ctrl & ~0x40000U)|0x80000U;
    W17_WRITE(0x190,0x7fff8000);
    W17_WRITE(0x1b0,0xff0000);
    W17_WRITE(0x194,(ext_timing & ~0x100000U)|0xff000000U);
    W17_WRITE(0x18c,quiet);
    delay(2);
    W17_WRITE(0x8c,0);
    W17_WRITE(0x80,0xbf);
    W17_WRITE(0x98,0x15);
    delay(5);
    W17_WRITE(0x88,pll_ctrl|4);
    if (path==LINUX_ALL) {
        /* The later Linux variant also isolates the LCD and memory bus. */
        for (unsigned off=0x4c4;off<=0x4d0;off+=4) W17_WRITE(off,0);
        W17_WRITE(0x524,0);
        W17_WRITE(0x18c,(quiet|0xf0000000U)&~1U);
    }
    W17_WRITE(0x98,0x1d);
    cpu_drain_writebuf();
}

static int
w29_restore(struct w100_softc *lcd,const struct w29_state *s,
    volatile uint32_t *vram,const uint32_t *image,unsigned words)
{
    /* Sharp and upstream both use ((u16 *)base)+6. Byte offset 6
     * would overwrite CPU_DEFAULTS in the adjacent byte. */
    w29_stage=2;
    uint16_t v=bus_space_read_2(lcd->iot,lcd->ioh_cfg,12);
    if (v==0xffff) return EIO;
    bus_space_write_2(lcd->iot,lcd->ioh_cfg,12,v|8);
    delay(100);
    bus_space_write_2(lcd->iot,lcd->ioh_cfg,12,0);
    delay(100);
    bus_space_write_1(lcd->iot,lcd->ioh_cfg,4,1);
    if (W17_READ(0)!=0x57411002U) return EIO;
    /* Capture evidence of reset before replaying any VGA settings. */
    w29_reset_pitch=W17_READ(0x41c);
    W17_WRITE(0x280,0x31);
    for (unsigned i=0;i<10000;i++) (void)W17_READ(0x280);
    W17_WRITE(0x280,0x30);
    for (unsigned i=0;i<DISPLAY_FIRST;i++) {
        W17_WRITE(w29_regs[i],s->value[i]);
        if (i==3) {
            bus_space_write_1(lcd->iot,lcd->ioh_cfg,5,s->intf);
            bus_space_write_1(lcd->iot,lcd->ioh_cfg,7,s->cpu);
        }
    }
    w29_stage=3;
    W17_WRITE(0x80,s->pin);
    W17_WRITE(0x90,0);
    W17_WRITE(0x8c,0);
    W17_WRITE(0x84,pll_div);
    W17_WRITE(0x88,pll_ctrl|2);
    delay(5);
    W17_WRITE(0x88,pll_ctrl);
    delay(500);
    freq_after=w18_frequency(lcd);
    pll_after=W17_READ(0x88);
    if (freq_after<freq_before-2 || freq_after>freq_before+2 ||
        pll_after!=pll_ctrl || W17_READ(0x84)!=(uint32_t)pll_div) return EIO;
    W17_WRITE(0x8c,sclk_before);
    W17_WRITE(0x90,pclk_ctrl);
    W17_WRITE(0x98,wpower);
    delay(10);
    sclk_after=W17_READ(0x8c);
    if (sclk_after!=sclk_before || W17_READ(0x90)!=(uint32_t)pclk_ctrl) return EIO;

    w29_stage=4;
    W17_WRITE(0x190,0x9fff8000U);
    W17_WRITE(0x1a4,0x7800);
    W17_WRITE(0x18c,ext_ctrl);
    W17_WRITE(0x198,0x200021);
    delay(100);
    W17_WRITE(0x198,0x80200021U);
    delay(100);
    W17_WRITE(0x198,ext_mode);
    delay(100);
    W17_WRITE(0x194,ext_timing);
    W17_WRITE(0x19c,s->io);
    W17_WRITE(0x1a4,s->bist);
    W17_WRITE(0x1b0,s->perf);
    ram_after=W17_READ(0x18c);
    if (ram_after!=ext_ctrl || W17_READ(0x190)!=0x9fff8000U ||
        W17_READ(0x194)!=(uint32_t)ext_timing ||
        W17_READ(0x198)!=(uint32_t)ext_mode) return EIO;
    w29_stage=5;
    W17_WRITE(0x4d8,0x78);
    for (unsigned i=DISPLAY_FIRST;i<__arraycount(w29_regs);i++)
        W17_WRITE(w29_regs[i],s->value[i]);
    W17_WRITE(0x4d8,0x7b);
    delay(50000);
    for (unsigned i=DISPLAY_FIRST;i<__arraycount(w29_regs);i++)
        if (W17_READ(w29_regs[i])!=s->value[i]) return EIO;
    w29_stage=6;
    if (w29_pattern(lcd)) return EIO;
    w29_stage=7;
    for (unsigned i=0;i<words;i++) vram[i]=image[i];
    cpu_drain_writebuf();
    vram_errors=0;
    for (unsigned i=0;i<words;i++) if (vram[i]!=image[i]) vram_errors++;
    return vram_errors ? EIO : 0;
}

static int
w29_cycle(struct w100_softc *lcd,int path,volatile uint32_t *vram,
    const uint32_t *image,unsigned words)
{
    struct w29_state s;
    w29_stage=1;
    s.pin=W17_READ(0x80);
    s.io=W17_READ(0x19c);
    s.perf=W17_READ(0x1b0);
    s.bist=W17_READ(0x1a4);
    s.intf=bus_space_read_1(lcd->iot,lcd->ioh_cfg,5);
    s.cpu=bus_space_read_1(lcd->iot,lcd->ioh_cfg,7);
    /* Keep the W18.1 bit assignments. Record every input even if the
     * first comparison fails. Do not re-read after restoring scanout. */
    w29_base=bus_space_read_1(lcd->iot,lcd->ioh_cfg,4);
    w29_pin=s.pin;
    w29_pitch=W17_READ(0x41c);
    w29_map=W17_READ(0x190);
    w29_graph=W17_READ(0x414);
    w29_intf=s.intf;
    w29_cpu=s.cpu;
    w29_io=s.io;
    w29_perf=s.perf;
    w29_bist=s.bist;
    /* C860 r2 returned 00/00/00 even while the register bank at
     * +0x10000 was live. Sharp and mainline program the config bytes
     * from constants, not readback. Restrict this path to that board
     * signature and retain every other VGA/PLL/memory guard. */
    w29_defaults=!w29_base && !s.intf && !s.cpu &&
        W17_READ(0)==0x57411002U && s.pin==0x3f &&
        (uint32_t)wpower==0xffff1100U && w29_graph==0x03de152e &&
        s.io==0x7ff87012 && s.perf==0 && s.bist==0x7800;
    if (w29_defaults) {
        s.intf=0x11; /* ad_inc_a and ad_inc_b */
        s.cpu=0x0e;  /* indirect A/B plus scratch, transition_size=0 */
    }
    cold_config=((uint32_t)w29_map!=0x9fff8000U) |
        ((s.io==~0U)<<1) | ((s.perf==~0U)<<2) | ((s.bist==~0U)<<3) |
        ((ext_ctrl!=0x40003)<<4) | ((ext_timing!=0x10002a4a)<<5) |
        ((ext_mode!=0x650021)<<6) | ((sclk_before!=0x301)<<7) |
        ((pclk_ctrl!=0x61)<<8) |
        (((pll_ctrl & ~W100_PLL_IOFFSET)!=0x4b000600U)<<9) |
        ((pll_div!=0x25500500)<<10) | (w29_graph&0x800) |
        ((w29_base!=1 && !w29_defaults)<<12) | ((s.pin==~0U)<<13) |
        ((wpower==-1)<<14) | ((w29_pitch!=1280)<<15);
    if (cold_config) {
        blocked=27;
        return EINVAL;
    }
    freq_before=w18_frequency(lcd);
    if (freq_before<4 || freq_before>=255) { blocked=28; return EIO; }
    delay(50000);
    for (unsigned i=0;i<__arraycount(w29_regs);i++) s.value[i]=W17_READ(w29_regs[i]);
    int error=0;
    if (path!=RESET_ONLY) {
        w30_off(lcd,path);
        error=boxer_sleep();
    }
    for (int pass=0;pass<2;pass++) {
        if (!w29_restore(lcd,&s,vram,image,words)) {
            w29_stage=8;
            /* Finish restoring before reporting an unconfirmed reset. */
            if (w29_reset_pitch==1280 || w29_reset_pitch==-1) {
                blocked=41;
                return EIO;
            }
            w29_resets++;
            return error;
        }
        /* Never reset under an outstanding accelerator command. */
        if (w29_stage==6) break;
    }
    /* The console itself lives in this aperture. No printf, PMF or
     * further framebuffer access on a failed recovery. Diskless only. */
    for (int i=0;i<w29_stage;i++) {
        scoop_led_set(SCOOP_LED_GREEN,1);
        delay(250000);
        scoop_led_set(SCOOP_LED_GREEN,0);
        delay(250000);
    }
    zaurus_c860_poweroff();
    for (;;) delay(100000);
}

/* Observe a fresh vertical interrupt without routing it to the CPU. */
static int
w29_scan(struct w100_softc *lcd)
{
    uint32_t old=W17_READ(0x488), mask=W17_READ(0x200);
    W17_WRITE(0x488,(W17_READ(0x428)>>16)&1023);
    W17_WRITE(0x200,mask|2);
    W17_WRITE(0x204,2);
    int error=ETIMEDOUT;
    for (int i=0;i<8000;i++) {
        delay(10);
        uint32_t status=W17_READ(0x204);
        if (status!=~0U && (status&2)) { error=0; break; }
    }
    W17_WRITE(0x200,mask);
    W17_WRITE(0x204,2);
    W17_WRITE(0x488,old);
    return error;
}
