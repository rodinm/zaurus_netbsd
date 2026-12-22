/* Desktop overlays. The document index exists only while Find is open. */
#include <dirent.h>
#include <sqlite3.h>
#include <ctype.h>
#include "document.h"

static int popup, choice, held=-1;
static Time pressed;
enum { FIND_ALL=1, CARD_MENU, PICK_APP };
static char launch_path[DOC_LEN];
static const char *toast;
static time_t expires;
static time_t uptime_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec;
}
static void notify(const char *s) { toast=s; expires=uptime_sec()+4; }

static int notifications(void) {
    static int sd=-1, low, ac=-1;
    struct stat root,card;
    int changed=0;
    if (toast && uptime_sec()>=expires) { toast=NULL; changed=1; }
    int present=!stat("/",&root) && !stat("/sd",&card) && root.st_dev!=card.st_dev;
    if (sd>=0 && sd!=present) {
        notify(present?TR("SD mounted","SD подключена"):TR("SD removed","SD отключена"));
        changed=1;
    }
    sd=present;
    if (st.ac>=0) {
        if (ac>=0 && ac!=st.ac) {
            notify(st.ac?TR("AC connected","Питание от сети"):TR("On battery","Питание от батареи"));
            changed=1;
        }
        ac=st.ac;
    }
    if (!unlink("/var/run/pda-transfer-done")) {
        notify(TR("SD transfer complete","Обмен с SD завершён")); changed=1;
    }
    if (st.batt>25 || ac==1) low=0;
    if (!low && ac==0 && st.batt>=0 && st.batt<=20) {
        low=1; notify(TR("Low battery  /  Connect AC","Мало заряда  /  Подключите питание")); changed=1;
    }
    return changed;
}

/* Snapshot once on switch, 18 KiB per open app. Skip direct video. */
enum { TW=112, TH=84 };
static uint16_t *preview[APPS];
static void capture(int app) {
    if (app==0 || app==5 || app==6) return;
    XImage *im=XGetImage(g_dpy,DefaultRootWindow(g_dpy),0,0,640,480,AllPlanes,ZPixmap);
    if (!im) return;
    if (!preview[app]) preview[app]=malloc(TW*TH*sizeof(uint16_t));
    if (preview[app]) for (int y=0;y<TH;y++) for (int x=0;x<TW;x++) {
        int sx=x*640/TW,sy=y*480/TH;
        if (portrait) { sx=y*640/TH; sy=479-x*480/TW; if (flip) { sx=639-sx; sy=479-sy; } }
        preview[app][y*TW+x]=XGetPixel(im,sx,sy);
    }
    XDestroyImage(im);
}

enum { INDEX_LIMIT=1024, VISIBLE=6 };
typedef struct { int app; char *name,*path,*body; } Result;
static Result results[INDEX_LIMIT];
static int hits[INDEX_LIMIT], size_index, found, recent, ru_keys, truncated;
static char phrase[64];
static void dismiss(void) {
    for (int i=0;i<size_index;i++) {
        free(results[i].name); free(results[i].path); free(results[i].body);
    }
    size_index=found=recent=truncated=popup=choice=0;
    held=-1;
}
static void add_result(int app,const char *name,const char *path,const char *body) {
    if (size_index>=INDEX_LIMIT) { truncated=1; return; }
    if (!name || !path || !*name || strlen(path)>=DOC_LEN) return;
    Result r={app,strdup(name),strdup(path),body?strndup(body,1024):NULL};
    if (!r.name || !r.path) { free(r.name); free(r.path); free(r.body); return; }
    results[size_index++]=r;
}
static void directory(const char *dir,int app,int depth) {
    DIR *d=opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e=readdir(d))) {
        if (size_index>=INDEX_LIMIT) { truncated=1; break; }
        const char *name=e->d_name,*ext=strrchr(name,'.');
        char path[DOC_LEN];
        if (*name=='.' || strpbrk(name,"\r\n") ||
            snprintf(path,sizeof(path),"%s/%s",dir,name)>=(int)sizeof(path)) continue;
        struct stat sb;
        if (lstat(path,&sb)) continue;
        if (depth && S_ISDIR(sb.st_mode)) { directory(path,app,depth-1); continue; }
        if (!S_ISREG(sb.st_mode)) continue;
        if (app==LIBRARY && (!ext || (strcasecmp(ext,".txt") && strcasecmp(ext,".fb2") &&
            strcasecmp(ext,".epub") && strcasecmp(ext,".tsv") && strcasecmp(ext,".zpg") && strcasecmp(ext,".zdb")))) continue;
        if (!app) {
            if (!ext) continue;
            if (!strcmp(ext,".game") && !strcmp(dir,"/usr/share/pda/games")) {
                FILE *f=fopen(path,"r");
                if (!f) continue;
                char linebuf[256],key[256];
                strlcpy(key,name,sizeof(key)); key[ext-name]=0;
                while (fgets(linebuf,sizeof(linebuf),f)) if (!strncmp(linebuf,"name=",5)) {
                    linebuf[strcspn(linebuf,"\r\n")]=0; add_result(0,linebuf+5,key,NULL); break;
                }
                fclose(f); continue;
            }
            if (strcasecmp(ext,".nes")) continue;
        }
        add_result(app,name,path,NULL);
    }
    closedir(d);
}
static unsigned folded(const unsigned char **p) {
    unsigned c=*(*p)++;
    if ((c==208 || c==209) && (**p&192)==128) {
        c=((c&31)<<6)|(*(*p)++&63);
        if (c==1025 || c==1105) return 1077;
        if (c>=1040 && c<=1071) c+=32;
    }
    return c=='_'?' ':c<128?(unsigned)tolower(c):c;
}
static int contains(const char *text) {
    if (!text) return 0;
    for (;*text;text++) {
        const unsigned char *s=(const unsigned char *)text,*q=(const unsigned char *)phrase;
        while (*q && *s) {
            if (folded(&s)!=folded(&q)) break;
            if (!*q) return 1;
        }
    }
    return 0;
}
static void filter_results(void) {
    choice=found=0;
    for (int i=0;i<size_index;i++) {
        Result *r=&results[i];
        if (!*phrase ? (i<recent || !*r->path) :
            (i>=recent && (contains(r->name) || contains(r->body))))
            hits[found++]=i;
    }
}
static void find_all(void) {
    dismiss(); popup=FIND_ALL; phrase[0]=0;
    FILE *f=fopen(RECENT_FILE,"r");
    if (f) {
        char path[DOC_LEN+2];
        while (recent<6 && fgets(path,sizeof(path),f)) {
            path[strcspn(path,"\r\n")]=0;
            if (path[0]!='/' || access(path,R_OK)) continue;
            add_result(strstr(path,"/Books/")?LIBRARY:1,strrchr(path,'/')+1,path,NULL);
            recent=size_index;
        }
        fclose(f);
    }
    for (int i=0;i<APPS;i++) add_result(i,titles[i][russian],"",titles[i][!russian]);
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    if (sqlite3_open_v2("/var/db/pda-personal.sqlite",&db,SQLITE_OPEN_READONLY,NULL)==SQLITE_OK &&
        sqlite3_prepare_v2(db,"SELECT id,name,info FROM items WHERE kind=0 ORDER BY id DESC LIMIT 256",-1,&q,NULL)==SQLITE_OK)
        while (sqlite3_step(q)==SQLITE_ROW)
            add_result(NOTES,(const char *)sqlite3_column_text(q,1),(const char *)sqlite3_column_text(q,0),
                (const char *)sqlite3_column_text(q,2));
    sqlite3_finalize(q); sqlite3_close(db);
    directory("/usr/share/pda/games",0,0);
    const char *roots[]={"/exchange","/sd","/root"};
    for (int i=0;i<3;i++) {
        char path[64];
        snprintf(path,sizeof(path),"%s/Books",roots[i]); directory(path,LIBRARY,0);
        snprintf(path,sizeof(path),"%s/Documents",roots[i]); directory(path,1,3);
    }
    directory("/games/roms",0,0);
    filter_results();
}
static void send_document(Window win) {
    XEvent msg={0};
    Atom atom=XInternAtom(g_dpy,OPEN_ATOM,False);
    XChangeProperty(g_dpy,win,atom,XA_STRING,8,PropModeReplace,
        (unsigned char *)launch_path,strlen(launch_path));
    msg.xclient.type=ClientMessage; msg.xclient.window=win;
    msg.xclient.message_type=atom; msg.xclient.format=32;
    XSendEvent(g_dpy,win,False,NoEventMask,&msg);
}
static void overlay(void) {
    int x=ui_w/2,y=ui_h/2;
    if (popup==FIND_ALL || popup==PICK_APP) {
        char text[128];
        int pick=popup==PICK_APP;
        fill_rect(0,0,ui_w,ui_h,UI_BG);
        ui_header(pick?TR("Choose app","Выбор программы"):TR("Find","Поиск"));
        window_control(ui_w-WIN_WIDTH,23,WIN_WIDTH,GLYPH_CLOSE);
        if (!pick) ui_button(ui_w-200,0,90,46,ru_keys?"RU":"EN",0);
        fill_rect(16,60,ui_w-32,44,UI_PANEL);
        fill_rect(16,60,4,44,UI_ACCENT);
        snprintf(text,sizeof(text),"%d%s",found,truncated?"+":"");
        draw_string(ui_w-80,74,text,UI_MINT,1);
        draw_string(32,74,pick?TR("Assign to Home","На главный экран"):*phrase?phrase:
            recent?TR("Recent   /   Type to search","Недавние   /   Введите запрос"):
            TR("Apps, files, books, notes, games","Программы, файлы, книги, заметки, игры"),UI_TEXT,1);
        int h=(ui_h-166)/VISIBLE;
        for (int i=0;i<VISIBLE;i++) {
            int j=choice/VISIBLE*VISIBLE+i;
            if (j>=found) break;
            Result *r=&results[hits[j]];
            int yy=114+i*h;
            fill_rect(16,yy,ui_w-32,h-3,j==choice?UI_FOCUS:UI_PANEL);
            if (j==choice) fill_rect(16,yy,4,h-3,UI_MINT);
            const char *kind=j<recent?TR("Recent","Недавнее"):*r->path?titles[r->app][russian]:TR("App","Программа");
            draw_string(30,yy+h/2-9,kind,UI_MINT,1);
            strlcpy(text,r->name,sizeof(text));
            while (*text && cells(text)>(ui_w-163)/8) {
                size_t n=strlen(text)-1;
                while (n && (text[n]&192)==128) n--;
                text[n]=0;
            }
            draw_string(132,yy+h/2-9,text,UI_TEXT,1);
        }
        if (!found) draw_string(32,146,TR("No matches","Ничего не найдено"),UI_MUTED,1);
        ui_footer(ui_h-52);
        ui_button(12,ui_h-50,100,48,"<",0);
        ui_button(112,ui_h-50,100,48,">",0);
        snprintf(text,sizeof(text),"%d / %d",found?choice+1:0,found);
        draw_string(228,ui_h-34,text,UI_MUTED,1);
        ui_button(ui_w-156,ui_h-50,144,48,pick?TR("Assign","Выбрать"):TR("Open","Открыть"),1);
    } else if (popup==CARD_MENU) {
        int app=app_at(selected);
        if (app<0) return;
        fill_rect(x-175,y-132,350,264,UI_BAR);
        draw_rect(x-175,y-132,350,264,2,UI_MINT);
        draw_string(x-148,y-113,titles[app][russian],UI_TEXT,2);
        ui_button(x-155,y-73,310,48,TR("Enter  Open","Enter  Открыть"),1);
        ui_button(x-155,y-25,310,48,(pinned&(1U<<app))?
            TR("F  Unpin","F  Убрать из избранного"):TR("F  Pin","F  В избранное"),0);
        ui_button(x-155,y+23,310,48,page==HOME && selected<4?
            TR("E  Replace card","E  Заменить карточку"):TR("/  Search","/  Поиск"),0);
        ui_button(x-155,y+71,310,48,TR("Q  Cancel","Q  Отмена"),0);
    } else if (toast && !confirm_power && !panel) {
        int w=cells(toast)*8+44;
        fill_rect(x-w/2,ui_h-94,w,44,UI_BAR);
        draw_rect(x-w/2,ui_h-94,w,44,1,UI_MINT);
        draw_string(x-w/2+22,ui_h-80,toast,UI_TEXT,1);
    }
}
static void pick_app(void) {
    dismiss(); popup=PICK_APP;
    for (int i=0;i<APPS;i++) if (i!=SETTINGS_CARD && i!=5)
        add_result(i,titles[i][russian],"",NULL);
    filter_results();
}
static void popup_input(XEvent *ev) {
    KeySym k=NoSymbol;
    char key[8];
    int len=0;
    if (ev->type==KeyPress) len=XLookupString(&ev->xkey,key,sizeof(key),&k,NULL);
    else if (ev->type==ButtonPress) {
        int x=ev->xbutton.x,y=ev->xbutton.y;
        if (portrait) to_portrait(x,y,&x,&y);
        if (popup==CARD_MENU) {
            int r=y-ui_h/2+73;
            k=abs(x-ui_w/2)>155 || r<0 || r>=144?XK_Escape:r<48?XK_Return:r<96?XK_f:XK_e;
        } else if (y<48) k=x>=ui_w-104?XK_Escape:x>=ui_w-200?XK_Tab:NoSymbol;
        else if (y>=ui_h-52) k=x<112?XK_Page_Up:x<212?XK_Page_Down:x>=ui_w-156?XK_Return:NoSymbol;
        else if (y>=114) {
            int j=choice/VISIBLE*VISIBLE+(y-114)/((ui_h-166)/VISIBLE);
            if (j<found) { choice=j; k=XK_Return; }
        }
    } else return;
    if (k==XK_Escape || (k==XK_q && (popup!=FIND_ALL || ev->xkey.state&ControlMask))) {
        dismiss(); return;
    }
    if (popup==CARD_MENU) {
        int app=app_at(selected);
        dismiss();
        if (app<0) return;
        if (k==XK_f) pin(app);
        if (k==XK_Return) launch_app(app);
        if (k==XK_e && page==HOME && selected<4) pick_app();
        else if (k==XK_e || k==XK_slash) find_all();
        return;
    }
    if (k==XK_Down || k==XK_Up || k==XK_Page_Down || k==XK_Page_Up) {
        choice+=k==XK_Down?1:k==XK_Up?-1:k==XK_Page_Down?VISIBLE:-VISIBLE;
        if (choice>=found) choice=found-1;
        if (choice<0) choice=0;
    } else if (k==XK_Return && found) {
        Result *r=&results[hits[choice]];
        int app=r->app;
        if (popup==PICK_APP) {
            for (int i=0;i<4;i++) if (home_apps[i]==app) home_apps[i]=home_apps[selected];
            home_apps[selected]=app;
            save_desktop(); dismiss(); notify(TR("Home updated","Карточка изменена"));
        } else {
            strlcpy(launch_path,r->path,sizeof(launch_path));
            dismiss(); launch_app(app); launch_path[0]=0;
        }
    } else if (popup==FIND_ALL) {
        int n=strlen(phrase);
        if (k==XK_Tab) { ru_keys=!ru_keys; return; }
        if (k==XK_BackSpace && n) {
            do { n--; } while (n && (phrase[n]&192)==128);
            phrase[n]=0;
        } else if (len==1 && key[0]>=32 && key[0]<127 && n<61 && cells(phrase)<40) {
            const char *en="qwertyuiop[]asdfghjkl;'zxcvbnm,.";
            const char *ru="йцукенгшщзхъфывапролджэячсмитьбю";
            const char *p=strchr(en,tolower((unsigned char)key[0]));
            if (ru_keys && p) { memcpy(phrase+n,ru+2*(p-en),2); phrase[n+2]=0; }
            else { phrase[n]=key[0]; phrase[n+1]=0; }
        } else return;
        filter_results();
    }
}
