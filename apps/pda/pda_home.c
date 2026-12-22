/*
 * Sharp Zaurus SL-C860 PDA Home Dashboard for NetBSD 10.2
 * Touch & keyboard friendly desktop (640x480 RGB565): six cards in a 3x2 grid
 * (games, files, terminal, audio, settings, power off) and a status line with
 * the time, battery, A/C and volume, read every 2 s.
 *
 * The SETTINGS card has -/+ buttons for the volume (mixer outputs.speaker) and
 * the backlight (wsdisplay brightness) for the stylus; on the keyboard the
 * kernel handles Fn+1/Fn+2 (volume) and Fn+3/Fn+4 (brightness) everywhere.
 * Key 5 or a tap elsewhere on the card opens pda_settings (date and time,
 * time zone, when the screen dims and goes off, power off).
 *
 * Folded with the screen up (tablet, sysctl hw.zkbd.position 2) the cards
 * are 2x3 on a 480x640 portrait canvas, turned by 90 degrees into the
 * window: X and the W100 stay 640x480, so nothing restarts and games are
 * not affected. The keys beside the screen: jog up/down (Up/Down in X)
 * choose, OK (Enter, formerly Right) opens. Which way the picture is turned depends on how
 * the Zaurus is held; the 180 button turns it round (kept in ~/.pda_portrait).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include "battery_display.h"
#include <sys/audioio.h>
#include <dev/apm/apmbios.h>
#include <dev/apm/apmio.h>
#include <dev/wscons/wsconsio.h>
#include <time.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <sys/mman.h>
#define PDA_RELEASE_CANVAS
#include "ui.h"
#include "display_power.h"
#include "session.h"
#include "pda_dev.h"

static Display *g_dpy = NULL;
static Window g_win = 0;
static GC g_gc = NULL;
static XImage *g_ximg = NULL;

/* Personal has an extra pair of cards. */
#define CARD_W 190
#define CARD_H 170
#define CARD_W_PORTRAIT 217
#define MAX_CARDS 8
#define SETTINGS_CARD 4

typedef struct {
    int x, y, w, h;
} Card;

static Card cards[MAX_CARDS];

enum { HOME, PERSONAL, FAVOURITES, TOOLS, RUNNING, PAGE_COUNT };
enum { SKETCH = 7, NOTES, CALENDAR, TASKS, CONTACTS, CALC, CLOCK_APP, EXPENSES, LIBRARY, MAPS, POCKET,
       APPS, LANGUAGE = APPS, THEME, ROTATE };
static int page, foreground = -1;
static pid_t children[APPS];
static Window windows[APPS];
static const char *titles[][2] = {
    {"Games","Игры"}, {"Files","Файлы"}, {"Terminal","Терминал"},
    {"Media","Медиа"}, {"Settings","Настройки"}, {"Power","Питание"},
    {"Power Lab","Power Lab"}, {"Pen","Перо"}, {"Notes","Заметки"},
    {"Calendar","Календарь"}, {"Tasks","Задачи"}, {"Contacts","Контакты"},
    {"Calc","Счёт"}, {"Clock","Часы"}, {"Expenses","Расходы"},
    {"Books","Книги"}, {"Maps","Карты"}, {"Pocket Unix","Pocket Unix"}, {"Language","Язык"}, {"Theme","Оформление"}, {"Rotate","Поворот"}
};
static const char *descriptions[][2] = {
    {"Library & saves","Игры и сохранения"}, {"Storage & folders","Папки и карты"}, {"",""},
    {"Music, photos, video","Звук, фото, видео"}, {"",""}, {"Shut down safely","Выключить КПК"},
    {"Charge & usage","Заряд и расход"}, {"D   Sketch","D   Рисование"},
    {"Folders & search","Папки и поиск"}, {"Events & dates","События и даты"},
    {"Lists & repeats","Сроки и повторы"}, {"Address book","Адресная книга"},
    {"Math & hex","Математика и HEX"}, {"Timer & stopwatch","Таймер и секундомер"},
    {"Monthly overview","Отчёт за месяц"}, {"L   Library","L   Библиотека"}, {"M   MBTiles + GPX","M   MBTiles + GPX"}, {"U   Lua + shell","U   Lua + shell"}, {"English / Русский","English / Русский"},
    {"Light / Dark","Светлая / Тёмная"}, {"Tablet 180","Планшет 180"}
};
static const char *tabs[][2] = {
    {"Home","Домой"}, {"Personal","Личное"}, {"Favorites","Избранное"},
    {"Tools","Сервис"}, {"Running","Открыто"}
};

static int home_apps[4]={0,1,2,3};
static int card_count(void) { return page==PERSONAL ? MAX_CARDS : 6; }
static int app_at(int slot) {
    static const int personal[] = {NOTES,CALENDAR,TASKS,CONTACTS,CALC,CLOCK_APP,SKETCH,LIBRARY};
    if (slot<0 || slot>=card_count()) return -1;
    static const int tools[] = {EXPENSES,POCKET,LANGUAGE,THEME,ROTATE,MAPS};
    if (page == HOME) return slot<4?home_apps[slot]:slot;
    if (page == PERSONAL) return personal[slot];
    if (page == TOOLS) return tools[slot];
    for (int a = 0; a < APPS; a++) {
        if ((page == RUNNING ? children[a] != 0 : !!(pinned & (1U<<a))) && !slot--)
            return a;
    }
    return -1;
}

static int wallpaper;
static void save_desktop(void) {
    FILE *f = fopen(DESKTOP_PREFS ".new", "w");
    if (!f) return;
    int ok = fprintf(f, "%d %d %u %d\n%d %d %d %d\n", russian, paper, pinned, wallpaper,
        home_apps[0],home_apps[1],home_apps[2],home_apps[3]) > 0;
    if (!fclose(f) && ok) rename(DESKTOP_PREFS ".new", DESKTOP_PREFS);
}

static void pin(int app) {
    if (app < 0 || app >= APPS || app == 5) return;
    unsigned bit = 1U << app;
    if (!(pinned & bit) && __builtin_popcount(pinned) >= 6) return;
    pinned ^= bit;
    save_desktop();
}

enum { POWER_MENU=1, SLEEP_CHECK, SLEEP_READY, SLEEP_REPORT };
static int confirm_power, sleep_seconds, sleep_error, sleep_mode, sleep_elapsed, sleep_blocked;

static int timed_wake;

static int str_value(const char *key) {
    int v;
    size_t n=sizeof(v);
    return sysctlbyname(key,&v,&n,NULL,0)==0 ? v : -1;
}

/* Key-up and pen-up can assert a wake GPIO. Require three quiet samples
 * before arming sleep, and let queued input cancel the request. */
static int sleep_input_released(void) {
    const char empty[32]={0};
    char keys[32];
    Window root, child;
    int rx,ry,wx,wy,quiet=0;
    unsigned mask;
    for (int i=0;i<30;i++) {
        usleep(100000);
        XQueryKeymap(g_dpy,keys);
        if (!XQueryPointer(g_dpy,g_win,&root,&child,&rx,&ry,&wx,&wy,&mask)) return 0;
        XEvent e;
        if (XCheckMaskEvent(g_dpy,KeyPressMask|ButtonPressMask,&e)) return 0;
        if (memcmp(keys,empty,sizeof(keys)) || (mask & Button1Mask)) quiet=0;
        else if (++quiet==3) return 1;
    }
    return 0;
}

/* A preview only. The kernel checks again during mode 3. */
static int sleep_gate(void) {
    char sample[96]={0};
    size_t len=sizeof(sample);
    if (sysctlbyname("hw.str.power",sample,&len,NULL,0)<0)
        return errno==ENOENT ? 0 : 1; /* spitz has no Boxer ADC */
    const char *gate=strstr(sample," gate=");
    if (!gate || gate[6]<'0' || gate[6]>'6' || gate[7]) return 1;
    return gate[6]-'0';
}

/* Retain the last manual attempt even if resume never reaches userspace.
 * Never leave a log descriptor open across suspend. */
static void sleep_log(int before, int err) {
    char path[128];
    FILE *dir=fopen("/var/run/exchange.logdir","r");
    if (!dir) return;
    int ok=fgets(path,sizeof(path),dir)!=NULL;
    fclose(dir);
    if (!ok || strncmp(path,"/exchange/logs/",15)) return;
    size_t n=strcspn(path,"\n");
    if (n<=15 || path[n]!='\n' || 15+strspn(path+15,"0123456789-")!=n) return;
    path[n]=0;
    if (strlcat(path,"/str.txt",sizeof(path))>=sizeof(path)) return;
    FILE *out=fopen(path,before?"w":"a");
    if (!out) return;
    fprintf(out,"%s time=%lld errno=%d",before?"request":"return",(long long)time(NULL),err);
    static const char *keys[]={"interval","attempts","cycles","result","blocked","failed_phase",
        "step","frozen","resumed","verified","elapsed","wake"};
    for (size_t i=0;i<sizeof(keys)/sizeof(keys[0]);i++) {
        char key[48];
        snprintf(key,sizeof(key),"hw.str.%s",keys[i]);
        fprintf(out," %s=%d",keys[i],str_value(key));
    }
    fputc('\n',out);
    fflush(out);
    fsync(fileno(out));
    fclose(out);
}

static const char *sleep_reason(void) {
    if (!sleep_mode)
        return sleep_error==ECANCELED ? TR("Release keys and stylus","Отпустите клавиши и стилус") :
            TR("Close the audio player","Закройте плеер");
    switch (sleep_blocked) {
    case 1: return TR("Power sensor busy","Датчик питания занят");
    case 2: return TR("Unstable AC input. Retry","Питание нестабильно. Повторите");
    case 3: return TR("Unplug AC adapter","Отключите адаптер");
    case 4: return TR("Lock battery cover","Закройте замок батареи");
    case 5: return TR("Charger active or fault","Зарядка активна или сбой");
    case 6: return TR("Need valid battery level >= 40%","Нужен заряд от 40%");
    case 7: return TR("RTC alarm active","Активен будильник RTC");
    case 8: return TR("Watchdog active","Активен сторожевой таймер");
    case 9: return TR("Disk sync busy","Идёт запись на диск");
    case 12: return TR("CF option invalid","Ошибка настройки CF");
    case 13: return TR("CF configuration lost","Сбой конфигурации CF");
    case 14: return TR("CF bus unavailable","Шина CF недоступна");
    case 15: return TR("CF transfer busy","Идёт обмен с CF");
    case 16: return TR("CF drive not ready","Карта CF не готова");
    case 17: return TR("CF command busy","Команда CF занята");
    case 18: return TR("CF IDENTIFY failed","Сбой IDENTIFY на CF");
    case 20: return TR("CF busy before sleep","CF занята перед сном");
    case 19: return TR("CF model changed","Модель CF изменилась");
    case 11: return TR("CF recovery failed. Check pda-power","Ошибка CF. См. pda-power");
    case 10: return TR("Requires active 640x480 display","Нужен экран 640x480");
    case 23: return TR("Charge the battery before deep sleep","Зарядите батарею перед глубоким сном");
    case 27: return TR("Unexpected W100 state","Проверьте режим W100");
    case 36: return TR("Check CF mounts and transfers","Проверьте разделы и операции с CF");
    case 37: return TR("Check CF and remove SD before sleep","Проверьте CF и извлеките SD перед сном");
    default: return TR("Check AC, charge, audio, RTC and VGA",
                       "Проверьте питание, заряд, звук, RTC и VGA");
    }
}

/* Offer longer RTC intervals only after a timed wake in this boot. */
static void next_alarm(void) {
    if (!timed_wake || confirm_power!=POWER_MENU) return;
    static const int presets[]={10,60,300,600,1800};
    int seconds=10;
    for (size_t i=0;i<sizeof(presets)/sizeof(presets[0]);i++)
        if (presets[i]>sleep_seconds) { seconds=presets[i]; break; }
    if (seconds>600 && str_value("hw.str.lab_version")==33) seconds=10;
    if (sysctlbyname("hw.str.interval",NULL,NULL,&seconds,sizeof(seconds))<0) {
        XBell(g_dpy,0);
    }
    sleep_seconds=str_value("hw.str.interval");
}

/* An explicit request from the foreground dashboard. No automatic trigger. */
static void sleep_action(void) {
    int quick=confirm_power==POWER_MENU && timed_wake && sleep_seconds>0;
    if (quick) confirm_power=SLEEP_CHECK;
    if (confirm_power==POWER_MENU && sleep_seconds>0) {
        confirm_power=SLEEP_CHECK;
        return;
    }
    if (confirm_power!=SLEEP_CHECK && confirm_power!=SLEEP_READY) return;
    int check=confirm_power==SLEEP_CHECK;
    confirm_power=SLEEP_REPORT;
    sleep_blocked=sleep_mode=sleep_error=sleep_elapsed=0;
    if (system("/usr/bin/pgrep -x '(.*/)?pda_player' >/dev/null; test $? -eq 1")!=0) {
        sleep_error=EBUSY;
        return;
    }
    if (!check && !sleep_input_released()) {
        sleep_error=ECANCELED;
        return;
    }
    static const int modes[]={1,4,2,3};
    for (int i=check?0:3;i<(check?3:4);i++) {
        int mode=modes[i];
        sleep_mode=mode;
        int before=str_value("hw.str.cycles");
        if (before<0 || (mode==3 && str_value("hw.str.interval")!=sleep_seconds)) {
            sleep_error=EAGAIN;
            return;
        }
        if (mode==3) sleep_log(1,0);
        XSync(g_dpy,False);
        int rc=sysctlbyname("hw.str.request",NULL,NULL,&mode,sizeof(mode));
        int err=rc<0?errno:0;
        if (mode==3) sleep_log(0,err);
        if (err!=(mode==4?ECANCELED:0) || str_value("hw.str.frozen")!=0 ||
            str_value("hw.str.phase")!=0 || str_value("hw.str.result")!=err ||
            (mode==3 && (str_value("hw.str.resumed")!=1 ||
                         str_value("hw.str.cycles")!=before+1))) {
            if (err && str_value("hw.str.result")==err)
                sleep_blocked=str_value("hw.str.blocked");
            sleep_error=err?err:EIO;
            return;
        }
    }
    if (check && (sleep_blocked=sleep_gate())!=0) {
        sleep_error=EBUSY;
        return;
    }
    if (check) {
        confirm_power=SLEEP_READY;
        if (quick) sleep_action(); /* repeat input and player checks before mode 3 */
    }
    else sleep_elapsed=str_value("hw.str.elapsed");
}
static int term_size = 1;
#define TERM_SIZE_FILE "/var/db/pda_term_size"

static void set_term_size(int size) {
    FILE *f = fopen(TERM_SIZE_FILE ".new", "w");
    term_size = size;
    if (f) {
        int ok = fprintf(f, "%d\n", size) > 0;
        if (fclose(f) == 0 && ok)
            rename(TERM_SIZE_FILE ".new", TERM_SIZE_FILE);
    }
}

/* 16 x 12 pixel icons, drawn at 3x on both layouts. */
static const uint16_t icons[][12] = {
    {0,0x3c3c,0x7ffe,0xeff7,0xc7eb,0x83df,0xc7bf,0xeff7,0xf81f,0xf00f,0x6006},
    {0,0x7c00,0xfe00,0xffff,0x8001,0xbffd,0xffff,0xffff,0xffff,0xffff,0x7ffe},
    {0xffff,0x8001,0x8001,0x9001,0x8801,0x8401,0x8801,0x91f1,0x8001,0x8001,0x8001,0xffff},
    {0x003e,0x03fe,0x0ffe,0x0fc6,0x0c06,0x0c06,0x0c3e,0x0c7e,0x7c3c,0xfc00,0xfc00,0x7800},
    {0},
    {0x0180,0x0180,0x0990,0x1998,0x318c,0x318c,0x300c,0x300c,0x1818,0x0c30,0x07e0},
    {0x1ff8,0x1008,0x7ffe,0x4002,0x43c2,0x47c2,0x4f82,0x4302,0x4702,0x4602,0x4002,0x7ffe},
    {0x000c,0x001e,0x003e,0x007c,0x00f8,0x01f0,0x03e0,0x07c0,0x0f80,0x1f00,0x1c00,0x3ffe},
    {0x3ff8,0x200c,0x2006,0x2002,0x2ffa,0x2002,0x2ffa,0x2002,0x2fc2,0x2002,0x2002,0x3ffe},
    {0x0810,0x7ffe,0x4812,0x4002,0x7ffe,0x4002,0x5b62,0x4002,0x5b62,0x4002,0x4002,0x7ffe},
    {0x0004,0x4008,0x2010,0x1020,0x0840,0x0480,0x0300,0,0x7ffe,0,0x7ffe},
    {0x03c0,0x07e0,0x07e0,0x07e0,0x03c0,0,0x0ff0,0x1ff8,0x3ffc,0x3ffc,0x3ffc},
    {0x3ffc,0x2004,0x2ff4,0x2ff4,0x2004,0x2db4,0x2004,0x2db4,0x2004,0x2db4,0x2004,0x3ffc},
    {0x07e0,0x1818,0x2104,0x4102,0x4102,0x41e2,0x4002,0x4002,0x4002,0x2004,0x1818,0x07e0},
    {0x000e,0x000e,0x000e,0x038e,0x038e,0x038e,0x738e,0x738e,0x738e,0x738e,0,0x7ffe},
    {0,0x7c3e,0x7e7e,0x4242,0x4242,0x5a5a,0x4242,0x5a5a,0x4242,0x7e7e,0x0180},
    {0,0x0c30,0x33cc,0x6246,0x4242,0x4242,0x4242,0x4242,0x6246,0x33cc,0x0c30},
    {0,0x7ffe,0x4002,0x5002,0x4802,0x4402,0x4802,0x51f2,0x4002,0x7ffe}
};

static int selected = 0;
static int resume_action = -1, restoring;

/* A saved session is a card number, not a command to run at boot. */
static void load_session(void) {
    FILE *f = fopen(SAVED_SESSION, "r");
    int app, tabs;
    if (!f) return;
    if (fscanf(f, "%d %d", &app, &tabs) == 2 && app >= 0 && app < 5 &&
        tabs >= 1 && tabs <= 8)
        selected = resume_action = app;
    fclose(f);
}

/* ---- portrait (tablet position, canvas and turning in ui.h) ---- */

/* the 180 button in the portrait bottom bar */

static void layout(void) {
    for (int i = 0; i < card_count(); i++) {
        Card *c = &cards[i];
        if (page==PERSONAL) {
            c->w=portrait ? CARD_W_PORTRAIT : 144;
            c->h=portrait ? 127 : CARD_H;
            c->x=portrait ? 16+(i%2)*(c->w+14) : 17+(i%4)*154;
            c->y=portrait ? 58+(i/2)*135 : 60+(i/4)*185;
            continue;
        }
        if (portrait) {
            c->x = 16 + (i % 2) * (CARD_W_PORTRAIT + 14);
            c->y = 58 + (i / 2) * (CARD_H + 12);
            c->w = CARD_W_PORTRAIT;
        } else {
            c->x = 20 + (i % 3) * (CARD_W + 15);
            c->y = 60 + (i / 3) * (CARD_H + 15);
            c->w = CARD_W;
        }
        c->h = CARD_H;
    }
}

static void set_portrait(int on) {
    ui_set_portrait(on);
    layout();
}

/* 1 if the desktop has to turn (folded or opened since it was drawn). The
 * start and every turn go to pdagui.log with the time since boot and the
 * hinge switches' reading at that moment (hw.zkbd.hinge, -1 without). */
static int position_changed(int start,int pos) {
    int on = pos == POS_TABLET, hinge = -1;
    size_t len = sizeof(hinge);
    struct timespec ts;

    if (on == portrait && !start)
        return 0;
    sysctlbyname("hw.zkbd.hinge", &hinge, &len, NULL, 0);
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(stderr, "pda_home: %lld.%ld s: position %d, hinge %d: %s\n",
            (long long)ts.tv_sec, ts.tv_nsec / 100000000, pos, hinge,
            on ? "tablet, portrait" : "landscape");
    set_portrait(on);
    return 1;
}

/* ---- time, battery, A/C, volume, backlight ---- */

typedef struct {
    int day, month;
    int min;            /* minute of the day, for the clock */
    int batt;           /* %, -1 unknown */
    int ac;             /* 1 on, 0 off, -1 unknown */
    int chg;            /* SL-C860 charger (hw.zapm.charge): -1 error, 0 off,
                           1 charging, 2 full; -2 unknown */
    int vol;            /* 0..255, -1 no mixer */
    int light, light_min, light_max;   /* -1 unknown */
} PdaStatus;     /* not "Status": an Xlib macro */

static PdaStatus st;

/* delta 0: read the volume into st.vol; else change it by delta */
static void volume(int delta) {
    st.vol = pda_volume(delta);
}

/* delta 0: read the backlight brightness; else change it by delta steps */
static void light(int delta) {
    st.light = pda_light(delta, &st.light_min, &st.light_max);
}

/* The time zone of /etc/localtime (pda_settings changes it) by name in TZ:
 * without TZ the C library reads /etc/localtime only once. */
static void read_zone(void) {
    static const char zi[] = "/usr/share/zoneinfo/";
    char link[256];
    ssize_t n = readlink("/etc/localtime", link, sizeof(link) - 1);

    if (n > 0) {
        link[n] = '\0';
        if (strncmp(link, zi, sizeof(zi) - 1) == 0) {
            setenv("TZ", link + sizeof(zi) - 1, 1);
            tzset();
            return;
        }
    }
    unsetenv("TZ");
    tzset();
}

static void read_status(void) {
    struct apm_power_info pi;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    size_t len;
    int fd;

    st.day = tm->tm_mday;
    st.month = tm->tm_mon + 1;
    st.min = tm->tm_hour * 60 + tm->tm_min;
    static struct battery_display gauge;
    struct timespec now;
    int critical = 0;
    st.batt = st.ac = -1;
    if ((fd = open("/dev/apm", O_RDONLY)) >= 0) {
        memset(&pi, 0, sizeof(pi));
        if (ioctl(fd, APM_IOC_GETPOWER, &pi) == 0) {
            critical = pi.battery_flags & APM_BATT_FLAG_CRITICAL;
            if (pi.battery_life <= 100)
                st.batt = pi.battery_life;
            if (pi.ac_state == APM_AC_ON || pi.ac_state == APM_AC_OFF)
                st.ac = pi.ac_state == APM_AC_ON;
        }
        close(fd);
    }
    len = sizeof(st.chg);
    if (sysctlbyname("hw.zapm.charge", &st.chg, &len, NULL, 0) == -1)
        st.chg = -2;
    clock_gettime(CLOCK_MONOTONIC, &now);
    st.batt = battery_display_update(&gauge, now.tv_sec, st.ac, st.chg, st.batt, critical);
    volume(0);
    light(0);
}

static const char *power_text(int compact) {
    if (st.chg == 1) return compact ? "CHG" : TR("Charging","Зарядка");
    if (st.ac != 1) return compact ? "..." : TR("Measuring","Замер");
    if (st.chg == -1) return compact ? "AC !" : TR("Charge error","Ошибка зарядки");
    if (st.chg == 2) return compact ? "AC end" : TR("Charge stopped","Заряд завершён");
    return compact ? "AC" : TR("External power","От сети");
}

/* Keep the same touch targets in both orientations. */
static int header_action(int x) {
    if (x >= ui_w-104) return CLOCK_APP;
    if (x >= ui_w-210) return 6;
    if (!portrait && x>=224 && x<322) return CALENDAR;
    return -1;
}

#include "desktop31.h"
#include "desktop32.h"

static void dashboard_bar(void) {
    char text[32];
    ui_header(tabs[page][russian]);
    int cf=portrait?226:306;
    int lens=ui_w-218;
    draw_rect(lens-8,14,12,12,2,UI_MINT);
    for (int j=0;j<6;j++) fill_rect(lens+2+j,24+j,3,3,UI_MINT);
    if (busy_cf>=0) {
        fill_rect(cf,12,24,22,busy_cf?UI_ACCENT:UI_PANEL);
        draw_string(cf+4,15,"CF",busy_cf?UI_BG:UI_MUTED,1);
    }
    if (!portrait) {
        draw_rect(236,14,16,16,2,UI_MUTED);
        fill_rect(236,18,16,2,UI_MUTED);
        fill_rect(239,11,2,6,UI_MUTED);
        fill_rect(247,11,2,6,UI_MUTED);
        snprintf(text,sizeof(text),"%02d.%02d",st.day,st.month);
        draw_string(262,16,text,UI_TEXT,1);
        if (st.vol>=0) {
            snprintf(text,sizeof(text),TR("Vol %d%%","Звук %d%%"),st.vol*100/255);
            draw_string(338,16,text,UI_MUTED,1);
        }
    }
    int x=ui_w-204;
    uint16_t ink=(st.batt>=0 && st.batt<=20) || (st.ac==1 && st.chg==-1)
        ? UI_ACCENT : UI_MINT;
    draw_rect(x,15,28,16,2,ink);
    fill_rect(x+28,20,3,6,ink);
    if (st.batt>=0) {
        fill_rect(x+4,19,20*st.batt/100,8,ink);
        snprintf(text,sizeof(text),"%d%%",st.batt);
    } else {
        if (st.chg==1) draw_string(x+10,15,"+",ink,1);
        snprintf(text,sizeof(text),"%s",power_text(1));
    }
    draw_string(x+40,16,text,ink,1);
    fill_rect(ui_w-105,12,1,22,UI_BORDER);
    snprintf(text,sizeof(text),"%02d:%02d",st.min/60,st.min%60);
    draw_string(ui_w-92,8,text,UI_TEXT,2);
}

/* SETTINGS card: -/+ buttons of the volume (row 0) and backlight (row 1) */
#define ROW_Y(c, r) ((c)->y + 86 + (r) * 46)
#define BTN 26

static void draw_level(const Card *c, int row, const char *label, int val, int lo, int hi,
                       uint16_t fg, uint16_t dim) {
    int y = ROW_Y(c, row), bx = c->x + 12 + BTN + 6, bw = c->w - 24 - 2 * (BTN + 6);

    draw_string(c->x + 12, y - 20, label, dim, 1);
    draw_rect(c->x + 12, y, BTN, BTN, 1, fg);
    draw_string(c->x + 12 + 9, y + 5, "-", fg, 1);
    draw_rect(c->x + c->w - 12 - BTN, y, BTN, BTN, 1, fg);
    draw_string(c->x + c->w - 12 - BTN + 9, y + 5, "+", fg, 1);
    draw_rect(bx, y + 4, bw, BTN - 8, 1, dim);
    if (val >= lo && hi > lo)
        fill_rect(bx + 2, y + 6, (bw - 4) * (val - lo) / (hi - lo), BTN - 12, fg);
}

/* -1 / +1 for a tap on a -/+ button of the SETTINGS card, row in *row; 0 otherwise */
static int status_button(int index, int x, int y, int *row) {
    const Card *c = &cards[index];

    for (int r = 0; r < 2; r++) {
        if (y < ROW_Y(c, r) || y >= ROW_Y(c, r) + BTN)
            continue;
        *row = r;
        if (x >= c->x + 12 && x < c->x + 12 + BTN)
            return -1;
        if (x >= c->x + c->w - 12 - BTN && x < c->x + c->w - 12)
            return 1;
    }
    return 0;
}

/* The bitmap font has no star glyph. Use the same mark on cards and tab. */
static void favorite_star(int cx,int y,uint16_t ink) {
    static const uint16_t bits[]={
        0x0040,0x0040,0x00e0,0x00e0,0x1fff,0x0ffe,0x07fc,
        0x03f8,0x03f8,0x03b8,0x071c,0x060c,0x0404
    };
    for (int row=0;row<13;row++)
        for (int col=0;col<13;col++)
            if (bits[row] & (1U<<col)) fill_rect(cx-6+col,y+row,1,1,ink);
}

static void render_dashboard(void) {
    /* Palette */
    uint16_t c_bg      = UI_BG;    /* Slate-900 */
    uint16_t c_card_bg = UI_PANEL;    /* Slate-800 */
    uint16_t c_card_sel= UI_FOCUS;    /* Lighter slate for selected */
    uint16_t c_border  = UI_BORDER;    /* Slate-700 */
    uint16_t c_text    = UI_TEXT; /* Bright white */
    uint16_t c_dim     = UI_MUTED; /* Dim text */
    char buf[48];

    int running=0;
    for (int a=0; a<APPS; a++) running+=children[a]!=0;
    wallpaper_paint(0,0,ui_w,ui_h,wallpaper);
    dashboard_bar();

    /* 3. Cards */
    layout();
    for (int i = 0; i < card_count(); i++) {
        Card *c = &cards[i];
        int is_sel = (i == selected);

        int app = app_at(i), mid = c->x + c->w/2;
        if (app < 0) {
            if (is_sel && app_at(0)>=0)
                draw_rect(c->x,c->y,c->w,c->h,1,c_border);
            continue;
        }
        fill_rect(c->x, c->y, c->w, c->h, is_sel ? c_card_sel : c_card_bg);
        draw_rect(c->x, c->y, c->w, c->h, is_sel ? 3 : 1, is_sel ? UI_ACCENT : c_border);
        if (is_sel) {
            fill_rect(c->x+3,c->y+3,c->w-6,2,UI_ACCENT);
            fill_rect(c->x+c->w-43,c->y,40,5,UI_MINT);
        }
        uint16_t accent = app == 5 ? rgb(224,60,82) : (i < 2 ? UI_ACCENT : UI_MINT);
        fill_rect(c->x+10,c->y+10,22,22,accent);
        char number[2] = {'1'+i,0};
        draw_string(c->x+17,c->y+13,number,c_bg,1);
        if (page==RUNNING) {
            window_control(c->x+c->w-WIN_WIDTH-4,c->y+20,WIN_WIDTH,GLYPH_CLOSE);
        } else if (app < APPS && app != 5) {
            if (pinned & (1U<<app)) favorite_star(c->x+c->w-20,c->y+16,UI_ACCENT);
            else draw_string(c->x+c->w-27,c->y+10,"+",UI_MUTED,2);
        }
        if (app < APPS && children[app]) {
            fill_rect(c->x+10,c->y+c->h-9,c->w-20,3,UI_MINT);
            if (app != SETTINGS_CARD && page!=RUNNING) {
                const char *label=TR("OPEN","ОКНО");
                fill_rect(mid-25,c->y+7,50,20,UI_MINT);
                draw_string(mid-16,c->y+9,label,c_bg,1);
            }
        } else if (page==HOME && app==resume_action && app!=SETTINGS_CARD) {
            const char *label=TR("R Resume","R Вернуть");
            draw_string(mid-4*cells(label),c->y+10,label,c_dim,1);
        }
        const char *title = titles[app][russian];
        if (page==RUNNING && app<APPS && preview[app]) {
            for (int y=0;y<TH;y++)
                memcpy(ui_buf+(c->y+38+y)*ui_w+mid-TW/2,preview[app]+y*TW,TW*2);
            draw_rect(mid-TW/2-1,c->y+37,TW+2,TH+2,1,c_border);
            draw_string(mid-4*cells(title),c->y+134,title,c_text,1);
            continue;
        }
        if (app == SETTINGS_CARD) {
            draw_string(c->x+39,c->y+13,title,c_text,1);
            if (st.batt >= 0) snprintf(buf,sizeof(buf),TR("Battery %d%%","Заряд %d%%"),st.batt);
            else snprintf(buf,sizeof(buf),"%s",power_text(0));
            draw_string(c->x+12,c->y+44,buf,c_text,1);
            draw_level(c,0,TR("Volume","Звук"),st.vol,0,255,accent,c_dim);
            draw_level(c,1,TR("Light","Яркость"),st.light,st.light_min,st.light_max,accent,c_dim);
            continue;
        }
        if (app < APPS) {
            for (int y=0;y<12;y++) for (int x=0;x<16;x++)
                if (icons[app][y] & (0x8000 >> x))
                    fill_rect(mid-24+x*3,c->y+31+y*3,3,3,accent);
        } else {
            const char *label = app == LANGUAGE ? TR("EN","RU") :
                app == THEME ? (paper ? TR("Light","День") : TR("Dark","Ночь")) : "180";
            draw_string(mid-8*cells(label),c->y+33,label,accent,2);
        }
        int compact=page==PERSONAL && (portrait || cells(title)>8);
        draw_string(mid-(compact?4:8)*cells(title),c->y+(compact?76:79),title,c_text,compact?1:2);
        if (app==3 && windows[3]) {
            ui_button(mid-82,c->y+116,94,46,TR("Play / II","Пуск / II"),0);
            ui_button(mid+12,c->y+116,70,46,">>",0);
        } else if (app == 2) {
            const char *sizes[] = {"7x14","9x18","10x20"};
            for (int j=0;j<3;j++) {
                int x=mid-81+j*54;
                fill_rect(x,c->y+124,52,32,j==term_size ? accent : c_bg);
                draw_string(x+26-4*cells(sizes[j]),c->y+132,sizes[j],j==term_size ? c_bg : c_text,1);
            }
        } else {
            const char *desc=descriptions[app][russian];
            if (cells(desc)*8<=c->w-6)
                draw_string(mid-4*cells(desc),c->y+(c->h<150?98:132),desc,c_dim,1);
        }
    }
    ui_footer(ui_h-42);
    for (int t=0;t<PAGE_COUNT;t++) {
        const char *label=t==PERSONAL && portrait?TR("PIM","Личное"):tabs[t][russian];
        if (t==RUNNING) {
            snprintf(buf,sizeof(buf),"%s %d",portrait ? TR("Apps","Окна") : label,running);
            label=buf;
        }
        int x=t*ui_w/PAGE_COUNT, width=(t+1)*ui_w/PAGE_COUNT-x;
        if (t==page) {
            fill_rect(x,ui_h-42,width,42,UI_FOCUS);
            fill_rect(x,ui_h-42,width,3,UI_MINT);
        }
        if (t==FAVOURITES) {
            favorite_star(x+width/2,ui_h-37,UI_ACCENT);
            if (portrait) label=TR("Favs","Избр.");
        }
        draw_string(x+width/2-4*cells(label),ui_h-(t==FAVOURITES?20:28),
                    label,t==page ? UI_MINT : UI_TEXT,1);
    }
    if (app_at(0)<0) {
        const char *heading=page==RUNNING ? TR("No open apps","Нет открытых окон") :
            TR("No favourites","Нет избранных");
        const char *hint=page==RUNNING ? TR("Home   Desktop","Home   На рабочий стол") :
            TR("F or + to pin an app","F или + для добавления");
        draw_string(ui_w/2-8*cells(heading),ui_h/2-38,heading,c_text,2);
        draw_string(ui_w/2-4*cells(hint),ui_h/2+12,hint,UI_MINT,1);
    }
    if (confirm_power) {
        int x = ui_w / 2, y = ui_h / 2;
        int menu=confirm_power==POWER_MENU;
        int report=confirm_power==SLEEP_REPORT;
        const char *title=menu?TR("Power","Питание"):
            report?(sleep_error?TR("Sleep blocked","Сбой перехода"):TR("Resumed","Возврат из сна")):
            TR("Sleep test","Проверка сна");
        fill_rect(x-220,y-120,440,240,c_bg);
        draw_rect(x-220,y-120,440,240,2,UI_MINT);
        draw_string(x-196,y-99,title,c_text,2);
        if (menu) {
            if (timed_wake) {
                ui_button(x-196,y-48,236,48,TR("S   Sleep","S   Сон"),0);
                snprintf(buf,sizeof(buf),TR("T  %d s","T  %d с"),sleep_seconds);
                ui_button(x+52,y-48,144,48,buf,0);
                ui_button(x-196,y+4,392,44,TR("C   Diagnostics","C   Диагностика"),0);
            } else {
                if (sleep_seconds>0)
                    ui_button(x-196,y-48,392,48,str_value("hw.str.lab_version")==33 ?
                        TR("S   Timed sleep","S   Сон по таймеру") :
                        TR("S   Sleep (experimental)","S   Сон (эксперимент)"),0);
                draw_string(x-196,y+14,TR("Y turns off the device","Y выключает устройство"),c_dim,1);
            }
        } else if (report) {
            if (sleep_error) {
                if (sleep_mode==2 && sleep_blocked)
                    snprintf(buf,sizeof(buf),"%s",TR("Power check","Проверка питания"));
                else snprintf(buf,sizeof(buf),"Mode %d    errno %d",sleep_mode,sleep_error);
                draw_string(x-196,y-45,buf,UI_ACCENT,1);
                draw_string(x-196,y-15,sleep_reason(),c_text,1);
                draw_string(x-196,y+15,"sysctl hw.str",c_dim,1);
            } else {
                snprintf(buf,sizeof(buf),"STR    %d s    #%d",sleep_elapsed,str_value("hw.str.cycles"));
                draw_string(x-196,y-36,buf,UI_MINT,1);
                uint32_t wake=(uint32_t)str_value("hw.str.wake");
                if (wake==0x80000000U)
                    snprintf(buf,sizeof(buf),"%s",TR("Wake: RTC alarm","Пробуждение по таймеру RTC"));
                else if (wake==1)
                    snprintf(buf,sizeof(buf),"%s",TR("Wake: Power button","Пробуждение кнопкой Power"));
                else snprintf(buf,sizeof(buf),TR("Wake mask 0x%08x","Маска пробуждения 0x%08x"),(unsigned)wake);
                draw_string(x-196,y-6,buf,c_text,1);
                draw_string(x-196,y+19,TR("Check storage, audio and input","Проверьте карту, звук и ввод"),c_dim,1);
            }
        } else {
            snprintf(buf,sizeof(buf),TR("Wake alarm in %d s","Пробуждение по RTC через %d с"),sleep_seconds);
            draw_string(x-196,y-48,buf,UI_MINT,1);
            draw_string(x-196,y-18,TR("Save work. Stop music and file transfers.",
                "Сохраните данные. Остановите звук и запись."),c_text,1);
            if (confirm_power==SLEEP_READY)
                draw_string(x-196,y+19,TR("Checks passed","Проверки пройдены"),UI_MINT,1);
            else draw_string(x-196,y+12,TR("Risk of data loss. Wake is not guaranteed.",
                "Риск потери данных. Возможен сбой запуска."),UI_ACCENT,1);
        }
        ui_button(x-196,y+54,184,48,report?TR("Q   Close","Q   Закрыть"):TR("Q   Cancel","Q   Отмена"),0);
        if (!report) ui_button(x+12,confirm_power==SLEEP_READY?y+6:y+54,184,48,menu?TR("Y   Shut down","Y   Выключить"):
            confirm_power==SLEEP_CHECK?TR("C   Check","C   Проверить"):TR("S   Sleep","S   Уснуть"),1);
    }
}

/* draw and show a rectangle of the canvas (in portrait turned into the window) */
/* The server already owns every submitted XPutImage. Release the private
 * canvases while another app owns the screen. Always repaint on return. */
#define CANVAS_BYTES (SCREEN_W*SCREEN_H*sizeof(uint16_t))
static uint16_t *canvas(void) {
    void *p=mmap(NULL,CANVAS_BYTES,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if (p==MAP_FAILED) { perror("desktop canvas"); exit(1); }
    return p;
}
static void release_canvases(void) {
    if (fb) munmap(fb,CANVAS_BYTES);
    if (pfb) munmap(pfb,CANVAS_BYTES);
    fb=pfb=ui_buf=NULL;
    g_ximg->data=NULL;
}
static void show(int x, int y, int w, int h) {
    if (!fb) fb=canvas();
    if (portrait && !pfb) pfb=canvas();
    if (!portrait && pfb) { munmap(pfb,CANVAS_BYTES); pfb=NULL; }
    ui_buf=portrait?pfb:fb;
    g_ximg->data=(char *)fb;
    if (panel) draw_panel();
    else if (popup==FIND_ALL || popup==PICK_APP) overlay();
    else if (y==0 && h==48) dashboard_bar();
    else { render_dashboard(); overlay(); }
    if (portrait) {
        to_window_rect(&x, &y, &w, &h);
        turn_rect(x, y, w, h);
    }
    ui_present(g_dpy, g_win, g_gc, g_ximg, x, y, w, h);
    XFlush(g_dpy);
}

/* The launcher owns only direct children. Keep a single window per tool. */
static void dashboard(void) {
    foreground = -1;
    read_zone();
    read_status();
    position_changed(0,read_position());
    XMapRaised(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, RevertToParent, CurrentTime);
    show(0,0,ui_w,ui_h);
}

static int child_pipe[2]={-1,-1};
static void child_event(int sig) {
    int saved=errno;
    (void)sig;
    (void)write(child_pipe[1],"x",1);
    errno=saved;
}
/* Keep the launch list in RAM. Foreground first, no shutdown or lab commands. */
static void live_apps(void) {
    char ids[64]="";
    for (int i=-1;i<APPS;i++) {
        int a=i<0?foreground:i;
        if (a<0 || a==5 || a==6 || !children[a] || (i>=0 && a==foreground)) continue;
        char item[12];
        snprintf(item,sizeof(item),"%s%d",*ids?" ":"",a);
        strlcat(ids,item,sizeof(ids));
    }
    session_put("live",ids);
}
static void reap(void) {
    pid_t pid;
    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0)
        for (int a=0; a<APPS; a++) if (children[a]==pid) {
            if (closing==a) closing=-1;
            free(preview[a]); preview[a]=NULL;
            children[a]=0;
            live_apps();
            windows[a]=None;
            if (foreground==a) dashboard();
            else if (foreground<0) show(0,0,ui_w,ui_h);
        }
}

static void confirm_close(int app) {
    if (app<0 || app>=APPS || !children[app]) return;
    open_panel(TASK_PANEL);
    saved_view=0;
    closing=app;
    close_pid=children[app];
    close_from_running=1;
}

static void switch_home(int destination) {
    /* A game may be writing directly to the W100 outside X. */
    if (foreground==5) return;
    if (foreground>=0) {
        Window focus;
        int revert;
        XGetInputFocus(g_dpy,&focus,&revert);
        if (focus==None || focus==PointerRoot || focus==g_win) return;
        if (foreground==0) {
            XClassHint hint={0};
            XWindowAttributes attr;
            if (!XGetClassHint(g_dpy,focus,&hint)) return;
            int catalog=hint.res_name && !strcmp(hint.res_name,"pda_games");
            XFree(hint.res_name);
            XFree(hint.res_class);
            if (!catalog || !XGetWindowAttributes(g_dpy,focus,&attr) ||
                attr.map_state!=IsViewable) return;
        }
        windows[foreground]=focus;
        capture(foreground);
    }
    dismiss(); open_panel(0);
    page=destination;
    selected=0;
    dashboard();
}

/* A saved window may have closed just before it was selected. */
static int xerror(Display *d, XErrorEvent *e) {
    (void)d;
    fprintf(stderr,"pda_home: X error %d on %lu\n", e->error_code,e->resourceid);
    return 0;
}

static const char *lab_once;
static void launch_app(int action) {
    pid_t pid;

    if (action < 0) return;
    if (action >= APPS) {
        if (action==LANGUAGE) russian=!russian;
        if (action==THEME) paper=!paper;
        if (action==ROTATE) { flip=!flip; save_flip(); }
        save_desktop();
        return;
    }
    if (children[action]) {
        Window focus = windows[action], top = focus, root, parent, *list;
        unsigned n;
        XWindowAttributes attr;
        if (!focus || !XGetWindowAttributes(g_dpy,focus,&attr) || attr.map_state!=IsViewable) return;
        while (XQueryTree(g_dpy,top,&root,&parent,&list,&n)) {
            XFree(list);
            if (!parent || parent==root) break;
            top=parent;
        }
        XUnmapWindow(g_dpy,g_win);
        XRaiseWindow(g_dpy,top);
        if (*launch_path) send_document(focus);
        XSetInputFocus(g_dpy,focus,RevertToParent,CurrentTime);
        XFlush(g_dpy);
        foreground=action;
        live_apps();
        release_canvases();
        return;
    }
    int open=0;
    for (int a=0;a<APPS;a++) open+=!!children[a];
    if (open>=6 && action!=5) { page=RUNNING; selected=0; return; }
    if (action == 5 && !confirm_power) {
        sleep_seconds = str_value("hw.str.interval");
        timed_wake = sleep_seconds>=10 && str_value("hw.str.verified")==1 &&
            str_value("hw.str.cycles")>0;
        confirm_power = POWER_MENU;
        return;
    }
    confirm_power = 0;
    if (action==5) {
        pid=fork();
        if (pid==0) {
            execl("/usr/bin/pda_home","pda_home","--poweroff",(char *)NULL);
            execl("/sbin/shutdown","shutdown","-p","now",(char *)NULL);
            _exit(1);
        }
        if (pid>0) { foreground=5; children[5]=pid; }
        else notify(TR("Cannot shut down","Ошибка выключения"));
        return;
    }
    if (action < 5) {
        char key[2] = { '0' + action, 0 };
        session_put("app", key);
    }
    XUnmapWindow(g_dpy,g_win);
    XFlush(g_dpy);
    release_canvases();
    pid = fork();
    if (pid == 0) {
        (void)setpgid(0,0);
        char desktop[32];
        snprintf(desktop,sizeof(desktop),"%lu",g_win);
        setenv("RETTYX_DESKTOP",desktop,1);
        if (*launch_path) setenv("PDA_DOCUMENT",launch_path,1);
        if (restoring) setenv("PDA_RESTORE", restoring==3?"sleep":restoring==2?"workspace":"1", 1);
        if (action==LIBRARY || action==POCKET || action==MAPS) {
            char home[32];
            snprintf(home,sizeof(home),"%lu",g_win);
            const char *app=action==MAPS?"pda_maps":action==POCKET?"pda_unix":"pda_library";
            execlp(app,app,home,(char *)NULL);
        } else if (action >= NOTES) {
            char tool[12], home[32];
            snprintf(tool,sizeof(tool),"%d",action-NOTES);
            snprintf(home,sizeof(home),"%lu",g_win);
            execl("/usr/bin/pda_personal","pda_personal",tool,home,(char *)NULL);
        } else if (action == 7) {
            execl("/usr/bin/pda_draw", "pda_draw", (char *)NULL);
        } else if (action == 6) {
            if (lab_once) sleep(4); /* let X startup finish setting focus */
            execl("/usr/bin/power_lab", "power_lab", lab_once, (char *)NULL);
            execl("/usr/bin/pda-term", "pda-term", "-title", "Battery", "-e",
                  "/bin/sh", "-c", "pda-power; echo; echo 'Enter  Back'; read answer", NULL);
        } else if (action == 0) {
            /* Game catalog: Doom, NES ROMs from /games/roms */
            execl("/usr/bin/pda_games", "pda_games", (char *)NULL);
        } else if (action == 1) {
            setenv("NNN_BMS", "g:/games;r:/games/roms;s:/games/saves;e:/exchange;d:/sd;h:/root", 1);
            char home[32];
            snprintf(home,sizeof(home),"%lu",g_win);
            execl("/usr/bin/pda_files", "pda_files", home, (char *)NULL);
        } else if (action == 2) {
            execl("/usr/bin/pda-term", "pda-term", NULL);
        } else if (action == 3) {
            char home[32];
            snprintf(home,sizeof(home),"%lu",g_win);
            execl("/usr/bin/pda_media","pda_media",home,(char *)NULL);
        } else if (action == SETTINGS_CARD) {
            execl("/usr/bin/pda_settings", "pda_settings", (char *)NULL);

        }
        exit(1);
    } else if (pid > 0) {
        (void)setpgid(pid,pid);
        children[action]=pid;
        foreground=action;
        live_apps();
    } else dashboard();
}

/* boot measurement (apps/boottime): the desktop is on the screen */
static void boot_mark(void) {
    struct timespec ts;
    FILE *f = fopen("/var/run/boottime.txt", "a");
    if (!f) return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(f, "%lld.%03ld pda_home drawn\n", (long long)ts.tv_sec, ts.tv_nsec / 1000000);
    fclose(f);
}

static int card_at(int x, int y) {
    for (int i = 0; i < card_count(); i++)
        if (x >= cards[i].x && x < cards[i].x + cards[i].w &&
            y >= cards[i].y && y < cards[i].y + cards[i].h)
            return i;
    return -1;
}

static void hide_cursor(Display *d, Window w) {
    XColor blank = {0};
    Pixmap mask = XCreateBitmapFromData(d,w,"",1,1);
    Cursor hidden = XCreatePixmapCursor(d,mask,mask,&blank,&blank,0,0);
    XFreePixmap(d,mask);
    XDefineCursor(d,w,hidden);
    XFreeCursor(d,hidden);
}

static int shutdown_screen(const char *why) {
    /* X can fail or hang. The parent must still power off. */
    pid_t splash=fork();
    if (splash!=0) {
        if (splash>0) sleep(2);
        execl("/sbin/shutdown","shutdown","-p","now",why,(char *)NULL);
        if (splash>0) kill(splash,SIGTERM);
        return 1;
    }
    alarm(15);
    Display *d=XOpenDisplay(NULL);
    if (d && DefaultDepth(d,DefaultScreen(d))==16) {
        int scr=DefaultScreen(d);
        XSetWindowAttributes attr={.override_redirect=True};
        Window w=XCreateWindow(d,DefaultRootWindow(d),0,0,640,480,0,CopyFromParent,
            InputOutput,CopyFromParent,CWOverrideRedirect,&attr);
        ui_preferences(); ui_font(d); load_flip();
        ui_set_portrait(read_position()==POS_TABLET);
        fb=canvas();
        if (portrait) pfb=canvas();
        ui_buf=portrait?pfb:fb;
        XImage *im=XCreateImage(d,DefaultVisual(d,scr),16,ZPixmap,0,(char *)fb,640,480,16,0);
        if (im && ui_buf && fb) {
            int x=ui_w/2,y=ui_h/2;
            fill_rect(0,0,ui_w,ui_h,UI_BG);
            rettyx_logo(x-140,y-112,8);
            draw_string(x-16,y-45,"Z860",UI_MINT,1);
            const char *title=TR("Shutting down","Выключение");
            const char *hint=TR("Saving data. Keep the card inserted.","Сохраняем данные. Не извлекайте карту.");
            draw_string(x-8*cells(title),y-14,title,UI_TEXT,2);
            draw_string(x-4*cells(hint),y+38,hint,UI_MUTED,1);
            for (int j=0;j<7;j++) fill_rect(x-68+j*20,y+88,16,4,j<3?UI_ACCENT:UI_MINT);
            if (portrait) turn_rect(0,0,640,480);
            hide_cursor(d,w);
            XMapRaised(d,w);
            XSetInputFocus(d,w,RevertToParent,CurrentTime);
            ui_present(d,w,DefaultGC(d,scr),im,0,0,640,480);
            XSync(d,False);
            sleep(12); /* stay mapped until X is stopped */
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc>=2 && !strcmp(argv[1],"--poweroff"))
        return shutdown_screen(argc>2?argv[2]:"reTTYx Z860");
    FILE *prefs = fopen(TERM_SIZE_FILE, "r");
    if (prefs) {
        int size = fgetc(prefs);
        if (size >= '0' && size <= '2')
            term_size = size - '0';
        fclose(prefs);
    }
    char *disp_env = getenv("DISPLAY");
    if (!disp_env || !*disp_env) {
        fprintf(stderr, "Error: DISPLAY environment variable not set. Run startx first.\n");
        return 1;
    }

    /* Retry connecting to X11 in case the display server is finishing startup */
    for (int retry = 0; retry < 15; retry++) {
        g_dpy = XOpenDisplay(NULL);
        if (g_dpy) break;
        usleep(200000);
    }
    if (!g_dpy) {
        fprintf(stderr, "Error: Cannot open X11 display. Run startx first.\n");
        return 1;
    }

    int scr = XDefaultScreen(g_dpy);
    Window root = XDefaultRootWindow(g_dpy);
    Visual *vis = XDefaultVisual(g_dpy, scr);
    int depth = XDefaultDepth(g_dpy, scr);

    g_win = XCreateSimpleWindow(g_dpy, root, 0, 0, SCREEN_W, SCREEN_H, 0,
                                XBlackPixel(g_dpy, scr), XBlackPixel(g_dpy, scr));

    XStoreName(g_dpy, g_win, "pda_home");
    XClassHint class_hint = { "pda_home", "pda_home" };
    XSetClassHint(g_dpy, g_win, &class_hint);

    XSizeHints size_hints;
    memset(&size_hints, 0, sizeof(size_hints));
    size_hints.flags = 0x0c; /* PPosition | PSize */
    size_hints.x = 0;
    size_hints.y = 0;
    size_hints.width = SCREEN_W;
    size_hints.height = SCREEN_H;
    XSetWMNormalHints(g_dpy, g_win, &size_hints);

    /* Tell window manager to not intercept mapping - display full-screen immediately */
    XSetWindowAttributes win_attr;
    memset(&win_attr, 0, sizeof(win_attr));
    win_attr.override_redirect = 1;
    XChangeWindowAttributes(g_dpy, g_win, CWOverrideRedirect, &win_attr);

    XSelectInput(g_dpy, g_win, KeyPressMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | ExposureMask);
    XMapWindow(g_dpy, g_win);
    XRaiseWindow(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, 2 /* RevertToParent */, 0 /* CurrentTime */);

    g_gc = XCreateGC(g_dpy, g_win, 0, NULL);
    ui_buf=fb=canvas();
    g_ximg = XCreateImage(g_dpy, vis, depth, 2, 0, (char *)fb, SCREEN_W, SCREEN_H, 16, 0);
    if (!g_ximg) {
        fprintf(stderr, "Error: Failed to create XImage.\n");
        return 1;
    }

    ui_preferences();
    prefs=fopen(DESKTOP_PREFS,"r");
    if (prefs) {
        if (fscanf(prefs,"%*d%*d%*u%d",&wallpaper)!=1 || wallpaper<0 || wallpaper>2)
            wallpaper=0;
        int a[4];
        if (fscanf(prefs,"%d%d%d%d",a,a+1,a+2,a+3)==4) {
            int ok=1;
            for (int i=0;i<4;i++) {
                if (a[i]<0 || a[i]>=APPS || a[i]==4 || a[i]==5) ok=0;
                for (int j=0;j<i;j++) if (a[i]==a[j]) ok=0;
            }
            if (ok) memcpy(home_apps,a,sizeof(a));
        }
        fclose(prefs);
    }
    if (argc == 2 && !strcmp(argv[1], "--startup")) {
        /* The hardware X server already runs with -nocursor. */
        hide_cursor(g_dpy,g_win);
        rettyx_startup();
        ui_present(g_dpy, g_win, g_gc, g_ximg, 0, 0, SCREEN_W, SCREEN_H);
        XSync(g_dpy, False);
        /* Keep startup short. Do not launch apps from taps on the splash. */
        for (int i=0; i<15; i++) {
            XEvent input;
            if (XCheckWindowEvent(g_dpy,g_win,KeyPressMask|ButtonPressMask,&input))
                break;
            usleep(100000);
        }
        XUndefineCursor(g_dpy,g_win);
    }
    ui_font(g_dpy);
    XSetErrorHandler(xerror);
    /* C860 Home sends XT 0x3e (F4). Allow Caps Lock and Num Lock. */
    KeyCode home_key=XKeysymToKeycode(g_dpy,XK_F4);
    KeyCode tab_key=XKeysymToKeycode(g_dpy,XK_Tab);
    const unsigned locks[]={0,LockMask,Mod2Mask,LockMask|Mod2Mask};
    for (unsigned i=0;i<4;i++) {
        if (home_key) XGrabKey(g_dpy,home_key,locks[i],root,False,GrabModeAsync,GrabModeAsync);
        if (tab_key) XGrabKey(g_dpy,tab_key,ControlMask|locks[i],root,False,GrabModeAsync,GrabModeAsync);
    }
    read_zone();
    read_status();
    load_flip();
    set_portrait(0);
    disk_sample();
    load_session();
    live_apps();
    if (access(SLEEP_PENDING,F_OK)==0) {
        open_panel(TASK_PANEL);
        saved_view=2;
        load_workspace();
        if (!saved_count) open_panel(0);
        unlink(SLEEP_PENDING);
    }
    position_changed(1,read_position());
    show(0, 0, ui_w, ui_h);
    XSync(g_dpy, False);
    boot_mark();
    /* Confirm only after X has displayed the new desktop. */
    if (!access("/exchange/w33.try",F_OK) && str_value("hw.str.lab_version")==33 &&
        !rename("/exchange/w33.try","/exchange/w33.ok")) sync();

    struct display_power power;
    watch_display_power(g_dpy, &power);
    struct timespec last_status, now;
    clock_gettime(CLOCK_MONOTONIC, &last_status);

    if (pipe2(child_pipe,O_NONBLOCK|O_CLOEXEC)==0)
        signal(SIGCHLD,child_event);
    /* Consume the marker before forking. Never repeat on X restart. */
    static const struct { int kernel; const char *pending, *used, *option; } jobs[] = {
        {32, "/exchange/w32.start", "/exchange/w32.used", "--night32"},
        {23, "/exchange/w23.start", "/exchange/w23.used", "--batch"},
        {22, "/exchange/panel22.once", "/exchange/panel22.used", "--panel"},
        {20, "/exchange/w20.once", "/exchange/w20.used", "--overnight"}
    };
    for (unsigned i=0;i<sizeof(jobs)/sizeof(jobs[0]);i++) {
        if (access(jobs[i].pending,F_OK) || str_value("hw.str.lab_version")!=jobs[i].kernel ||
            rename(jobs[i].pending,jobs[i].used)) continue;
        sync();
        lab_once=jobs[i].option;
        launch_app(6);
        lab_once=NULL;
        break;
    }
    int running = 1;
    while (running) {
        reap();
        XEvent ev;
        int need_redraw = 0;

        /* no event: every 0.5 s the position of the screen, every 2 s the
         * status line and card (battery, Fn+1..4 in the kernel) */
        if (!XPending(g_dpy)) {
            fd_set fds;
            struct timeval tv = { 0, 500000 };
            if (power.dark) {
                /* Retain child reaping while waiting for the wake event. */
                tv = (struct timeval){ 15, 0 };
                for (int a=0; a<APPS; a++) if (children[a]) tv.tv_sec=1;
            }

            FD_ZERO(&fds);
            int nfds=ConnectionNumber(g_dpy)+1;
            if (child_pipe[0]>=0) {
                FD_SET(child_pipe[0],&fds);
                if (nfds<=child_pipe[0]) nfds=child_pipe[0]+1;
                if (foreground>=0 || power.dark) tv=(struct timeval){30,0};
            }
            FD_SET(ConnectionNumber(g_dpy), &fds);
            int ready=select(nfds,&fds,NULL,NULL,&tv);
            if (ready<0) continue;
            if (ready && child_pipe[0]>=0 && FD_ISSET(child_pipe[0],&fds)) {
                char signals[64];
                while (read(child_pipe[0],signals,sizeof(signals))>0) {}
                continue;
            }
            if (ready==0) {
                PdaStatus old = st;

                if (foreground>=0 || power.dark) continue;
                int position=read_position();
                if (position==POS_CLOSED) continue;
                if (position_changed(0,position)) {
                    show(0, 0, ui_w, ui_h);
                    continue;
                }
                clock_gettime(CLOCK_MONOTONIC, &now);
                if (now.tv_sec - last_status.tv_sec < 2)
                    continue;
                last_status = now;
                if (popup) continue;
                if (panel==MONITOR) {
                    monitor_sample(0);
                    show(20,104,ui_w-40,320);
                    continue;
                }
                if (panel==ENERGY) {
                    static time_t plotted;
                    read_status();
                    if (old.batt!=st.batt || old.ac!=st.ac || old.chg!=st.chg ||
                        now.tv_sec-plotted>=30) {
                        show(0,98,ui_w,260);
                        plotted=now.tv_sec;
                    }
                    continue;
                }
                if (panel && panel!=QUICK) continue;
                read_status();
                int previous=busy_cf;
                if (!panel) disk_sample();
                if (!panel && notifications()) { show(0,0,ui_w,ui_h); continue; }
                if (memcmp(&old,&st,sizeof(st)) || previous!=busy_cf) {
                    int levels=old.batt!=st.batt || old.ac!=st.ac || old.chg!=st.chg ||
                        old.vol!=st.vol || old.light!=st.light;
                    if (panel || confirm_power || levels) show(0,0,ui_w,ui_h);
                    else show(0,0,ui_w,48);
                }
                continue;
            }
        }
        XNextEvent(g_dpy, &ev);
        if (display_changed(g_dpy, &power, &ev)) {
            if (!power.dark && foreground>=0 && foreground!=0 && foreground!=5) {
                /* VRAM may have changed without an X visibility transition.
                 * Ask the focused client to repaint. Never clear its pixels. */
                Window focus;
                int revert;
                XGetInputFocus(g_dpy,&focus,&revert);
                if (focus!=None && focus!=PointerRoot && focus!=g_win) {
                    XEvent paint={0};
                    paint.xexpose.type=Expose;
                    paint.xexpose.window=focus;
                    paint.xexpose.width=SCREEN_W;
                    paint.xexpose.height=SCREEN_H;
                    XSendEvent(g_dpy,focus,False,ExposureMask,&paint);
                    XFlush(g_dpy);
                }
            }
            if (!power.dark && foreground<0) {
                position_changed(0,read_position());
                read_status();
                show(0,0,ui_w,ui_h);
            }
            continue;
        }

        if (!confirm_power && ev.type==KeyPress && ev.xkey.keycode==home_key &&
            !(ev.xkey.state & ~(LockMask|Mod2Mask))) {
            switch_home(foreground<0 && page==HOME && !panel && !popup ? RUNNING : HOME);
            continue;
        }
        if (!confirm_power && ev.type==ClientMessage &&
            ev.xclient.message_type==XInternAtom(g_dpy,"PDA_MINIMIZE",False)) {
            Window focus;
            int revert;
            XGetInputFocus(g_dpy,&focus,&revert);
            if (foreground>=0 && (focus==(Window)ev.xclient.data.l[0] ||
                (foreground==1 && !ev.xclient.data.l[0]))) switch_home(HOME);
            continue;
        }
        if (!confirm_power && ((ev.type==KeyPress && (ev.xkey.state & ControlMask) &&
                XLookupKeysym(&ev.xkey,0)==XK_Tab) ||
                (ev.type==ClientMessage && ev.xclient.message_type==XInternAtom(g_dpy,"PDA_HOME",False)))) {
            switch_home(RUNNING);
            continue;
        }
        if (foreground>=0) continue;
        if (ev.type == Expose) {
            need_redraw = 1;
        } else if (popup) {
            popup_input(&ev);
            need_redraw=ev.type==KeyPress || ev.type==ButtonPress;
        } else if (panel) {
            panel_input(&ev);
            need_redraw=ev.type==KeyPress || ev.type==ButtonPress;
        } else if (!confirm_power && ev.type==KeyPress && XLookupKeysym(&ev.xkey,0)==XK_c) {
            open_panel(QUICK);
            need_redraw=1;
        } else if (confirm_power) {
            if (ev.type == KeyPress) {
                KeySym k = XLookupKeysym(&ev.xkey, 0);
                if (k == XK_y && confirm_power==POWER_MENU)
                    launch_app(5);
                else if (k==XK_t && confirm_power==POWER_MENU) next_alarm();
                else if (k==XK_c && confirm_power==POWER_MENU && timed_wake)
                    confirm_power=SLEEP_CHECK;
                else if ((k==XK_s && (confirm_power==POWER_MENU || confirm_power==SLEEP_READY)) ||
                         (k==XK_c && confirm_power==SLEEP_CHECK))
                    sleep_action();
                else if (k == XK_q || k == XK_Escape || k == XK_Left || k == XK_n)
                    confirm_power = 0;
            } else if (ev.type == ButtonPress) {
                int x = ev.xbutton.x, y = ev.xbutton.y;
                if (portrait) to_portrait(x, y, &x, &y);
                x -= ui_w / 2;
                y -= ui_h / 2;
                if (confirm_power==POWER_MENU && timed_wake && y>=4 && y<48 && x>=-196 && x<196)
                    confirm_power=SLEEP_CHECK;
                else if (confirm_power==POWER_MENU && y>=-48 && y<0 && x>=-196 && x<196) {
                    if (!timed_wake || x<40) sleep_action();
                    else if (x>=52) next_alarm();
                }
                else if (confirm_power==SLEEP_READY && y>=6 && y<54 && x>=12 && x<196)
                    sleep_action();
                else if (y>=54 && y<102) {
                    if (x>=12 && x<196) {
                        if (confirm_power==POWER_MENU) launch_app(5);
                        else if (confirm_power==SLEEP_CHECK) sleep_action();
                    } else if (x>=-196 && x< -12) confirm_power=0;
                }
            }
            need_redraw = 1;
        } else if (ev.type==KeyPress && (XLookupKeysym(&ev.xkey,0)==XK_slash ||
                    XLookupKeysym(&ev.xkey,0)==XK_s)) {
            find_all(); need_redraw=1;
        } else if (ev.type==KeyPress && XLookupKeysym(&ev.xkey,0)==XK_e && app_at(selected)>=0) {
            if (page==HOME && selected<4) pick_app();
            else if (app_at(selected)<APPS && app_at(selected)!=5) popup=CARD_MENU;
            need_redraw=1;
        } else if (ev.type==ButtonRelease && held>=0) {
            int x=ev.xbutton.x,y=ev.xbutton.y,slot=held;
            held=-1;
            if (portrait) to_portrait(x,y,&x,&y);
            if (slot==card_at(x,y)) {
                selected=slot;
                int app=app_at(slot);
                if (app>=0 && app<APPS && app!=5 && ev.xbutton.time-pressed>=550) popup=CARD_MENU;
                else launch_app(app);
            }
            need_redraw=1;
        } else if (ev.type == MotionNotify) {
            int mx = ev.xmotion.x, my = ev.xmotion.y, i;
            if (portrait)
                to_portrait(mx, my, &mx, &my);
            i = card_at(mx, my);
            if (i >= 0 && selected != i) {
                selected = i;
                need_redraw = 1;
            }
        } else if (ev.type == ButtonPress) {
            int bx = ev.xbutton.x, by = ev.xbutton.y, i, row, d;
            if (portrait)
                to_portrait(bx, by, &bx, &by);
            if (by>=0 && by<46 && bx>=0 && bx<138) {
                open_panel(QUICK);
                show(0,0,ui_w,ui_h);
                continue;
            }
            held=-1;
            if (by>=0 && by<46 && bx>=ui_w-234 && bx<ui_w-210) {
                find_all(); show(0,0,ui_w,ui_h); continue;
            }
            if (by>=0 && by<46 && header_action(bx)>=0) {
                if (header_action(bx)==6) open_panel(ENERGY);
                else launch_app(header_action(bx));
                need_redraw=1;
                continue;
            }
            i = card_at(bx, by);
            int app=app_at(i<0 ? 0 : i);
            if (by>=ui_h-42 && bx>=0 && bx<ui_w) {
                int tab=((bx+1)*PAGE_COUNT-1)/ui_w;
                if (tab==RUNNING && page==RUNNING) open_panel(TASK_PANEL);
                else { page=tab; selected=0; }
                need_redraw=1;
            } else if (page==RUNNING && i>=0 && bx>=cards[i].x+cards[i].w-WIN_WIDTH-4 && by<cards[i].y+39) {
                confirm_close(app);
                need_redraw=1;
            } else if (page!=RUNNING && i>=0 && bx>=cards[i].x+cards[i].w-37 && by<cards[i].y+42) {
                pin(app);
                need_redraw=1;
            } else if (page!=RUNNING && i>=0 && app==3 && windows[3] && by>=cards[i].y+116) {
                XEvent msg={0};
                msg.xclient.type=ClientMessage; msg.xclient.window=windows[3];
                msg.xclient.message_type=XInternAtom(g_dpy,"PDA_MEDIA",False);
                msg.xclient.format=32;
                msg.xclient.data.l[0]=bx<cards[i].x+cards[i].w/2+12?3:8;
                XSendEvent(g_dpy,windows[3],False,NoEventMask,&msg);
                XFlush(g_dpy);
            } else if (page!=RUNNING && i >= 0 && app == 2 && by >= cards[i].y + 120) {
                int x = bx - cards[i].x - cards[i].w / 2 + 81;
                if (x >= 0 && x < 162 && by < cards[i].y + 160)
                    set_term_size(x / 54);
                selected = i;
                need_redraw = 1;
            } else if (page!=RUNNING && i >= 0 && app == SETTINGS_CARD && (d = status_button(i, bx, by, &row)) != 0) {
                if (row == 0)
                    volume(d * 16);
                else
                    light(d);
                selected = i;
                need_redraw = 1;
            } else if (i >= 0) {
                selected = i;
                held=i; pressed=ev.xbutton.time;
                need_redraw = 1;
            }
        } else if (page==RUNNING && ev.type==KeyPress && XLookupKeysym(&ev.xkey,0)==XK_x) {
            confirm_close(app_at(selected));
            need_redraw=1;
        } else if (ev.type==KeyPress && XLookupKeysym(&ev.xkey,0)==XK_Tab) {
            page=(page+1)%PAGE_COUNT;
            selected=0; need_redraw=1;
        } else if (ev.type==KeyPress && XLookupKeysym(&ev.xkey,0)==XK_f) {
            pin(app_at(selected)); need_redraw=1;
        } else if (ev.type==KeyPress && XLookupKeysym(&ev.xkey,0)==XK_p) {
            page=PERSONAL; selected=0; need_redraw=1;
        } else if (ev.type==KeyPress && (XLookupKeysym(&ev.xkey,0)==XK_q || XLookupKeysym(&ev.xkey,0)==XK_Escape)) {
            page=HOME; selected=0; need_redraw=1;
        } else if (ev.type == KeyPress && portrait) {
            /* the keys beside the screen: jog Up/Down, OK Enter, Cancel Esc */
            KeySym k = XLookupKeysym(&ev.xkey, 0);
            if (k == XK_Up) {
                selected = (selected + card_count() - 1) % card_count();
                need_redraw = 1;
            } else if (k == XK_Down) {
                selected = (selected + 1) % card_count();
                need_redraw = 1;
            } else if (k == XK_Right || k == XK_Return || k == XK_KP_Enter) {
                launch_app(app_at(selected));
                need_redraw = 1;
            }
        } else if (ev.type == KeyPress) {
            KeySym k = XLookupKeysym(&ev.xkey, 0);
            if (k==XK_m || k==XK_u) {
                launch_app(k==XK_m ? MAPS : POCKET);
                continue;
            }
            if (k==XK_l) {
                launch_app(LIBRARY);
                need_redraw=1;
            } else if (k == XK_d) {
                launch_app(SKETCH);
                need_redraw = 1;
            } else if (k == XK_b) {
                launch_app(6);
                need_redraw = 1;
            } else if (k == XK_r && resume_action >= 0) {
                page = HOME;
                selected = resume_action;
                restoring = 1;
                launch_app(resume_action);
                restoring = 0;
                need_redraw = 1;
            } else if (k == XK_t) {
                page=HOME; selected = 2;
                set_term_size((term_size + 1) % 3);
                need_redraw = 1;
            } else if (k >= XK_1 && k < XK_1 + (KeySym)card_count()) {
                selected = (int)(k - XK_1);
                launch_app(app_at(selected));
                need_redraw = 1;
            } else if (k >= XK_KP_1 && k < XK_KP_1 + (KeySym)card_count()) {
                selected = (int)(k - XK_KP_1);
                launch_app(app_at(selected));
                need_redraw = 1;
            } else if (k == XK_Left) {
                selected = (selected + card_count() - 1) % card_count();
                need_redraw = 1;
            } else if (k == XK_Right) {
                selected = (selected + 1) % card_count();
                need_redraw = 1;
            } else if (k == XK_Up || k == XK_Down) {
                selected = (selected + card_count()/2) % card_count();
                need_redraw = 1;
            } else if (k == XK_Return || k == XK_KP_Enter || k == XK_space) {
                launch_app(app_at(selected));
                need_redraw = 1;
            }
        }

        if (need_redraw && foreground<0)
            show(0, 0, ui_w, ui_h);
    }

    XCloseDisplay(g_dpy);
    return 0;
}
