/* One X client per tool. Only the clock polls while covered. */
#include <sys/stat.h>
#include <sys/select.h>
#include <unistd.h>
#include <X11/keysym.h>
#include "ui.h"
#include "display_power.h"
#include "personal.h"
#include "document.h"
#include "vcard.h"

enum { QUIT=1, HOME, NEW, FIND, PREV, NEXT, SAVE, DELETE_ITEM, CANCEL,
       BACK, CLEAR, COPY, PASTE, LANG, SHIFT, SPACE, EARLIER, LATER, NOW,
       START, RESET, MINUS, PLUS, TIMER, ALARM, HOUR, MINUTE,
       FIELD=40, ROW=50, MARK=60, DATE=70, KEY=110, CALC=180 };
typedef struct { int x,y,w,h,id; } Hit;
static Hit hits[100];
static int nh,kind,editing,field,confirm,offset,rows,count,ru,shift;
static Entry draft,original,list[9];
static char query[1024],buf[256];
static const char *error;
static Display *d;
static Window win;
static int ask_close;

static void button(int x,int y,int w,int h,int id,const char *label,int on) {
    hits[nh++]=(Hit){x,y,w,h,id};
    ui_button(x,y,w,h,label,on);
}

static void bar(int i,int n,int y,int id,const char *label,int on) {
    button(i*ui_w/n,y,ui_w/n,46,id,label,on);
}

static void line(int x,int y,int width,const char *s,uint16_t color) {
    char part[192];
    int n=0;
    while (*s && width>=8 && n<188) {
        int len=1;
        while ((s[len]&0xc0)==0x80 && len<4) len++;
        memcpy(part+n,s,len);
        n+=len;
        s+=len;
        width-=8;
    }
    part[n]=0;
    draw_string(x,y,part,color,1);
}

static void calendar(void) {
    struct tm t;
    if (!parse_day(day,&t)) return;
    int first=(t.tm_wday+7-(t.tm_mday%7))%7;
    int marked[32]={0};
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"SELECT substr(day,9,2) FROM items WHERE "
        "(kind=1 AND substr(day,1,7)=substr(?1,1,7)) OR "
        "(kind=3 AND substr(day,6,2)=substr(?1,6,2))",-1,&q,NULL)==SQLITE_OK) {
        sqlite3_bind_text(q,1,day,-1,SQLITE_STATIC);
        while (sqlite3_step(q)==SQLITE_ROW) {
            int n=sqlite3_column_int(q,0);
            if (n>0 && n<=31) marked[n]=1;
        }
        sqlite3_finalize(q);
    }
    const char *days[][2]={{"Mo","Пн"},{"Tu","Вт"},{"We","Ср"},{"Th","Чт"},
                            {"Fr","Пт"},{"Sa","Сб"},{"Su","Вс"}};
    int w=ui_w/7;
    for (int i=0;i<7;i++) draw_string(i*w+w/2-8,96,days[i][russian],UI_MUTED,1);
    int month=t.tm_mon;
    for (int i=1;i<=31;i++) {
        t.tm_mday=i;
        if (mktime(&t)==(time_t)-1 || t.tm_mon!=month) break;
        int slot=first+i-1;
        snprintf(buf,sizeof(buf),"%d%s",i,marked[i]?"*":"");
        button(slot%7*w,112+slot/7*34,w,36,DATE+i,buf,i==atoi(day+8));
    }
}

static void expenses(void) {
    sqlite3_stmt *q;
    const char *sql="SELECT category,sum(cents) FROM items WHERE kind=6 "
                    "AND substr(day,1,7)=substr(?1,1,7) GROUP BY category ORDER BY 2 DESC";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) return;
    sqlite3_bind_text(q,1,day,-1,SQLITE_STATIC);
    int64_t total=0,amounts[3];
    int n=0;
    while (sqlite3_step(q)==SQLITE_ROW) {
        int64_t amount=sqlite3_column_int64(q,1);
        total+=amount;
        if (n>=3) continue;
        amounts[n]=amount;
        int y=126+n++*26;
        line(14,y,152,(const char*)sqlite3_column_text(q,0),UI_TEXT);
        money(buf,sizeof(buf),amount);
        draw_string(ui_w-150,y,buf,UI_TEXT,1);

    }
    sqlite3_finalize(q);
    for (int i=0;i<n && total;i++)
        fill_rect(178,130+i*26,(int)((double)amounts[i]/total*(ui_w-340)),8,UI_MINT);
    money(buf,sizeof(buf),total);
    draw_string(14,98,TR("Month","За месяц"),UI_MUTED,1);
    draw_string(178,98,buf,UI_ACCENT,1);
}

static void records(void) {
    int y=98;
    if (kind==EVENT || kind==COST) {
        bar(0,4,48,EARLIER,"<",0);
        snprintf(buf,sizeof(buf),"%.*s",kind==EVENT?10:7,day);
        bar(1,4,48,NOW,buf,1);
        bar(2,4,48,LATER,">",0);
        bar(3,4,48,NOW,TR("Today","Сегодня"),0);
        if (kind==EVENT) { calendar(); y=322; }
        else { expenses(); y=208; }
    } else {
        button(4,48,ui_w-90,46,FIND,*query?TR("Filter","Фильтр"):TR("Search  /","Поиск  /"),0);
        button(ui_w-86,48,82,46,CLEAR,"X",0);
        if (*query) { line(14,y,ui_w-28,query,UI_MINT); y+=22; }
    }
    rows=(ui_h-48-y)/52;
    if (rows>8) rows=8;
    count=entries(kind,query,offset,list,rows+1);
    if (!count) draw_string(16,y+16,TR("No entries","Нет записей"),UI_MUTED,1);
    if (count<0) error=TR("Read failed","Ошибка чтения");
    for (int i=0;i<count && i<rows;i++,y+=52) {
        Entry *e=list+i;
        int birthday=kind==EVENT && e->kind==CONTACT;
        fill_rect(8,y,ui_w-16,49,UI_PANEL);
        line(22,y+6,ui_w-110,e->text[NAME],UI_TEXT);
        snprintf(buf,sizeof(buf),"%.16s  %.64s  %.64s",
            birthday?TR("Birthday","День рождения"):kind==COST?e->text[AMOUNT]:e->text[DAY],
            e->text[GROUP],e->text[INFO]);
        line(22,y+26,ui_w-110,buf,UI_MUTED);
        if (birthday) continue;
        hits[nh++]=(Hit){8,y,ui_w-94,49,ROW+i};
        button(ui_w-84,y,76,48,MARK+i,kind==TASK?(e->marked?"[x]":"[ ]"):"*",e->marked);
    }
    bar(0,3,ui_h-46,PREV,"<",0);
    bar(1,3,ui_h-46,NEW,TR("+ New  N","+ Новая  N"),1);
    bar(2,3,ui_h-46,NEXT,">",0);
}

static const char en[]="1234567890-=" "qwertyuiop[]" "asdfghjkl;@'" "zxcvbnm,./:+";
static const char *letters[]={"йцукенгшщзхъфывапролджэёзячсмитьбю",
                              "ЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЁЗЯЧСМИТЬБЮ"};
static void symbol(int i,int upper,char *s) {
    if (ru && i>=12 && i<46) {
        memcpy(s,letters[upper]+(i-12)*2,2);
        s[2]=0;
    } else {
        s[0]=upper && en[i]>='a' && en[i]<='z' ? en[i]-32 : en[i];
        s[1]=0;
    }
}
static char *input(void) { return editing==2 ? query : draft.text[field]; }
static void append(const char *s) {
    if (strlen(input())+strlen(s)<1024) strcat(input(),s);
    else error=TR("Field full","Поле заполнено");
}
static int fields(void) { return kind==NOTE?3:kind==TASK || kind==COST?5:4; }
static void editor(void) {
    const char *labels[]={TR("Title","Название"),kind==CONTACT?TR("Phone","Телефон"):TR("Details","Текст"),
        kind==CONTACT?"Email":kind==TASK?TR("Priority","Приоритет"):kind==NOTE?TR("Folder","Папка"):
        kind==EVENT?TR("Time","Время"):TR("Category","Категория"),
        kind==CONTACT?TR("Birthday","Рождение"):TR("Date","Дата"),
        kind==TASK?TR("Repeat","Повтор"):TR("Amount","Сумма")};
    if (editing==1) for (int i=0;i<fields();i++) bar(i,fields(),48,FIELD+i,labels[i],field==i);
    else draw_string(16,62,TR("Search","Поиск"),UI_MINT,1);
    int base=ui_h-244,cols=(ui_w-32)/8,lines=(base-118)/17;
    const char *s=input();
    int skip=(cells(s)/cols+1-lines)*cols;
    while (*s && skip>0) if ((*s++ & 0xc0)!=0x80) skip--;
    while ((*s & 0xc0)==0x80) s++;
    fill_rect(8,96,ui_w-16,base-96,UI_PANEL);
    draw_rect(8,96,ui_w-16,base-96,1,UI_BORDER);
    int pos=0;
    while (*s) {
        line(16,102+pos/cols*17,cols*8,s,UI_TEXT);
        do { s++; while ((*s & 0xc0)==0x80) s++; pos++; } while (*s && pos%cols);
    }
    fill_rect(16+pos%cols*8,102+pos/cols*17,2,16,UI_MINT);
    if (editing==1 && (field==DAY || (field==AMOUNT && kind==TASK)))
        draw_string(16,base-18,field==DAY?"YYYY-MM-DD":TR("Days 1-365 or blank","Дней 1-365 или пусто"),UI_MUTED,1);
    for (int i=0;i<48;i++) {
        symbol(i,shift,buf);
        button(i%12*ui_w/12,base+i/12*38,ui_w/12,38,KEY+i,buf,0);
    }
    int y=ui_h-92;
    bar(0,6,y,LANG,ru?"RU":"EN",ru);
    bar(1,6,y,SHIFT,"Shift",shift);
    bar(2,6,y,SPACE,TR("Space","Пробел"),0);
    bar(3,6,y,BACK,"<-",0);
    bar(4,6,y,COPY,TR("Copy","Копия"),0);
    bar(5,6,y,PASTE,TR("Paste","Вставить"),0);
    bar(0,4,y+46,CANCEL,TR("Cancel","Отмена"),0);
    if (draft.id && editing==1) bar(1,4,y+46,DELETE_ITEM,confirm?TR("Sure?","Точно?"):TR("Delete","Удалить"),confirm);
    bar(2,4,y+46,CLEAR,TR("Clear","Очистить"),0);
    bar(3,4,y+46,SAVE,editing==2?"OK":TR("Save","Сохранить"),1);
}

static const char *keys[]={"7","8","9","/","sqrt","C","4","5","6","*","sin","cos",
                           "1","2","3","-","&","|","0",".","=","+","HEX","+/-"};
static char number[32]="0",op;
static int fresh,hex;
static double acc;
static int word(double v) { return v>=0 && v<=UINT32_MAX && trunc(v)==v; }
static void calculate(char k) {
    if (k=='H') { hex=!hex; return; }
    if (k=='C' || !strcmp(number,"Error")) {
        strcpy(number,"0"); op=hex=fresh=0;
        if (k=='C') return;
    }
    if ((k>='0' && k<='9') || k=='.') {
        if (fresh) strcpy(number,"0");
        fresh=0;
        if (k=='.' && strchr(number,'.')) return;
        if (!strcmp(number,"0") && k!='.') number[0]=0;
        if (strlen(number)<15) strncat(number,&k,1);
        return;
    }
    double v=strtod(number,NULL);
    if (k=='r') v=sqrt(v);
    else if (k=='s') v=sin(v);
    else if (k=='c') v=cos(v);
    else if (k=='~') v=-v;
    else {
        if (!fresh || k=='=') switch(op) {
        case '+': v=acc+v; break;
        case '-': v=acc-v; break;
        case '*': v=acc*v; break;
        case '/': v=v?acc/v:NAN; break;
        case '&': v=word(v)&&word(acc)?(double)((uint32_t)acc & (uint32_t)v):NAN; break;
        case '|': v=word(v)&&word(acc)?(double)((uint32_t)acc | (uint32_t)v):NAN; break;
        }
        acc=v;
        op=k=='='?0:k;
    }
    fresh=1;
    if (isfinite(v)) snprintf(number,sizeof(number),"%.14g",v);
    else strcpy(number,"Error");
}
static void calculator(void) {
    double value=strtod(number,NULL);
    if (hex && word(value) && strcmp(number,"Error"))
        snprintf(buf,sizeof(buf),"0x%08X",(unsigned)value);
    else snprintf(buf,sizeof(buf),"%s",number);
    draw_string(ui_w-24-16*cells(buf),80,buf,UI_MINT,2);
    snprintf(buf,sizeof(buf),"RAD    %c",op?op:' ');
    draw_string(18,122,buf,UI_MUTED,1);
    int h=(ui_h-154)/4;
    for (int i=0;i<24;i++)
        button(i%6*ui_w/6,150+i/6*h,ui_w/6,h,CALC+i,keys[i],i==20 || (i==22 && hex));
}

static int running,timer,minutes=5,alarm_on,hour=8,minute,ring;
static time_t started,elapsed;
static time_t monotime(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec;
}
static time_t duration(void) { return elapsed+(running?monotime()-started:0); }
static void clocks(int draw) {
    time_t now=time(NULL);
    struct tm t=*localtime(&now);
    time_t value=timer?minutes*60-duration():duration();
    if (timer && running && value<=0) { running=0; elapsed=minutes*60; value=0; ring=1; }
    if (alarm_on && t.tm_hour==hour && t.tm_min==minute) { alarm_on=0; ring=1; }
    if (ring==1) { XBell(d,80); ring=2; }
    if (!draw) return;
    strftime(buf,sizeof(buf),"%Y-%m-%d    %H:%M:%S",&t);
    draw_string(16,62,buf,UI_TEXT,2);
    const char *zones[]={"Europe/Moscow","Asia/Tokyo","America/New_York"};
    const char *names[]={"Moscow","Tokyo","New York"};
    for (int i=0;i<3;i++) {
        timezone_t z=tzalloc(zones[i]);
        if (!z) continue;
        struct tm there;
        localtime_rz(z,&now,&there);
        tzfree(z);
        snprintf(buf,sizeof(buf),"%s  %02d:%02d",names[i],there.tm_hour,there.tm_min);
        draw_string(12+i*ui_w/3,114,buf,UI_MUTED,1);
    }
    if (ring) { draw_string(16,148,TR("Time!","Время!"),UI_ACCENT,2); }
    snprintf(buf,sizeof(buf),"%02ld:%02ld:%02ld",(long)value/3600,(long)value/60%60,(long)value%60);
    draw_string(ui_w/2-64,193,buf,UI_MINT,2);
    bar(0,4,244,TIMER,timer?TR("Timer","Таймер"):TR("Stopwatch","Секундомер"),timer);
    bar(1,4,244,START,running?TR("Pause","Пауза"):TR("Start","Старт"),running);
    bar(2,4,244,RESET,TR("Reset","Сброс"),0);
    if (timer) {
        button(ui_w*3/4,244,ui_w/8,46,MINUS,"-",0);
        button(ui_w*7/8,244,ui_w/8,46,PLUS,"+",0);
    }
    snprintf(buf,sizeof(buf),"%02d:%02d",hour,minute);
    draw_string(18,324,buf,UI_TEXT,2);
    bar(1,4,316,HOUR,"+1 h",0);
    bar(2,4,316,MINUTE,"+1 m",0);
    bar(3,4,316,ALARM,TR("Alarm","Будильник"),alarm_on);
    draw_string(16,ui_h-48,TR("Keep Clock open and device awake","Оставьте часы открытыми и КПК включённым"),UI_MUTED,1);
}

static void action(int id) {
    error=NULL;
    if (id!=DELETE_ITEM) confirm=0;
    if (id==QUIT) {
        if (editing) editing=0;
        else { sqlite3_close(db); XCloseDisplay(d); exit(0); }
    } else if (kind==CALCULATOR) {
        if (id>=CALC) calculate("789/rC456*sc123-&|0.=+H~"[id-CALC]);
    } else if (kind==WATCH) {
        ring=0;
        if (id==TIMER) timer=!timer;
        if (id==TIMER || id==RESET) elapsed=running=0;
        if (id==START) {
            if (running) elapsed=duration();
            else { if (timer && elapsed>=minutes*60) elapsed=0; started=monotime(); }
            running=!running;
        }
        if ((id==PLUS || id==MINUS) && !running) {
            if (id==PLUS && minutes<1440) minutes++;
            if (id==MINUS && minutes>1) minutes--;
            elapsed=0;
        }
        if (id==ALARM) alarm_on=!alarm_on;
        if (id==HOUR) hour=(hour+1)%24;
        if (id==MINUTE) minute=(minute+1)%60;
    } else if (editing) {
        if (id==CANCEL) editing=0;
        if (id==SAVE) {
            if (editing==2 || store_entry(&draft)) {
                if (editing==1 && (kind==EVENT || kind==COST)) strcpy(day,draft.text[DAY]);
                editing=offset=0;
            }
            else error=TR("Check title, date, value or disk","Проверьте имя, дату, сумму и диск");
        }
        if (id==DELETE_ITEM) {
            if (!confirm) confirm=1;
            else if (remove_entry(&draft)) editing=offset=confirm=0;
            else error=TR("Delete failed","Ошибка удаления");
        }
        if (id==BACK) {
            char *s=input();
            int i=strlen(s);
            if (i) { do { i--; } while (i && (s[i]&0xc0)==0x80); s[i]=0; }
        }
        if (id==LANG) ru=!ru;
        if (id==SHIFT) shift=!shift;
        if (id==SPACE) append(" ");
        if (id==CLEAR) *input()=0;
        if (id==COPY) XStoreBytes(d,input(),strlen(input()));
        if (id==PASTE) {
            int n;
            char *s=XFetchBytes(d,&n);
            if (s) {
                for (int i=0;i<n;i++) {
                    unsigned char c=s[i];
                    if (c>=32 && c<127) { buf[0]=c; buf[1]=0; append(buf); }
                    else if ((c==208 || c==209) && i+1<n && (s[i+1]&0xc0)==0x80) {
                        buf[0]=c; buf[1]=s[++i]; buf[2]=0; append(buf);
                    }
                }
                XFree(s);
            }
        }
        if (id>=FIELD && id<FIELD+FIELDS) field=id-FIELD;
        if (id>=KEY) { symbol(id-KEY,shift,buf); append(buf); shift=0; }
    } else {
        if (id==NEW) {
            memset(&draft,0,sizeof(draft));
            draft.kind=kind;
            if (kind==EVENT || kind==COST) strcpy(draft.text[DAY],day);
            original=draft; editing=1; field=0;
        }
        if (id==FIND && kind!=EVENT && kind!=COST) editing=2;
        if (id==CLEAR) { query[0]=0; offset=0; }
        if (id==PREV && offset>0) offset=offset>rows?offset-rows:0;
        if (id==NEXT && count>rows) offset+=rows;
        if (id>=ROW && id<ROW+rows && id-ROW<count && list[id-ROW].kind==kind) {
            draft=list[id-ROW]; original=draft; editing=1; field=0;
        }
        if (id>=MARK && id<MARK+rows && id-MARK<count && list[id-MARK].kind==kind)
            if (!toggle(list+id-MARK)) error=TR("Write failed","Ошибка записи");
        if (id==NOW) { today(); offset=0; }
        if (id==EARLIER || id==LATER) { advance(day,0,id==EARLIER?-1:1); offset=0; }
        if (id>DATE && id<=DATE+31) { snprintf(day+8,3,"%02d",id-DATE); offset=0; }
    }
}

static void keypress(XKeyEvent *e) {
    char s[16];
    KeySym k;
    int n=XLookupString(e,s,sizeof(s),&k,NULL);
    if (k==XK_Escape) action(QUIT);
    else if (editing) {
        error=NULL; confirm=0;
        if (k==XK_Return || k==XK_KP_Enter || ((e->state&ControlMask)&&k==XK_s)) action(SAVE);
        else if (k==XK_BackSpace) action(BACK);
        else if (k==XK_Tab && editing==1) field=(field+1)%fields();
        else if (n==1 && s[0]>=32 && s[0]<127) {
            const char *p=strchr(en,XLookupKeysym(e,0));
            if (ru && p && *p) symbol(p-en,!!(e->state&ShiftMask),s);
            else s[1]=0;
            append(s);
        }
    } else if (k==XK_q) action(QUIT);
    else if (kind==CALCULATOR) {
        if (k==XK_Return) calculate('=');
        else if (n==1 && *s && strchr("0123456789.+-*/=&|",*s)) calculate(*s);
        else if (k==XK_c) calculate('C');
    } else if (kind==WATCH) {
        if (k==XK_space) action(START);
    } else if (k==XK_n) action(NEW);
    else if (k==XK_slash) action(FIND);
    else if (k==XK_Left) action(PREV);
    else if (k==XK_Right) action(NEXT);
    else if (k>=XK_1 && k<=XK_8) action(ROW+k-XK_1);
}

static void open_note(const char *id) {
    if (kind!=NOTE || !id || editing || confirm) return;
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"SELECT name,info,category,marked,id FROM items WHERE kind=0 AND id=?",-1,&q,NULL)!=SQLITE_OK) return;
    sqlite3_bind_text(q,1,id,-1,SQLITE_TRANSIENT);
    if (sqlite3_step(q)==SQLITE_ROW) {
        draft=(Entry){.id=sqlite3_column_int(q,4),.kind=NOTE,.marked=sqlite3_column_int(q,3)};
        for (int j=0;j<3;j++) snprintf(draft.text[j],sizeof(draft.text[j]),"%s",sqlite3_column_text(q,j));
        original=draft; editing=1; field=0;
    }
    sqlite3_finalize(q);
}

static void request_close(void) {
    if (editing==1) {
        for (int i=0;i<FIELDS;i++)
            if (strcmp(draft.text[i],original.text[i])) { ask_close=1; return; }
    }
    editing=0;
    action(QUIT);
}

int main(int argc,char **argv) {
    const char *titles[][2]={{"Notes","Заметки"},{"Calendar","Календарь"},{"Tasks","Задачи"},
        {"Contacts","Контакты"},{"Calculator","Калькулятор"},{"Clock","Часы"},{"Expenses","Расходы"}};
    kind=argc>1?atoi(argv[1]):0;
    umask(077);
    if (kind<0 || kind>COST) return 1;
    if (kind!=CALCULATOR && kind!=WATCH && !storage("/var/db/pda-personal.sqlite")) return 1;
    if (argc==2 && !strncmp(argv[1],"--",2)) {
        int ok=!strcmp(argv[1],"--export-vcf") ? export_contacts(stdout) :
               !strcmp(argv[1],"--import-vcf") && import_contacts(stdin);
        sqlite3_close(db);
        if (!ok) fprintf(stderr,"vCard: check command, FN, BDAY and storage\n");
        return !ok;
    }
    today();
    ui_preferences();
    d=XOpenDisplay(NULL);
    if (!d) return 1;
    ui_font(d);
    load_flip();
    ui_set_portrait(read_position()==POS_TABLET);
    XSetWindowAttributes attr={.override_redirect=True};
    win=XCreateWindow(d,DefaultRootWindow(d),0,0,SCREEN_W,SCREEN_H,0,CopyFromParent,
                      InputOutput,CopyFromParent,CWOverrideRedirect,&attr);
    XStoreName(d,win,titles[kind][0]);
    int screen=DefaultScreen(d);
    XImage *image=XCreateImage(d,DefaultVisual(d,screen),DefaultDepth(d,screen),
                              ZPixmap,0,(char*)fb,SCREEN_W,SCREEN_H,16,0);
    if (!image || image->bits_per_pixel!=16) return 1;
    XSelectInput(d,win,ExposureMask|KeyPressMask|ButtonPressMask|VisibilityChangeMask);
    XMapRaised(d,win);
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    struct display_power power={0};
    if (kind==WATCH) watch_display_power(d,&power);
    open_note(getenv("PDA_DOCUMENT"));
    int hidden=0;
    for (;;) {
        nh=0;
        if (!hidden && !power.dark) {
            fill_rect(0,0,ui_w,ui_h,UI_BG);
            ui_header(titles[kind][russian]);
            window_buttons(WIN_WIDTH);
            if (kind==CALCULATOR) calculator();
            else if (kind==WATCH) clocks(1);
            else if (editing) editor();
            else records();
            if (error) {
                fill_rect(0,48,ui_w,40,UI_ACCENT);
                draw_string(12,60,error,UI_BG,1);
            }
            if (ask_close) save_dialog();
            if (portrait) turn_rect(0,0,SCREEN_W,SCREEN_H);
            ui_present(d,win,DefaultGC(d,screen),image, 0, 0,SCREEN_W,SCREEN_H);
        } else if (kind==WATCH && (alarm_on || (timer && running))) clocks(0);
        XFlush(d);
        if (kind==WATCH && !XPending(d) && ((!hidden && !power.dark) || alarm_on || (timer && running))) {
            int fd=ConnectionNumber(d);
            fd_set set;
            FD_ZERO(&set); FD_SET(fd,&set);
            struct timeval tv={1,0};
            if (select(fd+1,&set,NULL,NULL,&tv)<=0) continue;
        }
        XEvent e;
        XNextEvent(d,&e);
        char request[DOC_LEN];
        if (receive_document(d,win,&e,request)) { open_note(request); continue; }
        if (kind==WATCH && display_changed(d,&power,&e)) continue;
        if (e.type==VisibilityNotify) hidden=e.xvisibility.state==VisibilityFullyObscured;
        if (ask_close) {
            int choice=save_choice(&e);
            if (choice==SAVE_WAIT) continue;
            ask_close=0;
            if (choice==SAVE_WRITE) action(SAVE);
            if (choice==SAVE_DISCARD) editing=0;
            if (!editing) action(QUIT);
            continue;
        }
        if (close_requested(d,win,&e)) { request_close(); continue; }
        if (e.type==KeyPress) keypress(&e.xkey);
        if (e.type==ButtonPress) {
            int x=e.xbutton.x,y=e.xbutton.y;
            if (portrait) to_portrait(x,y,&x,&y);
            int cmd=window_hit(x,y,WIN_WIDTH);
            if (cmd==WIN_MIN) { minimize_window(d,win); continue; }
            if (cmd==WIN_CLOSE) { request_close(); continue; }
            for (int i=0;i<nh;i++) {
                Hit h=hits[i];
                if (x>=h.x && y>=h.y && x<h.x+h.w && y<h.y+h.h) { action(h.id); break; }
            }
        }
    }
}
