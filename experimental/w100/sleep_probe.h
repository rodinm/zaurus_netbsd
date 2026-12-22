/* One request at a time, independent of the normal STR profile. */
#define STR_AUDIO_MASK ((1U << SCOOP0_AMP_ON) | (1U << SCOOP0_MIC_BIAS))

static uint16_t
str_audio_sleep(uint16_t original, uint16_t outputs)
{
    return original & ~(outputs & STR_AUDIO_MASK);
}

/* W23.1. Vary only the remote-control pull-up and the direction of
 * keyboard strobes 1..11. Keep strobe 0 and CF power intact. */
static int board_probe(int id) { return id>=14 && id<=16; }
static uint16_t board_pullup(int id,uint16_t value,uint16_t outputs) {
    return id==14 || id==16 ? value & ~(outputs & (1U<<SCOOP0_AKIN_PULLUP)) : value;
}
static uint32_t board_strobes(int id,uint32_t dir) {
    return id==15 || id==16 ? dir & ~0x3ff8U : dir;
}

static int
str_trial_check(int choice, int profile, int seconds, int qualified)
{
    if (!choice) return 0;
    if (board_probe(choice)) {
        if (profile != 2 || (seconds != 10 && seconds != 600)) return EINVAL;
        return seconds==10 || qualified==choice ? 0 : EAGAIN;
    }
    /* Combined panel + PLL + VRAM + PXA needs a clean panel/PLL
     * cycle, then its own short qualification before longer sampling. */
    if (choice == 13) {
        if (profile != 2 || (seconds != 10 && seconds != 120 &&
            seconds != 600 && seconds != 900)) return EINVAL;
        return qualified == 13 || (qualified == 12 && seconds == 10) ? 0 : EAGAIN;
    }
    if (choice == 11 || choice == 12) {
        if (profile != 2 || seconds != 10) return EINVAL;
        return choice == 12 && qualified != 11 ? EAGAIN : 0;
    }
    if (choice < 1 || choice > 10 || profile != 2) return EINVAL;
    if (seconds != 10 && qualified != choice) return EAGAIN;
    return 0;
}

/* Explicit, short, manual panel tests. Keep all older encodings intact. */
static int panel_code(int code) { return code == 20011 || code == 20012; }
/* Keep W18 codes intact. Reserve 10000 + seconds for VRAM + PXA only. */
/* 54xxx, 55xxx, 56xxx. Keep legacy requests disjoint. */
static int board_code(int code) { return code>=54000 && code<57000; }
static int str_lab_seconds(int code) { return board_code(code) ? code%1000 : code >= 30000 ? code-30000 : panel_code(code) ? 10 : code >= 10000 ? code - 10000 : code / 10; }
static int str_lab_trial(int code) { return board_code(code) ? code/1000-40 : code >= 30000 ? 13 : panel_code(code) ? code - 20000 : code >= 10000 ? 10 : code % 10; }

static int
str_lab_check(int code, int profile, int cf, int rtc_ok, int qualified)
{
    int seconds = str_lab_seconds(code), choice = str_lab_trial(code);
    if (code < 0 || seconds < 10 || seconds > 3600 ||
        (seconds > 900 && (choice != 10 || seconds % 900 != 0)) ||
        profile != 2 || cf != 1) return EINVAL;
    if (seconds != 10 && !rtc_ok) return EAGAIN;
    return str_trial_check(choice, profile, seconds, qualified);
}

/* PXA255 only. Trial 7 gates SSP and UARTs only across CP14 sleep. */
#define STR_PXA_QUIET (CKEN_LCD | CKEN_AC97 | CKEN_I2S | CKEN_FICP | CKEN_USBDC)
/* W100 SCLK force bits for command processor, 2D, 3D and IDCT.
 * Preserve memory controllers, clock source, divider and register access. */
#define STR_DYNAMIC (0xfU << 20)
static uint32_t
str_cken_target(uint32_t before, int id, int no_sd)
{
    if (id == 7 || id == 10 || id == 13) {
        uint32_t off = CKEN_STUART | CKEN_FFUART | CKEN_BTUART | CKEN_SSP;
        if (id == 10 || id == 13) off |= STR_PXA_QUIET;
        if (no_sd) off |= CKEN_MMC;
        return before & ~off;
    }
    return (id == 4 || id == 6) ? before & ~STR_PXA_QUIET : before;
}

static uint32_t
str_sclk_target(uint32_t before, int id)
{
    return (id == 5 || id == 6) ? before & ~STR_DYNAMIC : before;
}
