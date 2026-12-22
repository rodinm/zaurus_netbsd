/* Paired SD / empty reference. PID 1 and the complete program stay on md0. */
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
static int mounted;
static int save(const char *s) {
    struct msdosfs_args a={.fspec="/dev/dk0",.mask=0600,.dirmask=0700,
        .version=MSDOSFSMNT_VERSION,.flags=MSDOSFSMNT_VERSIONED|MSDOSFSMNT_LONGNAME};
    if(mounted || mount(MOUNT_MSDOS,"/sd",MNT_SYNCHRONOUS,&a,sizeof(a))) {
        perror("SD check/mount");
        return 0;
    }
    mounted=1;
    int fd=open("/sd/data/w26/id.txt",O_RDONLY);
    char tag[4];
    int ok=fd>=0 && read(fd,tag,4)==4 && !memcmp(tag,"W26\n",4);
    if(fd>=0) close(fd);
    if(ok) {
        fd=open("/sd/data/w26/test.log",O_WRONLY|O_CREAT|O_APPEND,0600);
        ok=fd>=0 && write(fd,s,strlen(s))==(ssize_t)strlen(s) && !fsync(fd);
        if(fd>=0 && close(fd)) ok=0;
    }
    for(int i=0;i<3 && mounted;i++) {
        if(!unmount("/sd",0)) mounted=0;
        else sleep(1);
    }
    if(mounted) return 0;
    if(!ok) perror("SD checkpoint");
    return ok;
}
#ifdef W26_SIM
static int duration,slot_reads,sim_sd=15;
static int control(int op) { sim_sd=op==2?1:15; return 0; }
static int read_stat(const char *k) {
    if(!strcmp(k,"hw.str.sd_control")) return sim_sd;
    if(!strcmp(k,"hw.str.lab_version")) return 26;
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
static int control(int op) {
    return sysctlbyname("hw.str.sd_control",NULL,NULL,&op,sizeof(op)) ? errno : 0;
}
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
#include <stdarg.h>
static char journal[12288], rows[6][80];
static size_t used,saved;
static int known,passed,attempts;
static void note(const char *fmt,...) {
    va_list ap;
    va_start(ap,fmt);
    int n=vsnprintf(journal+used,sizeof(journal)-used,fmt,ap);
    va_end(ap);
    if(n<0 || (size_t)n>=sizeof(journal)-used) return;
    printf("%s",journal+used);
    used+=n;
}
static int wait_sd(int flags,int limit) {
    int stable=0;
    for(int i=0;i<limit;i++) {
        if(R(cf_empty)!=1) return 0;
        stable=R(sd_control)==flags ? stable+1 : 0;
        if(stable>=3) return 1;
        /* A missed GPIO edge after resume must not strand the test. */
        if(i%15==6 && flags!=1 && !stable) {
            int now=R(sd_control);
            if(now>=0 && (now&1)==(flags&1)) control(3);
        }
#ifndef W26_SIM
        sleep(1);
#endif
    }
    return 0;
}
static int readable(void) {
    if(R(sd_control)!=15 || !sector(!known)) return 0;
    known=1;
    return 1;
}
static int checkpoint(int resume) {
    if(mounted || R(cf_empty)!=1) return 0;
    int reset=resume ? control(1) : 0;
    int ok=!reset && readable();
#ifdef W26_SIM
    if(resume && attempts==1) ok=0;
#endif
    if(resume) note("MMC reset=%d read=%d flags=%d\n",reset,ok,R(sd_control));
    if(!ok && (R(sd_control)&1)==1) {
        int hide=control(2);
        int down=!hide && wait_sd(1,15);
        int show=control(3);
        ok=!show && wait_sd(15,20) && readable();
        note("MMC rediscover hide=%d off=%d show=%d read=%d flags=%d\n",
             hide,down,show,ok,R(sd_control));
    }
#ifdef W26_SIM
    if(resume && attempts==2) ok=0;
#endif
    if(!ok || !save(journal+saved)) {
        note("SD checkpoint failed, keeping results in RAM\n");
        return 0;
    }
    saved=used;
    return 1;
}
static int series(int empty) {
    const char *name=empty?"EMPTY":"SD";
    int start=-1;
    for(int i=0;i<3;i++) {
        int sec=i?600:10, idx=3*empty+i;
        int flags=R(sd_control);
        if(mounted || R(cf_empty)!=1 || flags<0 ||
            (empty ? flags!=0 : (flags&3)!=3)) {
            note("SKIP %s slot flags=%d\n",name,flags);
            return !mounted && !empty;
        }
        int pending=saved!=used;
        note("BEGIN %d/6 %s %ds flags=%d\n",idx+1,name,sec,flags);
        if(!empty && !pending) checkpoint(0);
        if(mounted) return 0;
        attempts++;
        int err=request(sec*10+empty);
        int t=R(elapsed),a=R(preflight_adc),b=R(resume_adc),after=R(sd_control);
        unsigned w=R(wake);
        int ok=!err && !R(blocked) && R(resumed)==1 && t>=sec && t<=sec+5 &&
            R(armed_seconds)==sec && w==0x80000000U && a>=195 && a<255 && b>=195 && b<255 &&
            R(cf_empty)==1 && after>=0 && (empty ? after==0 : (after&3)==3);
        snprintf(rows[idx],sizeof(rows[idx]),"%s %-5s target=%d slept=%d ADC=%d->%d",
                 ok?"PASS":"FAIL",name,sec,t,a,b);
        note("%s pct=%d->%d wake=%08x PCFR=%x CKEN=%x/%x/%x CPR=%x GPIO1=%x block=%d errno=%d flags=%d\n",
            rows[idx],R(preflight_pct),R(resume_pct),w,R(sleep_pcfr),R(cken_before),
            R(sleep_cken),R(cken_after),R(cf_cpr),R(gpio1_sleep),R(blocked),err,after);
        if(ok) passed++;
        if(i==1) start=a;
        if(i==2 && ok) note("%s 20min ADC drop=%d\n",name,start-b);
        if(!empty) checkpoint(!err || R(resumed)==1);
        if(!ok || mounted) return 0;
    }
    return 1;
}
static void run(void) {
    if(R(lab_version)!=26 || !wait_cf() || !power_ready()) return;
    wait_sd(15,25);
    note("W26 Deep RAM SD vs EMPTY\n");
    if(!series(0)) return;
    puts("W26 REMOVE SD NOW. Leave CF out. Waiting 15 min.");
#ifdef W26_SIM
    sim_sd=0;
#endif
    if(!wait_sd(0,900)) {
        note("SD removal timeout flags=%d\n",R(sd_control));
        if(R(sd_control)==15) checkpoint(0);
        return;
    }
    series(1);
    note("SUMMARY %d/6\n",passed);
    puts("W26 INSERT SD NOW. Same SD only. Waiting 15 min.");
#ifdef W26_SIM
    sim_sd=15;
#endif
    for(int i=0;i<900;i++) {
        int state=R(sd_control);
        if(state>=0 && (state&1)) {
            wait_sd(15,25);
            checkpoint(0);
            break;
        }
        sleep(1);
    }
}
int main(void) {
    int fd=open("/dev/console",O_RDWR);
    if(fd>=0) for(int i=0;i<3;i++) dup2(fd,i);
    setbuf(stdout,NULL);
    puts("\nreTTYx Z860 / W26 RAM\nUnplug AC. Keep lid open. Wait for instructions.");
    run();
    puts("\nW26 / Deep sleep results");
    for(int i=0;i<6;i++) if(rows[i][0]) puts(rows[i]);
    int complete=used && saved==used && !mounted;
    puts(complete?"Saved /data/w26/test.log":"Incomplete log. Take a photo. Leave cards as is.");
    int delay=complete && passed==6 ? 30:120;
    printf("W26 %s %d/6. Power off in %d seconds.\n",passed==6?"DONE":"STOP",passed,delay);
    sleep(delay);
    reboot(RB_POWERDOWN,NULL);
    for(;;) pause();
}
