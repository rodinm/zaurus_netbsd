/* SPDX-License-Identifier: GPL-2.0-only */
/* Freestanding ARM EABI PID 1. No dynamic loader, shell or disk root. */
typedef unsigned long word;
static long call(int nr,word a,word b,word c,word d,word e) {
    register word r0 asm("r0")=a,r1 asm("r1")=b,r2 asm("r2")=c;
    register word r3 asm("r3")=d,r4 asm("r4")=e,r7 asm("r7")=nr;
    asm volatile("svc 0":"+r"(r0):"r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r7):"memory","cc");
    return r0;
}
static int open(const char *p,int mode) { return call(5,(word)p,mode,0,0,0); }
static void close(int f) { call(6,f,0,0,0,0); }
static void wait(int sec) { long ts[]={sec,0};call(162,(word)ts,0,0,0,0); }
static int serial=-1;
static void say(const char *s) {
    int n=0;
    while(s[n]) n++;
    call(4,1,(word)s,n,0,0);
    if(serial>=0) call(4,serial,(word)s,n,0,0);
}
static char buf[1024];
static int status(void) {
    int fd=open("/sys/kernel/l1",0);
    int n=call(3,fd,(word)buf,sizeof(buf)-1,0,0);
    close(fd);
    if(n<=0) { buf[0]=0; return 0; }
    buf[n]=0;
    return buf[0];
}
/* The card is the only possible disk (no MMC, MTD or USB). Never mount
 * its NetBSD partition. Each checkpoint is closed and unmounted before STR. */
static int spitz,storage_failed;
#ifdef L2
#include "l2_plan.h"
#define LAB "L2"
#define FILE_ID "l2"
#define RESULT "L2 DONE 13/13"
#define L2_LABEL(n,s) "BEGIN " #n "/13 " #s "s\n",
static const char *const steps[]={ L2_PLAN(L2_LABEL) };
#else
#define LAB "L1"
#define FILE_ID "l1"
#define RESULT "L1 DONE 4/4"
static const char *const steps[]={"BEGIN 1/4 10s\n","BEGIN 2/4 600s\n",
    "BEGIN 3/4 600s\n","BEGIN 4/4 600s\n"};
#endif
static const char logfile[]="/cf/logs/" FILE_ID ".log";
static int emit(int fd,const char *p) {
    int n=0;
    while(p[n]) n++;
    return call(4,fd,(word)p,n,0,0)==n;
}
static int checkpoint(const char *label,const char *body) {
    if(storage_failed) return 0;
    storage_failed=1;
    int mounted=0;
    for(int i=0;i<20;i++) {
        /* synchronous, nosuid, nodev, noexec */
        if(!call(21,(word)"/dev/sda1",(word)"/cf",(word)"vfat",30,0)) {
            mounted=1;
            break;
        }
        wait(1);
    }
    if(!mounted) { say("STOP: cannot mount CF FAT sda1\n"); return 0; }
    int ok=0;
    int marker=open(spitz?"/cf/zboot":"/cf/" FILE_ID ".ran",0);
    if(marker>=0) {
        close(marker);
        int fd=call(5,(word)logfile,1|64|1024,0600,0,0);
        if(fd>=0) {
            ok=emit(fd,label) && emit(fd,body) && !call(118,fd,0,0,0,0);
            if(call(6,fd,0,0,0,0)) ok=0;
        }
    }
    if(call(52,(word)"/cf",0,0,0,0)) ok=0;
    if(!ok) { say("STOP: check CF marker, logs and free space\n"); return 0; }
    storage_failed=0;
    return 1;
}
static void diagnostics(void) {
    static char ring[16384];
    int n=call(103,3,(word)ring,sizeof(ring)-1,0,0);
    if(n>0) {
        ring[n]=0;
        checkpoint("\nLinux kernel messages\n",ring);
    }
}
static int run(void) {
    if(call(21,(word)"sysfs",(word)"/sys",(word)"sysfs",0,0)) return 0;
    spitz=status()=='S';
    int fb=open("/sys/class/graphics/fb0/name",0);
    if(!spitz && fb<0) say("No framebuffer. Leave cards in place.\n");
    else close(fb);

    if(call(21,(word)"devtmpfs",(word)"/dev",(word)"devtmpfs",0,0)) {
        say("devtmpfs failed\n");
        return 0;
    }
    if(!checkpoint("\nLinux " LAB " CF AUTO / RAM\n",buf)) return 0;
    if(spitz) {
#ifdef L2
        /* The emulator cannot enter Husky sleep. Exercise every mount,
         * append, fsync and unmount using the same interval plan. */
        for(unsigned i=0;i<L2_STEPS;i++) {
            if(!checkpoint(steps[i],"") || !checkpoint("SPITZ simulated resume\n","")) return 0;
            say(steps[i]);
        }
#endif
        if(!checkpoint("SPITZ FAT PASS\n","")) return 0;
        say("reTTYx " LAB " SPITZ RAM BOOT PASS / FAT checkpoints\n");
        return 2;
    }
    diagnostics();
    if(storage_failed) return 0;
    if(fb<0) { checkpoint("STOP no framebuffer\n",""); return 0; }
    int ready=0;
    for(int i=0;i<60 && ready<3;i++) {
        wait(1);
        int r=status();
        ready=r=='R'?ready+1:0;
        if(!ready && !(i&7)) say(buf);
    }
    if(ready!=3) { checkpoint("STOP inputs\n",buf); return 0; }
    for(unsigned i=0;i<sizeof(steps)/sizeof(steps[0]);i++) {
        say(steps[i]);
        if(!checkpoint(steps[i],"")) return 0;
        int fd=open("/sys/kernel/l1",1);
        int ok=fd>=0 && call(4,fd,(word)"run",3,0,0)==3;
        if(fd>=0) close(fd);
        int r=status();
        say(buf);
        if(!checkpoint(ok && r=='R'?"RESUME\n":"STOP suspend\n",buf)) return 0;
        if(!ok || r!='R') return 0;
    }
    return checkpoint(RESULT "\n","");
}
void _start(void) {
    serial=open("/dev/ttyS0",1);
    say("\nreTTYx Z860 / Linux " LAB " CF AUTO / KEEP CF INSERTED\n");
    say("No SD, AC or remote. Keep lid open.\n");
    int ok=run();
    if(!ok && !storage_failed) diagnostics();
    if(ok!=2) say(ok?RESULT " saved logs/" FILE_ID ".log\n":LAB " STOP\n");
    say(ok?"Power off in 20 s\n":"Photo now. Power off in 90 s\n");
    wait(ok?20:90);
    call(88,0xfee1dead,672274793,0x4321fedc,0,0);
    for(;;) wait(60);
}
