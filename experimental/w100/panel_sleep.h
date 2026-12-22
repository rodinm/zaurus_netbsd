/* Boxer LZ9JG18 timing generator. Register assignments, delays and fallback
 * calibration from Sharp ROM 1.10, drivers/video/w100fb.c. The SSP bus is
 * write only. Never interpret a completed command stream as rail feedback. */
enum { TG_RES = 0, TG_PHASE = 1, TG_BIAS = 3, TG_RAIL = 4, TG_CTL = 6, TG_POL = 7 };
enum { TG_CLOCK = 1, TG_DATA = 2, TG_DAC = 4, TG_COM = 8, TG_5V = 16,
       TG_VW = 1, TG_GVSS = 2, TG_VDD = 4 };
#define TG_DEFAULT_COM 125

static void
tg_edge(unsigned value)
{
    zssp_write_lz9jg18_reg(TG_BIAS, value);
    delay(10);
}

static void
tg_voltage(unsigned base, unsigned value)
{
    const unsigned bytes[] = { 0x9c, 0, value };
    tg_edge(base | TG_DATA | TG_CLOCK);
    tg_edge(base | TG_CLOCK);
    tg_edge(base);
    for (unsigned i = 0; i < 3; i++) {
        /* Eight MSB-first bits and a ninth clock with data low. */
        for (unsigned bit = 128;; bit >>= 1) {
            unsigned out = base | ((bytes[i] & bit) ? TG_DATA : 0);
            tg_edge(out);
            tg_edge(out | TG_CLOCK);
            tg_edge(out);
            if (!bit) break;
        }
    }
    tg_edge(base);
    tg_edge(base | TG_CLOCK);
    tg_edge(base | TG_CLOCK | TG_DATA);
}

static void
tg_off(volatile uint32_t *pixels, unsigned words)
{
    /* PMF already blanked the backlight. Keep scanout alive for two frames. */
    for (unsigned i = 0; i < words; i++) pixels[i] = ~0U;
    cpu_drain_writebuf();
    delay(34000);
    zssp_write_lz9jg18_reg(TG_RAIL, TG_VDD | TG_GVSS);
    zssp_write_lz9jg18_reg(TG_CTL, 8);
    zssp_write_lz9jg18_reg(TG_BIAS, TG_DAC | TG_5V);
    tg_voltage(TG_DAC | TG_5V, 0);
    zssp_write_lz9jg18_reg(TG_RAIL, TG_VDD);
    zssp_write_lz9jg18_reg(TG_BIAS, TG_DAC);
    zssp_write_lz9jg18_reg(TG_CTL, 30);
    zssp_write_lz9jg18_reg(TG_BIAS, 0);
    zssp_write_lz9jg18_reg(TG_RAIL, 0);
}

static void
tg_on(void)
{
    unsigned idle = TG_CLOCK | TG_DATA;
    zssp_write_lz9jg18_reg(TG_CTL, 31);
    zssp_write_lz9jg18_reg(TG_BIAS, idle);
    zssp_write_lz9jg18_reg(TG_RAIL, 0);
    zssp_write_lz9jg18_reg(TG_RAIL, TG_VDD);
    delay(3000);
    zssp_write_lz9jg18_reg(TG_BIAS, idle | TG_DAC);
    zssp_write_lz9jg18_reg(TG_CTL, 9);
    tg_voltage(TG_DAC, TG_DEFAULT_COM);
    zssp_write_lz9jg18_reg(TG_BIAS, idle | TG_DAC | TG_5V);
    zssp_write_lz9jg18_reg(TG_RAIL, TG_VDD | TG_GVSS);
    delay(2000);
    zssp_write_lz9jg18_reg(TG_CTL, 1);
    zssp_write_lz9jg18_reg(TG_BIAS, idle | TG_DAC | TG_5V | TG_COM);
    zssp_write_lz9jg18_reg(TG_RAIL, TG_VDD | TG_GVSS | TG_VW);
    zssp_write_lz9jg18_reg(TG_CTL, 0);
    zssp_write_lz9jg18_reg(TG_PHASE, 1);
    zssp_write_lz9jg18_reg(TG_POL, 0);
    delay(1000);
    zssp_write_lz9jg18_reg(TG_RES, 0);
}
