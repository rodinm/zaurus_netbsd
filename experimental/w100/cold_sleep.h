/* C860 lab only. The caller has frozen I/O, saved the entire mapped
 * aperture, inhibited fetch and drained 2D. Preserve LCD sync and the
 * host register interface. No GPIO or panel power sequencing here.
 * Register fields and RAM command sequence: see docs/STR.md, W18. */
/* Only PLL_CNTL[15:14] varies with VCO calibration. Keep the raw
 * pre-sleep word intact for power down, restart and readback. */
#define W100_PLL_IOFFSET (3U << 14)
static int cold_config;
static int cold_step, ram_sleep, ram_after, pll_sleep, pll_after;
static int freq_before, freq_after, vram_errors;

static int
w18_frequency(struct w100_softc *lcd)
{
    uint32_t old = W17_READ(0x94);
    if (old & 0x80) return -1;
    W17_WRITE(0x94, 0x101); /* PLL, reset test counter */
    W17_WRITE(0x94, 1);
    W17_WRITE(0x94, 0x81);
    delay(30);
    int count = W17_READ(0x94) >> 24;
    W17_WRITE(0x94, old & 0x10f);
    return count;
}

static int
w18_cold(struct w100_softc *lcd, int pll, volatile uint32_t *vram,
    const uint32_t *image, unsigned words)
{
    uint32_t map = W17_READ(0x190), io = W17_READ(0x19c);
    uint32_t perf = W17_READ(0x1b0), bist = W17_READ(0x1a4);
    int error = EIO, clock_changed = 0, pll_changed = 0;
    cold_step = 1;
    cold_config = (map != 0x9fff8000U) |
        ((io == ~0U) << 1) | ((perf == ~0U) << 2) | ((bist == ~0U) << 3) |
        ((ext_ctrl != 0x40003) << 4) | ((ext_timing != 0x10002a4a) << 5) |
        ((ext_mode != 0x650021) << 6) | ((sclk_before != 0x301) << 7) |
        ((pclk_ctrl != 0x61) << 8) |
        (((pll_ctrl & ~W100_PLL_IOFFSET) != 0x4b000600U) << 9) |
        ((pll_div != 0x25500500) << 10) | (W17_READ(0x414) & (1U<<11));
    if (cold_config) {
        blocked = 27;
        return EINVAL;
    }
    if (pll) {
        freq_before = w18_frequency(lcd);
        if (freq_before < 4 || freq_before >= 255) {
            blocked = 28;
            return EIO;
        }
    }
    /* Allow the shadow display settings to latch before withdrawing RAM. */
    delay(40000);
    cold_step = 2;
    W17_WRITE(0x190, 0x7fff8000);
    if (W17_READ(0x190) != 0x7fff8000) {
        W17_WRITE(0x190, map);
        blocked = 29;
        return EIO;
    }
    W17_WRITE(0x1b0, 0xff0000);
    W17_WRITE(0x194, (ext_timing & ~0x100000U) | 0xff000000U);
    uint32_t quiet = (ext_ctrl & ~0x40000U) | 0x80000U;
    W17_WRITE(0x18c, quiet);
    delay(2);
    W17_WRITE(0x18c, quiet | 0x40000000U);
    quiet = (quiet | 0x40000000U) & ~1U;
    W17_WRITE(0x18c, quiet);
    ram_sleep = W17_READ(0x18c);
    if ((uint32_t)ram_sleep != quiet) { blocked = 29; goto restore; }

    if (pll) {
        cold_step = 3;
        /* Run both domains from XTAL before powering down the PLL.
         * Do not stop the oscillator or tri-state the LCD panel. */
        clock_changed = 1;
        W17_WRITE(0x90, 0);
        W17_WRITE(0x8c, sclk_before & ~3U);
        delay(10);
        sclk_sleep = W17_READ(0x8c);
        if (W17_READ(0x90) || sclk_sleep != (sclk_before & ~3)) {
            blocked = 24;
            goto restore;
        }
        pll_changed = 1;
        W17_WRITE(0x88, pll_ctrl | 3);
    }
    pll_sleep = W17_READ(0x88);
    if (pll_sleep != (pll_ctrl | (pll ? 3 : 0))) { blocked = 28; goto restore; }
    cold_step = 4;
    error = boxer_sleep();

restore:
    if (pll_changed) {
        /* Reuse the measured board calibration. Bound PLL lock attempts.
         * Leave the clock muxes on XTAL if the frequency does not return. */
        for (int i=0;i<2;i++) {
            W17_WRITE(0x88, pll_ctrl | 2);
            delay(5);
            W17_WRITE(0x88, pll_ctrl);
            delay(500);
            freq_after = w18_frequency(lcd);
            if (freq_after >= freq_before-2 && freq_after <= freq_before+2) break;
        }
        if (freq_after < freq_before-2 || freq_after > freq_before+2 ||
            W17_READ(0x88) != (uint32_t)pll_ctrl) {
            clock_changed = 0;
            blocked = 28;
            error = EIO;
        }
    }
    if (clock_changed) {
        W17_WRITE(0x8c, sclk_before);
        W17_WRITE(0x90, pclk_ctrl);
        delay(10);
    }
    pll_after = W17_READ(0x88);
    sclk_after = W17_READ(0x8c);
    if (sclk_after != sclk_before || W17_READ(0x90) != (uint32_t)pclk_ctrl) {
        if (!blocked) blocked = 24;
        error = EIO;
    }
    /* Issue SDRAM mode commands even on failed entry. Restore any
     * offscreen pixmaps before the first fetch and before releasing PMF. */
    for (int pass=0;pass<2;pass++) {
        W17_WRITE(0x190, map);
        W17_WRITE(0x1a4, 0x7800);
        W17_WRITE(0x18c, ext_ctrl);
        W17_WRITE(0x198, 0x200021);
        delay(100);
        W17_WRITE(0x198, 0x80200021U);
        delay(100);
        W17_WRITE(0x198, ext_mode);
        delay(100);
        W17_WRITE(0x194, ext_timing);
        W17_WRITE(0x19c, io);
        W17_WRITE(0x1a4, bist);
        W17_WRITE(0x1b0, perf);
        ram_after = W17_READ(0x18c);
        if (ram_after != ext_ctrl || W17_READ(0x190) != map ||
            W17_READ(0x194) != (uint32_t)ext_timing ||
            W17_READ(0x198) != (uint32_t)ext_mode) continue;
        for (unsigned i=0;i<words;i++) vram[i]=image[i];
        cpu_drain_writebuf();
        vram_errors = 0;
        for (unsigned i=0;i<words;i++)
            if (vram[i]!=image[i]) vram_errors++;
        if (!vram_errors) {
            if (!error) cold_step = 5;
            return error;
        }
    }
    blocked = 30;
    return EIO;
}
