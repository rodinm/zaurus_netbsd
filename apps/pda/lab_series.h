/* W16-W22. Only run after acquiring the one-shot marker, or explicit UI consent. */
#include "poweroff.h"
static int cancelled(void) {
    XEvent e;
    return XCheckWindowEvent(d,win,KeyPressMask|ButtonPressMask,&e);
}

static int countdown(const char *label, int seconds) {
    for (int t=seconds;t>0;t--) {
        snprintf(detail,sizeof(detail),"%s in %ds   /   Any key cancels",label,t);
        show();
        XResetScreenSaver(d);
        for (int j=0;j<10;j++) {
            if (cancelled()) return 0;
            usleep(100000);
        }
    }
    return !cancelled();
}

static void clock_report(FILE *f) {
    unsigned cb=STR("cken_before"), cs=STR("sleep_cken"), ca=STR("cken_after");
    unsigned sb=STR("sclk_before"), ss=STR("sclk_sleep"), sa=STR("sclk_after");
    fprintf(f,"CKEN=%08x/%08x/%08x SCLK=%08x/%08x/%08x changed=%08x,%08x\n",
        cb,cs,ca,sb,ss,sa,cb^cs,sb^ss);
    fprintf(f,"PCFR=%08x CPR=%04x/%04x CFcmd=%d GRAPH=%08x/%08x/%08x\n",
        STR("sleep_pcfr"),STR("cf_cpr"),STR("cpr_after"),STR("str_cf_result"),
        STR("panel_before"),STR("panel_sleep"),STR("panel_after"));
    fprintf(f,"GPDR=%08x,%08x,%08x GPLR=%08x,%08x,%08x PGSR=%08x,%08x,%08x\n",
        STR("dir0"),STR("dir1"),STR("dir2"),STR("level0"),STR("level1"),STR("level2"),
        STR("gpio0_sleep"),STR("gpio1_sleep"),STR("gpio2_sleep"));
    fprintf(f,"PLL=%08x DIV=%08x PCLK=%08x POWER=%08x EXT=%08x TIMING=%08x MODE=%08x\n",
        STR("pll_ctrl"),STR("pll_div"),STR("pclk_ctrl"),STR("wpower"),STR("ext_ctrl"),
        STR("ext_timing"),STR("ext_mode"));
    if (w181 || w19)
        fprintf(f,"PLL ioffset=%u config_mismatch=%08x\n",
            ((unsigned)STR("pll_ctrl")>>14)&3U,STR("cold_config"));
    if (w18)
        fprintf(f,"Cold step=%d RAM=%08x/%08x PLL=%08x/%08x count=%d/%d errors=%d\n",
            STR("cold_step"),STR("ram_sleep"),STR("ram_after"),STR("pll_sleep"),
            STR("pll_after"),STR("freq_before"),STR("freq_after"),STR("vram_errors"));
}

static void series(int night, int automatic) {
    /* Reverse the second half to reduce bias from battery state. */
    static const int cold[]={0,7,8,9};
    static const int old[]={0,1,3,2}, clocks[]={0,4,5,6};
    /* Only the W18.1 boot scan resumes the two missing W18 stages. */
    static const int paired[]={0,8,10};
    int compare=w19 && !w20 && automatic && !night;
    int video_only=w181 && automatic && !night;
    const int *order=compare?paired:video_only?cold+2:w18?cold:w17?clocks:old;
    int stages=compare?3:video_only?2:4;
    const char *version=w23?"23":w22?"22":w21?"21":w20?"20":w19?"19":w181?"18.1":w18?"18":w17?"17":"16";
    static const char *names[]={"Normal","W100","CF","Audio","PXA","Dynamic","Combined","Ports","VRAM","PLL","PXA+VRAM"};
    int n=(night || compare)?2*stages:stages, seconds=night?900:600;
    int delta[4]={0}, runs[4]={0}, done=0, saved=1, initial=trial;
    const char *result="PASS";
    int video_failure=0;
    int retries=STR("str_cf_errors"), lost=STR("str_cf_lost");
    strcpy(report_path,"/exchange/logs/scan-XXXXXX");
    int fd=mkstemp(report_path);
    FILE *f=fd<0?NULL:fdopen(fd,"w");
    if (!f) {
        if (fd>=0) close(fd);
        strcpy(status,"Scan cannot start. Check CF space.");
        return;
    }
    fprintf(f,"W%s %s auto=%d unix=%lld seconds=%d profile=%d cf=%d\n",version,
        night?"Night":"Scan",automatic,(long long)time(NULL),seconds,profile,STR("cf_mode"));
    saved=checkpoint(f);
    if (automatic && saved) {
        snprintf(status,sizeof(status),"W%s   %s   Battery only   Keep lid open",version,
            compare?"Compare 63 min":video_only?"VRAM + PLL  22 min":"41 min");
        if (!countdown("Start",15)) result="CANCELLED";
    }
    for (int i=0;saved && i<n && !strcmp(result,"PASS");i++) {
        int slot=i<stages?i:n-1-i;
        trial=order[slot];
        for (int check=1;check>=0;check--) {
            struct stage s={0};
            int target=check?10:seconds;
            fprintf(f,"BEGIN %d %s %ds\n",i+1,names[trial],target);
            if (!(saved=checkpoint(f))) break;
            if (profile!=2 || STR("profile")!=2 || STR("cf_mode")!=1)
                result="SELECT C AND AUTO";
            else if (retries<0 || lost<0 || retries!=STR("str_cf_errors") || lost!=STR("str_cf_lost"))
                result="CF RETRY";
            else if (cancelled()) result="CANCELLED";
            else {
                lab_seconds=target;
                snprintf(detail,sizeof(detail),"W%s %d/%d   %s   %ds   Power stops",version,i+1,n,names[trial],target);
                result=run(check?0:1,0,&s);
                lab_seconds=0;
                if (w17 && (s.n || s.block)) clock_report(f);
            }
            if (w18 && trial>=8 && !strcmp(result,"PASS") &&
                (STR("cold_step")!=5 || STR("vram_errors")!=0 ||
                 STR("ram_after")!=STR("ext_ctrl") || STR("pll_after")!=STR("pll_ctrl")))
                result="RESTORE FAIL";
            struct reading *r=&s.readings[0];
            if (!strcmp(result,"PASS") && (s.n!=1 || r->armed!=target ||
                r->seconds<target || r->adc0<0 || r->adc1<0 || STR("trial")!=trial))
                result="BAD SAMPLE";
            if (w18 && trial>=8 && ((s.block>=27 && s.block<=30) ||
                s.block==21 || s.block==24 || !strcmp(result,"RESTORE FAIL")))
                video_failure=1;
            fprintf(f,"%s samples=%d slept=%d wake=%08x ADC=%d->%d pct=%d->%d block=%d CFms=%d IOms=%d retries=%d lost=%d attempt=%d\n",
                result,s.n,r->seconds,r->wake,r->adc0,r->adc1,r->pct0,r->pct1,
                s.block,s.cf,s.io,s.retries,s.lost,STR("attempts"));
            if (!(saved=checkpoint(f)) || strcmp(result,"PASS")) break;
            if (!check) {
                delta[slot]+=r->adc0-r->adc1;
                runs[slot]++;
                done++;
            }
        }
    }
    trial=initial;
    fprintf(f,"SUMMARY %s %d/%d (ADC counts, no current measurement)\n",result,done,n);
    for (int i=0;i<stages;i++)
        fprintf(f,"%s seconds=%d ADC_drop=%d\n",names[order[i]],runs[i]*seconds,delta[i]);
    if (!checkpoint(f)) saved=0;
    if (fclose(f)) saved=0;
    snprintf(status,sizeof(status),"W%s   %s   %d/%d   %.30s",version,saved?result:"LOG FAIL",done,n,report_path);
    strcpy(detail,"Review scan report on CF before comparing ADC.");
    XResetScreenSaver(d);
    /* A failed display restore can leave the user without a visible menu.
     * Never shut down on a deliberate early wake or a manual scan error. */
    if (saved && (done==n || video_failure) && (automatic || night) &&
        countdown("Power off",30)) {
        sync();
        desktop_poweroff(video_failure?"Power Lab video error":"Power Lab complete");
        strcpy(detail,"Shutdown failed. Use Power menu.");
    } else if (done==n && saved && compare)
        snprintf(detail,sizeof(detail),"ADC drop   Normal %d   VRAM %d   PXA+VRAM %d",delta[0],delta[1],delta[2]);
    else if (done==n && saved && video_only)
        snprintf(detail,sizeof(detail),"ADC drop   VRAM %d   PLL %d",delta[0],delta[1]);
    else if (done==n && saved)
        snprintf(detail,sizeof(detail),"ADC drop  Base %d  %s %d  %s %d  %s %d",
            delta[0],names[order[1]],delta[1],names[order[2]],delta[2],names[order[3]],delta[3]);
}

/* Count armed RTC time, excluding qualification and awake CF checks.
 * A low battery can split one hour into two or four shorter requests. */
static void overnight(int automatic) {
    strcpy(report_path,"/exchange/logs/night-XXXXXX");
    int fd=mkstemp(report_path);
    FILE *f=fd<0?NULL:fdopen(fd,"w");
    if (!f) {
        if (fd>=0) close(fd);
        strcpy(status,"Night cannot start. Check CF space.");
        return;
    }
    int initial=trial, first=-1,last=-1,p0=-1,p1=-1, measured=0, actual=0;
    int retries=STR("str_cf_errors"),lost=STR("str_cf_lost");
    const char *result="PASS";
    int version=STR("lab_version");
    fprintf(f,"W%d Night auto=%d unix=%lld mode=PXA+VRAM target=28800 profile=%d cf=%d\n",
        version,automatic,(long long)time(NULL),profile,STR("cf_mode"));
    int saved=checkpoint(f);
    if (automatic && saved) {
        strcpy(status,"8h PXA+VRAM   Battery only   Keep lid open");
        if (!countdown("Start",15)) result="CANCELLED";
    }
    trial=10;
    for (int step=0;saved && measured<28800 && !strcmp(result,"PASS");step++) {
        struct stage s={0};
        int target=step?3600-measured%3600:10;
        fprintf(f,"BEGIN %d target=%d measured=%d unix=%lld\n",step,target,measured,(long long)time(NULL));
        if (!(saved=checkpoint(f))) break;
        if (profile!=2 || STR("profile")!=2 || STR("cf_mode")!=1)
            result="SELECT C AND AUTO";
        else if (retries<0 || lost<0 || retries!=STR("str_cf_errors") || lost!=STR("str_cf_lost"))
            result="CF RETRY";
        else if (cancelled()) result="CANCELLED";
        else {
            snprintf(detail,sizeof(detail),"W%d  %dh %02dm / 8h   Power stops",version,measured/3600,measured/60%60);
            lab_seconds=target;
            result=run(step?1:0,0,&s);
            lab_seconds=0;
            clock_report(f);
        }
        struct reading *r=&s.readings[0];
        if (!strcmp(result,"PASS")) {
            if (s.n!=1 || STR("trial")!=10 || STR("trial_ok")!=10 ||
                r->seconds<r->armed || r->seconds>r->armed+5 ||
                (r->armed!=target && !(step && r->armed<target &&
                    (r->armed==900 || r->armed==1800))) ||
                r->adc0<=0 || r->adc1<=0 || r->adc0>=255 || r->adc1>=255)
                result="BAD SAMPLE";
            else if (STR("cold_step")!=5 || STR("vram_errors")!=0 ||
                STR("ram_after")!=STR("ext_ctrl") || STR("pll_after")!=STR("pll_ctrl") ||
                STR("cken_before")!=STR("cken_after"))
                result="RESTORE FAIL";
            else {
                if (step) {
                    if (!measured) { first=r->adc0; p0=r->pct0; }
                    last=r->adc1; p1=r->pct1;
                    measured+=r->armed;
                    actual+=r->seconds;
                    if (!(measured%3600))
                        fprintf(f,"HOUR %d ADC=%d pct=%d unix=%lld\n",measured/3600,last,p1,(long long)time(NULL));
                }
                if (r->adc1<195 && measured<28800) result="LOW BATTERY";
            }
        }
        fprintf(f,"%s samples=%d armed=%d slept=%d wake=%08x ADC=%d->%d pct=%d->%d block=%d CFms=%d IOms=%d retries=%d lost=%d\n",
            result,s.n,r->armed,r->seconds,r->wake,r->adc0,r->adc1,r->pct0,r->pct1,
            s.block,s.cf,s.io,s.retries,s.lost);
        saved=checkpoint(f);
    }
    trial=initial;
    fprintf(f,"SUMMARY %s %d/8 measured=%d actual=%d ADC=%d->%d pct=%d->%d\n",
        result,measured/3600,measured,actual,first,last,p0,p1);
    if (measured) fprintf(f,"ADC_drop=%d estimated_drop_pp=%d (includes intermediate wakes)\n",first-last,p0-p1);
    if (!checkpoint(f)) saved=0;
    if (fclose(f)) saved=0;
    snprintf(status,sizeof(status),"W%d  %s  %dh %02dm  %.30s",version,saved?result:"LOG FAIL",
        measured/3600,measured/60%60,report_path);
    if (measured)
        snprintf(detail,sizeof(detail),"ADC %d -> %d   Battery %d%% -> %d%%",first,last,p0,p1);
    else strcpy(detail,"No measured interval");
    XResetScreenSaver(d);
    if (strcmp(result,"CANCELLED") && strcmp(result,"STOPPED") &&
        (automatic || measured==28800 || !strcmp(result,"LOW BATTERY")) &&
        countdown("Power off",30)) {
        sync();
        desktop_poweroff("Power Lab night ended");
        strcpy(detail,"Shutdown failed. Use Power menu.");
    }
}
