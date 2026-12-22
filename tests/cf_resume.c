/* Exercise the C860 recovery code with a simulated PCMCIA/ATA bus. */
#include <assert.h>
#include <stdbool.h>
#include <errno.h>
#include <string.h>
#include <time.h>
typedef void *device_t;
struct sysctlnode { void *sysctl_data; };
#define SYSCTLFN_ARGS struct sysctlnode *rnode, int *newp
#define SYSCTLFN_CALL(n) (n)
#define sysctl_lookup(n) (*(int *)(n)->sysctl_data=*newp,0)
#define atomic_cas_uint(a,b,c) 0
#define atomic_swap_uint(a,b) ((void)0)
#define __arraycount(a) (sizeof(a)/sizeof((a)[0]))
#define WDCS_BSY 128
#define WDCS_DRDY 64
#define WDCS_DRQ 8
#define WDCS_DWF 32
#define CMD_OK 0
#define CMD_AGAIN 1
#define AT_POLL 1
struct ataparams { char atap_model[8]; };
struct controller { device_t atac_dev; };
struct ata_xfer {
    int *ops, c_flags, c_bcount;
    struct { int flags; } c_bio;
};
struct ata_queue {
    int queue_active, queue_freeze;
    struct ata_xfer *queue_xfer, *active;
};
struct ata_channel { struct controller *ch_atac; struct ata_queue *ch_queue; };
static struct ata_queue queue;
static int locked, wdc_bio_xfer_ops, starts;
static struct ata_xfer write_xfer={&wdc_bio_xfer_ops, 8, 512, {0}};
#define ATA_READ 1
#define SIMPLEQ_FIRST(q) (*(q))
#define ata_channel_lock(ch) do { assert(!locked); locked=1; } while (0)
#define ata_channel_unlock(ch) do { assert(locked); locked=0; } while (0)
#define ata_queue_get_active_xfer_locked(ch) ((ch)->ch_queue->active)
#define ata_channel_thaw_locked(ch) do { assert(locked && (ch)->ch_queue->queue_freeze==1); (ch)->ch_queue->queue_freeze--; } while (0)
#define atastart(ch) do { assert(!locked); starts++; } while (0)
#define splbio() 1
#define splx(s) assert(s)
#include "../experimental/str/cf_queue.h"
struct drive { struct ata_channel *chnl_softc; };
struct bus {
    int (*ata_addref)(struct drive *);
    int (*ata_get_params)(struct drive *, int, struct ataparams *);
    void (*ata_delref)(struct drive *);
};
struct wd_softc { struct drive *drvp; struct bus *atabus; struct ataparams sc_params; };
static int fault, refs, calls, us, until;
static struct controller mock_ctrl;
#define device_find_by_xname(name) (fault==11?NULL:&mock_ctrl)
#define device_parent(x) (x)
#define device_is_a(x,s) ((x)!=NULL)
#define device_private(x) (x)
#define hz 100
#define MAX(a,b) ((a)>(b)?(a):(b))
#define mstohz(ms) ((ms)/10)
#define kpause(name,intr,t,lock) advance(t)
static int advance(int t) {
    assert(!locked);
    us+=t*10000;
    if (us>=until && fault!=15) queue.active=queue.queue_xfer=NULL;
    return 0;
}
#define delay(n) (us+=(n))
#define nanouptime(t) (*(t)=(struct timespec){0,us*1000})
#include "../experimental/w100/cf_resume.h"

int str_cf_config(device_t d,int saved) {
    assert(d==&mock_ctrl);
    if (fault==12) return 0xff;
    if (fault==13) return -1;
    return saved>0?saved:0x41;
}
int str_cf_status(device_t d) {
    assert(d==&mock_ctrl);
    return fault==16 || us<until ? WDCS_DRQ|WDCS_DRDY : 0x50;
}
static int acquire(struct drive *drive) {
    assert(drive);
    if (fault==14) return 1;
    refs++;
    return 0;
}
static void release(struct drive *drive) { assert(drive && refs==1); refs--; }
static int identify(struct drive *drive,int flags,struct ataparams *params) {
    assert(drive && flags==AT_POLL && refs==1);
    calls++;
    *params=(struct ataparams){"CF"};
    if (fault==19) params->atap_model[0]='X';
    return fault==17?CMD_AGAIN:fault==18?2:CMD_OK;
}
int main(void) {
    struct ata_channel ch={&mock_ctrl,&queue};
    struct drive drive={&ch};
    struct bus bus={acquire,identify,release};
    struct wd_softc disk={&drive,&bus,{"CF"}};
    struct sysctlnode node={0};
    int mode=3;
    assert(set_cf_mode(&node,&mode)==EINVAL && cf_mode==1);
    mock_ctrl.atac_dev=&mock_ctrl;
    assert(cf_failures==0);
    for (int i=11;i<=19;i++) {
        fault=i<=12?i:0;
        int rc=cf_prepare();
        if (i<=12) { assert(rc==i); continue; }
        assert(!rc);
        us=calls=0;
        fault=i;
        queue.active=i==15?&write_xfer:NULL;
        assert(cf_recover(&disk)==i && !cf_ready && cf_first==i);
        assert(!refs && cf_tries==(i>=18 || i==15?1:3));
        assert(calls==(i<17?0:i==17?3:1));
    }
    fault=0;
    for (int i=1;i<=3;i++) {
        us=calls=0;
        until=i==1?0:i==2?30000:90000;
        assert(!cf_prepare() && !cf_recover(&disk));
        assert(cf_ready && cf_tries==i && cf_first==(i==1?0:16));
        assert(cf_ms==(i==1?10:i==2?50:150));
        assert(!refs && calls==1);
    }

    us=calls=0; until=30000;
    assert(!cf_prepare());
    queue.active=&write_xfer;
    assert(!cf_wait_idle(&ch,1,1) && cf_pre_ticks==3);
    assert(cf_pre_kind==2 && cf_pre_flags==8 && cf_pre_left==512);
    assert(queue.queue_freeze==1 && cf_held==&ch);
    queue.queue_xfer=&write_xfer;
    until=70000;
#if defined(WLAB) && WLAB == 32
    assert(!cf_recover(&disk) && cf_first==16 && cf_tries==2 && !cf_post_ticks);
#else
    assert(!cf_recover(&disk) && cf_post_ticks==3 && cf_post_kind==6);
#endif
    cf_release();
    assert(!queue.queue_freeze && !locked && !cf_held && starts==1);
    assert(!cf_prepare());
    fault=15;
    write_xfer.c_bio.flags=ATA_READ;
    queue.active=&write_xfer;
    assert(cf_wait_idle(&ch,1,1)==20 && cf_pre_ticks==hz && cf_pre_kind==1);
    assert(!queue.queue_freeze && !locked && !cf_held);
    queue.active=NULL;
    fault=0;
    assert(!cf_prepare() && !cf_wait_idle(&ch,1,1));
    fault=13;
    assert(cf_recover(&disk)==13);
    cf_release();
    assert(!queue.queue_freeze && !cf_held && starts==2);
#if defined(WLAB) && WLAB == 32
    fault=calls=0;
    assert(!cf_prepare() && !cf_wait_idle(&ch,1,1));
    fault=16;
    assert(cf_recover(&disk)==16 && cf_held==&ch && !calls && starts==2);
    assert(queue.queue_freeze==1 && !refs);
#endif
}
