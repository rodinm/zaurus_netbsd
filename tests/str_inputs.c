/* Test executable only. Spitz supplies real STR request/result/cycles.
 * Model the Boxer input lines and RTC using files in the guest's tmpfs. */
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <unistd.h>
extern int __real_sysctlbyname(const char *, void *, size_t *, const void *, size_t);
static int read_int(const char *name) {
    int v=0;
    FILE *f=fopen(name,"r");
    if (f) { if (fscanf(f,"%d",&v)!=1) v=0; fclose(f); }
    return v;
}
int __wrap_sysctlbyname(const char *key,void *out,size_t *n,const void *in,size_t size)
{
    static int seconds=10;
    int v=0;
#ifdef W33_TEST
    if (!strcmp(key,"hw.str.auto_request") && in) {
        seconds=*(const int *)in;
        int mode=3;
        return __real_sysctlbyname("hw.str.request",NULL,NULL,&mode,sizeof(mode));
    }
    if (!strcmp(key,"hw.str.lab_version")) v=33;
    else if (!strcmp(key,"hw.zkbd.reopens")) v=read_int("/tmp/test-reopens");
    else if (!strcmp(key,"hw.str.cf_ready")) v=1;
    else if (!strcmp(key,"hw.str.deep_verified")) v=seconds==600 || !access("/tmp/rtc-ok",F_OK);
    else if (!strcmp(key,"hw.str.str_cf_errors") || !strcmp(key,"hw.str.str_cf_lost")) v=0;
    else if (!strcmp(key,"hw.str.wake")) {
        if (!unlink("/tmp/test-rtc")) {
            FILE *f=fopen("/tmp/rtc-ok","w");
            if (f) fclose(f);
            v=0x80000000U;
        } else v=1;
    }
    else
#endif
#ifdef W21_TEST
    static int armed;
#if W21_TEST == 33
    if (!strcmp(key,"hw.str.auto_request") && in) {
        armed=*(const int *)in;
        int mode=3;
        return __real_sysctlbyname("hw.str.request",NULL,NULL,&mode,sizeof(mode));
    }
    if (!strcmp(key,"hw.str.deep_verified")) v=armed>0;
    else if (!strcmp(key,"hw.str.cf_ready")) v=1;
    else if (!strcmp(key,"hw.str.str_cf_errors") || !strcmp(key,"hw.str.str_cf_lost")) v=0;
    else
#endif
    if (!strcmp(key,"hw.str.lab_request") && in) {
        armed=*(const int *)in-10000;
        int mode=3;
        return __real_sysctlbyname("hw.str.request",NULL,NULL,&mode,sizeof(mode));
    }
    else if (!strcmp(key,"hw.str.lab_version")) v=W21_TEST;
    else if (!strcmp(key,"hw.str.profile")) v=2;
    else if (!strcmp(key,"hw.str.cf_mode")) v=1;
    else if (!strcmp(key,"hw.str.trial_ok")) v=armed?10:0;
    else if (!strcmp(key,"hw.str.vram_errors")) v=0;
    else if (!strcmp(key,"hw.str.armed_seconds") || !strcmp(key,"hw.str.elapsed")) v=armed;
    else if (!strcmp(key,"hw.str.wake")) v=0x80000000U;
    else
#endif
    if (!strcmp(key,"hw.str.button")) v=read_int("/tmp/test-key");
    else if (!strcmp(key,"hw.str.power")) {
        snprintf(out,*n," gate=%d",read_int("/tmp/test-ac"));
        return 0;
    } else if (!strcmp(key,"hw.str.interval")) {
        v=seconds;
        if (in) seconds=*(const int *)in;
    } else if (!strcmp(key,"hw.str.verified")) v=1;
    else if (!strcmp(key,"hw.str.resume_adc")) v=210;
    else if (!strcmp(key,"hw.str.armed_seconds")) v=seconds;
    else if (!strcmp(key,"hw.str.elapsed")) v=seconds;
    else if (!strcmp(key,"hw.str.wake")) v=unlink("/tmp/test-rtc")==0 ? 0x80000000U : 1;
    else return __real_sysctlbyname(key,out,n,in,size);
    if (out) memcpy(out,&v,sizeof(v));
    return 0;
}
