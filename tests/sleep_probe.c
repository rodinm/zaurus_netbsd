#include <assert.h>
#include <stdint.h>
#include <errno.h>
#define SCOOP0_AKIN_PULLUP 6
#define SCOOP0_AMP_ON 7
#define SCOOP0_MIC_BIAS 9
#define CKEN_SSP (1U<<3)
#define CKEN_STUART (1U<<5)
#define CKEN_FFUART (1U<<6)
#define CKEN_BTUART (1U<<7)
#define CKEN_MMC (1U<<12)
#define CKEN_LCD (1U<<16)
#define CKEN_FICP (1U<<13)
#define CKEN_USBDC (1U<<11)
#define CKEN_AC97 (1U<<2)
#define CKEN_I2S (1U<<8)
#include "../experimental/w100/sleep_probe.h"
#if defined(TEST_W31) || defined(TEST_W32)
#ifdef TEST_W32
#define WLAB 32
#else
#define WLAB 31
#endif
#include "../experimental/w29/plan.h"

static void cf_plan(void) {
    int steps=WLAB==32?52:16;
    assert((int)W28_COUNT==steps && w28_plan[0].path==RESET_ONLY && !w28_plan[0].seconds);
    int total=0, qualified=0;
    for (int i=1;i<steps;i++) {
        const struct w28_step *p=&w28_plan[i];
        assert(p->token==i+1 && str_lab_seconds(p->code)==p->seconds);
        assert(str_lab_trial(p->code)==p->trial);
        assert(!str_lab_check(p->code,2,1,1,qualified));
        assert(w28_bus(p->token)==(i>=3));
        assert(p->path==(i>=3?LINUX_ALL:CONTROL));
        if(i<4) assert(p->seconds==10);
        else {
            assert(p->seconds==600 && p->trial==13);
            assert(str_lab_check(p->code,2,1,1,12)==EAGAIN);
            total+=p->seconds;
        }
        qualified=p->trial;
    }
    assert(total==(WLAB==32?28800:7200));
}
#else
#include "../experimental/w28/plan.h"
#endif

enum { WB_ID, W100_REG_GRAPHIC_CTRL, W100_REG_DISP_DB_BUF_CTRL };
struct w100_softc { int qvga, stuck; uint32_t reg[3]; };
#define w100_reg_read(sc,r) ((sc)->reg[r])
static void w100_reg_write(struct w100_softc *sc, int r, uint32_t v) {
    if (r==W100_REG_GRAPHIC_CTRL) {
        assert(sc->reg[W100_REG_DISP_DB_BUF_CTRL]==0x78);
        if (sc->stuck) return;
    }
    sc->reg[r]=v;
}
#define delay(n) ((void)(n))
#include "../experimental/w100/graph_sleep.h"

int main(void) {
#if defined(TEST_W31) || defined(TEST_W32)
    cf_plan();
#else
    int previous=0,total=0,samples=0;
    for(unsigned i=0;i<W28_COUNT;i++) {
        const struct w28_step *p=&w28_plan[i];
        assert(p->token==(int)i+1);
        assert(!str_lab_check(p->code,2,1,i>0,previous));
        assert(str_lab_seconds(p->code)==p->seconds && str_lab_trial(p->code)==p->trial);
        assert(!p->label || (i && p->seconds==600 && previous==p->trial));
        if(p->label) samples++;
        previous=p->trial;
        total+=p->seconds;
    }
    assert(total==4900 && samples==8);
#endif
    assert(str_lab_check(-1,2,1,1,0)==EINVAL);
    assert(str_lab_check(99,2,1,1,0)==EINVAL);
    assert(str_lab_check(97,2,1,1,0)==EINVAL);
    assert(str_lab_check(9010,2,1,1,0)==EINVAL);
    assert(str_lab_check(100,2,0,1,0)==EINVAL);
    assert(str_lab_check(100,1,1,1,0)==EINVAL);
    for (int i=0;i<=9;i++) {
        assert(!str_lab_check(100+i,2,1,0,0));
        assert(str_lab_check(6000+i,2,1,0,i)==EAGAIN);
        assert(!str_lab_check(9000+i,2,1,1,i));
        if (i) assert(str_lab_check(6000+i,2,1,1,0)==EAGAIN);
    }
    for (int i=0;i<=10;i++) {
        for (int bit=0;bit<32;bit++) {
            uint32_t b=1U<<bit;
            uint32_t normal=(i==4||i==6||i==10)?b&~0x12904U:b;
            assert(str_cken_target(b,i,1)==((i==7||i==10)?normal&~0x10e8U:normal));
            assert(str_cken_target(b,i,0)==((i==7||i==10)?normal&~0xe8U:normal));
            assert(str_sclk_target(b,i)==((i==5||i==6)?b&~0xf00000U:b));
        }
    }
    assert(!str_trial_check(0,0,3600,0));
    for (int i=1;i<=9;i++) {
        assert(str_trial_check(i,1,10,0)==EINVAL);
        assert(!str_trial_check(i,2,10,0));
        assert(str_trial_check(i,2,1200,0)==EAGAIN);
        assert(!str_trial_check(i,2,1200,i));
        assert(str_trial_check(i,2,1200,i%3+1)==EAGAIN);
    }
    assert(str_trial_check(17,2,10,0)==EINVAL);
    for (int id=0;id<=16;id++) {
        assert(board_pullup(id,0xffff,0xffff)==((id==14||id==16)?0xffbf:0xffff));
        assert(board_pullup(id,0xffff,0)==0xffff);
        assert(board_strobes(id,0x1fffc)==((id==15||id==16)?0x1c004:0x1fffc));
        if (id<14) continue;
        int base=(40+id)*1000;
        assert(str_lab_trial(base+10)==id);
        assert(!str_lab_check(base+10,2,1,0,0));
        assert(str_lab_check(base+10,1,1,1,id)==EINVAL);
        assert(str_lab_check(base+10,2,2,1,id)==EINVAL);
        assert(str_lab_check(base+20,2,1,1,id)==EINVAL);
        assert(str_lab_check(base+600,2,1,0,id)==EAGAIN);
        assert(str_lab_check(base+600,2,1,1,id-1)==EAGAIN);
        assert(!str_lab_check(base+600,2,1,1,id));
    }
    assert(str_lab_check(30010,2,1,1,0)==EAGAIN);
    assert(str_lab_check(30120,2,1,1,12)==EAGAIN);
    assert(!str_lab_check(30010,2,1,1,12));
    assert(!str_lab_check(30120,2,1,1,13));
    assert(!str_lab_check(30600,2,1,1,13));
    assert(!str_lab_check(30900,2,1,1,13));
    assert(str_lab_check(30901,2,1,1,13)==EINVAL);
    assert(str_lab_check(30011,2,1,1,13)==EINVAL);
    assert(str_lab_check(30010,1,1,1,12)==EINVAL);
    assert(str_lab_check(30010,2,2,1,12)==EINVAL);
    assert(str_cken_target(~0U,13,1)==str_cken_target(~0U,10,1));
    assert(str_trial_check(11,2,11,0)==EINVAL);
    assert(str_trial_check(12,2,600,11)==EINVAL);
    assert(str_lab_check(20010,2,1,1,10)==EINVAL);
    assert(str_lab_check(20013,2,1,1,11)==EINVAL);
    assert(str_lab_check(20011,2,2,1,0)==EINVAL);
    assert(str_lab_check(20011,1,1,1,0)==EINVAL);
    assert(!str_lab_check(20011,2,1,0,0));
    assert(str_lab_check(20012,2,1,1,10)==EAGAIN);
    assert(!str_lab_check(20012,2,1,1,11));
    assert(str_lab_check(10009,2,1,1,10)==EINVAL);
    assert(!str_lab_check(10010,2,1,0,0));
    assert(str_lab_check(10600,2,1,1,8)==EAGAIN);
    assert(str_lab_check(10600,2,1,0,10)==EAGAIN);
    assert(!str_lab_check(10600,2,1,1,10));
    assert(!str_lab_check(13600,2,1,1,10));
    assert(!str_lab_check(12700,2,1,1,10));
    assert(!str_lab_check(11800,2,1,1,10));
    assert(str_lab_check(13600,2,1,1,8)==EAGAIN);
    assert(str_lab_check(13601,2,1,1,10)==EINVAL);
    assert(str_lab_check(10901,2,1,1,10)==EINVAL);
    assert(str_lab_check(10600,2,2,1,10)==EINVAL);
    assert(str_lab_check(10600,1,1,1,10)==EINVAL);
    for (unsigned v=0;v<=UINT16_MAX;v++) {
        assert(str_audio_sleep(v,0)==v);
        assert(str_audio_sleep(v,0xffff)==(v&~0x280u));
        assert(str_audio_sleep(0xffff,v)==(0xffff&~(v&0x280u)));
    }
    struct w100_softc sc={0,0,{0x57411002,0xde1d0e,0x7b}};
    int old=-1, observed=-1;
    assert(!wb_sleep_graph(&sc,&old,&observed,0));
    assert(old==0xde1d0e && observed==0xde152e && sc.reg[2]==0x7b);
    assert(!wb_sleep_graph(&sc,&old,&observed,1) && observed==old);
    sc.stuck=1;
    assert(wb_sleep_graph(&sc,&old,&observed,0)==EIO);
    sc.qvga=1;
    assert(wb_sleep_graph(&sc,&old,&observed,0)==ENXIO);
    sc.qvga=0;
    sc.reg[0]=0;
    assert(wb_sleep_graph(&sc,&old,&observed,0)==ENXIO);
}
