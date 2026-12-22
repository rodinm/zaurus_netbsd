/* PID 1 for the diskless C860 measurement. */
#include <sys/param.h>
#include <sys/reboot.h>
#include <sys/sysctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef W27_SIM
static int duration,slot_reads;
static int read_stat(const char *k) {
    if(!strcmp(k,"hw.str.sd_control")) return 0;
    if(!strcmp(k,"hw.str.lab_version")) return 27;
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
static int request(int code) { if(code!=101 && code!=6001) return EINVAL; duration=code/10; return 0; }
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
            puts("RAM ready. REMOVE CF NOW. Keep SD OUT.");
            puts("Test starts automatically. Waiting up to 5 min.");
            prompted=1;
        }
        count=empty ? count+1 : 0;
        if(count==3) {
            puts("CF empty. Checking SD slot.");
            return 1;
        }
        sleep(1);
    }
    puts("CF removal timeout.");
    return 0;
}

static int empty(void) {
    return R(cf_empty)==1 && R(sd_control)==0;
}
static char rows[4][80];
static int run(void) {
    if(R(lab_version)!=27 || !wait_cf()) return 0;
    int stable=0;
    for(int i=0;i<180 && stable<3;i++) {
        stable=empty()?stable+1:0;
        if(!stable && i%15==0)
            printf("Remove both cards. CF empty=%d SD flags=%d\n",R(cf_empty),R(sd_control));
        sleep(1);
    }
    if(stable!=3 || !power_ready()) return 0;
    int start=0,end=0,seconds=0;
    for(int i=0;i<4;i++) {
        int sec=i?600:10;
        if(!empty()) return 0;
        printf("BEGIN %d/4 EMPTY %ds. Wait for RTC.\n",i+1,sec);
        int err=request(sec*10+1);
        int t=R(elapsed),a=R(preflight_adc),b=R(resume_adc);
        unsigned wake=R(wake);
        int ok=!err && !R(blocked) && R(resumed)==1 && t>=sec && t<=sec+5 &&
            R(armed_seconds)==sec && wake==0x80000000U && a>=195 && a<255 &&
            b>=195 && b<255 && empty() && !(R(gpio1_sleep)&2);
        snprintf(rows[i],sizeof(rows[i]),"%d  %-4s  %4ds  ADC %3d -> %3d  %3d%% -> %3d%%",
            i+1,ok?"PASS":"FAIL",t,a,b,R(preflight_pct),R(resume_pct));
        puts(rows[i]);
        if(!ok) {
            printf("Request error=%d blocker=%d\n",err,R(blocked));
            return 0;
        }
        if(i==1) start=a;
        if(i) { end=b; seconds+=t; }
    }
    printf("\n30 min sample  %ds  ADC %d -> %d  drop %+d\n",seconds,start,end,start-end);
    return 1;
}
int main(void) {
    int fd=open("/dev/console",O_RDWR);
    if(fd>=0) for(int i=0;i<3;i++) dup2(fd,i);
    setbuf(stdout,NULL);
    puts("\nreTTYx Z860 / W27 RAM\nUnplug AC. Keep lid open. No SD.");
    int ok=run();
    puts("reTTYx Z860   W27   DEEP SLEEP   /   NO CARDS");
    for(int i=0;i<4;i++) if(rows[i][0]) puts(rows[i]);
    printf("CF empty=%d SD flags=%d wake=%08x block=%d\n",R(cf_empty),R(sd_control),
        (unsigned)R(wake),R(blocked));
    printf("PCFR=%x CKEN=%x CPR=%x GPIO1=%x\n",R(sleep_pcfr),R(sleep_cken),
        R(cf_cpr),R(gpio1_sleep));
    printf("W27 %s. PHOTO NOW. No disk log. Power off in 5 min.\n",
        ok?"DONE 4/4":"STOP");
    sleep(300);
    reboot(RB_POWERDOWN,NULL);
    for(;;) pause();
}
