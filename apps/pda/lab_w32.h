/* Keep the same token and interval table as the experimental kernel. */
#define WLAB 32
#include "../../experimental/w29/plan.h"
#undef WLAB

static void night32_run(void)
{
    int logfd=open("/exchange/logs/w32.log",O_WRONLY|O_CREAT|O_EXCL,0600);
    FILE *f=logfd<0?NULL:fdopen(logfd,"w");
    int fd=open("/dev/ttyE0",O_RDWR);
    int measured=0,first=-1,last=-1,passed=0;
    const char *result="LOG FAIL";
    if (!f) {
        if (logfd>=0) close(logfd);
        goto finish;
    }
    fprintf(f,"W32 CF root / target_s=28800 / unix=%lld\n",(long long)time(NULL));
    if (!checkpoint(f)) goto close_log;
    result=batch_power(f);
    if (strcmp(result,"PASS")) goto close_log;
    strcpy(status,"Waiting for startup disk checks");
    /* exchange runs a FAT check 45 seconds after mounting. */
#ifdef W32_SIM
    int wait=1;
#else
    int wait=70;
#endif
    if (!countdown("Start",wait)) { result="CANCELLED"; goto close_log; }
    if (fd<0 || STR("w28_done")!=0 || STR("profile")!=2 || STR("cf_mode")!=1) {
        result="CONFIG"; goto close_log;
    }
    for (unsigned i=0;i<W28_COUNT;i++) {
        const struct w28_step *p=&w28_plan[i];
        snprintf(status,sizeof(status),"%d / %u   %s   %d s",p->token,(unsigned)W28_COUNT,p->label,p->seconds);
        snprintf(detail,sizeof(detail),"Sleep %dh %02dm    Power stops the test",measured/3600,measured/60%60);
        XResetScreenSaver(d);
        show();
        if (cancelled() || !input_clear()) { result="CANCELLED"; break; }
        if (system("/usr/bin/pgrep -x '(.*/)?(pda_player|pda-unpack|tar|pax|dd|cp|mv|fsck|fsck_msdos|shutdown)' >/dev/null; test $? -eq 1")) {
            result="BUSY"; break;
        }
        fprintf(f,"BEGIN %d target=%d measured_s=%d unix=%lld\n",
            p->token,p->seconds,measured,(long long)time(NULL));
        if (!checkpoint(f)) { result="LOG FAIL"; break; }
        if (light(fd,0)) { result="DISPLAY"; break; }
        int err=put("hw.str.lab_request",p->token)?errno:0;
        int display=light(fd,1)==0;
        XResetScreenSaver(d);
        XSync(d,False);
        int a=STR("preflight_adc"), b=STR("resume_adc"), seconds=STR("elapsed");
        unsigned wake=STR("wake");
        int cut=STR("w31_cut"), cpr=STR("cf_cpr"), ready=STR("cf_ready");
        int cpu=STR("sleep_cken"),pcfr=STR("sleep_pcfr");
        int f0=STR("freq_before"),f1=STR("freq_after"),block=STR("blocked");
        if (err || block || STR("w28_done")!=p->token || STR("frozen") ||
            STR("trial")!=p->trial || STR("tg_step")!=2) result="KERNEL";
        else if (!display) result="DISPLAY";
        else if (p->path!=CONTROL && (STR("w29_stage")!=8 || STR("vram_errors") ||
                 f0<4 || f0>=255 || f1<f0-2 || f1>f0+2)) result="W100";
        else if (!p->seconds && (seconds || wake || STR("resumed"))) result="RESET";
        else if (p->seconds && (wake!=0x80000000U || seconds<p->seconds ||
                 seconds>p->seconds+5 || STR("armed_seconds")!=p->seconds ||
                 STR("resumed")!=1 || ready!=1 || cpr!=STR("cpr_after") ||
                 cut!=w28_bus(p->token) || STR("cken_before")!=STR("cken_after") ||
                 (cut && (pcfr!=1 || STR("w24_ready")!=1 || STR("w24_cpr")!=(cpr&~0x83)))))
            result="RESTORE";
        else if (a<195 || a>=255 || (p->seconds && (b<195 || b>=255))) result="BATTERY";
        else if (!cf_ok(p->token) || STR("str_cf_errors") || STR("str_cf_lost")) result="CF IO";
        if (!strcmp(result,"PASS")) {
            passed++;
            if (p->seconds==600) {
                if (!measured) first=a;
                measured+=seconds;
                last=b;
            }
        }
        fprintf(f,"%s step=%d slept=%d ADC=%d->%d wake=%08x cut=%d CPR=%x/%x/%x ready=%d "
            "CFms=%d errors=%d lost=%d PCFR=%x CKEN=%x PLL=%d/%d VRAM=%d block=%d errno=%d measured_s=%d\n",
            result,p->token,seconds,a,b,wake,cut,cpr,STR("w24_cpr"),STR("cpr_after"),ready,
            STR("cf_ms"),STR("str_cf_errors"),STR("str_cf_lost"),pcfr,cpu,f0,f1,STR("vram_errors"),block,err,measured);
        if (!checkpoint(f)) { result="LOG FAIL"; break; }
        if (strcmp(result,"PASS")) break;
    }
close_log:
    fprintf(f,"SUMMARY %s %d/%u measured_s=%d ADC=%d->%d\n",result,passed,(unsigned)W28_COUNT,measured,first,last);
    int saved=checkpoint(f);
    if (fclose(f) || !saved) result="LOG FAIL";
finish:
    if (fd>=0) close(fd);
    snprintf(status,sizeof(status),"W32 %s  %d/%u  Sleep %ds",result,passed,(unsigned)W28_COUNT,measured);
    sync();
    if (strcmp(result,"CANCELLED") && countdown("Power off",20))
        desktop_poweroff("W32 overnight test ended");
}
