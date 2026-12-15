/* SL-C860 offscreen comparison. The visible framebuffer is never mapped. */
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/file.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../../experimental/w100/bench.h"

enum { WORDS=WB_PITCH*WB_LINES/2, REPEAT=32, UPLOAD=3 };
static uint32_t saved[WORDS], original[WORDS], expected[WORDS];
static volatile sig_atomic_t stop;

static void cancel(int sig) { stop=sig; }

static uint64_t ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}

static void draw(volatile uint32_t *dst, const volatile uint32_t *src,
    int op, unsigned variant)
{
    uint32_t color=WB_COLOR(variant)*0x10001U;
    for (unsigned y=0;y<WB_H;y++) {
        unsigned to=((WB_Y+y)*WB_PITCH+WB_X)/2;
        unsigned from=((WB_SOURCE(variant)+y)*WB_PITCH+WB_X)/2;
        for (unsigned x=0;x<WB_W/2;x++)
            dst[to+x]=op==WB_FILL ? color : src[from+x];
    }
}

static int verify(const volatile uint32_t *fb, const uint32_t *ref)
{
    for (unsigned i=0;i<WORDS;i++) {
        uint32_t got=fb[i];
        if (got!=ref[i]) {
            fprintf(stderr,"Mismatch at x=%u y=%u: %08x vs %08x\n",
                2*i%WB_PITCH,2*i/WB_PITCH,got,ref[i]);
            return -1;
        }
    }
    return 0;
}

static int measure(int fd, volatile uint32_t *fb, int gpu, int op)
{
    const char *name=op==WB_FILL ? "fill" : op==WB_COPY ? "copy" : "upload";
    printf("%s %-6s ",gpu?"W100":"CPU ",name);
    for (int i=0;i<WORDS;i++) fb[i]=original[i];
    if (verify(fb,original)) return -1;
    uint64_t start=0;
    /* Two untimed operations first. Check the entire region, including
     * source and guard pixels. Alternate sources to catch stale results. */
    for (int i=0;i<REPEAT+2;i++) {
        if (stop) return -1;
        unsigned variant=i&1;
        if (i==2) start=ns();
        if (gpu) {
            struct wb_cmd c={.op=op,.pattern=variant};
            if (ioctl(fd,W100IO_BENCH,&c)<0) {
                perror("2D operation");
                return -1;
            }
        } else draw(fb,op==UPLOAD ? original : fb,op,variant);
        if (i<2) {
            memcpy(expected,original,sizeof(expected));
            draw(expected,original,op,variant);
            if (verify(fb,expected)) return -1;
        }
    }
    /* Drain posted CPU stores before stopping the clock. */
    (void)fb[((WB_Y+WB_H-1)*WB_PITCH+WB_X+WB_W-2)/2];
    uint64_t end=ns();
    if (!start || end<=start || verify(fb,expected)) return -1;
    double us=(end-start)/1000.0/REPEAT;
    printf("%8.1f us  %7.2f MB/s  OK\n",us,WB_W*WB_H*2/us);
    return 0;
}

#ifdef W100_RECT_TEST
static int rectangles(int fd, volatile uint32_t *fb)
{
    struct wb_rect cases[]={
        {WB_FILL,WB_SCRATCH,0,0,300,225,20,15,0x1f,WB_HW},
        {WB_COPY,WB_SCRATCH,300,225,0,0,20,15,0,WB_HW},
        {WB_COPY,WB_SCRATCH,0,0,3,2,100,31,0,WB_CPU},
        {WB_COPY,WB_SCRATCH,3,2,0,0,100,31,0,WB_CPU},
        {WB_FILL,WB_SCRATCH,0,0,319,239,1,1,0xbeef,WB_CPU}
    };
    static uint16_t pixels[WB_LINES][WB_PITCH];
    memcpy(pixels,original,sizeof(pixels));
    for (unsigned i=0;i<WORDS;i++) fb[i]=original[i];
    if (verify(fb,original)) return -1;
    for (unsigned k=0;k<sizeof(cases)/sizeof(cases[0]);k++) {
        struct wb_rect r=cases[k];
        r.backend=~0U;
        if (stop || ioctl(fd,W100IO_RECT,&r)<0) { perror("rect"); return -1; }
        if (memcmp(&r,&cases[k],sizeof(r))) return -1;
        static uint16_t prior[WB_LINES][WB_PITCH];
        memcpy(prior,pixels,sizeof(prior));
        for (unsigned y=0;y<r.h;y++)
            for (unsigned x=0;x<r.w;x++)
                pixels[r.dy+y][r.dx+x]=r.op==WB_FILL ? r.color :
                    prior[r.sy+y][r.sx+x];
        memcpy(expected,pixels,sizeof(expected));
        if (verify(fb,expected)) return -1;
    }
    puts("Rectangles: GPU edges + CPU overlap OK");
    return 0;
}
#endif

int main(int argc,char **argv)
{
    setbuf(stdout,NULL);
    int gpu=argc==2 && !strcmp(argv[1],"--2d");
    int cpu=argc==2 && !strcmp(argv[1],"--cpu");
    int ram=argc==2 && !strcmp(argv[1],"--ram");
    if (argc!=2 || !(gpu || cpu || ram || !strcmp(argv[1],"--probe"))) {
        fprintf(stderr,"usage: w100bench --probe | --cpu | --2d | --ram\n");
        return 2;
    }
    int fd=-1;
    volatile uint32_t *fb;
    if (ram) {
        puts("RAM self-test only; no W100 measurements");
        fb=calloc(WORDS,sizeof(uint32_t));
        if (!fb) return 1;
    } else {
        if (access("/var/run/zaurus_w100",F_OK)) {
            fprintf(stderr,"No C860 W100 detected\n");
            return 1;
        }
        int lock=open("/var/run/w100bench.lock",O_CREAT|O_RDWR,0600);
        if (lock<0 || flock(lock,LOCK_EX|LOCK_NB)) { perror("lock"); return 1; }
        fd=open("/dev/ttyE0",O_RDWR);
        if (fd<0) { perror("ttyE0"); return 1; }
        if (!cpu) {
            struct wb_cmd c={.op=WB_PROBE};
            if (ioctl(fd,W100IO_BENCH,&c)<0) { perror("W100 probe"); return 1; }
            printf("chip=%08x memory=%08x status=%08x pitch=%u\n",
                c.chip,c.memory,c.status,c.pitch);
            if (!gpu) return 0;
            if (c.chip!=0x57411002U || c.pitch!=1280 ||
                (c.memory&65535)!=0x8000 || (c.memory>>16)<0x9257 ||
                (c.status>>31) || !(c.status&127)) {
                fprintf(stderr,"Unexpected W100 state; refusing test\n");
                return 1;
            }
        }
        fb=mmap(NULL,sizeof(saved),PROT_READ|PROT_WRITE,MAP_SHARED,fd,WB_OFFSET);
        if (fb==MAP_FAILED) { perror("offscreen mmap"); return 1; }
    }
    signal(SIGINT,cancel); signal(SIGTERM,cancel); signal(SIGHUP,cancel);
    for (unsigned i=0;i<WORDS;i++) {
        saved[i]=fb[i];
        original[i]=(i*0x9e3779b9U)^0x5ac31e07U;
    }
    printf("RGB565 %dx%d, %d iterations, destination bytes\n",WB_W,WB_H,REPEAT);
    int bad=measure(fd,fb,0,WB_FILL) || measure(fd,fb,0,WB_COPY) ||
        measure(fd,fb,0,UPLOAD) || (gpu && (measure(fd,fb,1,WB_FILL) ||
        measure(fd,fb,1,WB_COPY)));
#ifdef W100_RECT_TEST
    if (gpu && !bad && rectangles(fd,fb)) bad=1;
#endif
    for (unsigned i=0;i<WORDS;i++) fb[i]=saved[i];
    if (verify(fb,saved)) bad=1;
    if (ram) free((void *)fb);
    else { munmap((void *)fb,sizeof(saved)); close(fd); }
    puts(bad ? "FAILED" : "PASS, scratch restored");
    return bad;
}
