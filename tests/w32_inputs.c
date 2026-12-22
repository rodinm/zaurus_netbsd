/* QEMU-only register model. Execution, X11, updates and files use NetBSD. */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <string.h>
#include <unistd.h>
int __real_sysctlbyname(const char *,void *,size_t *,const void *,size_t);
int __wrap_sysctlbyname(const char *name,void *out,size_t *n,const void *in,size_t len)
{
    static int step;
    if(strncmp(name,"hw.str.",7)) return __real_sysctlbyname(name,out,n,in,len);
    const char *key=name+7;
    if(!strcmp(key,"lab_request") && in) {
        if(*(const int*)in!=step+1 || step>=52) return -1;
        step++;
        return 0;
    }
    if(!strcmp(key,"power")) {
        if(!out || *n<9) return -1;
        strcpy(out,"x gate=0");
        return 0;
    }
    int v=0;
    if(!strcmp(key,"lab_version")) v=32;
    else if(!strcmp(key,"profile") || !strcmp(key,"tg_step")) v=2;
    else if(!strcmp(key,"cf_mode")) v=1;
    else if(!strcmp(key,"w28_done")) v=step;
    else if(!strcmp(key,"trial")) v=step<3?11:step==3?12:13;
    else if(!strcmp(key,"w29_stage")) v=8;
    else if(!strcmp(key,"freq_before") || !strcmp(key,"freq_after")) v=228;
    else if(!strcmp(key,"preflight_adc")) v=215;
    else if(!strcmp(key,"resume_adc")) v=214;
    else if(!strcmp(key,"elapsed") || !strcmp(key,"armed_seconds")) v=step<2?0:step<5?10:600;
    else if(!strcmp(key,"wake")) v=step>1?0x80000000U:0;
    else if(!strcmp(key,"resumed") || !strcmp(key,"cf_ready")) v=step>1;
    else if(!strcmp(key,"cf_cpr") || !strcmp(key,"cpr_after")) v=0x80c2;
    else if(!strcmp(key,"w24_cpr")) v=step>=4?0x8040:0x80c2;
    else if(!strcmp(key,"sleep_pcfr")) v=step>=4?1:7;
    else if(!strcmp(key,"w31_cut") || !strcmp(key,"w24_ready")) v=step>=4;
    else if(!strcmp(key,"str_cf_lost") && step==4) v=!access("/exchange/w32.fault",F_OK);
    if(out) memcpy(out,&v,sizeof(v));
    return 0;
}
