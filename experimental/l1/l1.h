// SPDX-License-Identifier: GPL-2.0-only
/* Private PXA25x test kernel. No charger policy, MMC or RTC driver. */
#include <linux/sysfs.h>
#include <linux/delay.h>
#include <asm/hardware/scoop.h>
#include <asm/mach-types.h>
#include "regs-rtc.h"
#include "corgi.h"
#include "sharpsl_pm.h"

extern int max1111_read_channel(int);
extern struct platform_device corgiscoop_device;
void sharpsl_battery_kick(void) {}

static int l1_ready, l1_adc, l1_ac, l1_step, l1_error;
static u32 l1_elapsed, l1_wake, l1_pcfr;
#ifdef L2
#include "l2_plan.h"
#define L2_DURATION(n,s) s,
static const int seconds[] = { L2_PLAN(L2_DURATION) };
static int raw_adc[5], start_adc=-1;
static u32 rtc_entry, rtc_exit, measured_seconds;
struct l2_power {
    u32 cken, pgsr[3];
    u16 cpr, gpwr;
};
static struct l2_power entry_power, exit_power;
static void l2_snapshot(struct l2_power *p)
{
    p->cken=__REG(0x41300004);
    p->pgsr[0]=PGSR0;
    p->pgsr[1]=PGSR1;
    p->pgsr[2]=PGSR2;
    p->cpr=read_scoop_reg(&corgiscoop_device.dev,SCOOP_CPR);
    p->gpwr=read_scoop_reg(&corgiscoop_device.dev,SCOOP_GPWR);
}
#else
static const int seconds[] = {10,600,600,600};
#endif

static int l1_inputs(void)
{
    u32 pins = __REG(0x40e00000), outputs = __REG(0x40e00004);
    u16 csr;
    if (!l1_ready || !dev_get_drvdata(&corgiscoop_device.dev)) return -ENODEV;
    csr = read_scoop_reg(&corgiscoop_device.dev, SCOOP_CSR);
    if (csr==0xffff) return -EIO;
    if (csr & 4) return -EAGAIN;
    if ((pins & (BIT(1)|BIT(9)|BIT(11))) != (BIT(9)|BIT(11)) ||
        (outputs & (BIT(1)|BIT(6)|BIT(10)|BIT(11)))) return -EBUSY;
    return 0;
}

static int l1_sample(void)
{
    int i, n, sum=0, lo=255, hi=0;
#ifdef L2
    memset(raw_adc,0,sizeof(raw_adc));
#endif
    l1_adc=-1;
    l1_ac=max1111_read_channel(3);
    if (l1_ac) return -EBUSY;
    for (i=0;i<5;i++) {
        n=max1111_read_channel(2);
        if (n<=0 || n>=255) return -EIO;
#ifdef L2
        raw_adc[i]=n;
#endif
        lo=min(lo,n);
        hi=max(hi,n);
        sum+=n;
        if (i!=4) usleep_range(10000,10500);
    }
    l1_adc=(sum-lo-hi)/3; /* same trimmed mean as NetBSD zapm */
    return l1_adc<195 ? -ERANGE : l1_inputs();
}

/* Called with IRQs off, after device suspend. Own the alarm only
 * during this call. Do not overwrite an existing wake alarm. */
static void l1_sleep(void)
{
    u32 old, status, start, wake, edges, rise, fall, sec;
    l1_error=-EBUSY;
    if (l1_inputs() || l1_step>=ARRAY_SIZE(seconds)) return;
    status=RTSR;
    if (status & (RTSR_ALE|RTSR_AL)) return;
    old=RTAR;
    wake=PWER;
    rise=PRER;
    fall=PFER;
    edges=BIT(0)|BIT(1)|BIT(3)|BIT(11);
    PEDR=edges|PWER_RTC;
    PRER=edges;
    PFER=edges;
    PWER=edges|PWER_RTC;
    sec=seconds[l1_step];
#ifdef L2
    l2_snapshot(&entry_power);
#endif
    start=RCNR;
    RTAR=start+sec;
    RTSR=(status&RTSR_HZE)|RTSR_ALE;
    l1_pcfr=PCFR;
    if ((RTSR&RTSR_ALE) && RTAR==start+sec && (PWER&PWER_RTC) &&
        !(PGSR1 & (BIT(1)|BIT(6)|BIT(10)|BIT(11)))) {
        l1_error=cpu_suspend(PWRMODE_SLEEP, pxa25x_finish_suspend);
        l1_wake=PEDR;
        l1_elapsed=RCNR-start;
#ifdef L2
        rtc_entry=start;
        rtc_exit=start+l1_elapsed;
        l2_snapshot(&exit_power);
#endif
        if (l1_wake!=PWER_RTC || l1_elapsed<sec || l1_elapsed>sec+5)
            l1_error=-EIO;
    }
    RTSR=(status&RTSR_HZE)|RTSR_AL;
    RTAR=old;
    PWER=wake;
    PRER=rise;
    PFER=fall;
}

static char report[512];
static ssize_t l1_show(struct kobject *k,struct kobj_attribute *a,char *buf)
{
    int err;
    if (machine_is_spitz()) return sysfs_emit(buf,"SPITZ boot check only\n");
    err=l1_inputs();
    if (err==-EAGAIN) return sysfs_emit(buf,"Missing CF\n%s",report);
    if (!err) err=l1_sample();
    return sysfs_emit(buf,"%s ADC=%d AC=%d gate=%d GPIO=%08x/%08x\n%s",
        err?"BLOCK":"READY",l1_adc,l1_ac,err,__REG(0x40e00000),__REG(0x40e00004),report);
}

static ssize_t l1_store(struct kobject *k,struct kobj_attribute *a,const char *buf,size_t len)
{
    int before,rc,after;
#ifdef L2
    int samples[5];
    report[0]=0;
    rtc_entry=rtc_exit=l1_pcfr=0;
    memset(&entry_power,0,sizeof(entry_power));
    memset(&exit_power,0,sizeof(exit_power));
#endif
    if (!machine_is_husky() || current->pid!=1 || !sysfs_streq(buf,"run") ||
        l1_step>=ARRAY_SIZE(seconds) || l1_inputs() || l1_sample()) return -EINVAL;
    before=l1_adc;
#ifdef L2
    memcpy(samples,raw_adc,sizeof(samples));
    if (l1_step==1) start_adc=before;
#endif
    l1_error=-ECANCELED;
    l1_wake=l1_elapsed=0;
    rc=pm_suspend(PM_SUSPEND_MEM);
    after=l1_sample();
    if (!rc) rc=l1_error ? l1_error : after;
#ifdef L2
    if (!rc && l1_step) measured_seconds+=l1_elapsed;
    scnprintf(report,sizeof(report),
        "%d/13 %s target=%d slept=%u ADC=%d->%d wake=%08x err=%d RTC=%u->%u\n"
        "raw=%d,%d,%d,%d,%d->%d,%d,%d,%d,%d PCFR=%x CKEN=%08x/%08x "
        "CPR=%04x/%04x GPWR=%04x/%04x PGSR=%08x,%08x,%08x/%08x,%08x,%08x\n"
        "measured_s=%u start_adc=%d end_adc=%d\n",
        l1_step+1,rc?"FAIL":"PASS",seconds[l1_step],l1_elapsed,before,l1_adc,
        l1_wake,rc,rtc_entry,rtc_exit,
        samples[0],samples[1],samples[2],samples[3],samples[4],
        raw_adc[0],raw_adc[1],raw_adc[2],raw_adc[3],raw_adc[4],
        l1_pcfr,entry_power.cken,exit_power.cken,entry_power.cpr,exit_power.cpr,
        entry_power.gpwr,exit_power.gpwr,entry_power.pgsr[0],entry_power.pgsr[1],
        entry_power.pgsr[2],exit_power.pgsr[0],exit_power.pgsr[1],exit_power.pgsr[2],
        measured_seconds,start_adc,l1_adc);
#else
    scnprintf(report+strlen(report),sizeof(report)-strlen(report),
        "%d %s %us ADC %d -> %d wake=%08x PCFR=%x err=%d\n",
        l1_step+1,rc?"FAIL":"PASS",l1_elapsed,before,l1_adc,l1_wake,l1_pcfr,rc);
#endif
    if (rc) return -EIO;
    l1_step++;
    return len;
}
static struct kobj_attribute l1_attr=__ATTR(l1,0600,l1_show,l1_store);
static int __init l1_init(void)
{
    static const struct gpio pins[] = {
        {21,GPIOF_OUT_INIT_LOW,"ADC select"},
        {38,GPIOF_OUT_INIT_LOW,"charge off"}, {43,GPIOF_OUT_INIT_LOW,"bypass off"},
        {42,GPIOF_OUT_INIT_LOW,"discharge off"}, {33,GPIOF_OUT_INIT_LOW,"SD off"},
        {1,GPIOF_IN,"AC"}, {9,GPIOF_IN,"SD detect"}, {11,GPIOF_IN,"lock"}
    };
    if (machine_is_husky())
        l1_ready=!gpio_request_array(pins,ARRAY_SIZE(pins));
    return sysfs_create_file(kernel_kobj,&l1_attr.attr);
}
late_initcall(l1_init);
