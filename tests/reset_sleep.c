/* Host model: reset destroys configuration, display and all external RAM.
 * No claim about real clock lock times or panel voltages. */
#include <assert.h>
#include <errno.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define WLAB 30
#include "../experimental/w29/plan.h"
#define __arraycount(x) (sizeof(x)/sizeof((x)[0]))
#define WORDS (0x160000/4)
static uint32_t image[WORDS],ram[WORDS];
struct w100_softc { uint32_t r[0x600/4]; };
static struct w100_softc dev;
static int ext_ctrl=0x40003,ext_mode=0x650021,ext_timing=0x10002a4a;
static int sclk_before=0x301,pclk_ctrl=0x61,pll_div=0x25500500,wpower=0x11;
static int pll_ctrl=0x4b008600,pll_after,sclk_after,ram_after;
static int cold_config,base=1,iface=3,cpu=3,ignored;
static unsigned char config[8];
static int blocked,vram_errors,freq_before,freq_after,path,calls,resets,blink;
enum fault { OK, ABORT, LOST_PLL, BAD_RAM, BAD_ENGINE, BAD_TIMING, NO_SYNC };
static enum fault fail;
static jmp_buf halt;
#define REG(x) dev.r[(x)/4]
#define W17_READ(x) lcd->r[(x)/4]
#define W100_PLL_IOFFSET (3U<<14)
#define W17_WRITE(x,v) ((void)lcd,write_reg((x),(v)))
#define bus_space_read_1(t,h,o) ((o)==4?base:(o)==5?iface:cpu)
#define bus_space_write_1(t,h,o,v) (config[o]=(v))
#define bus_space_read_2(t,h,o) ((o)==12?0:0xffff)
#define bus_space_write_2(t,h,o,v) reset((o),(v))
#define scoop_led_set(l,on) (blink+=(on))
#define zaurus_c860_poweroff() longjmp(halt,1)
static void reset(unsigned addr,unsigned value) {
    assert(addr==12);
    if (value) {
        assert(value==8);
        resets++;
        if (ignored) return;
        memset(&dev,0,sizeof(dev));
        memset(ram,0,sizeof(ram));
        REG(0)=0x57411002;
    }
}
static void write_reg(unsigned off,uint32_t val) {
    if (off==0x420 && fail==BAD_TIMING) return;
    if (off==0x204) val=0;
    REG(off)=val;
}
static void delay(unsigned n) {
    if(n==10 && (REG(0x200)&2) && fail!=NO_SYNC) REG(0x204)=2;
}
static int w18_frequency(struct w100_softc *lcd) {
    assert(W17_READ(0x88)==(unsigned)pll_ctrl);
    return resets && fail==LOST_PLL?0:96;
}
static void cpu_drain_writebuf(void) {
    if (resets && fail==BAD_RAM) ram[WORDS-1]^=1;
}
static int boxer_sleep(void) {
    assert(path==SHARP_ALL || path==LINUX_ALL);
    assert(REG(0x190)==0x7fff8000 && REG(0x80)==0xbf);
    assert(REG(0x98)==0x1d && REG(0x88)==((unsigned)pll_ctrl|4));
    assert(REG(0x18c)==(path==LINUX_ALL?0xf0080002U:0x80003U));
    assert(REG(0x524)==(path==LINUX_ALL?0U:77U));
    calls++;
    return fail==ABORT?EBUSY:0;
}
#include "../experimental/w100/reset_sleep.h"
int w29_pattern(struct w100_softc *lcd) {
    assert(W17_READ(0x41c)==1280 && W17_READ(0x524)==77);
    ram[WORDS-1]=0xfeed;
    return fail==BAD_ENGINE ? EIO:0;
}
static void run(int mode,enum fault fault) {
    path=mode; fail=fault;
    calls=resets=blink=blocked=0;
    memset(&dev,0,sizeof(dev));
    REG(0x190)=0x9fff8000;
    REG(0x41c)=1280;
    REG(0x420)=123;
    REG(0x524)=77;
    REG(0x88)=pll_ctrl;
    if (setjmp(halt)) {
        assert(blink==w29_stage);
        assert((fail==LOST_PLL && blink==3) || (fail==BAD_RAM && blink==7) ||
               (fail==BAD_ENGINE && blink==6) || (fail==BAD_TIMING && blink==5));
        assert(resets==(fail==BAD_ENGINE?1:2));
        return;
    }
    int e=w29_cycle(&dev,path,ram,image,WORDS);
    assert(fail==OK || fail==ABORT || fail==NO_SYNC);
    assert(e==(fail==ABORT?EBUSY:0) && calls==(path!=RESET_ONLY));
    assert(resets==1 && !memcmp(image,ram,sizeof(ram)));
    assert(w29_scan(&dev)==(fail==NO_SYNC?ETIMEDOUT:0));
    assert(!REG(0x200) && !REG(0x488));
}
int main(void) {
    for(unsigned i=0;i<WORDS;i++) image[i]=i*771U;
    assert(W28_COUNT==12 && w28_plan[0].seconds==0);
    for(int i=6;i<12;i++) {
        assert(w28_plan[i].seconds==600);
        assert(w28_plan[i].path==w28_plan[17-i].path);
        assert(w28_plan[i].path==w28_plan[w28_plan[i].path+2].path);
    }
    run(RESET_ONLY,OK);
    for(int p=SHARP_ALL;p<=LINUX_ALL;p++)
        for(int f=OK;f<=NO_SYNC;f++) run(p,f);
    assert(cold_config==0);
    int prior=resets;
    base=0;
    assert(w29_cycle(&dev,RESET_ONLY,ram,image,WORDS)==EINVAL && cold_config==0x1000);
    /* W30 CF r2, actual zero readback plus working MMIO. */
    REG(0x80)=0x3f;
    REG(0x414)=0x03de152e;
    REG(0x19c)=0x7ff87012;
    REG(0x1a4)=0x7800;
    wpower=0xffff1100U;
    pll_ctrl=REG(0x88)=0x4b004600;
    iface=cpu=0;
    fail=OK;
    assert(!w29_cycle(&dev,RESET_ONLY,ram,image,WORDS) && w29_defaults);
    assert(config[4]==1 && config[5]==0x11 && config[7]==0x0e);
    ignored=1;
    assert(w29_cycle(&dev,RESET_ONLY,ram,image,WORDS)==EIO && blocked==41);
    assert(!memcmp(ram,image,sizeof(ram)));
    prior=resets;
    cpu=1;
    assert(w29_cycle(&dev,RESET_ONLY,ram,image,WORDS)==EINVAL && cold_config==0x1000);
    cpu=0;
    REG(0x80)=~0U;
    wpower=-1;
    REG(0x41c)=0;
    assert(w29_cycle(&dev,RESET_ONLY,ram,image,WORDS)==EINVAL && blocked==27);
    assert(cold_config==0xf000 && resets==prior && w29_stage==1);
    puts("PASS W29/W30 reset, sleep variants, unwinding and fault stops");
}
