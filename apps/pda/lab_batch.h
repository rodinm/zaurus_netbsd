#include "lab_plan.h"
#define BATCH_REPORT "/exchange/logs/w23.log"
#define BATCH_RETRY "/exchange/w23.retry"
static const char *batch_cycle(FILE *f,int id,int seconds,int *drop) {
    struct stage s={0};
    if (STR("profile")!=2 || STR("cf_mode")!=1) return "MODE CHANGED";
    if (cancelled()) return "CANCELLED";
    fprintf(f,"# BEGIN trial=%d target=%d unix=%lld\n",id,seconds,(long long)time(NULL));
    if (!checkpoint(f)) return "LOG FAIL";
    trial=id;
    lab_seconds=seconds;
    /* BUSY is the userspace process check before any STR request.
     * A periodic log copy can outlive a single poll. Never retry a sleep. */
    const char *res="BUSY";
    for (int wait=0;wait<=10;wait++) {
        if (wait) {
            if (cancelled()) { res="CANCELLED"; break; }
            strcpy(status,"Waiting for background I/O");
            show();
            sleep(1);
        }
        res=run(0,0,&s);
        if (strcmp(res,"BUSY")) break;
    }
    lab_seconds=trial=0;
    struct reading *r=s.readings;
    int cold=STR("cold_step"), errors=STR("vram_errors"), tg=STR("tg_step");
    if (!strcmp(res,"PASS")) {
        if (s.n!=1 || STR("trial")!=id || (id && STR("trial_ok")!=id) ||
            r->armed!=seconds || r->seconds<seconds || r->seconds>seconds+5 ||
            r->wake!=0x80000000U || r->adc0<195 || r->adc0>=255 || r->adc1>=255)
            res="SAMPLE FAIL";
        else if (r->adc1<195) res="LOW BATTERY";
        else if ((id>=11 && id<=13 && tg!=2) || (id>=8 && id<=13 && id!=11 && (cold!=5 || errors)) ||
            STR("cken_before")!=STR("cken_after") ||
            STR("cf_cpr")!=STR("cpr_after")) res="RESTORE FAIL";
        else if (id>=14 && (STR("dir2")!=STR("dir2_after") ||
            STR("scoop_before")!=STR("scoop_after") ||
            (id!=15 && (STR("scoop_before")^STR("scoop_sleep"))!=0x40) ||
            (id!=14 && (STR("dir2")^STR("dir2_sleep"))!=0x3ff8))) res="NO BOARD DELTA";
        else if (drop) *drop+=r->adc0-r->adc1;
    }
    if (w231)
        fprintf(f,"# BOARD trial=%d GPWR=%x/%x/%x GPDR2=%x/%x/%x PCFR=%x CPR=%x/%x\n",
            id,STR("scoop_before"),STR("scoop_sleep"),STR("scoop_after"),
            STR("dir2"),STR("dir2_sleep"),STR("dir2_after"),STR("sleep_pcfr"),
            STR("cf_cpr"),STR("cpr_after"));
    fprintf(f,"# END %s trial=%d armed=%d slept=%d wake=%08x ADC=%d->%d pct=%d->%d tg=%d cold=%d errors=%d pll=%d/%d cken=%x/%x/%x CFms=%d IOms=%d retries=%d lost=%d block=%d\n",
        res,id,r->armed,r->seconds,r->wake,r->adc0,r->adc1,r->pct0,r->pct1,tg,cold,errors,
        STR("freq_before"),STR("freq_after"),STR("cken_before"),STR("sleep_cken"),STR("cken_after"),
        s.cf,s.io,s.retries,s.lost,s.block);
    return checkpoint(f)?res:"LOG FAIL";
}
static const char *batch_stage(FILE *f,int i) {
    const struct lab_stage *a=&plan[i];
    int drop=0;
    const char *res="PASS";
    snprintf(detail,sizeof(detail),"W23  %s   Qualification   Power stops",a->name);
    if (a->id==13 && STR("trial_ok")!=13) {
        int q=STR("trial_ok");
        for (int id=q==11?12:q==12?13:11;id<=13;id++) {
            res=batch_cycle(f,id,10,NULL);
            if (strcmp(res,"PASS")) return res;
        }
    }
    if (i>=12 || (!a->id && a->seconds>10 && STR("verified")!=1)) {
        res=batch_cycle(f,a->id,10,NULL);
        if (strcmp(res,"PASS")) return res;
    }
    for (int j=0;j<a->count;j++) {
        snprintf(detail,sizeof(detail),"W23  %s   %d/%d   Power stops",a->name,j+1,a->count);
        res=batch_cycle(f,a->id,a->seconds,&drop);
        if (strcmp(res,"PASS")) return res;
    }
    fprintf(f,"# TOTAL %s seconds=%d ADC_drop=%d\n",a->name,a->count*a->seconds,drop);
    return res;
}
/* Wait for both the AC pin and the charger state machine to settle.
 * The kernel repeats its own fresh preflight on every sleep request. */
static const char *batch_power(FILE *f) {
    int stable=0, last=-2;
    const char *prompt[]={"Battery ready","Sensor busy","Power changing","Unplug AC",
        "Lock battery cover","Charger active","Check battery"};
    for (int left=180;left;left--) {
        char sample[128]={0};
        size_t len=sizeof(sample)-1;
        int gate=-1;
        if (!sysctlbyname("hw.str.power",sample,&len,NULL,0)) {
            char *s=strstr(sample," gate=");
            if (s && strlen(s)==7 && s[6]>='0' && s[6]<='6') gate=s[6]-'0';
        }
        if (gate!=last) {
            fprintf(f,"# POWER gate=%d left=%d %s\n",gate,left,sample);
            if (!checkpoint(f)) return "LOG FAIL";
            last=gate;
        }
        if (cancelled()) return "CANCELLED";
        stable=gate==0?stable+1:0;
        if (stable>=3) return "PASS";
        snprintf(status,sizeof(status),"W%d  %s  %d s",STR("lab_version"),gate<0?"Waiting for sensor":prompt[gate],left);
        strcpy(detail,"Starts on battery. Keep lid open. Any key cancels.");
        XResetScreenSaver(d);
        show();
        sleep(1);
    }
    return "POWER TIMEOUT";
}
static void batch_auto(void) {
    char name[24]={0};
    FILE *cfg=fopen("/exchange/w23.plan","r");
    if (cfg) {
        if (!fgets(name,sizeof(name),cfg) || fgetc(cfg)!=EOF) name[0]=0;
        fclose(cfg);
    }
    name[strcspn(name,"\r\n")]=0;
    unsigned mask=plan_mask(name);
    if (mask>=512 && !w231) mask=0;
    int retry=access(BATCH_RETRY,F_OK)==0;
    FILE *f=mask?fopen(BATCH_REPORT,retry?"wx":"r+"):NULL;
    struct progress p={0,0,-1};
    const char *res="PASS";
    profile=STR("profile");
    strcpy(status,"W23  Check plan or existing report");
    strcpy(detail,"No tests started");
    if (!f || (!retry && !replay(f,name,mask,&p))) {
        if (f) fclose(f);
        unlink(BATCH_RETRY);
        return;
    }
    if (retry) fprintf(f,"W23 %s\n",name);
    else if (fseek(f,0,SEEK_END)) { fclose(f); return; }
    if (p.active>=0) {
        fprintf(f,"# Interrupted %s\nS %d\n",plan[p.active].name,p.active);
        p.done|=1U<<p.active;
    }
    snprintf(status,sizeof(status),"W23 %s  %s  Battery only, lid open",name,retry?"Start":"Resume");
    if (!checkpoint(f)) res="LOG FAIL";
    else if (!countdown("Start",6)) res="CANCELLED";
    else if ((profile!=2 && put("hw.str.profile",2)) ||
        (STR("cf_mode")!=1 && put("hw.str.cf_mode",1))) res="MODE FAIL";
    if (!strcmp(res,"PASS")) res=batch_power(f);
    profile=STR("profile");
    int i;
    while (!strcmp(res,"PASS") && (i=next_stage(mask,p.done))>=0) {
        unsigned bit=1U<<i;
        if ((plan[i].needs & p.passed)!=plan[i].needs) {
            fprintf(f,"# Dependency skipped %s\nS %d\n",plan[i].name,i);
        } else {
            fprintf(f,"B %d\n# Stage %s\n",i,plan[i].name);
            if (!checkpoint(f)) { res="LOG FAIL"; break; }
            res=batch_stage(f,i);
            if (strcmp(res,"PASS")) break;
            p.passed|=bit;
            fprintf(f,"P %d\n",i);
        }
        p.done|=bit;
        if (!checkpoint(f)) res="LOG FAIL";
    }
    if (!strcmp(res,"PASS") && p.passed!=mask) res="PARTIAL";
    fprintf(f,"SUMMARY %s plan=%s passed=%x selected=%x\n",res,name,p.passed,mask);
    int saved=checkpoint(f);
    if (fclose(f) || !saved) res="LOG FAIL";
    unlink(BATCH_RETRY);
    sync();
    snprintf(status,sizeof(status),"W23 %s   %s",name,res);
    strcpy(detail,"See logs/w23.log");
    if ((!strcmp(res,"PASS") || !strcmp(res,"PARTIAL") || !strcmp(res,"LOW BATTERY")) &&
        countdown("Power off",20)) {
        desktop_poweroff("W23 complete");
        strcpy(detail,"Use Power menu");
    }
}
