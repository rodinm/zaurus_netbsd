/* Exercise the kernel flip path with a synthetic scanout interrupt. */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include "../experimental/w100/bench.h"
enum {
    WB_ID, WB_MEMORY, W100_REG_GRAPHIC_PITCH, W100_REG_GRAPHIC_OFFSET,
    W100_REG_GEN_INT_CNTL, W100_REG_GEN_INT_STATUS, W100_REG_ACTIVE_V_DISP,
    W100_REG_DISP_INT_CNTL, W100_REG_DISP_DB_BUF_CTRL, W100_REG_GRAPHIC_CTRL, NREG
};
#define W100_EXTMEM_OFFSET 0x800000
struct screen { int depth; void *buf_va; };
struct w100_softc { int qvga; struct screen *active; };
static int busy, elapsed, signal_at, drained;
static uint32_t reg[NREG];

static int str_display_enter(void)
{
    if (busy) return EBUSY;
    busy=1;
    return 0;
}
static void str_display_leave(void) { assert(busy); busy=0; }
static int wb_wait(struct w100_softc *sc,int slots)
{
    assert(sc->qvga && busy && !slots);
    return 0;
}
static void cpu_drain_writebuf(void) { drained++; }
static void delay(int us)
{
    elapsed+=us;
    assert(reg[W100_REG_GEN_INT_CNTL]==6 && reg[W100_REG_DISP_INT_CNTL]==321);
    if (elapsed==signal_at) reg[W100_REG_GEN_INT_STATUS]|=2;
}
static uint32_t w100_reg_read(struct w100_softc *sc,int i)
{
    assert(sc && busy);
    return reg[i];
}
static void w100_reg_write(struct w100_softc *sc,int i,uint32_t v)
{
    assert(sc && busy && drained);
    if (i==W100_REG_GEN_INT_STATUS) reg[i]&=~v;
    else reg[i]=v;
}
#include "../experimental/w100/flip.h"

static int w100_set_qvga(struct w100_softc *sc,int on)
{
    sc->qvga=on;
    reg[W100_REG_GRAPHIC_PITCH]=on ? 640 : 1280;
    reg[W100_REG_GRAPHIC_OFFSET]=on ? 0x925580 : 0x895b00;
    return 0;
}
#define WB_SLEEP_DRIVER
#include "../experimental/w100/sleep_pages.h"
static uint32_t vram[0x160000/4];
static struct wb_snapshot pages;

int main(void)
{
    struct screen screen={16,vram};
    struct w100_softc sc={0,&screen};
    assert(wb_flip_ioctl(&sc,3)==EINVAL && !busy);
    assert(wb_flip_ioctl(&sc,WB_QUERY)==ENODEV);
    reg[WB_ID]=0x57411002;
    assert(wb_flip_ioctl(&sc,WB_QUERY)==ENXIO);
    reg[WB_MEMORY]=0x9fff8000;
    assert(!wb_flip_ioctl(&sc,WB_QUERY));
    assert(wb_flip_ioctl(&sc,1)==EBUSY && !drained);
    sc.qvga=1;
    reg[W100_REG_GRAPHIC_PITCH]=640;
    reg[W100_REG_ACTIVE_V_DISP]=0x01410001;
    reg[W100_REG_GEN_INT_CNTL]=4;
    reg[W100_REG_DISP_INT_CNTL]=99;
    reg[W100_REG_GEN_INT_STATUS]=2;
    signal_at=15;
    assert(!wb_flip_ioctl(&sc,1) && !busy && elapsed==15);
    assert(reg[W100_REG_GRAPHIC_OFFSET]==0x94b580);
    elapsed=signal_at=0;
    assert(wb_flip_ioctl(&sc,0)==ETIMEDOUT && !busy && elapsed==30000);
    assert(reg[W100_REG_GRAPHIC_OFFSET]==0x925580);
    assert(reg[W100_REG_GEN_INT_CNTL]==4 && reg[W100_REG_DISP_INT_CNTL]==99);
    assert(reg[W100_REG_GEN_INT_STATUS]==0 && drained==2);
    busy=1;
    for (unsigned front=0;front<2;front++) {
        sc.qvga=1;
        assert(!wb_sleep_idle(&sc));
        reg[W100_REG_GRAPHIC_OFFSET]=front ? 0x94b580 : 0x925580;
        for (unsigned p=0;p<2;p++)
            for (unsigned i=0;i<WB_PAGE_WORDS;i++)
                wb_pixels(&sc,p)[i]=i+100000*p;
        assert(!wb_sleep_save(&sc,&pages) && !sc.qvga && pages.front==front);
        for (unsigned i=0;i<0x160000/4;i++) vram[i]=0xdeadbeef;
        elapsed=0; signal_at=10;
        assert(!wb_sleep_restore(&sc,&pages) && sc.qvga);
        assert(reg[W100_REG_GRAPHIC_OFFSET]==(front ? 0x94b580 : 0x925580));
        for (unsigned p=0;p<2;p++) {
            for (unsigned i=0;i<WB_PAGE_WORDS;i++)
                assert(wb_pixels(&sc,p)[i]==i+100000*p);
            assert(wb_pixels(&sc,p)[WB_PAGE_WORDS]==0xdeadbeef);
        }
        assert(vram[0]==0xdeadbeef);
    }
    reg[W100_REG_GRAPHIC_OFFSET]=123;
    assert(wb_sleep_save(&sc,&pages)==EINVAL && sc.qvga);
    w100_set_qvga(&sc,0);
    elapsed=signal_at=0;
    assert(wb_sleep_restore(&sc,&pages)==ETIMEDOUT && !sc.qvga);
    return 0;
}
