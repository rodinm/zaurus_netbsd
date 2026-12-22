/* Static PID 1 on md0. No shell, swap, or mount of the NetBSD CF partition. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/sysctl.h>
#include <msdosfs/msdosfsmount.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "plan.h"

static int raw=-1;
static unsigned char mbr[512];
static const char *names[]={"","Deep","Standby","CF-off","Sharp-bus","CF-off+bus"};
static int same_card(void) {
    unsigned char b[512];
    return pread(raw,b,sizeof(b),0)==sizeof(b) && !memcmp(mbr,b,sizeof(b));
}
static int checkpoint(const char *line) {
    struct msdosfs_args a={.fspec="/dev/wd0e",.mask=0600,.dirmask=0700,
        .version=MSDOSFSMNT_VERSION,.flags=MSDOSFSMNT_VERSIONED|MSDOSFSMNT_LONGNAME};
    if (!same_card() || mount(MOUNT_MSDOS,"/cf",MNT_SYNCHRONOUS,&a,sizeof(a))) {
        perror("CF check/mount");
        return 0;
    }
    int fd=open("/cf/logs/w24.log",O_WRONLY|O_CREAT|O_APPEND,0600);
    int ok=fd>=0 && write(fd,line,strlen(line))==(ssize_t)strlen(line) && !fsync(fd);
    if (fd>=0 && close(fd)) ok=0;
    if (unmount("/cf",0)) ok=0;
    if (!ok) perror("checkpoint");
    return ok;
}
#ifdef W24_SIM
#include "sim.h"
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
static int survey(void) {
    if (R(lab_version)!=24 || !checkpoint("W24 RAM survey\n")) return 0;
    if (!power_ready()) { checkpoint("STOP power gate\n"); return 0; }
    int passed=0;
    const int order[]={BASE,STANDBY,SHARP_BUS,CF_OFF,COMBINED};
    for (unsigned i=0;i<__arraycount(order);i++) {
        int id=order[i];
        for (int j=0;j<2;j++) {
            char line[512];
            int sec=j?600:10;
            snprintf(line,sizeof(line),"BEGIN %u/5 %s %ds\n",i+1,names[id],sec);
            printf("%s",line);
            if (!checkpoint(line)) return 0;
            int err=request(id*1000+sec);
            int before=R(cf_cpr),during=R(w24_cpr),after=R(cpr_after);
            int adc=R(preflight_adc),end=R(resume_adc),t=R(elapsed);
            int pcfr=R(sleep_pcfr),block=R(blocked),ata=R(str_cf_result);
            unsigned wake=R(wake);
            int skip=id==STANDBY && !j && block==22 && ata==EOPNOTSUPP;
            int ok=!err && !block && R(resumed)==1 && R(cf_ready)==1 &&
                R(w24_id)==id && R(armed_seconds)==sec && t>=sec && t<=sec+5 &&
                wake==0x80000000U && adc>=195 && adc<255 && end>=195 && end<255 &&
                !R(str_cf_errors) && !R(str_cf_lost) && (id!=STANDBY || ata==0) &&
                before==after && (before&0x83)==0x82 &&
                during==(cut_cf(id)?before&~0x83:before) &&
                (!cut_cf(id) || R(w24_ready)==1) && pcfr==(sharp_bus(id)?1:7);
            snprintf(line,sizeof(line),
                "%s %s target=%d slept=%d wake=%08x ADC=%d->%d pct=%d->%d "
                "CPR=%x/%x/%x PCFR=%x ATA=%d CFms=%d ready=%d tries=%d "
                "lost=%d retries=%d block=%d errno=%d\n",
                ok?"PASS":skip?"UNSUPPORTED":"FAIL",names[id],sec,t,wake,adc,end,
                R(preflight_pct),R(resume_pct),before,during,after,pcfr,ata,
                R(cf_ms),R(cf_ready),R(cf_tries),R(str_cf_lost),R(str_cf_errors),block,err);
            printf("%s",line);
            if (cut_cf(id) && during>=0 && (R(w24_ready)!=1 || R(cf_ready)!=1)) return 0;
            if (!checkpoint(line)) return 0;
            if (skip) break;
            if (!ok) return 0;
            passed+=j;
        }
    }
    if (!checkpoint(passed==5?"SUMMARY PASS 5/5\n":"SUMMARY PARTIAL 4/5\n")) return 0;
    return passed;
}
int main(void) {
    int fd=open("/dev/console",O_RDWR);
    if (fd>=0) for (int i=0;i<3;i++) dup2(fd,i);
    setbuf(stdout,NULL);
    printf("\nreTTYx Z860 / W24 RAM / CF survey\nKeep lid open, unplug AC. Power stops sleep.\n");
    for (int i=0;i<30 && raw<0;i++) {
        raw=open("/dev/rwd0d",O_RDONLY);
        if (raw<0) sleep(1);
    }
    int n=0;
    if (raw>=0 && pread(raw,mbr,sizeof(mbr),0)==sizeof(mbr) &&
        mbr[510]==0x55 && mbr[511]==0xaa) n=survey();
    else perror("CF MBR");
    if (raw>=0) close(raw);
    printf("W24 %s %d/5. Power off in %d seconds.\n",n?"DONE":"STOP",n,n?10:45);
    sleep(n?10:45);
    reboot(RB_POWERDOWN,NULL);
    for (;;) pause();
}
