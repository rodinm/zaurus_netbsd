#ifndef ZAURUS_GAME_VIDEO_H
#define ZAURUS_GAME_VIDEO_H
#include <sys/types.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <errno.h>
#include <time.h>
#include <stdio.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "pages.h"

enum game_mode { GV_CLASSIC, GV_PERFORMANCE, GV_SMOOTH, GV_AUTO, GV_COUNT };
static const char *const gv_names[]={"Classic","Performance","Smooth","Auto"};
static inline int gv_parse(const char *name)
{
    for (int i=0;name && i<GV_COUNT;i++)
        if (!strcmp(name,gv_names[i])) return i;
    return GV_CLASSIC;
}

#define GV_QVGA _IOW('W',0xa0,int)
static inline int gv_lock(void)
{
    int fd;
    if (access("/var/run/zaurus_w100",F_OK)) return -1;
    fd=open("/var/run/w100bench.lock",O_CREAT|O_RDWR|O_CLOEXEC,0600);
    if (fd>=0 && flock(fd,LOCK_EX|LOCK_NB)) { close(fd); return -1; }
    return fd;
}

/* The catalog also restores VGA if a game died without running atexit. */
static inline void gv_restore(void)
{
    int lock=gv_lock();
    int fd,off=0;
    if (lock<0) return;
    fd=open("/dev/ttyE0",O_RDWR);
    if (fd>=0) { ioctl(fd,GV_QVGA,&off); close(fd); }
    close(lock);
}

struct gv_display {
    int lock,fd,active;
    volatile uint32_t *page[2];
    struct q_pages frames;
};
static struct gv_display *gv;
static int gv_failed,gv_registered;

/* Frame intervals, including rendering and pacing. Keep the histogram in
 * RAM and emit a single summary on exit, never per-frame CF writes. */
static struct {
    uint64_t last, elapsed;
    unsigned samples, bins[501], gaps;
    int started;
    const char *path;
} gv_stats;

static inline void gv_report(void)
{
    unsigned p95=0, sum=0;
    char line[100];
    const char *fd=getenv("RETTYX_STATS_FD");
    if (!gv_stats.samples || !gv_stats.elapsed) return;
    while (p95<500) {
        sum+=gv_stats.bins[p95];
        if (sum*100ULL>=95ULL*gv_stats.samples) break;
        p95++;
    }
    snprintf(line,sizeof(line),"%s  %.1f FPS  avg %.1f ms  p95 %u ms",
        gv_stats.path,gv_stats.samples*1000000.0/gv_stats.elapsed,
        gv_stats.elapsed/(1000.0*gv_stats.samples),p95);
    fprintf(stderr,"reTTYx: %s (%u intervals, %u gaps)\n",
        line,gv_stats.samples,gv_stats.gaps);
    if (fd && atoi(fd)>2) (void)write(atoi(fd),line,strlen(line));
}

static inline void gv_frame(const char *fallback)
{
    struct timespec ts;
    uint64_t now,dt;
    if (!gv_stats.started) {
        gv_stats.started=1;
        atexit(gv_report);
    }
    gv_stats.path=gv ? (gv->page[1] ? "QVGA x2" : "QVGA") : fallback;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) return;
    now=(uint64_t)ts.tv_sec*1000000+ts.tv_nsec/1000;
    dt=now-gv_stats.last;
    if (gv_stats.last) {
        if (dt>500000) gv_stats.gaps++;
        else {
            gv_stats.elapsed+=dt;
            gv_stats.samples++;
            gv_stats.bins[(dt+500)/1000]++;
        }
    }
    gv_stats.last=now;
}

static inline void gv_stop(void)
{
    int off=0;
    if (!gv) return;
    if (gv->active) ioctl(gv->fd,GV_QVGA,&off);
    for (int i=0;i<2;i++)
        if (gv->page[i]) munmap((void *)gv->page[i],Q_BYTES);
    if (gv->fd>=0) close(gv->fd);
    close(gv->lock);
    free(gv);
    gv=NULL;
}
static inline int gv_fail(void)
{
    gv_stop();
    gv_failed=1;
    return 0;
}
static inline int gv_start(void)
{
    int mode,lock,dual;
    uint32_t probe=WB_QUERY;
    if (gv) return 1;
    if (gv_failed) return 0;
    mode=gv_parse(getenv("ZAURUS_VIDEO"));
    if (!mode) return gv_fail();
    lock=gv_lock();
    if (lock<0) return gv_fail();
    gv=(struct gv_display *)calloc(1,sizeof(*gv));
    if (!gv) { close(lock); return gv_fail(); }
    gv->lock=lock;
    gv->fd=open("/dev/ttyE0",O_RDWR|O_CLOEXEC);
    if (gv->fd<0 || (!gv_registered && atexit(gv_stop))) return gv_fail();
    gv_registered=1;
    /* Auto requires a verified device and stays on one page. Explicit
     * modes can also use kernels with the original QVGA ioctl only. */
    dual=0;
    if (!ioctl(gv->fd,W100IO_FLIP,&probe))
        dual=mode==GV_SMOOTH;
    else if (mode==GV_AUTO || errno!=ENOTTY)
        return gv_fail();
    for (int i=0;i<=dual;i++) {
        void *p=mmap(NULL,Q_BYTES,PROT_READ|PROT_WRITE,MAP_SHARED,gv->fd,
            i ? Q_SECOND : WB_OFFSET);
        if (p==MAP_FAILED) {
            if (!i) return gv_fail();
            break;
        }
        gv->page[i]=(volatile uint32_t *)p;
    }
    gv->frames.front=1; /* QVGA always starts on page zero */
    return 1;
}

static inline int gv_present(const uint16_t *src,unsigned w,unsigned h,
    unsigned stride,int stretch)
{
    uint32_t next,offset;
    int error=0;
    struct q_pages *s;
    if (!gv_start()) return 0;
    s=&gv->frames;
    if (!gv->page[1]) s->front=1;
    next=s->front^1;
    if (!q_render(s,gv->page[next],src,w,h,stride,stretch)) return gv_fail();
    if (s->bytes) (void)gv->page[next][Q_WORDS-1];
    if (!q_submit(s,1,&offset)) return gv_fail();
    if (!gv->active) {
        int on=1;
        error=ioctl(gv->fd,GV_QVGA,&on);
        gv->active=!error;
    } else if (gv->page[1]) {
        error=ioctl(gv->fd,W100IO_FLIP,&next);
    }
    if (!q_confirm(s,!error)) return gv_fail();
    return 1;
}
#endif
