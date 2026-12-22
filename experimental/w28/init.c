/* RAM PID 1. Only W30_CF keeps the boot card for checkpoints. */
#include <sys/param.h>
#include <sys/reboot.h>
#include <sys/sysctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef WLAB
#include "../w29/plan.h"
#else
#include "plan.h"
#define WLAB 28
#endif
#ifdef W28_SIM
static int duration,slot_reads,done;
static int read_stat(const char *k) {
#ifdef SIM_W29_VETO
    if(!strcmp(k,"hw.str.cold_config")) return 0x1000;
    if(!strcmp(k,"hw.str.blocked")) return 27;
    if(!strcmp(k,"hw.str.w29_stage")) return 1;
    if(!strcmp(k,"hw.str.w29_base")) return 0;
#endif
    if(!strcmp(k,"hw.str.w28_done")) return done;
    if(!strcmp(k,"hw.str.trial")) return done?w28_plan[done-1].trial:0;
    if(!strcmp(k,"hw.str.sleep_pcfr")) return w28_bus(done)?1:7;
#if WLAB == 31
#ifdef SIM_CF_LOST
    if(done==4 && (!strcmp(k,"hw.str.cf_ready") || !strcmp(k,"hw.str.w24_ready"))) return 0;
#endif
    if(!strcmp(k,"hw.str.cf_cpr") || !strcmp(k,"hw.str.cpr_after")) return 0x80c2;
    if(!strcmp(k,"hw.str.w24_cpr")) return w28_bus(done)?0x8040:0x80c2;
    if(!strcmp(k,"hw.str.w24_ready") || !strcmp(k,"hw.str.w31_cut")) return w28_bus(done);
#endif
    if(!strcmp(k,"hw.str.cf_ready")) return 1;
    if(!strcmp(k,"hw.str.sd_control")) return 0;
    if(!strcmp(k,"hw.str.lab_version")) return WLAB;
    if(!strcmp(k,"hw.str.lab_revision")) return 1;
    if(!strcmp(k,"hw.str.cf_empty")) {
        /* Simulate an inserted CF and a bouncing card-detect contact. */
        static const int states[]={0,1,0,1,1,1};
        return slot_reads<6 ? states[slot_reads++] : 1;
    }
#if WLAB > 28
    if(!strcmp(k,"hw.str.w29_stage")) return done && w28_plan[done-1].path!=CONTROL?8:0;
    if(!strcmp(k,"hw.str.w29_resets")) {
        int resets=0;
        for(int i=0;i<done;i++) resets+=w28_plan[i].path!=CONTROL;
        return resets;
    }
    if(!strcmp(k,"hw.str.freq_before") || !strcmp(k,"hw.str.freq_after")) return 96;
    if(!duration && (!strcmp(k,"hw.str.wake") || !strcmp(k,"hw.str.resumed"))) return 0;
#endif
    if(!strcmp(k,"hw.str.wake")) return 0x80000000U;
    if(!strcmp(k,"hw.str.resumed")) return 1;
    if(!strcmp(k,"hw.str.armed_seconds") || !strcmp(k,"hw.str.elapsed")) return duration;
    if(!strcmp(k,"hw.str.preflight_adc")) return 208;
    if(!strcmp(k,"hw.str.resume_adc")) return 206;
    return 0;
}
static int request(int code) {
    if(code!=done+1 || done>=(int)W28_COUNT) return EINVAL;
#ifdef SIM_W29_VETO
    return EINVAL;
#endif
    duration=w28_plan[done++].seconds;
    return 0;
}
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
#ifdef W30_CF
#include "../w30cf/log.h"
#else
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

static int slots_ok(void) {
    return R(cf_empty)==1 && R(sd_control)==0;
}
#endif
/* Alternate patterns to detect stale data as well as flipped bits. */
static volatile unsigned ram[256*1024];
static unsigned pattern(unsigned i,unsigned token) {
    return (i*2654435761U) ^ (token*0x5a5a5a5bU);
}
static char rows[W28_COUNT][80];
static unsigned bad,completed;
static int current,err;
#if WLAB == 28
static int strobes,pullup;
#else
static int resets;
#endif

static int run(void) {
#ifdef W30_CF
    if(R(lab_version)!=WLAB || !start_log()) return 0;
    if(!power_ready()) { checkpoint("STOP power gate\n"); return 0; }
#else
    if(R(lab_version)!=WLAB || !wait_cf()) return 0;
    int stable=0;
    for(int i=0;i<180 && stable<3;i++) {
        stable=slots_ok()?stable+1:0;
        if(!stable && i%15==0)
            printf("Remove both cards. CF empty=%d SD flags=%d\n",R(cf_empty),R(sd_control));
        sleep(1);
    }
    if(stable!=3 || !power_ready()) return 0;
#endif
    for(unsigned i=0;i<W28_COUNT;i++) {
        const struct w28_step *p=&w28_plan[i];
        current=p->token;
        if(!slots_ok()) return 0;
        char line[384];
        snprintf(line,sizeof(line),"BEGIN %d/%u %s %ds trial=%d\n",current,(unsigned)W28_COUNT,
            p->label?p->label:"Check",p->seconds,p->trial);
        fputs(line,stdout);
#ifdef W30_CF
        if(!checkpoint(line)) return 0;
#endif
        for(unsigned j=0;j<sizeof(ram)/sizeof(*ram);j++) ram[j]=pattern(j,current);
        err=request(current);
        for(unsigned j=0;j<sizeof(ram)/sizeof(*ram);j++)
            if(ram[j]!=pattern(j,current)) bad++;
        int t=R(elapsed),a=R(preflight_adc),b=R(resume_adc);
#ifdef W30_CF
#if WLAB == 31
        if(p->seconds && R(w31_cut)!=0 &&
            (R(w24_ready)!=1 || R(cf_ready)!=1 || R(cpr_after)!=R(cf_cpr))) {
            printf("CF restore failed, no writes. ready=%d drive=%d CPR=%x/%x/%x block=%d\n",
                R(w24_ready),R(cf_ready),R(cf_cpr),R(w24_cpr),R(cpr_after),R(blocked));
            log_safe=0;
            return 0;
        }
#endif
        if(R(blocked)==27 && R(w29_stage)==1) {
            int mask=R(cold_config);
            static const char *names[]={"MAP","IO","PERF","BIST","CTRL","TIMING",
                "MODE","SCLK","PCLK","PLL","DIV","FETCH","CFG_BASE","CLK_PIN","POWER","PITCH"};
            snprintf(line,sizeof(line),"W100 veto %04x",mask);
            for(unsigned j=0;j<__arraycount(names);j++) if(mask&(1U<<j)) {
                size_t off=strlen(line);
                snprintf(line+off,sizeof(line)-off," %s",names[j]);
            }
            puts(line);
            snprintf(rows[i],sizeof(rows[i]),"%.78s",line);
            if(!checkpoint(line)) return 0;
            snprintf(line,sizeof(line),
                "\nCFG=%02x INTF=%02x CPU=%02x PIN=%08x POWER=%08x PITCH=%d\n"
                "MAP=%08x GRAPH=%08x IO=%08x PERF=%08x BIST=%08x\n"
                "CTRL=%08x TIMING=%08x MODE=%08x SCLK=%08x PCLK=%08x PLL=%08x DIV=%08x\n",
                R(w29_base),R(w29_intf),R(w29_cpu),R(w29_pin),R(wpower),R(w29_pitch),
                R(w29_map),R(w29_graph),R(w29_io),R(w29_perf),R(w29_bist),
                R(ext_ctrl),R(ext_timing),R(ext_mode),R(sclk_before),R(pclk_ctrl),R(pll_ctrl),R(pll_div));
            fputs(line,stdout);
            checkpoint(line);
            return 0;
        }
        if(p->seconds && R(resumed)!=0 && R(cf_ready)!=1) {
            puts("CF not ready. No further disk access.");
            log_safe=0;
            return 0;
        }
#endif
        int ok=!err && !bad && R(w28_done)==current && R(trial)==p->trial &&
            !R(blocked) && slots_ok() && a>=195 && a<255;
#if WLAB > 28
        if(p->path!=CONTROL) {
            int f=R(freq_before),g=R(freq_after);
            ok=ok && R(w29_stage)==8 && !R(vram_errors) &&
                R(w29_resets)==resets+1 && f>=4 && f<255 && g>=f-2 && g<=f+2;
            if(ok) resets++;
            if(!p->seconds) {
                ok=ok && !R(resumed) && !R(wake) && !R(armed_seconds) && !t;
                snprintf(rows[i],sizeof(rows[i]),"W29 awake %s PLL %d/%d VRAM errors %d stage %d",
                    ok?"PASS":"FAIL",f,g,R(vram_errors),R(w29_stage));
                puts(rows[i]);
#ifdef W30_CF
                snprintf(line,sizeof(line),"%.79s defaults=%d reset_pitch=%d block=%d errno=%d\n",
                    rows[i],R(w29_defaults),R(w29_reset_pitch),R(blocked),err);
                if(!checkpoint(line)) return 0;
#endif
                if(!ok) return 0;
                completed++;
                sleep(3);
                continue;
            }
        }
#endif
        ok=ok &&
            R(w28_before)!=-1 && R(w28_before)==R(w28_after) &&
            R(resumed)==1 && t>=p->seconds && t<=p->seconds+5 &&
            R(armed_seconds)==p->seconds && (unsigned)R(wake)==0x80000000U &&
            b>=195 && b<255 && !(R(gpio1_sleep)&2) &&
            R(sleep_pcfr)==(w28_bus(current)?1:7) &&
            R(cken_before)==R(cken_after);
#ifdef W30_CF
#if WLAB == 31
        ok=ok && R(w31_cut)==w28_bus(current) && R(cf_cpr)==R(cpr_after) &&
            R(w24_cpr)==(R(cf_cpr) & (w28_bus(current)?~0x83:~0));
#endif
        ok=ok && R(cf_ready)==1 && !R(str_cf_errors) && !R(str_cf_lost);
        snprintf(line,sizeof(line),
            "%s %s target=%d slept=%d ADC=%d->%d wake=%08x CPR=%x/%x CFms=%d "
            "errors=%d lost=%d PLL=%d/%d stage=%d VRAM=%d block=%d errno=%d\n",
            ok?"PASS":"FAIL",p->label,p->seconds,t,a,b,R(wake),R(cf_cpr),R(cpr_after),
            R(cf_ms),R(str_cf_errors),R(str_cf_lost),R(freq_before),R(freq_after),
            R(w29_stage),R(vram_errors),R(blocked),err);
#if WLAB == 31
        if(ok && p->seconds==600) {
            if(!measured) first_adc=a;
            last_adc=b;
            measured+=t;
        }
        size_t off=strlen(line)-1;
        snprintf(line+off,sizeof(line)-off,
            " sleepCPR=%x cut=%d ready=%d PCFR=%x CKEN=%x/%x/%x measured_s=%d\n",
            R(w24_cpr),R(w31_cut),R(w24_ready),R(sleep_pcfr),R(cken_before),
            R(sleep_cken),R(cken_after),measured);
#endif
        if(!checkpoint(line)) return 0;
#endif
#if WLAB == 28
        if(p->trial==16) {
            strobes=R(dir2)^R(dir2_sleep);
            pullup=R(scoop_before)^R(scoop_sleep);
        }
#endif
        if(p->label || !ok) {
            snprintf(rows[i],sizeof(rows[i]),"%-9s %s %4ds  %3d>%3d  %+3d  %04x   %d",
                p->label?p->label:"Check",ok?"PASS":"FAIL",t,a,b,a-b,
                (unsigned)R(sleep_cken),R(sleep_pcfr));
            puts(rows[i]);
        }
        if(!ok) return 0;
        completed++;
    }
    return 1;
}
int main(void) {
    int fd=open("/dev/console",O_RDWR);
    if(fd>=0) for(int i=0;i<3;i++) dup2(fd,i);
    setbuf(stdout,NULL);
#ifdef W30_CF
#if WLAB == 31
    puts("reTTYx Z860 / W31 CF AUTO / 2h / KEEP CF INSERTED");
#else
    puts("reTTYx Z860 / W30 CF AUTO r3 / KEEP CF INSERTED");
#endif
    puts("No SD. Unplug AC. Keep lid open. Automatic power off.");
#else
    printf("\nreTTYx Z860 / W%d RAM\nUnplug AC. Keep lid open. No SD.\n",WLAB);
#endif
    int ok=run();
#ifdef W30_CF
    char summary[128];
    snprintf(summary,sizeof(summary),"SUMMARY %s %u/%u step=%d block=%d errno=%d RAM errors=%u\n",
        ok?"PASS":"STOP",completed,(unsigned)W28_COUNT,current,R(blocked),err,bad);
#if WLAB == 31
    char report[128];
    snprintf(report,sizeof(report),"measured_s=%d ADC=%d->%d drop=%d\n",
        measured,first_adc,last_adc,first_adc-last_adc);
    fputs(report,stdout);
    if(log_safe && !checkpoint(report)) ok=0;
#endif
    if(log_safe && checkpoint(summary)) puts("Saved " CF_LOG);
    else { puts("Log incomplete"); ok=0; }
    if(raw>=0) close(raw);
    printf("reTTYx Z860 / W%d CF\n",WLAB);
#else
    printf("\nreTTYx Z860 / W%d   NO CARDS\n",WLAB);
#endif
#if WLAB != 29
    puts("Profile   Test   Time    ADC   Drop  CKEN  PCFR");
#endif
    for(unsigned i=0;i<W28_COUNT;i++) if(rows[i][0]) puts(rows[i]);
    printf("SDRAM 1 MiB mismatches=%u  MDREFR=%08x/%08x\n",bad,R(w28_before),R(w28_after));
#if WLAB == 28
    printf("GPIO changed=%x SCOOP changed=%x CF empty=%d SD=%d\n",
           strobes,pullup,R(cf_empty),R(sd_control));
#else
#ifdef W30_CF
    printf("W100 resets=%d stage=%d\n",R(w29_resets),R(w29_stage));
#else
    printf("W100 resets=%d stage=%d CF empty=%d SD=%d\n",
           R(w29_resets),R(w29_stage),R(cf_empty),R(sd_control));
#endif
#endif
    printf("Step %d trial=%d wake=%08x block=%d errno=%d\n",
           current,R(trial),R(wake),R(blocked),err);
#ifdef W30_CF
    printf("W%d CF %s %u/%u. Power off in %ds.\n",WLAB,ok?"DONE":"STOP",
        completed,(unsigned)W28_COUNT,ok?15:90);
    sleep(ok?15:90);
#else
    printf("W%d %s %u/%u. PHOTO NOW. Power off in 10 min.\n",
           WLAB,ok?"DONE":"STOP",completed,(unsigned)W28_COUNT);
    sleep(600);
#endif
    reboot(RB_POWERDOWN,NULL);
    for(;;) pause();
}
