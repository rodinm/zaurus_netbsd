/* Experimental, single-CPU STR. Never part of a production kernel. */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/device.h>
#include <sys/device_impl.h>
#include <sys/proc.h>
#include <sys/atomic.h>
#include <sys/sysctl.h>
#include <sys/vfs_syscalls.h>
#include <sys/mount.h>
#include <sys/vnode.h>
#include <sys/fstrans.h>
#include <sys/timetc.h>
#include <sys/bus.h>
#include <uvm/uvm_extern.h>
#include <arm/cpufunc.h>
#include <arm/xscale/pxa2x0reg.h>
#include <arm/xscale/pxa2x0var.h>
#include <zaurus/zaurus/zaurus_reg.h>
#include <zaurus/zaurus/zaurus_var.h>

#if defined(STR_BOXER) == defined(STR_SPITZ)
#error select one STR target
#endif

#define REG(b,o) (*(volatile uint32_t *)((b)+(o)))
#define PM(o) REG(ZAURUS_POWMAN_VBASE,o)
#define GPIO(o) REG(ZAURUS_GPIO_VBASE,o)
#define IC(o) REG(ZAURUS_INTCTL_VBASE,o)
#define MEM(o) REG(ZAURUS_MEMCTL_VBASE,o)
#define CLK(o) REG(ZAURUS_CLKMAN_VBASE,o)
#define DELTA 0x20000000U

uint32_t str_context[32] __aligned(32);
uint32_t str_l1[4096] __aligned(16384);
extern int str_cpu_enter(int);
extern void str_cpu_resume(void);
void str_clean(void);

static volatile unsigned busy;
static int blocked, failed_phase, step, frozen, resumed, verified;
#ifdef STR_BOXER
static int interval = 10;
/* W9: keep the RTC policy identical for controlled comparisons. */
int str_deep_profile = 2;
static int last_profile = -1;
static volatile unsigned presses, listener_until, ignore_until;
static bool swallow_release;

/* Process context (pda_idle) owns the policy. Without a live listener
 * short Power retains the original backlight action. */
bool str_power_button(bool, bool);
bool
str_power_button(bool down, bool held)
{
    unsigned now = getticks();
    if (down) {
        swallow_release = ignore_until && (int)(ignore_until - now) > 0;
        return swallow_release;
    }
    if (swallow_release) {
        swallow_release = false;
        return true;
    }
    if (held || !listener_until || (int)(listener_until - now) <= 0)
        return false;
    presses = (presses + 1) & 0x7fffffffU;
    return true;
}

static int
button_poll(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int value = presses;
    node.sysctl_data = &value;
    int error = sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
    if (value != 0 && value != 1) return EINVAL;
    listener_until = value ? getticks() + 6 * hz : 0;
    return 0;
}
#else
static int interval = 1;
#endif
static int cycles, phase, wake, elapsed, result, vector, attempts, ticks;
static bus_space_handle_t ost;
#define OST(o) bus_space_read_4(&pxa2x0_bs_tag, ost, o)
#define OSET(o,v) bus_space_write_4(&pxa2x0_bs_tag, ost, o, v)
static const char * const targets[] = {
    "audio0",
#ifdef STR_BOXER
    /* Stop DMA before the codec. Resume in reverse so I2S is ready
     * before audio_resume restores the mixer and restarts streams. */
    "zaudio0",
#endif
    "ztp0", "zkbd0",
#ifdef STR_BOXER
    "w100lcd0",
#endif
#ifndef RAM25
    "wd0"
#endif
};

void
str_clean(void)
{
    cpu_dcache_wbinv_all();
    cpu_drain_writebuf();
}

/* Before ROM entry the boot mappings are gone. Check every assumed address
 * while the VM system is still available, including all four L1 pages. */
static int
prepare(void)
{
    const vaddr_t va[] = { (vaddr_t)str_cpu_resume, (vaddr_t)str_context,
        (vaddr_t)str_l1, (vaddr_t)str_l1 + 4096, (vaddr_t)str_l1 + 8192,
        (vaddr_t)str_l1 + 12288 };
    for (size_t i = 0; i < __arraycount(va); i++) {
        paddr_t pa;
        if (!pmap_extract(pmap_kernel(), va[i], &pa) ||
            pa != va[i] - DELTA || pa < 0xa0000000 || pa >= 0xa4000000)
            return EFAULT;
    }
    vector = va[0] - DELTA;
    for (unsigned i = 0; i < 64; i++) {
        /* ARMv5 section, domain 0, privileged RW, non-cacheable. */
        str_l1[0xa00 + i] = str_l1[0xc00 + i] = 0xa0000402 | (i << 20);
    }
    return 0;
}

static void
restore_timer(uint32_t count, uint32_t match[4], uint32_t ier)
{
    OSET(0x1c, 0);
    OSET(0x14, 3);
    /* Preserve the driver's OSCR time domain. Make a due tick fire soon
     * even if the ROM discarded OSSR or the match is already behind. */
    for (unsigned i = 0; i < 4; i++) {
        if (i < 2 && (int32_t)(match[i] - count) < 4096)
            match[i] = count + 4096;
        OSET(4*i, match[i]);
    }
    OSET(0x10, count);
    OSET(0x1c, ier);
}

#ifdef STR_BOXER
#include <sys/kmem.h>
#include <dev/wscons/wsconsio.h>
#include <dev/wscons/wsdisplayvar.h>
#include <zaurus/dev/w100var.h>
#include <zaurus/dev/scoopreg.h>
#ifdef STR_W100_PAGES
#include "bench.h"
#include "sleep_pages.h"
#include "cf_resume.h"
#include "sleep_probe.h"
#ifdef RAM24
#include "w24plan.h"
#include <sys/disklabel.h>
static int w24_id, w24_ok, w24_cpr, w24_ready;
static int lab_version = 24, lab_revision, lab_active;
#else
#if defined(RAM28) || defined(W33)
#ifdef W33
#include "daily.h"
static int deep_active, deep_verified;
#else
#include "w28_plan.h"
#endif
#ifdef WLAB
static int lab_version = WLAB, lab_revision, lab_active;
static int w29_awake;
#if WLAB == 32 || WLAB == 33
#define W32_ROOT
#endif
#if WLAB >= 31
#define W31_CF
static int w24_cpr, w24_ready, w31_cut;
#endif
#else
static int lab_version = 28, lab_revision, lab_active;
#endif
#ifndef W33
static int w28_done;
#endif
static int w28_before, w28_after;
#elif defined(RAM27)
static int lab_version = 27, lab_revision, lab_active;
#elif defined(RAM26)
static int lab_version = 26, lab_revision, lab_active;
#elif defined(RAM25)
static int lab_version = 25, lab_revision = 1, lab_active;
#else
static int lab_version = 23, lab_revision = 1, lab_active;
#endif
#endif
static int trial, trial_ok, panel_before, panel_sleep, panel_after;
static int dir2_sleep, dir2_after, scoop_after;
static int scoop_before, scoop_sleep, scoop_dir, gpio0_sleep, gpio1_sleep, gpio2_sleep;
int str_cf_trial, str_cf_result;
static int qvga_restores;
static int cken_before, cken_after, cpr_after;
static int dir0, dir1, dir2, level0, level1, level2;
static int sclk_before, sclk_sleep, sclk_after, pll_ctrl, pclk_ctrl;
static int ext_ctrl, ext_timing, ext_mode, wpower, pll_div;
#define W17_READ(off) bus_space_read_4(lcd->iot, lcd->ioh_reg, (off))
#define W17_WRITE(off,v) bus_space_write_4(lcd->iot, lcd->ioh_reg, (off), (v))

static int boxer_sleep(void);
#include "cold_sleep.h"
#ifdef WLAB
#include <zaurus/dev/scoopvar.h>
#include "reset_sleep.h"
#endif
#include <zaurus/dev/zsspvar.h>
#include "panel_sleep.h"
static int tg_step;
static int
lab_clock_sleep(struct w100_softc *lcd, uint32_t *image)
{
    if (W17_READ(0x0000) != 0x57411002U) return ENXIO;
    pll_div = W17_READ(0x84);
    pll_ctrl = W17_READ(0x88);
    pclk_ctrl = W17_READ(0x90);
    wpower = W17_READ(0x98);
    ext_ctrl = W17_READ(0x18c);
    ext_timing = W17_READ(0x194);
    ext_mode = W17_READ(0x198);
    sclk_before = W17_READ(0x8c);
    if (sclk_before == -1) return EIO;
#ifdef WLAB
#ifdef W33
    int path=deep_active ? LINUX_ALL : CONTROL;
#else
    int path=w28_plan[w28_done].path;
#endif
    if (path!=CONTROL)
        return w29_cycle(lcd,path,lcd->active->buf_va,image,
            W100_EXTMEM_SIZE/sizeof(*image));
#endif
    if (trial == 11 || board_probe(trial)) return boxer_sleep();
    if (trial >= 8)
        return w18_cold(lcd, trial == 9 || trial == 12 || trial == 13, lcd->active->buf_va, image,
            W100_EXTMEM_SIZE / sizeof(*image));
    uint32_t target = str_sclk_target(sclk_before, trial);
    if (target != (uint32_t)sclk_before) W17_WRITE(0x8c, target);
    sclk_sleep = W17_READ(0x8c);
    int error = EIO;
    if ((uint32_t)sclk_sleep == target)
        error = boxer_sleep();
    if (target != (uint32_t)sclk_before) W17_WRITE(0x8c, sclk_before);
    sclk_after = W17_READ(0x8c);
    if ((uint32_t)sclk_sleep != target || sclk_after != sclk_before) {
        blocked = 24;
        return EIO;
    }
    return error;
}
#endif
#define FRAME_BYTES (640 * 480 * 2)
#define SCOOP(o) (*(volatile uint16_t *)(ZAURUS_SCOOP0_VBASE + (o)))
#ifdef W30_CF
#include <sys/disklabel.h>
static int
lab_slots_ok(void)
{
    uint16_t csr=SCOOP(SCOOP_CSR);
    return ZAURUS_ISC860 && root_device &&
#ifdef W32_ROOT
        root_device==device_find_by_xname("wd0") &&
#else
        device_is_a(root_device,"md") &&
#endif
        device_find_by_xname("wd0") && !(csr&SCP_CSR_MISSING) &&
        (GPIO(GPIO_GPLR0)&(1U<<C860_GPIO_SD_DETECT_PIN)) &&
        !(GPIO(GPIO_GPLR1)&(1U<<(C860_GPIO_SD_POWER_PIN-32)));
}
#elif defined(RAM25)
/* Same card-detect input as scoop_pcic_read(PXAPCIC_CARD_STATUS).
 * The bridge kernel has no CF disk attached. Never infer removal from
 * absence of wd0 or from a failed read of the entire register. */
static int
sd_slot_state(void)
{
    if (!ZAURUS_ISC860 || !root_device || !device_is_a(root_device,"md") ||
        device_find_by_xname("wd0") || device_find_by_xname("wdc0")) return -1;
    uint16_t status = SCOOP(SCOOP_CSR);
    if (status == 0xffff) return -1;
    return (status & SCP_CSR_MISSING) ? 1 : 0;
}
static int
read_slot(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int value = sd_slot_state();
    node.sysctl_data = &value;
    return sysctl_lookup(SYSCTLFN_CALL(&node));
}
#endif
#ifdef RAM26
#include "w26_control.h"
#endif
#if defined(RAM28) && !defined(W30_CF)
static int lab_slots_ok(void) { return sd_slot_state()==1 && w26_state()==0; }
#endif
static const unsigned scoop_regs[] = {
    SCOOP_MCR, SCOOP_GPWR, SCOOP_GPCR, SCOOP_CPR, SCOOP_CCR, SCOOP_IMR
};
extern int str_sample_pct(int);
static int preflight_pct = -1, resume_pct = -1;
static int preflight_adc = -1, resume_adc = -1, armed_seconds;
static int sleep_cken, sleep_pcfr, cf_cpr;
extern int str_refresh_battery(void);
extern int str_power_block(int *sample);
static const unsigned timing[] = {
    MEMCTL_MSC0, MEMCTL_MSC1, MEMCTL_MSC2, MEMCTL_MECR,
    MEMCTL_MCMEM(0), MEMCTL_MCMEM(1), MEMCTL_MCATT(0), MEMCTL_MCATT(1),
    MEMCTL_MCIO(0), MEMCTL_MCIO(1)
};
static const unsigned gpio[] = {
    GPIO_GPDR0, GPIO_GPDR1, GPIO_GPDR2, GPIO_GAFR0_L, GPIO_GAFR0_U,
    GPIO_GAFR1_L, GPIO_GAFR1_U, GPIO_GAFR2_L, GPIO_GAFR2_U,
    GPIO_GRER0, GPIO_GRER1, GPIO_GRER2, GPIO_GFER0, GPIO_GFER1, GPIO_GFER2
};
static bus_space_handle_t rtc;
#define RTC(o) bus_space_read_4(&pxa2x0_bs_tag, rtc, o)
#define RSET(o,v) bus_space_write_4(&pxa2x0_bs_tag, rtc, o, v)

static int
boxer_sleep(void)
{
    uint16_t saved[__arraycount(scoop_regs)];
    uint32_t timings[__arraycount(timing)], pins[__arraycount(gpio)];
    uint32_t level[3], sleep[3], match[4];
    uint32_t mask = IC(4), route = IC(8), ctrl = IC(0x14);
    uint32_t enable = CLK(CLKMAN_CKEN), cfg = PM(POWMAN_PCFR);
    uint32_t rising = PM(POWMAN_PRER), falling = PM(POWMAN_PFER);
    uint32_t pwer = PM(POWMAN_PWER), refresh = MEM(MEMCTL_MDREFR);
    uint32_t alarm = RTC(RTC_RTAR), status = RTC(RTC_RTSR);
    uint32_t start = RTC(RTC_RCNR), ier = OST(0x1c);
    uint32_t scratch = PM(POWMAN_PSPR);
    /* No charger, cover locked, no pending or armed RTC alarm, no watchdog. */
    uint32_t levels = GPIO(GPIO_GPLR0);
    if (levels & (1U << 1)) blocked = 3;       /* AC present */
    else if (!(levels & (1U << 11))) blocked = 4;
    else if (GPIO(GPIO_GPLR1) & ((1U << 6) | (1U << 10))) blocked = 5;
    else if (status & 5) blocked = 7;
    else if (OST(0x18) & 1) blocked = 8;
    if (blocked) return EBUSY;

    for (unsigned i = 0; i < __arraycount(saved); i++)
        saved[i] = SCOOP(scoop_regs[i]);
    for (unsigned i = 0; i < __arraycount(timing); i++)
        timings[i] = MEM(timing[i]);
    for (unsigned i = 0; i < __arraycount(gpio); i++)
        pins[i] = GPIO(gpio[i]);
    for (unsigned i = 0; i < 3; i++) {
        level[i] = GPIO(GPIO_GPLR0 + 4*i);
        sleep[i] = PM(POWMAN_PGSR(i));
        PM(POWMAN_PGSR(i)) = i == 2 ? (level[i] & ~0x3ffcU) | 4 : level[i];
    }
#ifdef STR_W100_PAGES
    dir0 = pins[0]; dir1 = pins[1]; dir2 = pins[2];
    level0 = level[0]; level1 = level[1]; level2 = level[2];
    gpio0_sleep = PM(POWMAN_PGSR(0));
    gpio1_sleep = PM(POWMAN_PGSR(1));
    gpio2_sleep = PM(POWMAN_PGSR(2));
    scoop_before = SCOOP(SCOOP_GPWR);
    scoop_dir = SCOOP(SCOOP_GPCR);
    if (trial == 3)
        SCOOP(SCOOP_GPWR) = str_audio_sleep(scoop_before, scoop_dir);
    if (board_probe(trial)) {
        uint16_t goal=board_pullup(trial,scoop_before,scoop_dir);
        if (goal!=scoop_before) SCOOP(SCOOP_GPWR)=goal;
    }
    scoop_sleep = SCOOP(SCOOP_GPWR);
#endif
    /* Corgi keyboard interrupt, AC insertion, wake input, cover and RTC.
     * The first trial always uses a 10 s alarm. Never take over an armed alarm. */
    const uint32_t edges = 0x80b;
    PM(POWMAN_PEDR) = edges;
    PM(POWMAN_PRER) = edges;
    PM(POWMAN_PFER) = edges;
    PM(POWMAN_PWER) = edges | (1U << 31);
    /* Record the socket configuration before any experimental power cut. */
    cf_cpr = SCOOP(SCOOP_CPR);
    sleep_cken = enable;
    last_profile = str_deep_profile;
    PM(POWMAN_PCFR) = cfg | POWMAN_FP | POWMAN_FS |
        (str_deep_profile >= 1 ? POWMAN_OPDE : 0);
#ifdef RAM24
    if (sharp_bus(w24_id))
        PM(POWMAN_PCFR) &= ~(POWMAN_FP | POWMAN_FS);
#endif
#ifdef W33
    w28_before=refresh;
    if (deep_active) PM(POWMAN_PCFR) &= ~(POWMAN_FP | POWMAN_FS);
#elif defined(RAM28)
    w28_before=refresh;
    if (w28_bus(w28_done+1))
        PM(POWMAN_PCFR) &= ~(POWMAN_FP | POWMAN_FS);
#endif
    sleep_pcfr = PM(POWMAN_PCFR);
    armed_seconds = interval;
    if (preflight_adc < 199 && armed_seconds > 900) armed_seconds = 900;
    if (preflight_adc < 205 && armed_seconds > 1800) armed_seconds = 1800;
    RSET(RTC_RTAR, start + armed_seconds);
    RSET(RTC_RTSR, (status & 8) | 4);
    IC(4) = 0;
    for (unsigned i = 0; i < 4; i++) match[i] = OST(4*i);
    uint32_t count = OST(0x10);
    PM(POWMAN_RCSR) = 15;
    PM(POWMAN_PSPR) = (uint32_t)vector;
    int error = 0;
#ifdef STR_W100_PAGES
    cken_before = enable;
    uint32_t target = str_cken_target(enable, trial,
        (level[0] & (1U << C860_GPIO_SD_DETECT_PIN)) != 0);
    if (target != enable) CLK(CLKMAN_CKEN) = target;
    sleep_cken = CLK(CLKMAN_CKEN);
    uint32_t dir_target=board_strobes(trial,pins[2]);
    if (dir_target!=pins[2]) GPIO(GPIO_GPDR2)=dir_target;
    dir2_sleep=GPIO(GPIO_GPDR2);
#if defined(RAM24) || defined(W31_CF)
#ifdef W33
    const bool wants_cut=deep_active;
    /* In the conservative profile keep the original PCFR clock bits. */
    const unsigned expected_pcfr=deep_active ? 1 : (cfg | POWMAN_FP | POWMAN_FS |
        (str_deep_profile >= 1 ? POWMAN_OPDE : 0));
#elif defined(W31_CF)
    const bool wants_cut=w28_bus(w28_done+1), sharp=wants_cut;
#else
    const bool wants_cut=cut_cf(w24_id), sharp=sharp_bus(w24_id);
#endif
#ifndef W33
    const unsigned expected_pcfr=sharp?1:7;
#endif
    /* Only touch the socket after wd_suspend and the queue freeze. */
    const unsigned supply=SCP_CPR_PWR|SCP_CPR_3V|SCP_CPR_5V;
    bool cut=false;
    if (!cf_held || (wants_cut && (gpio1_sleep&2)) || (SCOOP(SCOOP_CSR)&SCP_CSR_MISSING) ||
        (cf_cpr & supply)!=(SCP_CPR_PWR|SCP_CPR_5V) ||
        SCOOP(SCOOP_CCR)!=0 || (unsigned)sleep_pcfr!=expected_pcfr) {
        blocked=33;
        error=EIO;
    } else if (wants_cut) {
#ifdef W31_CF
        w31_cut=1;
#endif
        cut=true;
        SCOOP(SCOOP_CPR)=cf_cpr & ~supply;
    }
    w24_cpr=SCOOP(SCOOP_CPR);
    if (w24_cpr!=(cut ? (cf_cpr & ~supply) : (unsigned)cf_cpr)) {
        blocked=34;
        error=EIO;
    }
    if (error) { /* veto */ } else
#endif
#ifdef RAM28
    if (sleep_pcfr!=(w28_bus(w28_done+1)?1:7) || (gpio1_sleep&2)) {
        blocked=39;
        error=EIO;
    } else
#endif
    if (board_probe(trial) && ((uint32_t)dir2_sleep!=dir_target ||
        scoop_sleep!=board_pullup(trial,scoop_before,scoop_dir))) {
        blocked=31;
        error=EIO;
    } else if ((uint32_t)sleep_cken != target) {
        blocked = 25;
        error = EIO;
    } else
#endif
        error = str_cpu_enter(3);

    PM(POWMAN_PSPR) = scratch;
    CLK(CLKMAN_CKEN) = enable;
#ifdef STR_W100_PAGES
    cken_after = CLK(CLKMAN_CKEN);
    if ((uint32_t)cken_after != enable) { blocked = 25; error = EIO; }
#endif
    MEM(MEMCTL_MDREFR) = refresh;
#if defined(RAM28) || defined(W33)
    w28_after=MEM(MEMCTL_MDREFR);
    if (w28_after!=w28_before) { blocked=38; error=EIO; }
#endif
    for (unsigned i = 0; i < __arraycount(timing); i++)
        MEM(timing[i]) = timings[i];
    for (unsigned i = 0; i < 3; i++) {
        GPIO(GPIO_GPSR0 + 4*i) = level[i] & pins[i];
        GPIO(GPIO_GPCR0 + 4*i) = ~level[i] & pins[i];
        PM(POWMAN_PGSR(i)) = sleep[i];
    }
    for (unsigned i = 0; i < __arraycount(gpio); i++)
        GPIO(gpio[i]) = pins[i];
    wake = PM(POWMAN_PEDR);
    if (wake & 1) ignore_until = getticks() + hz;
    PM(POWMAN_PEDR) = wake;
    PM(POWMAN_PWER) = pwer;
    PM(POWMAN_PRER) = rising;
    PM(POWMAN_PFER) = falling;
    PM(POWMAN_PCFR) = cfg;
    PM(POWMAN_PSSR) = POWMAN_PH | POWMAN_RDH;
#if defined(RAM24) || defined(W31_CF)
    if (cut && (error || RTC(RTC_RCNR)-start<2)) delay(400000);
#endif
    for (unsigned i = 0; i < __arraycount(saved); i++)
        if (SCOOP(scoop_regs[i]) != saved[i])
            SCOOP(scoop_regs[i]) = saved[i];
#ifdef STR_W100_PAGES
#if defined(RAM24) || defined(W31_CF)
    /* CPR has been restored from the saved register, never select a
     * different voltage. Follow pxapcic_socket_enable reset timings. */
    if (cut) {
        delay(320000);
        SCOOP(SCOOP_CCR)=SCP_CCR_RESET;
        delay(3010);
        SCOOP(SCOOP_CCR)=0;
        delay(20000);
        for (int i=0;i<10000;i++) {
            unsigned csr=SCOOP(SCOOP_CSR);
            if ((csr & (SCP_CSR_READY|SCP_CSR_MISSING))==SCP_CSR_READY) { w24_ready=1; break; }
            delay(500);
        }
        if (!w24_ready) { blocked=35; error=EIO; }
    }
#endif
    dir2_after = GPIO(GPIO_GPDR2);
    scoop_after = SCOOP(SCOOP_GPWR);
    if (board_probe(trial) && ((uint32_t)dir2_after!=pins[2] || scoop_after!=scoop_before)) {
        blocked=32;
        error=EIO;
    }
    cpr_after = SCOOP(SCOOP_CPR);
    if (lab_active && cpr_after != cf_cpr) { blocked = 26; error = EIO; }
#ifndef RAM25
    /* CF is quiescent. Drop only its stale edge and re-arm GPIO17. */
    const uint32_t cf_bit = 1U << C860_CF0_IRQ;
    GPIO(GPIO_GFER0) &= ~cf_bit;
    GPIO(GPIO_GEDR0) = cf_bit;
    GPIO(GPIO_GFER0) |= cf_bit;
    cf_irq = !!(GPIO(GPIO_GPLR0) & cf_bit);
#endif
#endif
    elapsed = RTC(RTC_RCNR) - start;
    RSET(RTC_RTSR, (status & 8) | 1);
    RSET(RTC_RTAR, alarm);
    restore_timer(count, match, ier);
    IC(8) = route;
    IC(0x14) = ctrl;
    IC(4) = mask;
    if (error || elapsed < 0 || elapsed > armed_seconds + 5) return EIO;
    /* Only a timed wake qualifies for a longer trial. */
    if ((wake & (1U << 31)) && elapsed >= armed_seconds) verified = 1;
    return 0;
}
#endif

#ifdef W32_ROOT
/* Never resume a mounted filesystem on an unresponsive socket. */
static void
w32_stop(void)
{
    zaurus_c860_poweroff();
    for (;;) delay(100000);
}
#endif

static int
cycle(int mode)
{
    device_t devices[__arraycount(targets)];
    unsigned n = 0;
    struct mount *root = rootvnode->v_mount;
    phase = 1;
    int error = prepare();
    if (error) return error;
#ifdef STR_BOXER
    struct w100_softc *lcd = NULL;
    uint32_t *frame = NULL;
    size_t image_bytes = FRAME_BYTES;
    bool copied = false;
#ifdef STR_W100_PAGES
    struct wb_snapshot *pages = NULL;
    bool saved_pages = false;
    device_t display = device_find_by_xname("w100lcd0");
    if (lab_active && trial >= 8 && !board_probe(trial)) {
        if (!display || ((struct w100_softc *)device_private(display))->qvga) {
            blocked = 10;
            return EBUSY;
        }
        image_bytes = W100_EXTMEM_SIZE;
    }
    if (display && ((struct w100_softc *)device_private(display))->qvga && mode != 3) {
        blocked = 10;
        return EBUSY;
    }
#endif
    if (!ZAURUS_ISC860) return ENODEV;
    if (mode == 3) {
        preflight_pct = resume_pct = -1;
        preflight_adc = resume_adc = -1;
        armed_seconds = 0;
        blocked = str_power_block(&preflight_adc);
        if (!blocked) preflight_pct = str_sample_pct(preflight_adc);
        if (blocked) return EBUSY;
#ifdef STR_W100_PAGES
        if (lab_active && preflight_adc < 195) { blocked = 23; return EBUSY; }
#ifdef RAM25
        /* Independent SD reference. Preserve SD power and the MMC clock.
         * Never use a CF-root resume path in this build. */
#ifdef RAM26
        int sd=w26_state();
        if (sd_slot_state()!=1 || (w26_empty ? sd!=0 : (sd&3)!=3)) {
            blocked=37;
            return EBUSY;
        }
#else
        if (sd_slot_state()!=1 || !device_find_by_xname("ld0") ||
            (GPIO(GPIO_GPLR0)&(1U<<C860_GPIO_SD_DETECT_PIN)) ||
            !(GPIO(GPIO_GPLR1)&(1U<<(C860_GPIO_SD_POWER_PIN-32)))) {
            blocked=37;
            return EBUSY;
        }
#endif
#else
#ifdef W30_CF
        if (!lab_slots_ok()) { blocked=37; return EBUSY; }
#endif
        blocked = cf_prepare();
#endif
        if (blocked) return EIO;
#endif
        if (!rtc && bus_space_map(&pxa2x0_bs_tag, PXA2X0_RTC_BASE, 0x10, 0, &rtc))
            return ENOMEM;
    }
#else
    if (!ZAURUS_ISC3000) return ENODEV;
#endif
    if (mode == 3 && !ost &&
        bus_space_map(&pxa2x0_bs_tag, PXA2X0_OST_BASE, 0x20, 0, &ost))
        return ENOMEM;
    do_sys_sync(curlwp);
    if (vfs_syncwait() != 0) { blocked = 9; return EBUSY; }
#ifdef STR_BOXER
    if (mode == 3) {
        frame = kmem_alloc(image_bytes, KM_NOSLEEP);
        if (!frame) return ENOMEM;
#ifdef STR_W100_PAGES
        if (display && ((struct w100_softc *)device_private(display))->qvga) {
            pages = kmem_alloc(sizeof(*pages), KM_NOSLEEP);
            if (!pages) { error = ENOMEM; goto unwind; }
        }
#endif
    }
#endif
    /* Prevent new FFS transactions while wd0 is suspended. NetBSD
     * serializes vfs_suspend globally, so never nest it for /exchange. */
    error = vfs_suspend(root, 1);
    if (error) goto unwind;
    frozen = 1;
    /* The platform has legacy non-PMF buses. Suspend only the named
     * drivers, leaving the PCMCIA socket powered. Reverse on any error. */
    for (unsigned i = 0; i < __arraycount(targets); i++) {
        step = i + 1;
        device_t d = device_find_by_xname(targets[i]);
        if (!d || !device_pmf_is_registered(d)) {
            /* ztp registers only while its wscons mouse is enabled. */
            if (strcmp(targets[i], "ztp0") == 0) continue;
            printf("STR: no PMF driver for %s\n", targets[i]);
            error = ENXIO;
            goto unwind;
        }
        if (!device_is_active(d)) { error = EBUSY; goto unwind; }
#ifdef STR_BOXER
        if (!strcmp(targets[i], "w100lcd0")) {
            lcd = device_private(d);
#ifdef STR_W100_PAGES
            /* Do not touch write-only panel rails with unknown scanout. */
            if (lab_active && (trial == 11 || trial == 12 || trial == 13)) {
                uint32_t graph = W17_READ(0x414);
                if (W17_READ(0) != 0x57411002U || lcd->qvga ||
                    !device_find_by_xname("zssp0") || graph == ~0U ||
                    !(graph & (1U << 11)) || W17_READ(0x190) != 0x9fff8000U) {
                    blocked = 21;
                    error = EINVAL;
                    goto unwind;
                }
            }
            /* Drain in-flight 2D work before saving either display mode. */
            error = wb_sleep_idle(lcd);
            if (error) { blocked = 10; goto unwind; }
            if (lcd->qvga) {
                error = pages ? wb_sleep_save(lcd, pages) : EBUSY;
                if (error) { blocked = 10; goto unwind; }
                saved_pages = true;
            }
#endif
        }
#endif
#ifdef STR_W100_PAGES
        struct ata_channel *root_ch = NULL;
        if (mode == 3 && device_is_a(d, "wd")) {
            struct wd_softc *wd = device_private(d);
#if defined(RAM24) || defined(W30_CF)
            struct disk *dk=&wd->sc_dksc.sc_dkdev;
            mutex_enter(&dk->dk_openlock);
#ifdef W32_ROOT
            /* Only the root FFS and exchange FAT partitions may be open. */
            bool safe=frozen && root_device==d && dk->dk_copenmask==0 &&
                dk->dk_bopenmask==((1<<0)|(1<<4));
#else
            bool safe=dk->dk_bopenmask==0 && dk->dk_copenmask==(1<<RAW_PART);
            safe=safe && root_device && device_is_a(root_device,"md");
#endif
            mutex_exit(&dk->dk_openlock);
            if (!safe) {
                blocked=36;
                error=EBUSY;
                goto unwind;
            }
#endif
            root_ch = wd->drvp->chnl_softc;
            blocked = cf_wait_idle(root_ch, 1, 0);
            if (blocked) { error = EBUSY; goto unwind; }
        }
#endif
        devices[n++] = d;
#ifdef STR_W100_PAGES
        str_cf_trial = root_ch && (trial == 2 || trial == 6);
#endif
        bool suspended = pmf_device_suspend(d, PMF_Q_NONE);
#ifdef STR_W100_PAGES
        str_cf_trial = 0;
        if (root_ch && (trial == 2 || trial == 6) && (!suspended || str_cf_result != 0)) {
            blocked = 22;
            error = EIO;
            goto unwind;
        }
#endif
        if (!suspended) { error = EIO; goto unwind; }
#ifdef STR_W100_PAGES
        /* wd0 is last. Let wd_suspend flush before gating new work. */
        if (root_ch) {
            blocked = cf_wait_idle(root_ch, 1, 1);
            if (blocked) { error = EBUSY; goto unwind; }
        }
#endif
        if (mode == 4) { error = ECANCELED; goto unwind; }
    }
    step = 0;
    phase = 2;
    if (mode >= 2) {
        uint32_t psw = disable_interrupts(I32_bit | F32_bit);
        if (mode == 2)
            error = str_cpu_enter(2) ? EIO : 0;
        else {
            phase = 3;
#ifdef STR_BOXER
            if (!lcd || lcd->qvga || !lcd->active || !lcd->active->buf_va ||
                lcd->active->depth != 16) {
                blocked = 10;
                error = EBUSY;
            } else {
                volatile uint32_t *vram = lcd->active->buf_va;
                for (unsigned i = 0; i < image_bytes / 4; i++)
                    frame[i] = vram[i];
                copied = true;
#ifdef STR_W100_PAGES
                if (trial == 1 || trial == 5 || trial == 6 || (trial >= 8 && !board_probe(trial))) {
                    if (trial == 11 || trial == 12 || trial == 13) {
                        tg_off(vram, FRAME_BYTES / 4);
                        tg_step = 1;
                    }
                    error = wb_sleep_graph(lcd, &panel_before, &panel_sleep, 0);
                    if (!error) error = lab_active ? lab_clock_sleep(lcd, frame) : boxer_sleep();
                    else blocked = 21;
                    /* Also undo the white scanout on a veto before RAM sleep. */
                    if (tg_step && (trial == 11 || cold_step < 2)) {
                        for (unsigned i = 0; i < FRAME_BYTES / 4; i++)
                            vram[i] = frame[i];
                        cpu_drain_writebuf();
                    }
                    if (panel_before != -1 &&
                        wb_sleep_graph(lcd, &panel_before, &panel_after, 1)) {
                        error = EIO;
                        blocked = 21;
                    }
#ifdef WLAB
                    if (!error && w29_stage==8 && w29_scan(lcd)) {
                        blocked=40;
                        error=EIO;
                    }
#endif
                    if (tg_step) {
                        tg_on();
                        tg_step = 2;
                    }
                } else if (lab_active) error = lab_clock_sleep(lcd, frame);
                else
#endif
                    error = boxer_sleep();
            }
#else
            /* Spitz models CP14 standby as a CPU halt with a direct
             * physical PSPR jump. Permit only OST2 to wake the vCPU. */
            uint32_t mask = IC(4), ier = OST(0x1c), match[4];
            uint32_t refresh = MEM(MEMCTL_MDREFR);
            if ((ier & 4) || (OST(0x14) & 4)) {
                error = EBUSY;
            } else {
                IC(4) = 1U << 28;
                for (unsigned i = 0; i < 4; i++) match[i] = OST(4*i);
                uint32_t before = OST(0x10);
                OSET(8, before + 3250000);
                OSET(0x1c, ier | 4);
                PM(POWMAN_PSPR) = (uint32_t)vector;
                error = str_cpu_enter(3) ? EIO : 0;
                ticks = OST(0x10) - before;
                wake = PM(POWMAN_PSSR);
                PM(POWMAN_PSPR) = 0;
                PM(POWMAN_PSSR) = POWMAN_STS;
                MEM(MEMCTL_MDREFR) = refresh;
                if (!(OST(0x14) & 4) || !(wake & POWMAN_STS)) error = EIO;
                OSET(0x14, 4);
                restore_timer(before, match, ier);
                elapsed = ticks / 3250000;
                IC(4) = mask;
            }
#endif
        }
#ifdef WLAB
        if (!w29_awake)
#endif
        if (!error && str_context[31] != (mode == 3)) error = EIO;
        if (error) failed_phase = phase;
#ifdef WLAB
        if (!w29_awake)
#endif
        if (mode == 3) resumed = str_context[31] == 1;
        phase = 4;
        restore_interrupts(psw);
    }
unwind:
    if (error && !failed_phase) failed_phase = phase;
    phase = 4;
    while (n) {
        device_t dev = devices[--n];
#ifdef W32_ROOT
        if (w31_cut && device_is_a(dev,"wd") &&
            (!w24_ready || cpr_after!=cf_cpr || !cf_held)) w32_stop();
#endif
        if (!pmf_device_resume(dev, PMF_Q_NONE)) {
#ifdef W32_ROOT
            if (w31_cut && device_is_a(dev,"wd")) w32_stop();
#endif
#ifdef STR_W100_PAGES
            cf_release();
#endif
            failed_phase = 4;
            error = EIO;
            continue;
        }
#ifdef STR_BOXER
#ifdef STR_W100_PAGES
        bool probe_drive=resumed;
#ifdef W31_CF
        if (w31_cut) probe_drive=w24_ready && cpr_after==cf_cpr;
#endif
        if (mode == 3 && probe_drive && device_is_a(dev, "wd")) {
            int drive_error = cf_recover(dev);
            if (drive_error) {
#ifdef W32_ROOT
                if (w31_cut) w32_stop();
#endif
                blocked = drive_error;
                failed_phase = 4;
                error = EIO;
            }
        }
        cf_release(); /* Aborted entry or failed socket restore. */
#endif
        /* w100_resume reinitializes the display controller. Restore pixels
         * only after it has finished, before returning input to wscons. */
        if (copied && device_private(dev) == lcd) {
            if (!lcd->active || !lcd->active->buf_va || lcd->active->depth != 16 ||
                lcd->qvga) {
                failed_phase = 4;
                error = EIO;
            } else {
                volatile uint32_t *vram = lcd->active->buf_va;
                for (unsigned i = 0; i < FRAME_BYTES / 4; i++)
                    vram[i] = frame[i];
                cpu_drain_writebuf();
            }
        }
#ifdef STR_W100_PAGES
        if (saved_pages && device_private(dev) == lcd) {
            int restore = wb_sleep_restore(lcd, pages);
            if (restore) {
                failed_phase = 4;
                blocked = 10;
                error = restore;
            } else qvga_restores++;
        }
#endif
#endif
    }
    if (frozen) {
        vfs_resume(root);
        frozen = 0;
    }
#ifdef STR_BOXER
#ifdef STR_W100_PAGES
    if (pages) kmem_free(pages, sizeof(*pages));
#endif
    if (frame) kmem_free(frame, image_bytes);
#endif
#ifdef STR_BOXER
    if (!error && mode == 3 && resumed) {
        resume_adc = str_refresh_battery();
        resume_pct = str_sample_pct(resume_adc);
    }
#endif
    if (!error && mode == 3 && elapsed > 0 && elapsed <= 3605) {
        struct timespec ts;
        nanotime(&ts);
        ts.tv_sec += elapsed;
        tc_setclock(&ts);
    }
#ifdef WLAB
    if (!w29_awake)
#endif
    if (!error && mode == 3) cycles++;
    return error;
}

static int
request(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int mode = 0;
    node.sysctl_data = &mode;
    int error = sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
#ifdef STR_W100_PAGES
    const int lab = strcmp(rnode->sysctl_name, "lab_request") == 0;
    const int automatic = strcmp(rnode->sysctl_name, "auto_request") == 0;
#ifdef RAM24
    if (!lab || curproc->p_pid!=1 || str_deep_profile!=2 || cf_mode!=1 ||
        !w24_valid(mode/1000,mode%1000,w24_ok)) return EINVAL;
    w24_id=mode/1000;
    w24_ok=0;
    w24_cpr=-1;
    w24_ready=0;
    mode=(mode%1000)*10+(w24_id==STANDBY ? 2 : 0);
#endif
#ifdef RAM28
#ifdef W32_ROOT
    if (strcmp(curproc->p_comm,"power_lab")) return EPERM;
#else
    if (curproc->p_pid!=1) return EPERM;
#endif
    if (!lab || str_deep_profile!=2 || cf_mode!=1 ||
        (unsigned)w28_done>=W28_COUNT || mode!=w28_plan[w28_done].token)
        return EINVAL;
#ifndef W30_CF
    w26_empty=1;
#endif
    mode=w28_plan[w28_done].code;
#elif defined(RAM26)
    if (!lab || curproc->p_pid!=1 || str_deep_profile!=2 ||
        (mode!=100 && mode!=6000 && mode!=101 && mode!=6001)) return EINVAL;
#ifdef RAM27
    if (mode!=101 && mode!=6001) return EINVAL;
#endif
    w26_empty=mode%10;
    if (mode>=6000 && w26_qualified!=w26_empty) return EAGAIN;
    mode-=w26_empty;
#elif defined(RAM25)
    if (!lab || curproc->p_pid!=1 || str_deep_profile!=2 ||
        (mode!=100 && mode!=6000)) return EINVAL;
#endif
#ifdef W33
    /* Refuse lab tokens, including stale W32 jobs. */
    if (lab || (!automatic && mode>4)) return EINVAL;
#endif
    if (automatic && (mode < 10 || mode > 3600)) return EINVAL;
    if (!lab && !automatic && (mode < 1 || mode > 7)) return EINVAL;
#else
    if (mode < 1 || mode > 4) return EINVAL;
#endif
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
#ifdef STR_W100_PAGES
    int saved_interval = interval;
    /* Bind one automatic RTC interval to its request under the same lock.
     * Never overwrite a manual alarm or bypass first-wake qualification. */
    if (automatic) {
        if (mode != 10 && (!verified || !cycles)) {
            atomic_swap_uint(&busy, 0);
            return EAGAIN;
        }
        interval = mode;
        mode = 3;
    }
    if (lab) {
        error = str_lab_check(mode, str_deep_profile, cf_mode,
            verified && cycles, trial_ok);
        if (error) {
            atomic_swap_uint(&busy, 0);
            return error;
        }
        interval = str_lab_seconds(mode);
        int id = str_lab_trial(mode);
        mode = id ? 4 + id : 3;
        lab_active = 1;
    }
    int choice = mode >= 5 ? mode-4 : 0;
    error = str_trial_check(choice, str_deep_profile, interval, trial_ok);
    if (error) {
        lab_active = 0;
        interval = saved_interval;
        atomic_swap_uint(&busy, 0);
        return error;
    }
#ifdef WLAB
#ifdef W31_CF
    w24_cpr=-1;
    w24_ready=w31_cut=0;
#endif
#ifdef W33
    deep_active=daily_deep(mode,str_deep_profile,cf_mode,str_cf_errors,str_cf_lost,cf_failures);
    if (deep_active) {
        interval=daily_interval(interval,deep_verified);
        choice=13;
        lab_active=1;
    }
#else
    w29_awake=w28_plan[w28_done].path==RESET_ONLY;
#endif
    w29_stage=w29_defaults=0;
    w29_reset_pitch=-1;
#endif
    trial = choice;
    if (trial) mode = 3;
    cold_config = -1;
    tg_step = cold_step = 0;
    ram_sleep = ram_after = pll_sleep = pll_after = -1;
    freq_before = freq_after = vram_errors = -1;
    cken_before = sleep_cken = cken_after = cpr_after = cf_cpr = -1;
    sclk_before = sclk_sleep = sclk_after = pll_ctrl = pclk_ctrl = -1;
    ext_ctrl = ext_timing = ext_mode = wpower = pll_div = -1;
    dir0 = dir1 = dir2 = level0 = level1 = level2 = -1;
    dir2_sleep = dir2_after = scoop_after = -1;
    gpio0_sleep = gpio1_sleep = gpio2_sleep = -1;
    str_cf_result = panel_before = panel_sleep = panel_after = -1;
    scoop_dir = scoop_before = scoop_sleep = -1;
#endif
    sysctl_unlock();
    attempts++;
    blocked = wake = elapsed = ticks = resumed = failed_phase = step = 0;
    KERNEL_LOCK(1, NULL);
    error = cycle(mode);
#ifdef STR_W100_PAGES
#ifdef W33
    if (deep_active) {
        if (!error && (!resumed || !w31_cut || !w24_ready || !cf_ready ||
            w24_cpr!=(cf_cpr & ~0x83) || cpr_after!=cf_cpr || sleep_pcfr!=1 ||
            w29_stage!=8 || tg_step!=2 || vram_errors || !lab_slots_ok())) {
            blocked=39;
            error=EIO;
        }
        if (error) deep_verified=0;
        else if (wake==0x80000000U && elapsed>=armed_seconds) deep_verified=1;
        interval=saved_interval;
        lab_active=0;
    }
#endif
    if (lab || automatic) {
        interval = saved_interval;
        lab_active = 0;
    }
    if (trial) trial_ok = !error && resumed && wake == 0x80000000U &&
        elapsed >= armed_seconds ? trial : 0;
#ifdef W33
    /* Avoid waking the console on each unattended RTC cycle. */
    if (mode == 3 && (blocked >= 11 && blocked <= 20)) cf_failures++;
#else
    if (mode == 3 && (resumed || (blocked >= 11 && blocked <= 20))) {
        if (blocked >= 11 && blocked <= 20) cf_failures++;
        printf("W23 CF attempt=%d resumed=%d phase=%d blocker=%d mode=%d "
            "tries=%d first=%d ms=%d opt=%x/%x/%x irq=%d status=%x "
            "identify=%d failures=%d retries=%u lost=%u rescued=%u polled=%u pre=%d/%d/%d/%x post=%d/%d/%d/%x\n",
            attempts, resumed, failed_phase, blocked, cf_mode, cf_tries,
            cf_first, cf_ms, cf_before, cf_after, cf_fixed, cf_irq, cf_status,
            cf_ident, cf_failures, str_cf_errors, str_cf_lost, cf_rescued, cf_polled,
            cf_pre_ticks, cf_pre_kind, cf_pre_left, cf_pre_flags,
            cf_post_ticks, cf_post_kind, cf_post_left, cf_post_flags);
    }
#endif
#endif
    KERNEL_UNLOCK_ONE(NULL);
    if (error && !failed_phase) failed_phase = phase;
    if (error && mode == 3) {
        verified = 0;
#ifdef STR_BOXER
        interval = 10;
#endif
    }
#ifdef RAM24
    if (!error && resumed && cf_ready && wake==0x80000000U &&
        elapsed>=armed_seconds && armed_seconds==10) w24_ok=w24_id;
#endif
#ifdef RAM26
    w26_qualified=(!error && resumed && wake==0x80000000U &&
        elapsed>=armed_seconds) ? w26_empty : -1;
#endif
#ifdef RAM28
    const struct w28_step *step28=&w28_plan[w28_done];
#ifdef WLAB
    if (w29_awake) {
        if (!error && !resumed && !armed_seconds && !wake && !elapsed &&
            w29_stage==8 && !vram_errors && tg_step==2 &&
            lab_slots_ok()) {
            w28_done++;
            scoop_led_set(SCOOP_LED_GREEN,1);
            delay(300000);
            scoop_led_set(SCOOP_LED_GREEN,0);
        } else if (!error) { blocked=39; error=EIO; }
    } else
#endif
    if (!error &&
#ifdef W30_CF
#ifdef W31_CF
        w31_cut==w28_bus(step28->token) &&
        (!w31_cut || (w24_ready && w24_cpr==(cf_cpr & ~0x83))) &&
#endif
        resumed && cf_ready && wake==0x80000000U && elapsed>=armed_seconds &&
        (cf_cpr&0x83)==0x82 && cpr_after==cf_cpr &&
#else
        w26_qualified==1 &&
#endif
        trial==step28->trial &&
        armed_seconds==step28->seconds && elapsed<=armed_seconds+5 &&
        sleep_pcfr==(w28_bus(step28->token)?1:7) &&
        lab_slots_ok() && !(gpio1_sleep&2))
        w28_done++;
    else if (!error) { blocked=39; error=EIO; }
#endif
    result = error;
    phase = 0;
    sysctl_relock();
    atomic_swap_uint(&busy, 0);
    return error;
}

#ifdef STR_BOXER
extern int str_power_sample(char *, size_t);
static int
read_power_sample(SYSCTLFN_ARGS)
{
    char buf[96] = {0};
    struct sysctlnode node = *rnode;
    if (newp) return EPERM;
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
    sysctl_unlock();
    KERNEL_LOCK(1, NULL);
    int error = str_power_sample(buf, sizeof(buf));
    KERNEL_UNLOCK_ONE(NULL);
    sysctl_relock();
    atomic_swap_uint(&busy, 0);
    if (error) return error;
    node.sysctl_data = buf;
    node.sysctl_size = sizeof(buf);
    return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
set_profile(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int choice = str_deep_profile;
    node.sysctl_data = &choice;
    int error = sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
    if (choice < 0 || choice > 2) return EINVAL;
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
    if (choice != str_deep_profile) {
#ifdef W33
        deep_verified=0;
#endif
#ifdef STR_W100_PAGES
        trial_ok = 0;
#endif
        str_deep_profile = choice;
        verified = 0;
        interval = 10;
    }
    atomic_swap_uint(&busy, 0);
    return 0;
}

static int
set_interval(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int seconds = interval;
    node.sysctl_data = &seconds;
    int error = sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
    if (seconds < 10 || seconds > 3600) return EINVAL;
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
    if (seconds != 10 && (!verified || !cycles)) error = EAGAIN;
    else interval = seconds;
    atomic_swap_uint(&busy, 0);
    return error;
}
#endif

SYSCTL_SETUP(sysctl_str_setup, "Experimental Zaurus sleep")
{
    const struct sysctlnode *node;
    if (sysctl_createv(clog, 0, NULL, &node, 0, CTLTYPE_NODE, "str",
        NULL, NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL)) return;
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "request", SYSCTL_DESCR("1 PMF, 2 context, 3 sleep, 4 rollback, W15: 5 display, 6 CF, 7 audio"),
        request, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
#define STAT(x) sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READONLY, \
    CTLTYPE_INT, #x, NULL, NULL, 0, &x, 0, CTL_CREATE, CTL_EOL)
#ifdef STR_W100_PAGES
#ifdef RAM24
    STAT(w24_id); STAT(w24_ok); STAT(w24_cpr); STAT(w24_ready);
#endif
#ifdef RAM25
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READONLY, CTLTYPE_INT,
        "cf_empty", SYSCTL_DESCR("SCOOP CF absent and RAM system ready"),
        read_slot, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
#endif
#ifdef RAM26
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "sd_control", SYSCTL_DESCR("Read slot flags or request MMC recovery"),
        sd_control, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
#endif
#if defined(RAM28) || defined(W33)
#ifdef WLAB
#ifdef W31_CF
    STAT(w24_cpr); STAT(w24_ready); STAT(w31_cut);
#endif
    STAT(w29_stage); STAT(w29_resets); STAT(w29_defaults); STAT(w29_reset_pitch);
    STAT(w29_base); STAT(w29_pin); STAT(w29_pitch); STAT(w29_map); STAT(w29_graph);
    STAT(w29_intf); STAT(w29_cpu); STAT(w29_io); STAT(w29_perf); STAT(w29_bist);
#endif
#ifdef W33
    STAT(deep_active); STAT(deep_verified);
#else
    STAT(w28_done);
#endif
    STAT(w28_before); STAT(w28_after);
#endif
    STAT(lab_version); STAT(lab_revision); STAT(cold_config);
    STAT(tg_step); STAT(cold_step); STAT(ram_sleep); STAT(ram_after);
    STAT(pll_sleep); STAT(pll_after); STAT(freq_before); STAT(freq_after); STAT(vram_errors);
    STAT(cken_before); STAT(cken_after); STAT(cpr_after);
    STAT(dir0); STAT(dir1); STAT(dir2); STAT(level0); STAT(level1); STAT(level2);
    STAT(sclk_before); STAT(sclk_sleep); STAT(sclk_after); STAT(pll_ctrl); STAT(pclk_ctrl);
    STAT(ext_ctrl); STAT(ext_timing); STAT(ext_mode); STAT(wpower); STAT(pll_div);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "auto_request", SYSCTL_DESCR("One automatic STR cycle with RTC interval in seconds"),
        request, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "lab_request", SYSCTL_DESCR("One lab sleep, including 54xxx to 56xxx board trials"),
        request, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
    STAT(trial); STAT(trial_ok); STAT(panel_before); STAT(panel_sleep); STAT(panel_after);
    STAT(scoop_before); STAT(scoop_sleep); STAT(scoop_dir); STAT(str_cf_result);
    STAT(dir2_sleep); STAT(dir2_after); STAT(scoop_after);
    STAT(gpio0_sleep); STAT(gpio1_sleep); STAT(gpio2_sleep);
    STAT(qvga_restores);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "cf_mode", SYSCTL_DESCR("CF writes: 0 IRQ, 1 guarded IRQ, 2 poll"),
        set_cf_mode, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
    STAT(cf_pre_ticks); STAT(cf_pre_kind); STAT(cf_pre_left); STAT(cf_pre_flags);
    STAT(cf_post_ticks); STAT(cf_post_kind); STAT(cf_post_left); STAT(cf_post_flags);
    STAT(cf_tries); STAT(cf_first); STAT(cf_status); STAT(cf_fixed);
    STAT(cf_ident); STAT(cf_failures);
    STAT(cf_checks); STAT(cf_rescued); STAT(cf_polled); STAT(cf_alt);
    STAT(cf_before); STAT(cf_after); STAT(cf_ms); STAT(cf_ready); STAT(cf_irq);
    STAT(str_cf_errors); STAT(str_cf_lost);
#endif
    STAT(blocked); STAT(failed_phase); STAT(step); STAT(frozen); STAT(resumed); STAT(verified);
#ifdef STR_BOXER
    STAT(last_profile);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "profile", SYSCTL_DESCR("0 original clocks, 1 OPDE, 2 OPDE and codec off"),
        set_profile, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
    STAT(preflight_pct); STAT(resume_pct);
    STAT(preflight_adc); STAT(resume_adc); STAT(armed_seconds);
    STAT(sleep_cken); STAT(sleep_pcfr); STAT(cf_cpr);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READONLY, CTLTYPE_STRING,
        "power", SYSCTL_DESCR("C860 live AC GPIO and MAX1111 input"),
        read_power_sample, 0, NULL, 96, CTL_CREATE, CTL_EOL);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "button", SYSCTL_DESCR("Short Power count, write 1 to listen for six seconds"),
        button_poll, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
    sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READWRITE, CTLTYPE_INT,
        "interval", SYSCTL_DESCR("RTC wake delay in seconds"), set_interval,
        0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
#else
    STAT(interval);
#endif
    STAT(cycles); STAT(attempts); STAT(phase); STAT(wake);
    STAT(result); STAT(vector); STAT(elapsed); STAT(ticks);
}
