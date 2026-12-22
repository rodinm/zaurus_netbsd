/* SD-only reference. PID 1 and the complete program stay on md0. */
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <sys/disk.h>
#include <sys/dkio.h>
#include <sys/reboot.h>
#include <sys/sysctl.h>
#include <msdosfs/msdosfsmount.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static unsigned char first[512];
static int sector(int initial) {
    unsigned char buf[512];
    struct dkwedge_info wi;
    int fd=open("/dev/rdk0",O_RDONLY);
    if(fd<0) return 0;
    int ok=!ioctl(fd,DIOCGWEDGEINFO,&wi) && !strcmp(wi.dkw_parent,"ld0") &&
        !strcmp(wi.dkw_ptype,DKW_PTYPE_FAT) && read(fd,buf,512)==512 &&
        buf[510]==0x55 && buf[511]==0xaa;
    close(fd);
    if(!ok) return 0;
    if(initial) memcpy(first,buf,512);
    return !memcmp(first,buf,512);
}
static int save(const char *s) {
    struct msdosfs_args a={.fspec="/dev/dk0",.mask=0600,.dirmask=0700,
        .version=MSDOSFSMNT_VERSION,.flags=MSDOSFSMNT_VERSIONED|MSDOSFSMNT_LONGNAME};
    if(!sector(0) || mount(MOUNT_MSDOS,"/sd",MNT_SYNCHRONOUS,&a,sizeof(a))) {
        perror("SD check/mount");
        return 0;
    }
    int fd=open("/sd/data/w25/id.txt",O_RDONLY);
    char tag[4];
    int ok=fd>=0 && read(fd,tag,4)==4 && !memcmp(tag,"W25\n",4);
    if(fd>=0) close(fd);
    if(ok) {
        fd=open("/sd/data/w25/test.log",O_WRONLY|O_CREAT|O_APPEND,0600);
        ok=fd>=0 && write(fd,s,strlen(s))==(ssize_t)strlen(s) && !fsync(fd);
        if(fd>=0 && close(fd)) ok=0;
    }
    if(unmount("/sd",0)) ok=0;
    if(!ok) perror("SD checkpoint");
    return ok;
}
#ifdef W25_SIM
static int duration,slot_reads;
static int read_stat(const char *k) {
    if(!strcmp(k,"hw.str.lab_version")) return 25;
    if(!strcmp(k,"hw.str.lab_revision")) return 1;
    if(!strcmp(k,"hw.str.cf_empty")) {
        /* Simulate an inserted CF and a bouncing card-detect contact. */
        static const int states[]={0,1,0,1,1,1};
        return slot_reads<6 ? states[slot_reads++] : 1;
    }
    if(!strcmp(k,"hw.str.wake")) return 0x80000000U;
    if(!strcmp(k,"hw.str.resumed")) return 1;
    if(!strcmp(k,"hw.str.armed_seconds") || !strcmp(k,"hw.str.elapsed")) return duration;
    if(!strcmp(k,"hw.str.preflight_adc")) return 208;
    if(!strcmp(k,"hw.str.resume_adc")) return 206;
    return 0;
}
static int request(int code) { duration=code/10; return 0; }
static int power_ready(void) { return 1; }
#else
static int read_stat(const char *key) {
    int n;
    size_t len=sizeof(n);
    return sysctlbyname(key,&n,&len,NULL,0) || len!=sizeof(n) ? -1 : n;
}
static int request(int code) {
    return sysctlbyname("hw.str.lab_request",NULL,NULL,&code,sizeof(code)) ? errno : 0;
}
static int power_ready(void) {
    int stable=0;
    for (int i=0;i<180;i++) {
        char s[128]={0};
        size_t len=sizeof(s)-1;
        if (!sysctlbyname("hw.str.power",s,&len,NULL,0) && strstr(s," gate=0")) {
            if (++stable==3) return 1;
        } else {
            stable=0;
            if (!(i%10)) printf("Unplug AC, check battery. %s\n",s);
        }
        sleep(1);
    }
    return 0;
}
#endif
#define R(k) read_stat("hw.str." #k)
static int wait_cf(void) {
    int count=0, prompted=0;
    for(int left=300;left>0;left--) {
        int empty=R(cf_empty);
        if(empty!=0 && empty!=1) {
            puts("Slot status unknown. Leave CF in place.");
            return 0;
        }
        if(!empty && !prompted) {
            puts("RAM ready. REMOVE CF NOW. Keep SD inserted.");
            puts("Test starts automatically. Waiting up to 5 min.");
            prompted=1;
        }
        count=empty ? count+1 : 0;
        if(count==3) {
            puts("CF empty. Starting SD test.");
            return 1;
        }
        sleep(1);
    }
    puts("CF removal timeout.");
    return 0;
}
static int run(void) {
    if(R(lab_version)!=25 || R(lab_revision)!=1 || !wait_cf()) return 0;
    int i;
    for(i=0;i<30 && !sector(1);i++) sleep(1);
    if(i==30) { printf("No FAT SD on ld0/dk0\n"); return 0; }
    if(!save("W25 SD-only Deep RAM\n")) return 0;
    if(!power_ready()) { save("STOP power gate\n"); return 0; }
    const int durations[]={10,600,600};
    for(i=0;i<3;i++) {
        char line[384];
        int sec=durations[i];
        snprintf(line,sizeof(line),"BEGIN %d/3 SD %ds\n",i+1,sec);
        printf("%s",line);
        if(!save(line)) return 0;
        int err=request(sec*10);
        int t=R(elapsed),a=R(preflight_adc),b=R(resume_adc);
        unsigned w=R(wake);
        int ok=!err && !R(blocked) && R(resumed)==1 && t>=sec && t<=sec+5 &&
            R(armed_seconds)==sec && w==0x80000000U && a>=195 && a<255 && b>=195 && b<255;
        snprintf(line,sizeof(line),"%s SD target=%d slept=%d ADC=%d->%d pct=%d->%d wake=%08x "
            "PCFR=%x CKEN=%x/%x/%x CPR=%x GPIO1=%x block=%d errno=%d\n",
            ok?"PASS":"FAIL",sec,t,a,b,R(preflight_pct),R(resume_pct),w,
            R(sleep_pcfr),R(cken_before),R(sleep_cken),R(cken_after),R(cf_cpr),
            R(gpio1_sleep),R(blocked),err);
        printf("%s",line);
        if(!save(line) || !ok) return 0;
    }
    return save("SUMMARY PASS 3/3\n");
}
int main(void) {
    int fd=open("/dev/console",O_RDWR);
    if(fd>=0) for(int i=0;i<3;i++) dup2(fd,i);
    setbuf(stdout,NULL);
    printf("\nreTTYx Z860 / W25 SD RAM\nUnplug AC. Keep lid open. Wait for instructions.\n");
    int ok=run();
    printf("W25 %s. Power off in %d seconds.\n",ok?"DONE 3/3":"STOP - take a photo",ok?10:90);
    sleep(ok?10:90);
    reboot(RB_POWERDOWN,NULL);
    for(;;) pause();
}
