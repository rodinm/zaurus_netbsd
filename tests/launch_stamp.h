#include <time.h>
#include <stdio.h>
static void stamp(const char *name) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    FILE *out=fopen("/tmp/launch.log","a");
    if (out) {
        fprintf(out,"%s %lld\n",name,(long long)ts.tv_sec*1000+ts.tv_nsec/1000000);
        fclose(out);
    }
}
