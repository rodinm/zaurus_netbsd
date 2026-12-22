/* Host test for the W11 timeout callback, with a single simulated channel.
 * Supply an empty sys/atomic.h in a temporary include directory. */
#include <stdbool.h>
#include <assert.h>
#define C_DMA 1
#define C_PIOBM 2
#define C_ATAPI 4
#define C_TIMEOU 8
#define C_POLL 16
#define ATA_READ 1
#define WDCS_BSY 128
#define WDCS_DRDY 64
#define WDCS_DWF 32
#define WDCS_DRQ 8
#define WDCS_ERR 1
#define ATACH_IRQ_WAIT 1
#define ATA_DELAY 10000
#define hz 100
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CHAN_TO_WDC(c) (c)
#define atomic_inc_uint(p) (++*(p))
static int wdc_bio_xfer_ops, status, handled, timer, calls, stale;
struct ata_xfer {
    int *ops, c_flags, c_bcount;
    struct { int flags, nbytes; } c_bio;
};
static struct ata_xfer active={&wdc_bio_xfer_ops,0,512,{0,512}};
struct wdc_regs { int ctl_iot, ctl_ioh; };
struct ata_channel { int ch_flags,ch_channel,c_timo_callout; struct wdc_regs regs[1]; };
#define splbio() 1
#define splx(s) assert(s)
#define callout_ack(c) ((void)(c))
#define ata_queue_get_active_xfer(c) (&active)
#define ata_timo_xfer_check(active) stale
#define callout_reset(c,t,f,a) (timer=(t))
#define bus_space_read_1(t,h,r) ((void)(t),status)
#define wdcintr(c) (calls++,handled)
#include "../experimental/str/cf_tail.h"
int cf_mode=1, cf_alt=-1;
unsigned cf_checks, cf_rescued, cf_polled;
int main(void) {
    struct ata_channel ch={0};
    cf_tail_check(&ch);
    ch.ch_flags=ATACH_IRQ_WAIT;
    stale=1;
    cf_tail_check(&ch);
    assert(!timer && !cf_checks);
    stale=0;
    for (int i=1;i<=C_POLL;i*=2) {
        active.c_flags=i;
        cf_tail_check(&ch);
    }
    active.c_flags=0;
    active.c_bio.flags=ATA_READ;
    cf_tail_check(&ch);
    active.c_bio.flags=0;
    active.c_bcount=1024;
    cf_tail_check(&ch);
    assert(!cf_checks && timer==990);
    active.c_bcount=512;
    for (status=0;status<256;status++) {
        calls=0;
        cf_tail_check(&ch);
        assert(calls==((status&0xe9)==0x40));
    }
    assert(!cf_rescued && cf_checks==256);
    handled=1;
    status=0x50;
    cf_tail_check(&ch);
    assert(cf_rescued==1 && cf_alt==0x50);
}
