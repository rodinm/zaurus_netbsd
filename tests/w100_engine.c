/* Host-side command decoder. Only a physical W100 can validate register
 * meanings and performance. Keep expected offsets separate from engine.h. */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <sys/ioctl.h>
#define W100_RECT_TEST
static int mock_ioctl(unsigned long,void *);
#define ioctl(fd,req,data) mock_ioctl(req,data)
#define main bench_main
#include "../apps/tools/w100bench.c"
#undef main
#undef ioctl

#define W100_EXTMEM_OFFSET 0x800000
#define W100_REG_GRAPHIC_PITCH 0x41c
struct screen { int depth; void *buf_va; };
struct w100_softc { int qvga; struct screen *active; };
static uint32_t reg[0x2000/4], backing[WB_OFFSET/4+WORDS];
#define mem (backing+WB_OFFSET/4)
static unsigned writes, starts, delays;
static void delay(unsigned n) { delays+=n; }
#define w100_reg_read(sc,off) (reg[(off)/4])
#define w100_reg_write(sc,off,val) put(off,val)

static void put(unsigned off, uint32_t value)
{
    assert(off>=0x1000 && off<0x1300 && !(off%4));
    reg[off/4]=value;
    writes++;
    if (off!=0x1198) return;
    starts++;
    assert(reg[0x1004/4]==0x900000 && reg[0x11ac/4]==0x900000);
    assert(reg[0x1008/4]==320 && reg[0x11b0/4]==320);
    assert(reg[0x11c8/4]==63 && reg[0x11c0/4]==0x00f00140);
    unsigned rop=(reg[0x106c/4]>>17)&255;
    unsigned brush=(reg[0x106c/4]>>4)&15;
    assert((rop==0xcc && brush==15) || (rop==0xf0 && brush==13));
    unsigned src=reg[0x1034/4], dst=reg[0x1038/4];
    assert(value && !(value & 0x10000));
    for (unsigned row=0;row<(value&65535);row++)
        for (unsigned x=0;x<(value>>16);x+=2) {
            unsigned di=((dst>>16)+row)*160+((dst&65535)+x)/2;
            unsigned si=((src>>16)+row)*160+((src&65535)+x)/2;
            assert(di<WORDS && (rop!=0xcc || si<WORDS));
            mem[di]=rop==0xcc ? mem[si] : (reg[0x107c/4]&65535)*65537U;
        }
}

static volatile unsigned busy;
#define atomic_cas_uint(p,old,newval) __sync_val_compare_and_swap(p,old,newval)
#define atomic_swap_uint(p,val) __atomic_exchange_n(p,val,__ATOMIC_SEQ_CST)
#define membar_enter() __sync_synchronize()
#define membar_exit() __sync_synchronize()
static int w100_set_qvga(struct w100_softc *sc, int on)
{
    assert(busy);
    sc->qvga=on;
    return 0;
}
#include "../experimental/w100/str_gate.h"
#include "../experimental/w100/str_driver.h"
#include "../experimental/w100/reset_engine.h"

static struct w100_softc *device;
static int mock_ioctl(unsigned long req,void *data)
{
    assert(req==W100IO_RECT);
    return str_rect_ioctl(device,data) ? -1 : 0;
}

int main(void)
{
    uint16_t *vram=(uint16_t *)backing;
    struct screen screen={16,vram};
    struct w100_softc sc={0,&screen};
    struct wb_cmd c={0};
    int on=1;
    busy=1;
    assert(str_display_ioctl(&sc,&c,true)==EBUSY);
    assert(str_display_ioctl(&sc,&on,false)==EBUSY && !sc.qvga && busy);
    busy=0;
    assert(str_display_ioctl(&sc,&c,true)==ENODEV && !busy);
    assert(!str_display_ioctl(&sc,&on,false) && sc.qvga && !busy);
    on=0;
    assert(!str_display_ioctl(&sc,&on,false) && !sc.qvga && !busy);
    reg[0]=0x57411002; reg[0x140/4]=0x110;
    reg[0x41c/4]=1280;
    assert(!wb_run(&sc,&c));
    c.op=WB_COPY;
    assert(wb_run(&sc,&c)==ENXIO);
    reg[0x190/4]=0x9fff8000;
    sc.qvga=1;
    assert(wb_run(&sc,&c)==EBUSY);
    sc.qvga=0; c.pattern=2;
    assert(wb_run(&sc,&c)==EINVAL && !writes);
    for (unsigned i=0;i<WORDS;i++) original[i]=i*0x13579U;
    for (unsigned op=1;op<=2;op++) for (unsigned v=0;v<=1;v++) {
        memcpy(mem,original,sizeof(original));
        memcpy(expected,original,sizeof(expected));
        c.op=op; c.pattern=v;
        draw(expected,original,op,v);
        assert(!wb_run(&sc,&c) && !verify(mem,expected));
    }
    assert(starts==4);
    struct wb_rect r={WB_COPY,WB_SCREEN,0,0,1,1,639,479,0,0};
    for (unsigned i=0;i<640*480;i++) vram[i]=i*7;
    assert(!str_rect_ioctl(&sc,&r) && r.backend==WB_CPU);
    for (unsigned y=1;y<480;y++) for (unsigned x=1;x<640;x++)
        assert(vram[y*640+x]==(uint16_t)(((y-1)*640+x-1)*7));
    r.dx=UINT32_MAX;
    assert(str_rect_ioctl(&sc,&r)==EINVAL && !busy);
    r.dx=0; r.w=0;
    assert(str_rect_ioctl(&sc,&r)==EINVAL);
    r.w=640; r.sx=1;
    assert(str_rect_ioctl(&sc,&r)==EINVAL);
    r=(struct wb_rect){WB_FILL,WB_SCRATCH,0,0,319,239,1,1,0xfeed,0};
    assert(!str_rect_ioctl(&sc,&r) && r.backend==WB_CPU);
    assert(vram[WB_OFFSET/2+WORDS*2-1]==0xfeed);
    r.surface=2;
    assert(str_rect_ioctl(&sc,&r)==EINVAL);
    r=(struct wb_rect){WB_FILL,WB_SCRATCH,0,0,WB_X,WB_Y,WB_W,WB_H,0xabcd,WB_CPU};
    assert(!str_rect_ioctl(&sc,&r) && r.backend==WB_HW && starts==5);
    assert(mem[(WB_Y*WB_PITCH+WB_X)/2]==0xabcdabcd);

    device=&sc;
    assert(!rectangles(0,mem) && starts==7);
    assert(!w29_pattern(&sc) && starts==9);
    reg[0x140/4]=0;
    assert(str_display_ioctl(&sc,&c,true)==ETIMEDOUT && !busy && delays==20000);
    reg[0x140/4]=0x110;
    assert(wb_run(&sc,&c)==EIO && starts==9);
    puts("PASS W100 register model, guards and timeout");
}
