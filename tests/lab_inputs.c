/* Only linked into the QEMU test copy. Model W20 registers, not a real STR. */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
int __real_sysctlbyname(const char *,void *,size_t *,const void *,size_t);
int __wrap_sysctlbyname(const char *key,void *out,size_t *n,const void *in,size_t size)
{
    static int low, cap, early, trial, qualified;
    static int mode=1,rescued,tries,block;
    static int profile=2, interval=10, cycles, verified, elapsed,errors,lost,slow;
    int v=0, val=in?*(const int *)in:0;
    if (strncmp(key,"hw.str.",7)) return __real_sysctlbyname(key,out,n,in,size);
    key+=7;
    if (!strcmp(key,"power") && out) {
        static int samples;
        const char *sample=samples++<2?"pin=1 gate=3":"pin=0 gate=0";
        if (*n<=strlen(sample)) return -1;
        strcpy(out,sample);
        return 0;
    }
    int lab=!strcmp(key,"lab_request") && in;
    if (lab) {
        int id=val>=54000?val/1000-40:val>=30000?13:val==20011 || val==20012?val-20000:val>=10000?10:val%10;
        interval=id>=14?val%1000:id==13?val-30000:id>10?10:id==10?val-10000:val/10;
        val=id?id+4:3;
        key="request";
    }
    if (!strcmp(key,"lab_version")) v=!access("/exchange/w23.plan",F_OK)?23:access("/exchange/panel22.once",F_OK)==0 ||
        access("/exchange/panel22.used",F_OK)==0?22:20;
    else if (!strcmp(key,"attempts")) v=cycles;
    else if (!strcmp(key,"tg_step")) v=trial>=11 && trial<=13?2:0;
    else if (!strcmp(key,"lab_revision")) v=!access("/exchange/w23.plan",F_OK);
    else if (!strcmp(key,"scoop_before") || !strcmp(key,"scoop_after")) v=0x40;
    else if (!strcmp(key,"scoop_sleep")) v=trial==14 || trial==16?0:0x40;
    else if (!strcmp(key,"dir2") || !strcmp(key,"dir2_after")) v=0x1fffc;
    else if (!strcmp(key,"dir2_sleep")) v=trial==15 || trial==16?0x1c004:0x1fffc;
    else if (!strcmp(key,"cken_before") || !strcmp(key,"cken_after")) v=0x10e8;
    else if (!strcmp(key,"sleep_cken")) v=(trial==7 || trial==10)?0:0x10e8;
    else if (!strcmp(key,"sclk_before") || !strcmp(key,"sclk_after")) v=0x301;
    else if (!strcmp(key,"sclk_sleep")) v=trial==9?0x300:0x301;
    else if (!strcmp(key,"cold_step")) v=trial>=8 && trial<=13 && trial!=11?5:0;
    else if (!strcmp(key,"vram_errors")) v=trial>=8 && trial<=13 && trial!=11?0:-1;
    else if (!strcmp(key,"pll_sleep")) v=trial==9?0x4b008603:0x4b008600;
    else if (!strcmp(key,"pll_ctrl") || !strcmp(key,"pll_after")) v=0x4b008600;
    else if (!strcmp(key,"ext_ctrl") || !strcmp(key,"ram_after")) v=0x40003;
    else if (!strcmp(key,"ram_sleep")) v=trial>=8?0x40080002:-1;
    else if (!strcmp(key,"freq_before") || !strcmp(key,"freq_after")) v=trial==9 || trial==12 || trial==13?96:-1;
    else if (!strcmp(key,"trial")) v=trial;
    else if (!strcmp(key,"trial_ok")) v=qualified;
    else if (!strcmp(key,"cf_mode")) {
        if (in) mode=val;
        v=mode;
    } else if (!strcmp(key,"cf_rescued")) v=rescued;
    else if (!strcmp(key,"cf_pre_ticks")) v=block==20?100:0;
    else if (!strcmp(key,"cf_pre_kind")) v=block==20?2:0;
    else if (!strcmp(key,"cf_pre_left")) v=block==20?512:0;
    else if (!strcmp(key,"cf_tries")) v=tries;
    else if (!strcmp(key,"cf_first")) v=tries>1?16:0;
    else if (!strcmp(key,"blocked")) v=block;
    else if (!strcmp(key,"profile")) {
        if (in) { profile=val; verified=0; interval=10; }
        v=profile;
    } else if (!strcmp(key,"interval")) {
        if (in) interval=val;
        v=interval;
    } else if (!strcmp(key,"request")) {
        trial=val==3?0:val-4;
        if ((trial==13 && qualified!=12 && qualified!=13) || (trial==12 && qualified!=11) || !in || (val!=3 && (val<5 || val>(lab?20:7) || profile!=2)) ||
            (interval!=10 && (!verified || (trial && qualified!=trial)))) {errno=EINVAL; return -1;}
        tries=!unlink("/tmp/cf-reprobe")?2:1;
        block=0;
        if (trial>=8 && !unlink("/tmp/ram-fault")) {
            block=30; verified=0; errno=EIO; return -1;
        }
        if (!unlink("/tmp/cf-held")) {
            block=20; tries=0; verified=0; interval=10; errno=EBUSY; return -1;
        }
        if (!unlink("/tmp/cf-init")) {
            block=16; tries=3; verified=0; interval=10; errno=EIO; return -1;
        }
        low=interval>10 && !unlink("/tmp/night-low");
        if (!unlink("/tmp/energy-cap")) cap=900;
        early=!unlink("/tmp/energy-stop");
        cycles++; verified=1; elapsed=cap && interval>cap?cap:interval;
        if (interval==3600 && !unlink("/tmp/night-limit")) elapsed=900;
        if (early) elapsed=4;
        if (trial) qualified=early?0:trial;
        if (!unlink("/tmp/cf-retry")) errors++;
        if (!unlink("/tmp/cf-lost")) lost++;
        if (!unlink("/tmp/cf-rescue")) rescued++;
        slow=!unlink("/tmp/cf-slow");
    } else if (!strcmp(key,"cycles")) v=cycles;
    else if (!strcmp(key,"last_profile")) v=profile;
    else if (!strcmp(key,"elapsed")) v=elapsed;
    else if (!strcmp(key,"armed_seconds")) v=early?interval:elapsed;
    else if (!strcmp(key,"preflight_pct")) v=cycles?93:-1;
    else if (!strcmp(key,"resume_pct")) v=cycles?88:-1;
    else if (!strcmp(key,"verified")) v=verified;
    else if (!strcmp(key,"resumed")) v=block!=20;
    else if (!strcmp(key,"cf_ready")) v=1;
    else if (!strcmp(key,"cf_ms")) v=slow?2500:14;
    else if (!strcmp(key,"str_cf_errors")) v=errors;
    else if (!strcmp(key,"str_cf_lost")) v=lost;
    else if (!strcmp(key,"wake")) v=early?1:0x80000000U;
    else if (!strcmp(key,"preflight_adc")) v=210;
    else if (!strcmp(key,"resume_adc")) v=low?194:208;
    if (out) memcpy(out,&v,sizeof(v));
    return 0;
}
