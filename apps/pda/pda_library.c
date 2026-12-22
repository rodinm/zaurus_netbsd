/* Local bookshelf, text reader and pre-rendered PDF/photo albums. */
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sqlite3.h>
#include <X11/keysym.h>
#include "ui.h"
#include "document.h"
#include "display_power.h"
#include "books.h"
#include "epub.h"
#include "photo.h"

enum { LIMIT=512, ALBUM_W=480, ALBUM_H=536 };
static const char *shelves[]={"/exchange/Books","/sd/Books","/root/Books"};
static char names[LIMIT][256],path[512],search[64];
static int shelf,count,selected,reading,index_page,mark=-1,scale=1,searching;
static FILE *album;
static unsigned char pixels[ALBUM_W*ALBUM_H];
static sqlite3 *db;
static const char *notice;

static int cmp(const void *a,const void *b) { return strcasecmp(a,b); }
static void scan(void) {
    count=selected=0;
    notice=NULL;
    DIR *dir=opendir(shelves[shelf]);
    if (!dir) return;
    struct dirent *e;
    while (count<LIMIT && (e=readdir(dir))) {
        const char *s=e->d_name,*ext=strrchr(s,'.');
        if (*s=='.' || !ext || strlen(s)>=sizeof(names[0])) continue;
        if (!strcasecmp(ext,".txt") || !strcasecmp(ext,".fb2") ||
            !strcasecmp(ext,".zdb") || !strcasecmp(ext,".epub") || !strcasecmp(ext,".tsv") || !strcasecmp(ext,".zpg")) strcpy(names[count++],s);
    }
    closedir(dir);
    qsort(names,count,sizeof(names[0]),cmp);
}
static int cols(void) { return (ui_w-32)/(8*scale); }
static int rows(void) { return (ui_h-102)/(18*scale); }
static int visible(void) { return (ui_h-150)/42; }
static int position(void) { return album?index_page:starts[index_page]; }
static int locate(int offset) {
    if (offset<0) return 0;
    return album?(offset<pages?offset:0):page_at(offset);
}
#include "reader_tools.h"
static Photo cover;
static int cover_id=-1;
static void cover_for_selection(void) {
    if (cover_id==selected) return;
    cover_id=selected;
    char file[544];
    snprintf(file,sizeof(file),"%s/%s",shelves[shelf],names[selected]);
    char *ext=strrchr(file,'.');
    if (ext) {
        strcpy(ext,".jpg");
        if (!load_photo(&cover,file)) { strcpy(ext,".png"); load_photo(&cover,file); }
    }
    credit[0]=0;
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"SELECT title FROM catalog WHERE path=?",-1,&q,NULL)==SQLITE_OK) {
        snprintf(file,sizeof(file),"%s/%s",shelves[shelf],names[selected]);
        sqlite3_bind_text(q,1,file,-1,SQLITE_STATIC);
        if (sqlite3_step(q)==SQLITE_ROW) snprintf(credit,sizeof(credit),"%s",sqlite3_column_text(q,0));
        sqlite3_finalize(q);
    }
}
static int save_state(void) {
    if (reference) return 1;
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO reading VALUES(?,?,?,?)",-1,&q,NULL)!=SQLITE_OK)
        return 0;
    sqlite3_bind_text(q,1,path,-1,SQLITE_STATIC);
    sqlite3_bind_int(q,2,position());
    sqlite3_bind_int(q,3,mark);
    sqlite3_bind_int(q,4,scale);
    int ok=sqlite3_step(q)==SQLITE_DONE;
    sqlite3_finalize(q);
    return ok;
}
static void close_book(void) {
    unlink(SESSION_DIR "/book");
    sqlite3_close(reference); reference=NULL;
    if (album) fclose(album);
    album=NULL;
    free(book); book=NULL;
    reading=searching=0;
}
static void open_book(void) {
    if (!count) return;
    snprintf(path,sizeof(path),"%s/%s",shelves[shelf],names[selected]);
    notice=TR("Check file, UTF-8 and size","Проверьте файл, UTF-8 и размер");
    struct stat st;
    if (stat(path,&st) || !S_ISREG(st.st_mode)) return;
    FILE *f=fopen(path,"rb");
    if (!f) return;
    const char *ext=strrchr(path,'.');
    ru_input=0; first_line=last_line=hit=-1; credit[0]=0; cover_id=-1; release_photo(&cover);
    mark=-1; scale=1; search[0]=0;
    int where=0;
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"SELECT pos,mark,scale FROM reading WHERE path=?",-1,&q,NULL)==SQLITE_OK) {
        sqlite3_bind_text(q,1,path,-1,SQLITE_STATIC);
        if (sqlite3_step(q)==SQLITE_ROW) {
            where=sqlite3_column_int(q,0); mark=sqlite3_column_int(q,1);
            scale=sqlite3_column_int(q,2)==2?2:1;
        }
        sqlite3_finalize(q);
    }
    if (!strcasecmp(ext,".zdb")) {
        fclose(f);
        length=0;
        if (sqlite3_open_v2(path,&reference,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK) {
            close_book(); return;
        }
        sqlite3_limit(reference,SQLITE_LIMIT_LENGTH,TEXT_LIMIT);
        sqlite3_exec(reference,"PRAGMA cache_size=-256; PRAGMA trusted_schema=OFF;",NULL,NULL,NULL);
        if (!lookup(0)) { close_book(); return; }
        session_put("book",path); remember_document(path); searching=reading=1; notice=NULL; mark=-1;
        return;
    }
    if (!strcasecmp(ext,".zpg")) {
        char sig[4];
        off_t size=st.st_size-4;
        if (size<=0 || size%(ALBUM_W*ALBUM_H) || size/(ALBUM_W*ALBUM_H)>MAX_PAGES ||
            fread(sig,1,4,f)!=4 || memcmp(sig,"ZPG1",4)) { fclose(f); return; }
        album=f;
        pages=size/(ALBUM_W*ALBUM_H);
    } else {
        book=malloc(TEXT_LIMIT+1);
        int ok=book && (!strcasecmp(ext,".epub") ? read_epub(path,credit,sizeof(credit)):
            read_text(f,!strcasecmp(ext,".fb2"))) && paginate(cols(),rows());
        if (ok && !strcasecmp(ext,".fb2") && *fb_title)
            snprintf(credit,sizeof(credit),"%s%s%s",fb_title,*fb_author?" / ":"",fb_author);
        if (ok && *credit && sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO catalog VALUES(?,?)",-1,&q,NULL)==SQLITE_OK) {
            sqlite3_bind_text(q,1,path,-1,SQLITE_STATIC);
            sqlite3_bind_text(q,2,credit,-1,SQLITE_STATIC);
            sqlite3_step(q); sqlite3_finalize(q);
        }
        fclose(f);
        if (!ok) { close_book(); return; }
    }
    if (mark>=(album?pages:length)) mark=-1;
    index_page=locate(where);
    session_put("book",path); remember_document(path); notice=NULL; reading=1;
}

static void title(int x,int y,int w,const char *s,uint16_t color) {
    char part[256];
    size_t n=0;
    while (*s && w>=8) {
        int len=1;
        while ((s[len]&192)==128) len++;
        if (n+len>=sizeof(part)) break;
        memcpy(part+n,s,len); s+=len; n+=len; w-=8;
    }
    part[n]=0;
    draw_string(x,y,part,color,1);
}
static void render(void) {
    char buf[256];
    fill_rect(0,0,ui_w,ui_h,UI_BG);
    if (!reading) {
        if (count) cover_for_selection();
        ui_header(TR("Library","Библиотека"));
        window_buttons(WIN_WIDTH);
        for (int i=0;i<3;i++) ui_button(i*ui_w/3,48,ui_w/3,46,shelves[i],i==shelf);
        int v=visible(),first=selected/v*v;
        if (!count) draw_string(16,144,TR("Add TXT, FB2, EPUB, TSV or ZPG to Books","Добавьте TXT, FB2, EPUB, TSV или ZPG в Books"),UI_MUTED,1);
        for (int i=0;i<v && first+i<count;i++) {
            int y=98+i*42,on=first+i==selected;
            fill_rect(10,y,ui_w-136,39,on?UI_FOCUS:UI_PANEL);
            if (on) draw_rect(10,y,ui_w-136,39,1,UI_MINT);
            snprintf(buf,sizeof(buf),"%3d",first+i+1);
            draw_string(18,y+11,buf,on?UI_MINT:UI_MUTED,1);
            title(60,y+11,ui_w-198,on && *credit?credit:names[first+i],UI_TEXT);
        }
        if (count) {
            int x=ui_w-116;
            fill_rect(x,98,104,142,UI_PANEL);
            if (cover.data) blit_photo(&cover,x,98,104,142,1,0,0);
            else {
                fill_rect(x,98,6,142,UI_MINT);
                title(x+14,120,84,strrchr(names[selected],'.')+1,UI_MINT);
                title(x+14,158,84,names[selected],UI_TEXT);
            }
            draw_string(x,258,TR("F  Find","F  Поиск"),UI_MUTED,1);
            draw_string(x,282,TR("C  Quote","C  Цитата"),UI_MUTED,1);
            draw_string(x,306,"Ctrl+Tab",UI_MUTED,1);
        }
        snprintf(buf,sizeof(buf),"%d / %d",count?selected+1:0,count);
        ui_button(0,ui_h-48,ui_w/3,48,"<",0);
        ui_button(ui_w/3,ui_h-48,ui_w/3,48,buf,1);
        ui_button(2*ui_w/3,ui_h-48,ui_w/3,48,">",0);
    } else {
        fill_rect(0,0,ui_w,46,UI_BAR);
        title(10,15,ui_w-304,*credit?credit:names[selected],UI_TEXT);
        window_buttons(48);
        if (!album) ui_button(ui_w-296,0,82,46,TR("Quote","Цитата"),first_line>=0);
        snprintf(buf,sizeof(buf),"%s%d / %d",mark>=0 && locate(mark)==index_page?"* ":"",index_page+1,pages);
        draw_string(ui_w-102-cells(buf)*8,15,buf,UI_MINT,1);
        if (album) {
            if (fseeko(album,4+(off_t)index_page*sizeof(pixels),SEEK_SET) ||
                fread(pixels,1,sizeof(pixels),album)!=sizeof(pixels)) notice=TR("Read error","Ошибка чтения");
            else {
                int h=ui_h-96,w=h*ALBUM_W/ALBUM_H;
                if (w>ui_w) { w=ui_w; h=w*ALBUM_H/ALBUM_W; }
                for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
                    int a=pixels[y*ALBUM_H/h*ALBUM_W+x*ALBUM_W/w];
                    ui_buf[(48+y)*ui_w+(ui_w-w)/2+x]=rgb(a,a,a);
                }
            }
        } else {
            int at=starts[index_page];
            for (int i=0;i<rows() && at<length;i++) {
                int prev=at;
                at=next_line(at,cols(),buf);
                if ((first_line>=0 && i>=first_line && i<=last_line) || (hit>=prev && hit<at))
                    fill_rect(10,50+i*18*scale,ui_w-20,18*scale,UI_FOCUS);
                draw_string(16,52+i*18*scale,buf,UI_TEXT,scale);
            }
        }
        const char *buttons[]={"<",">",album?"-":scale==1?"A+":"A-",reference?"N":"*",reference?"F":TR("Go *","К *"),album?"-":TR("Find","Поиск"),TR("Back","Назад")};
        for (int i=0;i<7;i++) ui_button(i*ui_w/7,ui_h-48,ui_w/7,48,buttons[i],i==3 && mark>=0);
    }
    if (notice || searching) {
        fill_rect(0,0,ui_w,46,UI_BAR);
        if (searching) snprintf(buf,sizeof(buf),"%s  [Tab]  %s_",ru_input?"RU":"EN",search);
        title(12,14,ui_w-24,searching?buf:notice,UI_ACCENT);
    }
}

static int command(int n) {
    if (n==15 && reading && !album) {
        if (first_line<0) notice=TR("Tap the first and last lines","Коснитесь первой и последней строк");
        else notice=quote()?TR("Saved in Notes","Сохранено в заметках"):TR("Select fewer lines or check storage","Выберите меньше строк или проверьте место");
        first_line=last_line=-1;
        return 1;
    }
    if (n>=0) first_line=last_line=-1;
    if (!reading) {
        if (n==6) return 0;
        if (n==0 && selected>0) selected--;
        if (n==1 && selected+1<count) selected++;
        if (n==2) open_book();
        if (n>=10 && n<=12) { shelf=n-10; cover_id=-1; scan(); }
        return 1;
    }
    if (n==0 && index_page) index_page--;
    if (n==1 && index_page+1<pages) index_page++;
    if (n==2 && !album) {
        int at=position();
        scale=3-scale;
        if (!paginate(cols(),rows())) {
            scale=3-scale; paginate(cols(),rows());
            notice=TR("Too many pages","Слишком много страниц");
        }
        index_page=page_at(at);
    }
    if (n==3 && reference) find_next();
    else if (n==3) mark=position();
    if (n==4 && reference) n=5;
    if (n==4 && mark>=0) index_page=locate(mark);
    if (n==5 && !album) { searching=1; search[0]=0; }
    if (n==3 || n==6) {
        if (!save_state()) notice=TR("Cannot save position","Ошибка записи");
        if (n==6) close_book();
    }
    return 1;
}

static void open_document(const char *file) {
    if (!file) return;
    for (int i=0;i<3;i++) {
        size_t n=strlen(shelves[i]);
        if (strncmp(file,shelves[i],n) || file[n]!='/') continue;
        if (reading) {
            if (!save_state()) { notice=TR("Save failed","Ошибка записи"); return; }
            close_book();
        }
        shelf=i; cover_id=-1; scan();
        for (int j=0;j<count;j++) if (!strcmp(file+n+1,names[j])) {
            selected=j; open_book(); return;
        }
        notice=TR("Book unavailable","Книга недоступна");
        return;
    }
}

int main(void) {
    umask(077);
    if (sqlite3_open("/var/db/pda-library.sqlite",&db)!=SQLITE_OK ||
        sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS reading(path TEXT PRIMARY KEY,pos INT,mark INT,scale INT); CREATE TABLE IF NOT EXISTS catalog(path TEXT PRIMARY KEY,title TEXT)",NULL,NULL,NULL)!=SQLITE_OK)
        return 1;
    Display *d=XOpenDisplay(NULL);
    if (!d) return 1;
    ui_preferences(); ui_font(d); load_flip(); ui_set_portrait(read_position()==POS_TABLET);
    int screen=DefaultScreen(d);
    XSetWindowAttributes attr={.override_redirect=True};
    Window win=XCreateWindow(d,DefaultRootWindow(d),0,0,SCREEN_W,SCREEN_H,0,CopyFromParent,
        InputOutput,CopyFromParent,CWOverrideRedirect,&attr);
    XStoreName(d,win,"Library");
    XImage *img=XCreateImage(d,DefaultVisual(d,screen),DefaultDepth(d,screen),
        ZPixmap,0,(char*)fb,SCREEN_W,SCREEN_H,16,0);
    if (!img || img->bits_per_pixel!=16) return 1;
    XSelectInput(d,win,ExposureMask|KeyPressMask|ButtonPressMask);
    XMapRaised(d,win); XSetInputFocus(d,win,RevertToParent,CurrentTime);
    scan();
    unlink(SESSION_DIR "/book");
    struct display_power power;
    watch_display_power(d,&power);
    if (getenv("PDA_RESTORE") && !strcmp(getenv("PDA_RESTORE"),"sleep")) {
        FILE *f=fopen(SLEEP_SESSION,"r");
        if (f) {
            char line[4098];
            for (int i=0;i<4 && fgets(line,sizeof(line),f);i++)
                if (i==3) { line[strcspn(line,"\r\n")]=0; open_document(line); }
            fclose(f);
        }
    }
    open_document(getenv("PDA_DOCUMENT"));
    for (;;) {
        render();
        if (portrait) turn_rect(0,0,SCREEN_W,SCREEN_H);
        ui_present(d,win,DefaultGC(d,screen),img, 0, 0,SCREEN_W,SCREEN_H);
        XEvent e;
        XNextEvent(d,&e);
        if (close_requested(d,win,&e)) {
            if (reading && !save_state()) {
                notice=TR("Cannot save position","Ошибка записи");
                continue;
            }
            if (reading) close_book();
            break;
        }
        if (display_changed(d,&power,&e)) {
            if (power.dark && reading) save_state();
            continue;
        }
        char request[DOC_LEN];
        if (receive_document(d,win,&e,request)) { open_document(request); continue; }
        int n=-1;
        if (e.type==Expose) continue;
        notice=NULL;
        if (e.type==KeyPress) {
            KeySym k;
            char key[8];
            int size=XLookupString(&e.xkey,key,sizeof(key),&k,NULL);
            if (searching) {
                search_key(k,key,size);
                continue;
            }
            if (k==XK_q || k==XK_Escape) n=6;
            if (k==XK_Left || k==XK_Up) n=0;
            if (k==XK_Right || k==XK_Down || k==XK_space) n=1;
            if (k==XK_Return || k==XK_z) n=2;
            if (k==XK_c) n=15;
            if (k==XK_n && reading && !album && *search) find_next();
            if (k==XK_m) n=3;
            if (k==XK_b) n=4;
            if ((k==XK_slash || k==XK_f) && reading) n=5;
            if (!reading && k>=XK_1 && k<=XK_3) n=10+k-XK_1;
        } else if (e.type==ButtonPress) {
            int x=e.xbutton.x,y=e.xbutton.y;
            if (portrait) to_portrait(x,y,&x,&y);
            int cmd=window_hit(x,y,reading?48:WIN_WIDTH);
            if (cmd==WIN_MIN) {
                if (reading) save_state();
                minimize_window(d,win);
                continue;
            }
            if (cmd==WIN_CLOSE) {
                if (reading && !save_state()) {
                    notice=TR("Cannot save position","Ошибка записи");
                    continue;
                }
                if (reading) close_book();
                break;
            }
            if (searching) { searching=0; continue; }
            int col=x*3/ui_w;
            if (reading && !album && y<46 && x>=ui_w-296 && x<ui_w-214) n=15;
            else if (y<46) continue;
            else if (reading && !album && x>=ui_w/4 && x<3*ui_w/4 && y>=52 && y<ui_h-48) {
                int r=(y-52)/(18*scale);
                if (r<rows()) {
                    if (first_line<0 || r<first_line || last_line>first_line) first_line=r;
                    last_line=r;
                }
            }
            else if (reading) n=y>=ui_h-48?x*7/ui_w:x>=ui_w/2;
            else if (y>=48 && y<94) n=10+col;
            else if (y>=ui_h-48) {
                if (col==1) n=2;
                else {
                    selected+=col==0?-visible():visible();
                    if (selected>=count) selected=count-1;
                    if (selected<0) selected=0;
                }
            } else if (y>=98 && (y-98)/42<visible()) {
                int i=selected/visible()*visible()+(y-98)/42;
                if (i<count) { selected=i; n=2; }
            }
        }
        if (!command(n)) break;
    }
    release_photo(&cover); sqlite3_close(db); XCloseDisplay(d);
    return 0;
}
