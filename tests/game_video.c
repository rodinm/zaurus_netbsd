#include <assert.h>
#include <sys/types.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../experimental/w100/pages.h"
static uint32_t ram[2][Q_WORDS];
static int dual, fail, active, flips, locked, board=1;
static int request(unsigned long req, void *data);
static void *mapping(unsigned off)
{
    assert(off==WB_OFFSET || off==WB_SECOND);
    return ram[off==WB_SECOND];
}
#define access(a,b) (!board)
#define open(a,...) (strcmp(a,"/dev/ttyE0")==0 ? 18 : 17)
#define close(fd) do { if ((fd)==17) locked=0; } while (0)
#define flock(fd,flags) (locked ? -1 : (locked=1,0))
#define mmap(a,b,c,d,e,f) mapping(f)
#define munmap(a,b) ((void)0)
#define ioctl(fd,r,d) request(r,d)
#include "../experimental/w100/game_video.h"
static int request(unsigned long req, void *data)
{
    assert(locked);
    if (req==GV_QVGA) {
        active=*(int *)data;
        if (active) assert(ram[0][0]==0x1234);
        return 0;
    }
    assert(req==W100IO_FLIP);
    unsigned page=*(uint32_t *)data;
    if (page==WB_QUERY) {
        if (dual) return 0;
        errno=ENOTTY;
        return -1;
    }
    assert(active && page==(unsigned)((flips+1)%2));
    flips++;
    return fail ? -1 : 0;
}
int main(void)
{
    static uint16_t src[320*240];
    assert(gv_parse(NULL)==0 && gv_parse("bogus")==0);
    for (int i=0;i<GV_COUNT;i++) {
        assert(gv_parse(gv_names[i])==i);
        setenv("ZAURUS_VIDEO",gv_names[i],1);
        if (i==GV_AUTO) {
            gv_failed=0;
            assert(!gv_start() && !locked);
            dual=1;
        }
        gv_failed=0;
        src[0]=0x1234;
        assert(gv_present(src,320,240,320,0)==!!i);
        assert(active==!!i && locked==!!i);
        if (i) {
            src[0]++;
            assert(gv_present(src,320,240,320,0) && ram[0][0]==src[0]);
            assert(!flips);
        }
        gv_stop();
        assert(!active && !locked);
    }
    setenv("ZAURUS_VIDEO","Smooth",1);
    board=0;
    assert(!gv_start() && !locked);
    board=dual=1;
    gv_failed=0;
    src[0]=0x1234;
    assert(gv_present(src,320,240,320,0));
    src[0]++;
    assert(gv_present(src,320,240,320,0) && ram[1][0]==src[0]);
    assert(gv_present(src,320,240,320,0) && ram[0][0]==src[0]);
    fail=1;
    assert(!gv_present(src,320,240,320,0));
    assert(!active && !locked && !gv_start() && flips==3);
    return 0;
}
