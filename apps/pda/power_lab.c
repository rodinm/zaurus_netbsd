/* W22 Power Lab. All suspend requests use the normal kernel interlocks. */
#include <sys/types.h>
#include <dev/apm/apmbios.h>
#include <dev/apm/apmio.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/file.h>
#include <sys/audioio.h>
#include <dev/wscons/wsconsio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <poll.h>
#include <X11/keysym.h>
#include "ui.h"
#include "position.h"
#include "panel_stage.h"
#include "../pda_idle/sleep_policy.h"

#define HISTORY "/exchange/logs/powerlab.csv"
static Display *d;
static Window win;
static XImage *img;
static int lab_seconds, w16, w17, w18, w181, w19, w20, w21, w22, w23, w231, panel_ready, panel_choice;
static int profile, confirm, page, has_energy, has_trial, trial;
static const char *trials[]={"D  Normal","D  W100","D  CF sleep","D  Audio","   PXA clocks","   W100 dynamic","   Combined","   UART SSP MMC","   VRAM","   VRAM + PLL","   PXA + VRAM","   Panel","   Panel + VRAM + PLL","   PXA + LCD + VRAM + PLL","   Remote","   Keys","   Remote + Keys"};
static const char *trial_info[]={"Standard Deep Sleep","Pause display fetch. Keep VRAM powered.",
    "ATA standby after flush. Root CF stays powered.","Gate speaker and mic bias on SCOOP outputs."};
static char status[76]="Open lid  /  Disconnect AC  /  Stop music and transfers";
static char detail[76]="Power wakes early and stops a test";
static const char *profiles[]={"A  Baseline","B  Oscillator","C  Deep"};
static const char *tests[]={"1   Quick Sleep","2   Battery","3   Extended"};
static const int duration[]={10,1200,3600};

static int get(const char *name) {
    int v;
    size_t n=sizeof(v);
    return sysctlbyname(name,&v,&n,NULL,0)==0 ? v : -1;
}
#define STR(k) get("hw.str." k)
static int put(const char *name,int value) {
    return sysctlbyname(name,NULL,NULL,&value,sizeof(value));
}
#define PANEL_PASS "/var/run/pda-panel-pass"
static int panel_pass(void) {
    int pass=0;
    FILE *f=fopen(PANEL_PASS,"r");
    if (!f) return 0;
    if (fscanf(f,"%d",&pass)!=1) pass=0;
    fclose(f);
    return pass;
}
static int panel_check(int pass) {
    return panel_qualified(pass,STR("attempts"),STR("trial"),STR("trial_ok"),STR("tg_step"));
}
static int panel_attempt;

struct reading {
    int seconds, armed, adc0, adc1, pct0, pct1;
    unsigned wake;
};
struct stage {
    struct reading readings[12];
    int n, seconds, cf, io, block, retries, lost, assisted, reprobes;
    const char *result;
};
static struct stage report[3];
static char report_path[64], headline[72], estimate[72];
static const char *stage_name[]={"Quick Sleep","Battery","Extended"};

static void report_view(void) {
    char row[82];
    draw_string(20,153,headline,UI_MINT,1);
    draw_string(20,187,"Stage          Sleep    Runs   Battery       Result",UI_MUTED,1);
    for (int i=0;i<3;i++) {
        struct stage *s=&report[i];
        char pct[22]="--";
        if (s->n) snprintf(pct,sizeof(pct),"%d%% -> %d%%",s->readings[0].pct0,s->readings[s->n-1].pct1);
        snprintf(row,sizeof(row),"%-13s %4ds     %2d    %-13s %s",stage_name[i],
            s->seconds,s->n,pct,s->result?s->result:"Skipped");
        draw_string(20,215+32*i,row,UI_TEXT,1);
    }
    draw_string(20,322,estimate,UI_ACCENT,1);
    draw_string(20,355,detail,UI_TEXT,1);
    draw_string(20,388,"4  Back to menu    /    Q  Close",UI_MUTED,1);
}

static void history(void) {
    FILE *f=fopen(HISTORY,"r");
    char lines[8][256]={{0}};
    int n=0;
    if (f) {
        char row[256];
        while (fgets(row,sizeof(row),f)) {
            row[strcspn(row,"\r\n")]=0;
            if (*row>='0' && *row<='9') strcpy(lines[n++%8],row);
        }
        fclose(f);
    }
    draw_string(24,148,"Profile  Test  CF    Count   Result          Init   I/O   Block",UI_MINT,1);
    if (!n) draw_string(24,200,"No results saved on CF",UI_MUTED,1);
    for (int i=0;i<n && i<8;i++) {
        char *row=lines[(n-1-i)%8], label[96], result[24], prof;
        int test,count,init=0,io=0,mode=-1,block=0;
        int fields=sscanf(row,"%*d,%c,%d,%d,%*d,%*d,%*d,%23[^,],%d,%d,%*d,%*d,%d,%*d,%*d,%*d,%*d,%d",
            &prof,&test,&count,result,&init,&io,&mode,&block);
        if (fields<4) continue;
        snprintf(label,sizeof(label),"   %c      %d    %-4s   %2d     %-14s  %4d  %4d    %2d",
            prof,test,mode==1?"Auto":mode==2?"Poll":mode==0?"IRQ":"-",count,result,init,io,block);
        draw_string(24,178+i*25,label,UI_TEXT,1);
    }
    draw_string(24,390,"5 = awake comparison   6 = sleep comparison   times in ms",UI_MUTED,1);
}
static int night32;
static void show(void) {
    char s[90];
    int mode=STR("cf_mode");
    fill_rect(0,0,640,480,UI_BG);
    if (night32) {
        ui_header("POWER LAB   /   W32");
        draw_string(24,90,"Overnight sleep",UI_TEXT,2);
        draw_string(24,160,"8 hours    /    48 x 10 min    /    CF root",UI_MUTED,1);
        draw_string(24,220,status,UI_MINT,1);
        draw_string(24,262,detail,UI_TEXT,1);
        draw_string(24,350,"Keep CF inserted and lid open. Leave SD out.",UI_ACCENT,1);
        draw_string(24,389,"Logs on CF   /   logs/w32.log",UI_MUTED,1);
        XPutImage(d,win,DefaultGC(d,DefaultScreen(d)),img,0,0,0,0,640,480);
        XSync(d,False);
        return;
    }
    ui_header(w231?"POWER LAB   /   W23.1":w23?"POWER LAB   /   W23":w22?"POWER LAB   /   W22.2":w21?"POWER LAB   /   W21":w20?"POWER LAB   /   W20":w19?"POWER LAB   /   W19":w181?"POWER LAB   /   W18.1":w18?"POWER LAB   /   W18":w17?"POWER LAB   /   W17":w16?"POWER LAB   /   W16":has_trial?"POWER LAB   /   W15":has_energy?"POWER LAB   /   W14":STR("cf_pre_ticks")>=0?"POWER LAB   /   W13 CF":STR("cf_tries")>=0?"POWER LAB   /   W12 CF":mode>=0?"POWER LAB   /   W11 CF":STR("cf_ready")>=0?"POWER LAB   /   W10 CF RECOVERY":"POWER LAB   /   SUSPEND TO RAM");
    window_buttons(WIN_WIDTH);
    for (int i=0;i<3;i++) ui_button(12+206*i,56,204,60,profiles[i],profile==i);
    if (!page && w22) {
        ui_button(16,116,92,33,"9 Full",confirm==6);
        ui_button(110,116,98,33,"S Scan",confirm==8);
        ui_button(210,116,84,33,"N 8h",confirm==9);
        ui_button(296,116,122,33,"P 1/2 LCD",confirm==10 && panel_choice==11);
    } else if (!page && w16) {
        ui_button(16,116,132,33,"9 Full",confirm==6);
        ui_button(150,116,132,33,"S Scan",confirm==8);
        ui_button(284,116,132,33,w20?"N 8h":"N Night",confirm==9);
    } else if (!page && has_energy)
        ui_button(16,116,400,33,"9  Full test   /   82 min",confirm==6);
    else draw_string(24,119,profile<0?"W9 required for tests and switching profiles":
        profile==0?"Original clock policy  /  Codec standby":
        profile==1?"13 MHz oscillator off  /  Codec standby":"13 MHz oscillator off  /  Codec power down",UI_MUTED,1);
    if (!page && STR("cf_tries")>=0)
        ui_button(422,116,w22?86:202,33,w22?"8 CF":"8  Auto vs Poll",confirm==5);
    if (!page && w22)
        ui_button(510,116,116,33,"V 2/2 PLL",panel_ready || (confirm==10 && panel_choice==12));
    if (page==9) report_view();
    else if (page==5) history();
    else if (page==4) {
        const char *keys[]={"hw.zapm.battery","hw.str.preflight_adc","hw.str.resume_adc",
            "hw.str.armed_seconds","hw.str.elapsed","hw.str.cycles","hw.str.blocked",
            "hw.str.sleep_cken","hw.str.sleep_pcfr","hw.str.cf_cpr","hw.str.wake"};
        for (unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++) {
            int v=get(keys[i]);
            snprintf(s,sizeof(s),i<7?"%-20s %d":"%-20s 0x%08x",keys[i],v);
            draw_string(22+310*(i/6),160+32*(i%6),s,UI_TEXT,1);
        }
        snprintf(s,sizeof(s),"Checks %d   Recovered %d   Polled %d   Alt %d",
            STR("cf_checks"),STR("cf_rescued"),STR("cf_polled"),STR("cf_alt"));
        draw_string(22,370,mode>=0?s:"-1 = unavailable   /   4 menu",UI_MUTED,1);
        if (STR("cf_tries")>=0) {
            snprintf(s,sizeof(s),"Tries %d   First %d   Status %x   ID %d   Failures %d",
                STR("cf_tries"),STR("cf_first"),STR("cf_status"),STR("cf_ident"),STR("cf_failures"));
            draw_string(22,394,s,UI_MUTED,1);
        }
    } else {
        for (int i=0;i<3;i++) {
            int y=150+i*56;
            fill_rect(16,y,608,50,confirm==i+1?UI_FOCUS:UI_PANEL);
            if (confirm==i+1) draw_rect(16,y,608,50,2,UI_MINT);
            draw_string(32,y+10,tests[i],UI_TEXT,2);
            draw_string(378,y+17,i==0?"10 x 10 s   CF + audio":i==1?"20 min   ADC comparison":"60 min   ADC comparison",UI_MINT,1);
        }
        if (has_trial) {
            ui_button(16,315,138,41,"7  CF awake",confirm==4);
            ui_button(158,315,132,41,mode==1?"M  Auto":mode==2?"M  Poll":"M  IRQ",0);
            ui_button(294,315,170,41,trials[trial],trial!=0);
            ui_button(468,315,156,41,w20?(access(STANDARD_LID,F_OK)==0?"L Lid Normal":"L Lid PXA+"):"0  Off ref",confirm==7);
        } else if (mode>=0 && mode<=2) {
            ui_button(16,315,300,41,"7  CF test  /  awake",confirm==4);
            ui_button(320,315,304,41,mode==1?"M  CF Auto":mode==2?"M  CF Poll":"M  CF IRQ",0);
        } else {
            snprintf(s,sizeof(s),"ADC %d     Cycles %d     Last sleep %d s     Blocker %d",
                get("hw.zapm.battery"),STR("cycles"),STR("elapsed"),STR("blocked"));
            draw_string(24,328,s,UI_MUTED,1);
        }
        draw_string(24,360,confirm?"Start?   Y  Run     N  Cancel":status,UI_ACCENT,1);
        draw_string(24,386,confirm==10?(panel_choice==12?"Panel + VRAM + PLL 10s. Only if image looks OK.":"Panel rails 10s. Save work. Keep lid open."):w20 && confirm==9?"8h  PXA+VRAM  Battery only  Auto power off":w18 && confirm==8?"41 min   VRAM + PLL   Keep lid open":w18 && confirm==9?"2h   VRAM + PLL   Auto power off":confirm==8?"41 min   C + Auto   Includes CF standby":confirm==9?"2h   C + Auto   Includes CF standby and power off":confirm==7?"Save battery sample only. Shutdown is manual.":confirm && trial?trial_info[trial]:confirm==6?"Unplug AC. Keep open. Power stops the series.":confirm==5?"Unplug AC. Each mode: awake + 3 sleeps of 10 s":confirm?"Save your work first. Keep the lid open.":detail,UI_TEXT,1);
    }
    ui_footer(425);
    ui_button(8,426,200,52,page?"4  Menu":"4  Hardware",0);
    ui_button(212,426,202,52,"5  Results",0);
    ui_button(418,426,214,52,confirm?"Y  Start":"6  Battery",confirm!=0);
    XPutImage(d,win,DefaultGC(d,DefaultScreen(d)),img,0,0,0,0,640,480);
    XSync(d,False);
}

/* Exercise the root filesystem without overwriting an existing file. */
static int cf_ok(int seq) {
    char path[]="/var/tmp/lab.XXXXXX";
    static unsigned char data[16384],buf[16384];
    size_t len=seq%3==0?512:seq%3==1?2048:sizeof(data);
    for (size_t i=0;i<len;i++) data[i]=(unsigned char)(seq*17+i+i/512);
    int f=mkstemp(path);
    if (f<0) return 0;
    int ok=write(f,data,len)==(ssize_t)len && fsync(f)==0;
    if (close(f)) ok=0;
    f=open(path,O_RDONLY);
    ok=ok && f>=0 && read(f,buf,len)==(ssize_t)len && !memcmp(buf,data,len);
    if (f>=0) close(f);
    return unlink(path)==0 && ok;
}
static int audio_ok(void) {
    int fd=open("/dev/audio",O_WRONLY|O_NONBLOCK);
    if (fd<0) return 0;
    audio_info_t a;
    AUDIO_INITINFO(&a);
    a.play.sample_rate=22050; a.play.channels=1;
    a.play.precision=16; a.play.encoding=AUDIO_ENCODING_SLINEAR_LE;
    static short silence[4096];
    int ok=0;
    if (!ioctl(fd,AUDIO_SETINFO,&a) && !ioctl(fd,AUDIO_GETBUFINFO,&a)) {
        unsigned before=a.play.samples;
        if (write(fd,silence,sizeof(silence))>0)
            for (int i=0;i<30;i++) {
                usleep(50000);
                if (!ioctl(fd,AUDIO_GETBUFINFO,&a) && a.play.samples!=before) { ok=1; break; }
            }
    }
    ioctl(fd,AUDIO_FLUSH,NULL);
    close(fd);
    return ok;
}
static int light(int fd,int on) {
    struct wsdisplay_param p={.param=WSDISPLAYIO_PARAM_BACKLIGHT,.curval=on};
    return ioctl(fd,WSDISPLAYIO_SETPARAM,&p);
}
static int input_clear(void) {
    char map[32],zero[32]={0};
    Window root,child,focus;
    int x,y,a,b,revert;
    unsigned mask;
    XGetInputFocus(d,&focus,&revert);
    XQueryKeymap(d,map);
    return focus==win && !memcmp(map,zero,32) && read_position()!=POS_CLOSED &&
        XQueryPointer(d,win,&root,&child,&x,&y,&a,&b,&mask) && !(mask&Button1Mask);
}
static long long ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (long long)t.tv_sec*1000+t.tv_nsec/1000000;
}
/* Capture every wake in memory. Do not add a FAT write between cycles. */
struct queue_sample {
    int attempt, resumed, block;
    int pre, pk, pl, pf, post, sk, sl, sf;
    int probe, graph, quiet, restored, standby, pins, masked, direction, gpio[3];
};
static const char *operation(int k) {
    static const char *names[]={"idle","read","write","cmd","held","Qread","Qwrite","Qcmd"};
    return k>=0 && k<8 ? names[k] : "?";
}
static int cancelled(void);
static const char *run(int test,int compare,struct stage *stage) {
    struct queue_sample samples[12];
    int count=0;
    static const char *causes[]={"CF CTRL","CF OPTION","CF CONFIG","CF BUS","CF ACTIVE",
        "CF NOT READY","CF CMD BUSY","CF IDENTIFY","CF MODEL","CF PRE BUSY"};
    int remaining=lab_seconds?lab_seconds:test==3?0:duration[test], reprobes=0;
    int probe=compare || test==3 ? 0 : trial;
    int awake=test==3, mode=STR("cf_mode"), checks=STR("cf_checks");
    int rescued=STR("cf_rescued"), polled=STR("cf_polled");
    int errors=STR("str_cf_errors"), lost=STR("str_cf_lost");
    int monitored=STR("cf_ready")>=0, max_resume=0, max_io=0;

    int old=STR("interval"), want=lab_seconds?1:awake?12:compare?3:test?1:10, done=0, total=0, first=-1,last=-1;
    int fd=awake?-1:open("/dev/ttyE0",O_RDWR);
    const char *result="BLOCKED";
    int reason=0;
    if (probe && profile!=2) { result="SELECT C"; goto finish; }
    if ((!awake && (fd<0 || old<10)) || profile<0 || profile>2) goto finish;
    if (system("/usr/bin/pgrep -x '(.*/)?(pda_player|pda-unpack|tar|pax|dd|cp|mv|fsck|shutdown)' >/dev/null; test $? -eq 1")!=0) {
        result="BUSY"; goto finish;
    }
    if (awake) {
        if (mode<0 || errors<0 || lost<0) goto finish;
        first=last=get("hw.zapm.battery");
    }
    while (done<want) {
        if (awake) {
            snprintf(status,sizeof(status),"CF awake   %d / %d   Peak %d ms",done+1,want,max_io);
            XResetScreenSaver(d);
        } else {
            int warm=!lab_seconds && test && (STR("verified")!=1 || (probe && STR("trial_ok")!=probe));
            int seconds=warm?10:(lab_seconds || test)?remaining:duration[test], before=STR("cycles");
            snprintf(status,sizeof(status),"%s   %d / %d    %ds",warm?"RTC check":tests[test],done+1,want,seconds);
            if (lab_seconds) snprintf(status,sizeof(status),"%s   %ds",trials[probe]+3,seconds);
            else snprintf(detail,sizeof(detail),"CF peak %d ms   I/O peak %d ms   Power stops test",max_resume,max_io);
            show();
            usleep(800000);
            if (!input_clear()) { result="INPUT OR LID"; break; }
            if (before<0 || STR("profile")!=profile) { result="PROFILE"; break; }
            if (lab_seconds && cancelled()) { result="CANCELLED"; break; }
            if (!lab_seconds && put("hw.str.interval",seconds)) break;
            XResetScreenSaver(d); XSync(d,False);
            if (light(fd,0)) { result="DISPLAY"; break; }
            int failed=lab_seconds?put("hw.str.lab_request",probe>=14?(40+probe)*1000+seconds:probe==13?30000+seconds:probe>=11?20000+probe:probe==10?10000+seconds:seconds*10+probe):put("hw.str.request",probe?probe+4:3);
            light(fd,1);
            XResetScreenSaver(d); XSync(d,False);
            reason=STR("blocked");
            if (STR("cf_pre_ticks")>=0 && count<12 && (STR("resumed")==1 || reason>=11))
                samples[count++]=(struct queue_sample){
                    STR("attempts"),STR("resumed"),reason,
                    STR("cf_pre_ticks"),STR("cf_pre_kind"),STR("cf_pre_left"),STR("cf_pre_flags"),
                    STR("cf_post_ticks"),STR("cf_post_kind"),STR("cf_post_left"),STR("cf_post_flags"),
                    STR("trial"),STR("panel_before"),STR("panel_sleep"),STR("panel_after"),
                    STR("str_cf_result"),STR("scoop_before"),STR("scoop_sleep"),STR("scoop_dir"),
                    {STR("gpio0_sleep"),STR("gpio1_sleep"),STR("gpio2_sleep")}};
            int recovery=STR("cf_ms");
            if (STR("cf_tries")>1) reprobes++;
            if (recovery>max_resume) max_resume=recovery;
            if (failed || STR("result")!=0 || STR("cycles")!=before+1 ||
                STR("resumed")!=1 || STR("frozen")!=0 || STR("last_profile")!=profile) {
                if (reason==31 || reason==32) { result="BOARD VERIFY"; break; }
                if (reason==27) { result="W100 CONFIG"; break; }
                if (reason==28) { result="PLL CHECK"; break; }
                if (reason==29) { result="RAM CLOCK"; break; }
                if (reason==30) { result="VRAM VERIFY"; break; }
                if (reason==24) { result="SCLK"; break; }
                if (reason==25) { result="CKEN"; break; }
                if (reason==26) { result="CF POWER"; break; }
                if (reason==23 || (w20 && reason==6)) { result="LOW BATTERY"; break; }
                if (reason==21) { result="W100 CTRL"; break; }
                if (reason==22) { result="CF STANDBY"; break; }
                result=reason>=11 && reason<=20?(STR("cf_tries")<0?"CF INIT FAIL":causes[reason-11]):"STR FAIL"; break;
            }
            if (probe && (STR("trial")!=probe || ((probe==2 || probe==6) && STR("str_cf_result")!=0))) {
                result="MODE FAIL"; break;
            }
            int elapsed=STR("elapsed"),armed=STR("armed_seconds");
            if (stage && !warm) {
                int p0=STR("preflight_pct"), p1=STR("resume_pct");
                if (stage->n>=12 || elapsed<0 || armed<10 || armed>seconds ||
                    p0<0 || p0>100 || p1<0 || p1>100) { result="SAMPLE FAIL"; break; }
                stage->readings[stage->n++]=(struct reading){elapsed,armed,STR("preflight_adc"),
                    STR("resume_adc"),p0,p1,(unsigned)STR("wake")};
                stage->seconds+=elapsed;
            }
            if (!warm) {
                if (!done) first=STR("preflight_adc");
                last=STR("resume_adc");
                total+=elapsed;
            }
            if ((unsigned)STR("wake")!=0x80000000U || elapsed<armed) { result="STOPPED"; break; }
            if (armed!=seconds && !(w20 && lab_seconds && probe==10)) {
                if (!test || warm || (armed!=900 && armed!=1800) ||
                    seconds-armed<10 || want>=4) { result="RTC LIMITED"; break; }
                remaining-=armed;
                want++;
            }
            if (monitored && (STR("cf_ready")!=1 || recovery<0)) {
                result="CF INIT FAIL"; break;
            }
            if (monitored && (errors<0 || lost<0 || STR("str_cf_errors")!=errors ||
                              STR("str_cf_lost")!=lost)) { result="CF RETRY"; break; }
            if (recovery>=2000) { result="CF SLOW"; break; }
            if (warm) {
                if (STR("verified")!=1 || (probe && STR("trial_ok")!=probe)) { result="RTC FAIL"; break; }
                continue;
            }
            snprintf(status,sizeof(status),"Wake %d / %d    Checking CF    Recovery %d ms",done+1,want,recovery);
        }
        strcpy(detail,"Wait for the write to finish. Keep the card inserted.");
        show();
        long long start=ms();
        int io_ok=cf_ok(awake?done:done*3+2);
        int io=(int)(ms()-start);
        if (io>max_io) max_io=io;
        if (!io_ok) { result="CF FAIL"; break; }
        if (monitored && (STR("str_cf_errors")!=errors || STR("str_cf_lost")!=lost)) {
            result="CF RETRY"; break;
        }
        if (io>=2000) { result="CF SLOW"; break; }
        if (!test && !audio_ok()) { result="AUDIO FAIL"; break; }
        if (!awake && (first<0 || last<0)) { result="ADC FAIL"; break; }
        done++;
        if (done==want) result=monitored?"PASS":"NO CF COUNTERS";
    }
    if (!lab_seconds && !awake && (STR("verified")==1 || old==10)) put("hw.str.interval",old);
finish:
    if (fd>=0) close(fd);

    if (monitored && !strcmp(result,"PASS") &&
        (STR("str_cf_errors")!=errors || STR("str_cf_lost")!=lost)) result="CF RETRY";
    checks=STR("cf_checks")-checks;
    rescued=STR("cf_rescued")-rescued;
    polled=STR("cf_polled")-polled;
    if (!strcmp(result,"PASS") && rescued>0) result="CF RECOVERED";
    if (!strcmp(result,"PASS") && reprobes) result="CF REPROBE";
    snprintf(status,sizeof(status),"%s   %d/%d   %ds   ADC %d -> %d   Blocker %d",result,done,want,total,first,last,reason);
    if (awake) snprintf(status,sizeof(status),"CF awake   %s   %d/%d   Peak %d ms",result,done,want,max_io);
    FILE *f=fopen(HISTORY,"a");
    int saved=0;
    if (f) {
        int n=fprintf(f,"%lld,%c,%d,%d,%d,%d,%d,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",(long long)time(NULL),'A'+profile,compare?(awake?5:6):test+1,done,total,first,last,result,
            max_resume,max_io,STR("str_cf_errors")-errors,STR("str_cf_lost")-lost,
            mode,checks,rescued,polled,STR("cf_alt"),reason,reprobes,awake?0:STR("cf_tries"),
            awake?0:STR("cf_first"),awake?-1:STR("cf_status"),awake?-1:STR("cf_fixed"),awake?-1:STR("cf_ident"));
        saved=fclose(f)==0 && n>0;
    }
    snprintf(detail,sizeof(detail),"%s   CF init %d ms   I/O %d ms   Retry %d   IRQ lost %d",
        saved?"Saved":"No log",max_resume,max_io,STR("str_cf_errors")-errors,STR("str_cf_lost")-lost);
    if (!awake && STR("cf_tries")>=0)
        snprintf(detail,sizeof(detail),"%s  Init %dms  I/O %dms  Tries %d  First %d  St %x",
            saved?"Saved":"No log",max_resume,max_io,STR("cf_tries"),STR("cf_first"),STR("cf_status"));
    if (count) {
        FILE *q=fopen("/exchange/logs/cfqueue.csv","a");
        int ok=q!=NULL;
        for (int i=0;ok && i<count;i++) {
            struct queue_sample *a=&samples[i];
            ok=fprintf(q,"%lld,%d,%d,%d,%d,%d,%s,%d,%x,%d,%s,%d,%x\n",
                (long long)time(NULL),a->attempt,mode,a->resumed,a->block,
                a->pre,operation(a->pk),a->pl,a->pf,a->post,operation(a->sk),a->sl,a->sf)>0;
        }
        if (q && fclose(q)) ok=0;
        saved=saved && ok;
        if (has_trial) {
            FILE *diag=fopen("/exchange/logs/rails.csv","a");
            int good=diag!=NULL;
            for (int i=0;good && i<count;i++) {
                struct queue_sample *v=&samples[i];
                good=fprintf(diag,"%lld,%d,%d,%d,%d,%x,%x,%x,%d,%x,%x,%x,%x,%x,%x\n",
                    (long long)time(NULL),v->attempt,v->probe,v->resumed,v->block,
                    v->graph,v->quiet,v->restored,v->standby,v->pins,v->masked,v->direction,
                    v->gpio[0],v->gpio[1],v->gpio[2])>0;
            }
            if (diag && fclose(diag)) good=0;
            saved=saved && good;
        }
        struct queue_sample *a=&samples[count-1];
        snprintf(detail,sizeof(detail),"%s  Block %d  Pre %dt %s %dB  Post %dt %s %dB",
            saved?"Saved":"No log",reason,a->pre,operation(a->pk),a->pl,a->post,operation(a->sk),a->sl);
    }
    if (stage) {
        stage->cf=max_resume; stage->io=max_io; stage->block=reason;
        stage->retries=STR("str_cf_errors")-errors;
        stage->lost=STR("str_cf_lost")-lost;
        stage->assisted=rescued; stage->reprobes=reprobes;
        if (stage->retries || stage->lost) result="CF RETRY";
    }
    return saved?result:"LOG FAIL";
}

static int checkpoint(FILE *f) {
    return !ferror(f) && fflush(f)==0 && fsync(fileno(f))==0;
}

/* User-triggered off-state reference. NetBSD may boot with the filesystem
 * clock on Boxer. Do not infer powered-off time from two wall timestamps. */
static void off_sample(void) {
    struct apm_power_info pi;
    int fd=open("/dev/apm",O_RDONLY);
    int ok=fd>=0 && ioctl(fd,APM_IOC_GETPOWER,&pi)==0;
    if (fd>=0) close(fd);
    int adc=get("hw.zapm.battery");
    if (!ok || pi.ac_state!=APM_AC_OFF || pi.battery_life>100 ||
        adc<=0 || adc>=255 || get("hw.zapm.charge")!=0) {
        strcpy(status,"Need a valid battery reading with AC unplugged");
        strcpy(detail,"Wait for a fresh reading and try again");
        return;
    }
    const char *file="/exchange/logs/offstate.csv";
    FILE *f=fopen(file,"a+");
    if (!f) { strcpy(status,"Cannot open offstate.csv"); return; }
    rewind(f);
    char line[128];
    int n=0, last=0, pct=0, a,b;
    while (fgets(line,sizeof(line),f)) {
        if (sscanf(line,"%*d,%d,%d",&a,&b)==2 && a>0 && a<255 && b>=0 && b<=100) {
            last=a; pct=b; n++;
        }
    }
    ok=!ferror(f) && !fseek(f,0,SEEK_END) &&
        fprintf(f,"%lld,%d,%d,%s\n",(long long)time(NULL),adc,pi.battery_life,
            (n&1)?"after":"before")>0 && checkpoint(f);
    if (fclose(f)) ok=0;
    if (!ok) { strcpy(status,"Off-state log failed"); return; }
    if (n&1) {
        snprintf(status,sizeof(status),"Off reference   ADC %d -> %d   %d%% -> %d%%",last,adc,pct,pi.battery_life);
        strcpy(detail,"Includes boot cost. Use external clock for duration.");
    } else {
        snprintf(status,sizeof(status),"Saved baseline   ADC %d   %d%%",adc,pi.battery_life);
        strcpy(detail,"Shut down manually. After boot use 0 again.");
    }
}

static void full_test(void) {
    int mode=STR("cf_mode"), initial_profile=profile;
    int retries=STR("str_cf_errors"), lost=STR("str_cf_lost");
    int total=0, completed=0, start=-1, end=-1, assisted=0;
    memset(report,0,sizeof(report));
    strcpy(report_path,"/exchange/logs/energy-XXXXXX");
    int fd=mkstemp(report_path);
    FILE *f=fd<0?NULL:fdopen(fd,"w");
    if (!f) {
        if (fd>=0) close(fd);
        strcpy(status,"Cannot create energy report");
        strcpy(detail,"Check free space on CF");
        return;
    }
    fprintf(f,"reTTYx W%d%s Power Lab   unix %lld   profile %c   CF %d   trial %d\n",w23?23:w22?22:w21?21:w20?20:w19?19:w18?18:w17?17:w16?16:has_trial?15:14,w181?".1":"",
        (long long)time(NULL),'A'+profile,mode,trial);
    fprintf(f,"Battery percentages are ADC estimates. No current sensor used.\n");
    int ok=checkpoint(f);
    for (int i=0;ok && i<3;i++) {
        struct stage *s=&report[i];
        fprintf(f,"\n%d  %s   target %d s\n",i+1,stage_name[i],i?duration[i]:100);
        if (!(ok=checkpoint(f))) break;
        if (profile!=initial_profile || STR("profile")!=profile || mode<0 || STR("cf_mode")!=mode)
            s->result="MODE CHANGED";
        else if (retries<0 || lost<0 || STR("str_cf_errors")!=retries || STR("str_cf_lost")!=lost)
            s->result="CF RETRY";
        else if (i && STR("verified")!=1) s->result="RTC FAIL";
        else s->result=run(i,0,s);
        for (int j=0;j<s->n;j++) {
            struct reading *r=&s->readings[j];
            fprintf(f,"  %2d  RTC %ds  slept %ds  wake %08x  ADC %d -> %d  battery %d%% -> %d%%\n",
                j+1,r->armed,r->seconds,r->wake,r->adc0,r->adc1,r->pct0,r->pct1);
            if (start<0) start=r->pct0;
            end=r->pct1;
        }
        total+=s->seconds;
        fprintf(f,"%s   sleep %ds   cycles %d   blocker %d\n",s->result,s->seconds,s->n,s->block);
        fprintf(f,"CF peak %dms   file peak %dms   retries %d   lost %d   recovered %d   reprobes %d\n",
            s->cf,s->io,s->retries,s->lost,s->assisted,s->reprobes);
        if (!(ok=checkpoint(f))) break;
        if (strcmp(s->result,"PASS") && strcmp(s->result,"CF RECOVERED") && strcmp(s->result,"CF REPROBE")) break;
        if (strcmp(s->result,"PASS")) assisted=1;
        completed++;
    }
    snprintf(headline,sizeof(headline),"%s   %d/3   Sleep %dh %02dm %02ds   Profile %c",
        completed==3?(assisted?"CHECK CF":"PASS"):"STOPPED",completed,total/3600,total/60%60,total%60,'A'+initial_profile);
    strcpy(estimate,"Insufficient data for a discharge estimate");
    if (completed==3 && start>=0 && end>=0 && total>0) {
        int rate=((start-end)*36000+total/2)/total;
        if (start>end)
            snprintf(estimate,sizeof(estimate),"Battery %d%% -> %d%%   Estimated drop %d.%d pp/h",start,end,rate/10,rate%10);
        else snprintf(estimate,sizeof(estimate),"Battery %d%% -> %d%%   No measurable drop",start,end);
    }
    fprintf(f,"\n%s\n%s\n",headline,estimate);
    fprintf(f,"pp/h = percentage points per hour of sleep. Includes brief awake checks.\n");
    if (!checkpoint(f)) ok=0;
    if (fclose(f)) ok=0;
    if (ok) snprintf(detail,sizeof(detail),"Saved  %s",report_path);
    else strcpy(detail,"Report incomplete. Check CF.");
    strcpy(status,headline);
    page=9;
}

static void compare_cf(void) {
    int old=STR("cf_mode");
    const char *summary[2]={"Skipped","Skipped"};
    if (old<0 || old>2) return;
    for (int m=1;m<=2;m++) {
        if (put("hw.str.cf_mode",m) || STR("cf_mode")!=m) {
            summary[m-1]="MODE FAIL";
            break;
        }
        int retries=STR("str_cf_errors"), lost=STR("str_cf_lost");
        for (int phase=0;phase<2;phase++) {
            const char *r=run(phase?0:3,1,NULL);
            if (STR("str_cf_errors")!=retries || STR("str_cf_lost")!=lost) r="CF RETRY";
            if (strcmp(r,"PASS") && strcmp(r,"CF RECOVERED") && strcmp(r,"CF REPROBE")) {
                summary[m-1]=r;
                goto restore;
            }
            if (!phase || strcmp(r,"PASS")) summary[m-1]=r;
        }
    }
restore:
    snprintf(status,sizeof(status),"Auto: %s    Poll: %s",summary[0],summary[1]);
    if (put("hw.str.cf_mode",old) || STR("cf_mode")!=old)
        strcpy(detail,"CF mode restore failed. Check M before continuing.");
}

#include "lab_series.h"

/* Both manual and unattended runs require a clean, logged LCD stage. */
static int panel_test(void) {
    int id=panel_choice, previous=trial;
    if (profile!=2 || STR("cf_mode")!=1 || (id==12 && !panel_check(panel_attempt))) {
        strcpy(status,"Select C Deep and M CF Auto, then press P");
        strcpy(detail,"Keep lid open. Disconnect AC.");
        return 0;
    }
    FILE *log=fopen("/exchange/logs/panel22.log","a");
    if (!log || fprintf(log,"BEGIN %lld trial=%d\n",(long long)time(NULL),id)<0 || !checkpoint(log)) {
        if (log) fclose(log);
        strcpy(status,"Cannot start panel log on CF");
        return 0;
    }
    panel_attempt=panel_ready=0;
    unlink(PANEL_PASS);
    trial=id;
    lab_seconds=10;
    const char *result=run(0,0,NULL);
    lab_seconds=0;
    trial=previous;
    int step=STR("tg_step"), cold=STR("cold_step"), errors=STR("vram_errors");
    if (!strcmp(result,"PASS") && (STR("trial_ok")!=id || step!=2 ||
        (id==12 && (cold!=5 || errors!=0)))) result="VERIFY FAIL";
    fprintf(log,"END %s trial=%d tg=%d cold=%d vram=%d pll=%d/%d wake=%08x elapsed=%d blocker=%d\n",
        result,id,step,cold,errors,STR("freq_before"),STR("freq_after"),
        (unsigned)STR("wake"),STR("elapsed"),STR("blocked"));
    int saved=checkpoint(log);
    if (fclose(log) || !saved) result="LOG FAIL";
    if (id==11 && !strcmp(result,"PASS")) {
        panel_attempt=STR("attempts");
        panel_ready=panel_check(panel_attempt);
        if (panel_ready) {
            FILE *f=fopen(PANEL_PASS,"w");
            if (f) { fprintf(f,"%d\n",panel_attempt); fclose(f); }
        }
    }
    snprintf(status,sizeof(status),"%s  %s  TG %d  Block %d",id==11?"1/2 LCD":"2/2 VRAM + PLL",result,step,STR("blocked"));
    strcpy(detail,panel_ready?"Image OK? Press V then Y for stage 2.":"Check image and sound. See logs/panel22.log");
    return !strcmp(result,"PASS") && (id==12 || panel_ready);
}

/* Only the allow-listed desktop job starts this sequence. Never retry on
 * failure. A user wake or any input during the countdown stops the series. */
static void panel_auto(void) {
    profile=STR("profile");
    strcpy(status,"Auto 1/2 LCD   2/2 LCD + VRAM + PLL");
    if (!countdown("Start",6)) goto cancel;
    if ((profile!=2 && put("hw.str.profile",2)) ||
        (STR("cf_mode")!=1 && put("hw.str.cf_mode",1))) {
        strcpy(status,"Auto stopped: cannot select Deep + CF Auto");
        strcpy(detail,"Check power and profile");
        return;
    }
    profile=STR("profile");
    panel_choice=11;
    if (!panel_test()) return;
    if (!countdown("Stage 2",4)) goto cancel;
    panel_choice=12;
    if (!panel_test()) return;
    strcpy(status,"PASS 2/2   LCD + VRAM + PLL   20s asleep");
    strcpy(detail,"Saved to logs/panel22.log   Q Close");
    sync();
    return;
cancel:
    strcpy(status,"Auto cancelled");
    strcpy(detail,"No further tests scheduled");
}

#include "lab_batch.h"
#include "lab_w32.h"

int main(int argc, char **argv) {
    /* W14 exposes both nodes at boot with -1 until the first STR sample. */
    int sample;
    size_t len=sizeof(sample);
    has_energy=sysctlbyname("hw.str.preflight_pct",&sample,&len,NULL,0)==0 &&
        sysctlbyname("hw.str.resume_pct",&sample,&len,NULL,0)==0;
    has_trial=has_energy && STR("trial")>=0;
    w23=has_trial && STR("lab_version")==23 && STR("tg_step")>=0;
    w231=w23 && STR("lab_revision")==1;
    w22=w23 || (has_trial && STR("lab_version")==22 && STR("tg_step")>=0);
    w21=w22 || (has_trial && STR("lab_version")==21);
    w20=w21 || (has_trial && STR("lab_version")==20);
    w19=w20 || (has_trial && STR("lab_version")==19);
    w18=w19 || (has_trial && STR("lab_version")==18);
    w181=!w19 && w18 && STR("lab_revision")==1;
    w17=w18 || (has_trial && STR("lab_version")==17);
    w16=w17 || (has_trial && STR("lab_version")==16);
    d=XOpenDisplay(NULL);
    if (!d) return 1;
    int screen=DefaultScreen(d);
    if (DefaultDepth(d,screen)!=16) return 1;
    ui_preferences(); ui_font(d);
    win=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,640,480,0,0,0);
    XSetWindowAttributes attr={.override_redirect=True};
    XChangeWindowAttributes(d,win,CWOverrideRedirect,&attr);
    XStoreName(d,win,"Power Lab");
    XSelectInput(d,win,ExposureMask|KeyPressMask|ButtonPressMask);
    XMapRaised(d,win); XSetInputFocus(d,win,RevertToParent,CurrentTime);
    img=XCreateImage(d,DefaultVisual(d,screen),16,ZPixmap,0,(char *)fb,640,480,16,0);
    if (!img) return 1;
    if (argc==2 && !strcmp(argv[1],"--night32")) {
        if (STR("lab_version")!=32 || access("/exchange/w32.used",F_OK)) return 1;
        night32=1;
        night32_run();
        return 0;
    }
    if (w23 && argc==2 && !strcmp(argv[1],"--batch")) {
        batch_auto();
    } else if (w22 && argc==2 && !strcmp(argv[1],"--panel")) {
        panel_auto();
    } else if (w20 && argc==2 && !strcmp(argv[1],"--overnight")) {
        profile=STR("profile");
        overnight(1);
    } else if (w16 && argc==2 && !strcmp(argv[1],"--scan")) {
        profile=STR("profile");
        series(0,1);
    }
    /* Release the idle daemon's sleep interlock after viewing results. */
    if (w22) panel_attempt=panel_pass();
    long long last_input=ms();
    for (;;) {
        profile=STR("profile");
        if (w22) panel_ready=panel_attempt>0 && panel_check(panel_attempt);
        show();
        XEvent e;
        if (!XPending(d)) {
            struct pollfd pfd={ConnectionNumber(d),POLLIN,0};
            long long left=120000-(ms()-last_input);
            if (left<=0 || poll(&pfd,1,(int)left)<=0) break;
            if (!XPending(d)) continue;
        }
        XNextEvent(d,&e);
        int k=0;
        if (e.type==KeyPress) k=XLookupKeysym(&e.xkey,0);
        if (e.type==ButtonPress) {
            int x=e.xbutton.x,y=e.xbutton.y;
            int cmd=window_hit(x,y,WIN_WIDTH);
            if (cmd==WIN_MIN) { minimize_window(d,win); continue; }
            if (cmd==WIN_CLOSE) k='q';
            if (y>=56 && y<116 && x>=12 && x<630) k='a'+(x-12)/206;
            if (!page && y>=116 && y<149) k=w22?(x>=510?'v':x>=422?'8':x>=296?'p':x>=210?'n':x>=110?'s':'9'):x>=422?'8':w16 && x>=150?(x>=284?'n':'s'):'9';
            if (!page && y>=315 && y<356 && STR("cf_mode")>=0)
                k=has_trial?(x<156?'7':x<292?'m':x<466?'d':w20?'l':'0'):(x<320?'7':'m');
            if (!page && y>=150 && y<315) k='1'+(y-150)/56;
            if (y>=426) k=x<210?'4':x<418?'5':confirm?'y':'6';
        }
        if (!k) continue;
        last_input=ms();
        if (confirm) {
            int choice=confirm-1;
            confirm=0;
            if (k=='y' && choice==6) off_sample();
            else if (k=='y' && profile>=0) {
                if (choice==9 && w22) panel_test();
                else if (choice==8 && w20) overnight(0);
                else if (choice>=7) series(choice==8,0);
                else if (choice==4) compare_cf();
                else if (choice==5) full_test();
                else run(choice,0,NULL);
                last_input=ms();
            }
            continue;
        }
        if (k=='q' || k==XK_Escape) break;
        if (k=='4' || k=='5') page=page && k=='4'?0:k-'0';
        if (k=='6') execl("/usr/bin/pda-term","pda-term","-title","Battery","-e","/bin/sh","-c","pda-power; echo; echo 'Enter  Back'; read answer",(char *)NULL);
        if (!page && w22 && (k=='p' || k=='v')) {
            panel_choice=panel_request(k,panel_ready);
            if (panel_choice) confirm=10;
            else {
                strcpy(status,panel_ready?"1/2 LCD passed. Press V for stage 2.":"First run P then Y for stage 1.");
                strcpy(detail,"Only proceed if image and sound are OK.");
            }
            continue;
        }
        if (!page && w20 && k=='l') {
            int normal=access(STANDARD_LID,F_OK)==0;
            int fd=normal?-1:open(STANDARD_LID,O_CREAT|O_EXCL|O_WRONLY,0600);
            int ok=normal?unlink(STANDARD_LID)==0:fd>=0 && close(fd)==0;
            strcpy(status,ok?(normal?"Lid: PXA+VRAM with C Deep and CF Auto":"Lid: normal STR"):"Cannot change lid mode");
            strcpy(detail,"Until reboot. Night always tests PXA+VRAM.");
        }
        if (!page && k=='0') { confirm=7; continue; }
        if (profile<0) continue;
        if (!page && k=='d' && has_trial) {
            if (profile!=2) strcpy(status,"Select C Deep for power trials");
            else {
                trial=(trial+1)%4;
                strcpy(status,trial_info[trial]);
                strcpy(detail,"Only tests 1, 2, 3 and 9 use this setting.");
            }
        }
        if (k>='a' && k<='c') {
            trial=0;
            page=0;
            snprintf(status,sizeof(status),"%s",put("hw.str.profile",k-'a')?"Profile busy":"Profile active until reboot");
            strcpy(detail,"Power wakes early and stops a test");
        }
        if (!page && w16 && (k=='s' || k=='n')) confirm=k=='s'?8:9;
        if (!page && k=='9' && has_energy) confirm=6;
        if (!page && k=='8' && STR("cf_tries")>=0) confirm=5;
        if (!page && k=='7' && STR("cf_mode")>=0) confirm=4;
        if (!page && k=='m') {
            int mode=STR("cf_mode");
            if (mode>=0) strcpy(status,put("hw.str.cf_mode",(mode+1)%3)?"CF mode busy":"CF mode changed until reboot");
        }
        if (!page && k>='1' && k<='3') confirm=k-'0';
    }
    XCloseDisplay(d);
    return 0;
}
