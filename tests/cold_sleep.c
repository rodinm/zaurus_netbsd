/* Replay the C860 W17 snapshot. Model loss of RAM, not electrical timing. */
#include <assert.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
#define WORDS (0x160000/4)
static uint32_t image[WORDS], ram[WORDS];
struct w100_softc { uint32_t r[0x500/4]; };
static struct w100_softc dev;
static int blocked, calls, drains, starts, pll_off;
static int ext_ctrl, ext_timing, ext_mode, sclk_before, pclk_ctrl;
static int pll_ctrl, pll_div, sclk_sleep, sclk_after;
enum failure { GOOD, BAD_MAP, RAM_CLOCK, LOST_PLL, NO_SLEEP, CORRUPT, RETRY,
    NO_COUNT, BAD_PLL_WRITE, BAD_MUX };
static enum failure fault;
#define REG(x) dev.r[(x)/4]
#define W17_READ(x) lcd->r[(x)/4]
#define W17_WRITE(x,v) wr((x),(v))
#define delay(x) ((void)(x))
static void wr(unsigned reg, uint32_t value)
{
    if (reg==0x190 && value==0x7fff8000 && fault==BAD_MAP) return;
    if (reg==0x18c && !(value&1)) {
        if (fault==RAM_CLOCK) return;
        memset(ram,0,sizeof(ram));
    }
    if (reg==0x8c && value==0x300 && fault==BAD_MUX) return;
    if (reg==0x88 && (value&1)) {
        assert(!(REG(0x18c)&1) && !(REG(0x8c)&3) && !(REG(0x90)&3));
        if (fault==BAD_PLL_WRITE) return;
        pll_off++;
    }
    if (reg==0x94 && (value&0x80)) {
        starts++;
        if (fault!=NO_COUNT && !(fault==LOST_PLL && starts>1)) value |= 96U<<24;
    }
    REG(reg)=value;
}
static int boxer_sleep(void)
{
    calls++;
    assert(!(REG(0x18c)&1));
    assert(REG(0x190)==0x7fff8000);
    return fault==NO_SLEEP?EBUSY:0;
}
static void cpu_drain_writebuf(void)
{
    assert(REG(0x18c)==0x40003 && REG(0x198)==0x650021);
    assert(REG(0x190)==0x9fff8000);
    drains++;
    if (fault==CORRUPT || (fault==RETRY && drains==1)) ram[WORDS-1]^=1;
}
#include "../experimental/w100/cold_sleep.h"
static void init(enum failure fail)
{
    fault=fail;
    starts=drains=calls=blocked=pll_off=0;
    memset(&dev,0,sizeof(dev));
    REG(0x190)=0x9fff8000;
    REG(0x19c)=0x7ff87012;
    REG(0x18c)=ext_ctrl=0x40003;
    REG(0x194)=ext_timing=0x10002a4a;
    REG(0x198)=ext_mode=0x650021;
    REG(0x8c)=sclk_before=0x301;
    REG(0x90)=pclk_ctrl=0x61;
    REG(0x88)=pll_ctrl=0x4b004600;
    REG(0x84)=pll_div=0x25500500;
    memcpy(ram,image,sizeof(image));
}
int main(void)
{
    for (unsigned i=0;i<WORDS;i++) image[i]=i^0x5a3c7d21U;
    /* Replay W17 (1), W18 (2) and both remaining calibration codes.
     * Even a single unrelated bit must still reject before RAM withdrawal. */
    for (int offset=0; offset<4; offset++) {
        int original=0x4b000600 | (offset<<14);
        for (int pll=0;pll<=1;pll++) {
            init(GOOD);
            REG(0x88)=pll_ctrl=original;
            assert(!w18_cold(&dev,pll,ram,image,WORDS));
            assert(!cold_config && calls==1 && pll_off==pll);
            assert(pll_sleep==(original | (pll?3:0)));
            assert(pll_after==original && REG(0x88)==(uint32_t)original);
        }
        for (int bit=0;bit<32;bit++) {
            if (bit==14 || bit==15) continue;
            init(GOOD);
            REG(0x88)=pll_ctrl=original^(1U<<bit);
            assert(w18_cold(&dev,1,ram,image,WORDS)==EINVAL);
            assert(blocked==27 && cold_config==0x200 && !calls && !starts && !drains);
        }
    }
    for (int f=GOOD;f<=BAD_MUX;f++) {
        init(f);
        int error=w18_cold(&dev,1,ram,image,WORDS);
        if (f==GOOD || f==RETRY) {
            assert(!error && cold_step==5 && !vram_errors && calls==1);
            assert(freq_before==96 && freq_after==96 && pll_off==1);
            assert(drains==(f==RETRY?2:1));
        } else if (f==NO_SLEEP) assert(error==EBUSY);
        else assert(error && blocked);
        if (f==LOST_PLL) assert(starts==3 && blocked==28 && REG(0x8c)==0x300);
        else assert(REG(0x8c)==0x301 && REG(0x90)==0x61);
        if (f==CORRUPT) assert(drains==2 && vram_errors==1 && blocked==30);
        else assert(!memcmp(image,ram,sizeof(ram)));
        if (f==BAD_MAP || f==RAM_CLOCK || f==BAD_MUX || f==NO_COUNT || f==BAD_PLL_WRITE)
            assert(!calls);
        assert(REG(0x88)==0x4b004600 && REG(0x190)==0x9fff8000);
    }
    init(GOOD);
    assert(!w18_cold(&dev,0,ram,image,WORDS) && !pll_off && !starts);
    assert(!memcmp(image,ram,sizeof(ram)));
    init(GOOD);
    ext_mode=0;
    assert(w18_cold(&dev,1,ram,image,WORDS)==EINVAL && blocked==27 && !calls);
}
