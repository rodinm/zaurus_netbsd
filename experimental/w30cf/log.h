/* md0 root. Hold only the raw read descriptor during suspend, as in W24. */
#include <sys/mount.h>
#include <msdosfs/msdosfsmount.h>
#if WLAB == 31
#define CF_LOG "logs/w31.log"
static int measured,first_adc,last_adc;
#else
#define CF_LOG "logs/w30cf.log"
#endif
static int raw=-1,log_safe;
static unsigned char mbr[512];

static int slots_ok(void)
{
    unsigned char b[512];
    if(!log_safe || pread(raw,b,sizeof(b),0)!=sizeof(b) || memcmp(mbr,b,sizeof(b))) {
        log_safe=0;
        return 0;
    }
    return 1;
}

static int checkpoint(const char *text)
{
    struct msdosfs_args a={.fspec="/dev/wd0e",.mask=0600,.dirmask=0700,
        .version=MSDOSFSMNT_VERSION,.flags=MSDOSFSMNT_VERSIONED|MSDOSFSMNT_LONGNAME};
    if(!slots_ok()) return 0;
    log_safe=0;
    if(mount(MOUNT_MSDOS,"/cf",MNT_SYNCHRONOUS,&a,sizeof(a))) {
        perror("FAT mount");
        return 0;
    }
    int fd=open("/cf/" CF_LOG,O_WRONLY|O_CREAT|O_APPEND,0600);
    size_t n=strlen(text);
    int ok=fd>=0 && write(fd,text,n)==(ssize_t)n && !fsync(fd);
    if(fd>=0 && close(fd)) ok=0;
    if(unmount("/cf",0)) ok=0;
    if(!ok) perror("CF checkpoint");
    log_safe=ok;
    return ok;
}

static int start_log(void)
{
    for(int i=0;i<30 && raw<0;i++) {
        raw=open("/dev/rwd0d",O_RDONLY);
        if(raw<0) sleep(1);
    }
    if(raw<0 || pread(raw,mbr,sizeof(mbr),0)!=sizeof(mbr) ||
        mbr[510]!=0x55 || mbr[511]!=0xaa) return 0;
    log_safe=1;
#if WLAB == 31
    return checkpoint("\nW31 CF AUTO / md0 / Linux W100 + CF off / 12 x 600s\n");
#else
    return checkpoint("\nW30 CF AUTO / md0 / control-sharp-linux-linux-sharp-control\n");
#endif
}
