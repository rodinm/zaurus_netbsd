#include <sys/stat.h>
/* Panels owned by pda_home. No helper processes or periodic storage writes. */
#include <sys/iostat.h>
#include <sys/sched.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <uvm/uvm_extern.h>
#include <signal.h>

enum { QUICK=1, MONITOR, TASK_PANEL, ABOUT, ENERGY };
static int close_from_running;
static int panel, line, eco, closing=-1, busy_cf=-1;
static pid_t close_pid;
static const char *problem;
static const char *sections[][2]={
    {"",""},{"Control","Пульт"},{"Monitor","Монитор"},{"Session","Сеанс"},{"About","Система"},{"Power","Питание"}
};
struct task_info { int pid, kb; char name[24]; };
static struct {
    int cpu, used, ram, cf, count;
    struct task_info *list;
    char machine[80], kernel[80], release[48];
    int str;
} stats;

static void disk_sample(void) {
    static uint64_t last;
    static int known;
    struct io_sysctl dev[16];
    int mib[]={CTL_HW,HW_IOSTATS,sizeof(*dev)};
    size_t n=sizeof(dev);
    busy_cf=-1;
    if (sysctl(mib,3,dev,&n,NULL,0)) return;
    for (size_t i=0;i<n/sizeof(*dev);i++) {
        if (strcmp(dev[i].name,"wd0")) continue;
        uint64_t bytes=dev[i].rbytes+dev[i].wbytes;
        busy_cf=dev[i].busy || (known && bytes!=last);
        known=1;
        last=bytes;
        break;
    }
}

static int by_rss(const void *a,const void *b) {
    const struct task_info *l=a,*r=b;
    return l->kb==r->kb ? l->pid-r->pid : r->kb-l->kb;
}

static void sample_processes(void) {
    int mib[]={CTL_KERN,KERN_PROC2,KERN_PROC_ALL,0,sizeof(struct kinfo_proc2),0};
    size_t n=0;
    if (sysctl(mib,6,NULL,&n,NULL,0) || !n || n>1024*1024) return;
    n+=8*sizeof(struct kinfo_proc2);
    struct kinfo_proc2 *p=malloc(n);
    if (!p) return;
    mib[5]=n/sizeof(*p);
    if (!sysctl(mib,6,p,&n,NULL,0)) {
        int count=n/sizeof(*p);
        struct task_info *list=calloc(count,sizeof(*list));
        if (list) {
            for (int i=0;i<count;i++) {
                list[i].kb=p[i].p_vm_rssize*(getpagesize()/1024);
                list[i].pid=p[i].p_pid;
                strlcpy(list[i].name,p[i].p_comm,sizeof(list[i].name));
            }
            qsort(list,count,sizeof(*list),by_rss);
            free(stats.list);
            stats.list=list;
            stats.count=count;
            if (line*6>=count) line=count?(count-1)/6:0;
        }
    }
    free(p);
}

static void monitor_sample(int first) {
    static uint64_t last[CPUSTATES];
    uint64_t ticks[CPUSTATES],total=0;
    size_t n=sizeof(ticks);
    stats.cpu=-1;
    if (!sysctlbyname("kern.cp_time",ticks,&n,NULL,0) && n==sizeof(ticks)) {
        for (int i=0;i<CPUSTATES;i++) total+=ticks[i]-last[i];
        if (!first && total) stats.cpu=100-(ticks[CP_IDLE]-last[CP_IDLE])*100/total;
        memcpy(last,ticks,n);
    }
    struct uvmexp_sysctl u;
    n=sizeof(u);
    if (!sysctlbyname("vm.uvmexp2",&u,&n,NULL,0)) {
        stats.ram=u.npages*u.pagesize/1048576;
        stats.used=(u.npages-u.free)*u.pagesize/1048576;
    }
    struct statvfs v;
    if (!statvfs("/",&v)) {
        stats.cf=(uint64_t)v.f_bavail*v.f_frsize/1048576;

    }
    sample_processes();
}

#define IDLE_PATH "/etc/pda_idle.conf"
static int profile_change(int delta) {
    FILE *in=fopen(IDLE_PATH,"r");
    if (!in) return -1;
    char path[]=IDLE_PATH ".XXXXXX", buf[512];
    int fd=-1,value=0;
    FILE *out=NULL;
    if (delta) {
        fd=mkstemp(path);
        if (fd<0 || !(out=fdopen(fd,"w"))) {
            if (fd>=0) { close(fd); unlink(path); }
            fclose(in);
            return -1;
        }
    }
    while (fgets(buf,sizeof(buf),in)) {
        int val;
        if (sscanf(buf," battery_eco = %d",&val)==1) value=val;
        else if (out) fputs(buf,out);
    }
    int bad=ferror(in);
    fclose(in);
    if (value<0 || value>2) value=0;
    if (out) {
        value=(value+delta+3)%3;
        if (fchmod(fd,0644)) bad=1;
        fprintf(out,"battery_eco = %d\n",value);
        bad |= ferror(out);
        if (fclose(out) || bad || rename(path,IDLE_PATH)) { unlink(path); return -1; }
        if (system("pkill -HUP -x '(.*/)?pda_idle'")) return -1;
    }
    return value;
}

static void init_sessions(void);
static int handles_close(int app) {
    return app==SKETCH || (app>=NOTES && app<=EXPENSES) ||
        app==POCKET || app==LIBRARY || app==MAPS;
}

static void open_panel(int tab) {
    if (panel==MONITOR) {
        free(stats.list);
        stats.list=NULL;
        stats.count=0;
    }
    close_from_running=0;
    panel=tab;
    line=0;
    closing=-1;
    problem=NULL;
    if (tab==MONITOR) monitor_sample(1);
    if (tab==TASK_PANEL) init_sessions();
    if (tab==QUICK || tab==ENERGY) eco=profile_change(0);
    if (tab==ABOUT) {
        struct utsname u;
        if (!uname(&u)) snprintf(stats.release,sizeof(stats.release),"%.12s %.12s / %.14s",u.sysname,u.release,u.machine);
        size_t n=sizeof(stats.machine);
        if (sysctlbyname("hw.model",stats.machine,&n,NULL,0)) strlcpy(stats.machine,"--",sizeof(stats.machine));
        n=sizeof(stats.kernel);
        if (sysctlbyname("kern.configname",stats.kernel,&n,NULL,0)) strlcpy(stats.kernel,"--",sizeof(stats.kernel));
        stats.str=str_value("hw.str.cycles");
    }
}

static void wallpaper_paint(int x,int y,int w,int h,int style) {
    fill_rect(x,y,w,h,UI_BG);
    if (!style) return;
    if (style==1) {
        for (int j=0;j<h;j+=12)
            for (int i=0;i<w;i+=12) fill_rect(x+i,y+j,2,2,UI_BORDER);
    } else {
        for (int j=0;j<h;j+=2) {
            int k=(j*2+w/3)%(w+w/4)-w/4;
            int left=k<0?0:k, right=k+w/4>w?w:k+w/4;
            fill_rect(x+left,y+j,right-left,2,UI_FOCUS);
            if (k>=0 && k<w) fill_rect(x+k,y+j,2,2,UI_MINT);
        }
    }
}

static int task_list(int ids[6]) {
    int n=0;
    for (int a=0;a<APPS && n<6;a++)
        if (children[a]>0 && a!=5) ids[n++]=a;
    return n;
}

static void launch_app(int);
#include "centers.h"
static void init_sessions(void) { saved_view=0; load_workspace(); }

static void draw_panel(void) {
    int w=ui_w-40;
    char s[100];
    fill_rect(0,0,ui_w,ui_h,UI_BG);
    ui_header(panel==ENERGY?TR("Power Center","Энергия"):panel==TASK_PANEL?(saved_view==2?TR("Restore after sleep","Вернуть после сна"):TR("Session Manager","Управление сеансом")):TR("3.2   Control center","3.2   Управление"));
    window_control(ui_w-WIN_WIDTH,23,WIN_WIDTH,GLYPH_CLOSE);
    for (int i=1;i<=5;i++) {
        snprintf(s,sizeof(s),"%d %s",i,sections[i][russian]);
        ui_button((i-1)*ui_w/5,50,ui_w/5,46,s,i==panel);
    }
    const char *help=TR("Tab   Next page","Tab   Следующий раздел");
    if (panel==QUICK) {
        const char *labels[]={TR("Volume","Громкость"),TR("Light","Подсветка"),
            TR("Battery","Питание"),TR("Wallpaper","Обои")};
        const char *profiles[]={TR("Normal","Обычный"),"Eco","Max"};
        const char *walls[]={TR("Solid","Сплошной"),TR("Grid","Сетка"),TR("Wave","Волна")};
        for (int i=0;i<4;i++) {
            int y=110+68*i;
            fill_rect(20,y,w,58,i==line?UI_FOCUS:UI_PANEL);
            if (i==line) fill_rect(20,y,4,58,UI_ACCENT);
            draw_string(36,y+21,labels[i],UI_TEXT,1);
            ui_button(138,y+4,52,50,"-",0);
            draw_rect(142,y+10,44,38,1,UI_BORDER);
            ui_button(ui_w-78,y+4,52,50,"+",0);
            draw_rect(ui_w-74,y+10,44,38,1,UI_BORDER);
            int span=ui_w-292;
            if (i<2) {
                int value=i?st.light:st.vol, lo=i?st.light_min:0, hi=i?st.light_max:255;
                int pct=hi>lo && value>=lo ? (value-lo)*100/(hi-lo) : -1;
                fill_rect(202,y+25,span-48,8,UI_BORDER);
                if (pct>=0 && pct<=100) {
                    fill_rect(202,y+25,(span-48)*pct/100,8,UI_MINT);
                    snprintf(s,sizeof(s),"%d%%",pct);
                } else strlcpy(s,"--",sizeof(s));
                draw_string(202+span-40,y+21,s,UI_TEXT,1);
            } else {
                draw_string(202,y+21,i==2 ? (eco<0?"--":profiles[eco]) : walls[wallpaper],UI_TEXT,1);
                if (i==3) wallpaper_paint(ui_w-174,y+11,78,36,wallpaper);
            }
        }
        help=TR("Up/Down   Select     Left/Right   Change","Вверх/вниз   Выбор     Влево/вправо   Изменить");
    } else if (panel==MONITOR) {
        const char *names[]={"CPU","RAM","CF /"};
        for (int i=0;i<3;i++) {
            int x=20+i*w/3;
            fill_rect(x,108,w/3-4,78,UI_PANEL);
            draw_string(x+10,119,names[i],UI_MINT,1);
            if (!i) {
                if (stats.cpu<0) strcpy(s,"...");
                else snprintf(s,sizeof(s),"%d%%",stats.cpu);
            } else if (i==1) snprintf(s,sizeof(s),"%d / %d MiB",stats.used,stats.ram);
            else snprintf(s,sizeof(s),TR("%d MiB free","Своб. %d MiB"),stats.cf);
            draw_string(x+10,149,s,UI_TEXT,1);
        }
        snprintf(s,sizeof(s),TR("Processes  %d     Top by RSS","Процессы  %d     По памяти RSS"),stats.count);
        draw_string(24,204,s,UI_MUTED,1);
        snprintf(s,sizeof(s),"<  %d / %d  >",line+1,(stats.count+5)/6);
        draw_string(ui_w-138,204,s,UI_MINT,1);
        for (int j=0;j<6 && line*6+j<stats.count;j++) {
            struct task_info *proc=&stats.list[line*6+j];
            int y=232+j*32;
            if (!(j%2)) fill_rect(20,y,w,30,UI_PANEL);
            snprintf(s,sizeof(s),"%5d    %-20.20s   %7d KiB",proc->pid,proc->name,proc->kb);
            draw_string(30,y+7,s,UI_TEXT,1);
        }
        help=TR("RAM incl. cache    Left/Right   Pages","ОЗУ с кешем    Влево/вправо   Страницы");
    } else if (panel==TASK_PANEL) {
        draw_sessions();
        help=saved_view?TR("Enter  Restore one app    L  Live","Enter  Открыть приложение    L  Окна"):
            TR("S  Save app list    X  Close app","S  Записать список    X  Закрыть окно");
    } else if (panel==ENERGY) {
        draw_power_center();
        help=TR("T  Sleep to shutdown    Left/Right  Profile","T  От сна до выключения    Стрелки  Профиль");
    } else {
        rettyx_logo(32,124,5);
        draw_string(232,130,"Z860   /   Desktop 3.2",UI_MINT,1);
        const char *info[]={stats.release,stats.kernel,stats.machine,
            access("/var/run/zaurus_w100",F_OK)==0 ? "SL-C860    ATI W100    640 x 480" : "640 x 480    RGB565",
            TR("Sleep cycles","Циклы сна")};
        for (int i=0;i<5;i++) {
            int y=196+i*44;
            fill_rect(20,y,w,40,UI_PANEL);
            snprintf(s,sizeof(s),"%.48s",info[i]);
            if (i==4) {
                if (stats.str>=0) snprintf(s,sizeof(s),"%s   %d",info[i],stats.str);
                else strlcpy(s,TR("STR unavailable","STR недоступен"),sizeof(s));
            }
            draw_string(32,y+12,s,UI_TEXT,1);
        }
    }
    ui_footer(ui_h-42);
    draw_string(20,ui_h-28,problem?problem:help,problem?UI_ACCENT:UI_MUTED,1);
    if (closing>=0) {
        int x=ui_w/2-214,y=ui_h/2-84;
        fill_rect(x,y,428,168,UI_BAR);
        draw_rect(x,y,428,168,2,UI_ACCENT);
        snprintf(s,sizeof(s),TR("Close %s?","Закрыть %s?"),titles[closing][russian]);
        draw_string(x+20,y+22,s,UI_TEXT,1);
        draw_string(x+20,y+58,closing==2 ?
            TR("The tmux session may stay active","Сеанс tmux может остаться активным") :
            handles_close(closing) ?
            TR("You can review pending edits","Можно проверить изменения") :
            TR("Unsaved work may be lost","Несохранённые данные могут пропасть"),UI_ACCENT,1);
        ui_button(x+16,y+96,190,54,TR("N  Cancel","N  Отмена"),1);
        ui_button(x+222,y+96,190,54,TR("Y  Close","Y  Закрыть"),0);
    }
}


static void panel_input(XEvent *ev) {
    KeySym k=NoSymbol;
    int x=-1,y=-1;
    if (ev->type==KeyPress) k=XLookupKeysym(&ev->xkey,0);
    else if (ev->type==ButtonPress) {
        x=ev->xbutton.x; y=ev->xbutton.y;
        if (portrait) to_portrait(x,y,&x,&y);
    } else return;
    problem=NULL;
    if (closing>=0) {
        int dx=x-ui_w/2+214,dy=y-ui_h/2+84;
        if (k==XK_y || (dy>=96 && dy<150 && dx>=222 && dx<412)) {
            if (close_pid>1 && children[closing]==close_pid) {
                if (handles_close(closing)) {
                    int app=closing;
                    Window w=windows[app];
                    launch_app(app);
                    if (foreground!=app) {
                        problem=TR("Cannot restore window","Окно недоступно");
                        closing=-1;
                        return;
                    }
                    open_panel(0);
                    XEvent request={0};
                    request.xclient.type=ClientMessage;
                    request.xclient.window=w;
                    request.xclient.format=32;
                    request.xclient.message_type=XInternAtom(g_dpy,"RETTYX_CLOSE",False);
                    XSendEvent(g_dpy,w,False,NoEventMask,&request);
                    XFlush(g_dpy);
                    return; /* Never turn a cancelled or failed save into SIGTERM. */
                }
                /* Only a direct, unreaped child with its own group. */
                if (getpgid(close_pid)!=close_pid || kill(-close_pid,SIGTERM))
                    problem=TR("Close failed","Не удалось закрыть");
            }
        }
        closing=-1;
        if (close_from_running && !problem) open_panel(0);
        return;
    }
    if (k==XK_q || k==XK_Escape || k==XK_c || (y>=0 && y<46 && x>=ui_w-100)) {
        open_panel(0); return;
    }
    if (k==XK_Tab) { open_panel(panel%5+1); return; }
    if (k>=XK_1 && k<=XK_5) { open_panel(k-XK_1+1); return; }
    if (y>=50 && y<96) { open_panel(1+x*5/ui_w); return; }
    if (panel==MONITOR) {
        if (y>=188 && y<228 && x>=ui_w-154)
            k=x<ui_w-92 ? XK_Left : XK_Right;
        if ((k==XK_Left || k==XK_Up) && line>0) line--;
        if ((k==XK_Right || k==XK_Down) && (line+1)*6<stats.count) line++;
        return;
    }
    if (panel==TASK_PANEL) { session_input(k,x,y); return; }
    if (panel==ENERGY) {
        if (y>=98 && y<146) {
            if (x>=ui_w-206 && x<ui_w-156) k=XK_Left;
            if (x>=ui_w-70 && x<ui_w-20) k=XK_Right;
        }
        if (y>=372 && y<428) k=x<ui_w/2?XK_t:x<3*ui_w/4?XK_Return:XK_b;
        if (k==XK_t) { change_sleep_timer(); return; }
        if (k==XK_Return || k==XK_b) { open_panel(0); launch_app(k==XK_b?6:4); }
        if (k==XK_Left || k==XK_Right) {
            eco=profile_change(k==XK_Left?-1:1);
            if (eco<0) problem=TR("Check power settings","Проверьте питание");
        }
        return;
    }
    if (panel!=QUICK) return;
    if (k==XK_Up || k==XK_Down) { line=(line+4+(k==XK_Up?-1:1))%4; return; }
    int delta=k==XK_Left ? -1 : k==XK_Right ? 1 : 0;
    if (y>=110 && y<382 && (y-110)%68<58) {
        line=(y-110)/68;
        if (x>=138 && x<190) delta=-1;
        if (x>=ui_w-78 && x<ui_w-26) delta=1;
    }
    if (!delta) return;
    switch (line) {
    case 0: volume(16*delta); break;
    case 1: light(delta); break;
    case 2:
        eco=profile_change(delta);
        if (eco<0) problem=TR("Check power settings","Проверьте питание");
        break;
    case 3: wallpaper=(wallpaper+delta+3)%3; save_desktop(); break;
    }
}
