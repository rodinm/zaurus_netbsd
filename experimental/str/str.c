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
    "audio0", "ztp0", "zkbd0",
#ifdef STR_BOXER
    "w100lcd0",
#endif
    "wd0"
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
#define FRAME_BYTES (640 * 480 * 2)
#define SCOOP(o) (*(volatile uint16_t *)(ZAURUS_SCOOP0_VBASE + (o)))
static const unsigned scoop_regs[] = {
    SCOOP_MCR, SCOOP_GPWR, SCOOP_GPCR, SCOOP_CPR, SCOOP_CCR, SCOOP_IMR
};
extern int str_power_block(void);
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
    /* Corgi keyboard interrupt, AC insertion, wake input, cover and RTC.
     * The first trial always uses a 10 s alarm. Never take over an armed alarm. */
    const uint32_t edges = 0x80b;
    PM(POWMAN_PEDR) = edges;
    PM(POWMAN_PRER) = edges;
    PM(POWMAN_PFER) = edges;
    PM(POWMAN_PWER) = edges | (1U << 31);
    PM(POWMAN_PCFR) = cfg | POWMAN_FP | POWMAN_FS;
    RSET(RTC_RTAR, start + interval);
    RSET(RTC_RTSR, (status & 8) | 4);
    IC(4) = 0;
    for (unsigned i = 0; i < 4; i++) match[i] = OST(4*i);
    uint32_t count = OST(0x10);
    PM(POWMAN_RCSR) = 15;
    PM(POWMAN_PSPR) = (uint32_t)vector;
    int error = str_cpu_enter(3);

    PM(POWMAN_PSPR) = scratch;
    CLK(CLKMAN_CKEN) = enable;
    MEM(MEMCTL_MDREFR) = refresh;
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
    for (unsigned i = 0; i < __arraycount(saved); i++)
        if (SCOOP(scoop_regs[i]) != saved[i])
            SCOOP(scoop_regs[i]) = saved[i];
    elapsed = RTC(RTC_RCNR) - start;
    RSET(RTC_RTSR, (status & 8) | 1);
    RSET(RTC_RTAR, alarm);
    restore_timer(count, match, ier);
    IC(8) = route;
    IC(0x14) = ctrl;
    IC(4) = mask;
    if (error || elapsed < 0 || elapsed > interval + 5) return EIO;
    /* Only a timed wake qualifies for a longer trial. */
    if ((wake & (1U << 31)) && elapsed >= interval) verified = 1;
    return 0;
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
    bool copied = false;
    if (!ZAURUS_ISC860) return ENODEV;
    if (mode == 3) {
        blocked = str_power_block();
        if (blocked) return EBUSY;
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
        frame = kmem_alloc(FRAME_BYTES, KM_NOSLEEP);
        if (!frame) return ENOMEM;
    }
#endif
    /* Prevent new FFS transactions while wd0 is suspended. NetBSD
     * serializes vfs_suspend globally, so never nest it for /exchange. */
    error = vfs_suspend(root, 1);
    if (error) goto unwind;
    frozen = 1;
    /* The platform has legacy non-PMF buses. Suspend only the named leaf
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
        if (!strcmp(targets[i], "w100lcd0")) lcd = device_private(d);
#endif
        devices[n++] = d;
        if (!pmf_device_suspend(d, PMF_Q_NONE)) { error = EIO; goto unwind; }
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
                for (unsigned i = 0; i < FRAME_BYTES / 4; i++)
                    frame[i] = vram[i];
                copied = true;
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
        if (!error && str_context[31] != (mode == 3)) error = EIO;
        if (error) failed_phase = phase;
        if (mode == 3) resumed = str_context[31] == 1;
        phase = 4;
        restore_interrupts(psw);
    }
unwind:
    if (error && !failed_phase) failed_phase = phase;
    phase = 4;
    while (n) {
        device_t dev = devices[--n];
        if (!pmf_device_resume(dev, PMF_Q_NONE)) {
            failed_phase = 4;
            error = EIO;
            continue;
        }
#ifdef STR_BOXER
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
#endif
    }
    if (frozen) {
        vfs_resume(root);
        frozen = 0;
    }
#ifdef STR_BOXER
    if (frame) kmem_free(frame, FRAME_BYTES);
#endif
    if (!error && mode == 3 && elapsed > 0 && elapsed < 3600) {
        struct timespec ts;
        nanotime(&ts);
        ts.tv_sec += elapsed;
        tc_setclock(&ts);
    }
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
    if (mode < 1 || mode > 4) return EINVAL;
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
    sysctl_unlock();
    attempts++;
    blocked = wake = elapsed = ticks = resumed = failed_phase = step = 0;
    KERNEL_LOCK(1, NULL);
    error = cycle(mode);
    KERNEL_UNLOCK_ONE(NULL);
    if (error && !failed_phase) failed_phase = phase;
    if (error && mode == 3) {
        verified = 0;
#ifdef STR_BOXER
        interval = 10;
#endif
    }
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
set_interval(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int seconds = interval;
    node.sysctl_data = &seconds;
    int error = sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
    if (seconds < 10 || seconds > 1800) return EINVAL;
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
        "request", SYSCTL_DESCR("1 PMF, 2 context, 3 sleep, 4 rollback test"),
        request, 0, NULL, sizeof(int), CTL_CREATE, CTL_EOL);
#define STAT(x) sysctl_createv(clog, 0, &node, NULL, CTLFLAG_READONLY, \
    CTLTYPE_INT, #x, NULL, NULL, 0, &x, 0, CTL_CREATE, CTL_EOL)
    STAT(blocked); STAT(failed_phase); STAT(step); STAT(frozen); STAT(resumed); STAT(verified);
#ifdef STR_BOXER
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
