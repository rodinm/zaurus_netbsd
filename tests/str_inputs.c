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
    if (!strcmp(key,"hw.str.button")) v=read_int("/tmp/test-key");
    else if (!strcmp(key,"hw.str.power")) {
        snprintf(out,*n," gate=%d",read_int("/tmp/test-ac"));
        return 0;
    } else if (!strcmp(key,"hw.str.interval")) {
        v=seconds;
        if (in) seconds=*(const int *)in;
    } else if (!strcmp(key,"hw.str.verified")) v=1;
    else if (!strcmp(key,"hw.str.elapsed")) v=seconds;
    else if (!strcmp(key,"hw.str.wake")) v=unlink("/tmp/test-rtc")==0 ? 0x80000000U : 1;
    else return __real_sysctlbyname(key,out,n,in,size);
    if (out) memcpy(out,&v,sizeof(v));
    return 0;
}
