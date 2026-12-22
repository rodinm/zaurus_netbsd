/* Pen notebook. Keep the page orientation fixed until the user exits. */
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <sqlite3.h>
#include <zlib.h>
#include <sys/statvfs.h>
#include "ui.h"

enum { TOP = 48, BOTTOM = 48, COLORS = 5 };
static const uint8_t palette[COLORS][3] = {
    {255,255,255}, {20,32,52}, {31,95,205}, {208,49,62}, {0,128,94}
};
static uint16_t ink[COLORS];
enum { HISTORY=6, THUMB=96 };
static uint8_t page[SCREEN_W * SCREEN_H], history[HISTORY][sizeof(page)];
static uint8_t packed[sizeof(page)+1024];
static int color=1, thick, dirty, depth, head, paper_type, current=1, last=1, overview;
static char note[80];
static sqlite3 *db;

/* Store independent landscape and portrait notebooks. A failed write
 * leaves the working page intact and blocks navigation. */
static int commit(void) {
    if (!dirty) return 1;
    uint8_t preview[THUMB*THUMB]={0};
    for (int y=TOP;y<ui_h-BOTTOM;y++)
        for (int x=0;x<ui_w;x++)
            if (page[y*ui_w+x])
                preview[(y-TOP)*THUMB/(ui_h-TOP-BOTTOM)*THUMB+x*THUMB/ui_w]=page[y*ui_w+x];
    uLongf size=sizeof(packed);
    sqlite3_stmt *q;
    if (compress2(packed,&size,page,sizeof(page),1)!=Z_OK ||
        sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO pages VALUES(?,?,?,?,?)",-1,&q,NULL)!=SQLITE_OK)
        return 0;
    sqlite3_bind_int(q,1,ui_w);
    sqlite3_bind_int(q,2,current);
    sqlite3_bind_int(q,3,paper_type);
    sqlite3_bind_blob(q,4,packed,size,SQLITE_STATIC);
    sqlite3_bind_blob(q,5,preview,sizeof(preview),SQLITE_STATIC);
    int ok=sqlite3_step(q)==SQLITE_DONE;
    sqlite3_finalize(q);
    if (ok) dirty=0;
    return ok;
}

static int load_page(int n) {
    if (n<1 || n>last+1 || !commit()) return 0;
    if (n>last) {
        memset(page,0,sizeof(page));
        last=n;
        dirty=1;
    } else {
        sqlite3_stmt *q;
        if (sqlite3_prepare_v2(db,"SELECT style,ink FROM pages WHERE width=? AND num=?",-1,&q,NULL)!=SQLITE_OK)
            return 0;
        sqlite3_bind_int(q,1,ui_w);
        sqlite3_bind_int(q,2,n);
        uLongf size=sizeof(page);
        int ok=sqlite3_step(q)==SQLITE_ROW && sqlite3_column_bytes(q,1)>0 &&
            uncompress(packed,&size,sqlite3_column_blob(q,1),sqlite3_column_bytes(q,1))==Z_OK &&
            size==sizeof(page);
        if (ok) {
            paper_type=sqlite3_column_int(q,0);
            memcpy(page,packed,size);
        }
        sqlite3_finalize(q);
        if (!ok) return 0;
    }
    head=depth=overview=0;
    current=n;
    return 1;
}

static uint16_t pixel(int i) {
    if (page[i] && page[i]<COLORS) return ink[page[i]];
    if (paper_type && ((i/ui_w-TOP)%24==23 || (paper_type==2 && i%24==0)))
        return rgb(204,221,235);
    return ink[0];
}

static Display *display;
static Window win;
static GC gc;
static XImage *image;

static void present(int x, int y, int w, int h) {
    if (portrait) {
        to_window_rect(&x, &y, &w, &h);
        turn_rect(x, y, w, h);
    }
    ui_present(display, win, gc, image, x, y, w, h);
    XFlush(display);
}

static void controls(void) {
    const char *labels[]={"","","","",thick?TR("Wide","Толст"):TR("Fine","Тонк"),
        TR("Erase","Ласт"),TR("Undo","Назад"),TR("Clear","Чист"),"BMP",TR("Exit","Выход")};
    int w = (ui_w-96)/9;
    fill_rect(0, 0, ui_w, TOP, UI_BG);
    for (int i = 0; i < 9; i++) {
        if (i < 4) {
            fill_rect(i*w+7, 8, w-14, 32, ink[i+1]);
            draw_rect(i*w+5, 6, w-10, 36, 2, color == i+1 ? UI_MINT : UI_BORDER);
        } else {
            ui_button(i*w, 0, w, TOP, labels[i], (i == 5 && !color) || (i == 4 && thick));
        }
    }
    window_buttons(48);
    ui_footer(ui_h - BOTTOM);
    char number[24];
    snprintf(number,sizeof(number),"%d/%d%s",current,last,dirty?"*":"");
    const char *bottom[]={"<",number,">",TR("+ New","+ Лист"),
        paper_type==0?TR("Plain","Белый"):paper_type==1?TR("Ruled","Линии"):TR("Grid","Сетка"),
        TR("Pages","Листы"),"SD"};
    for (int i=0;i<7;i++) ui_button(i*ui_w/7,ui_h-BOTTOM,ui_w/7,BOTTOM,bottom[i],i==1);
    if (*note) {
        fill_rect(0,ui_h-BOTTOM,ui_w,BOTTOM,UI_BAR);
        draw_string(12,ui_h-32,note,UI_MINT,1);
    }
    present(0, 0, ui_w, TOP);
    present(0, ui_h-BOTTOM, ui_w, BOTTOM);
}

static void repaint(void) {
    for (int i = TOP*ui_w; i < (ui_h-BOTTOM)*ui_w; i++)
        ui_buf[i] = pixel(i);
    present(0, TOP, ui_w, ui_h-TOP-BOTTOM);
    controls();
}

static void checkpoint(void) {
    memcpy(history[head],page,sizeof(page));
    head=(head+1)%HISTORY;
    if (depth<HISTORY) depth++;
    dirty=1;
}

static void thumbnails(void) {
    sqlite3_stmt *q;
    fill_rect(0,0,ui_w,ui_h,UI_BG);
    ui_header(TR("Pen  /  Pages","Перо  /  Листы"));
    window_buttons(48);
    int w=ui_w/3,h=(ui_h-100)/2;
    if (sqlite3_prepare_v2(db,"SELECT num,preview FROM pages WHERE width=? AND num BETWEEN ? AND ?",
                           -1,&q,NULL)!=SQLITE_OK) return;
    sqlite3_bind_int(q,1,ui_w);
    sqlite3_bind_int(q,2,overview);
    sqlite3_bind_int(q,3,overview+5);
    while (sqlite3_step(q)==SQLITE_ROW) {
        int n=sqlite3_column_int(q,0),i=n-overview;
        if (sqlite3_column_bytes(q,1)!=THUMB*THUMB) continue;
        const uint8_t *a=sqlite3_column_blob(q,1);
        int x=i%3*w+14,y=54+i/3*h;
        int pw=w-28,ph=pw*(ui_h-TOP-BOTTOM)/ui_w;
        if (ph>h-42) ph=h-42;
        for (int r=0;r<ph;r++) for (int c=0;c<pw;c++) {
            int v=a[r*THUMB/ph*THUMB+c*THUMB/pw];
            ui_buf[(y+r)*ui_w+x+c]=ink[v<COLORS?v:0];
        }
        char label[24];
        snprintf(label,sizeof(label),"%d",n);
        draw_string(x,y+ph+5,label,n==current?UI_MINT:UI_TEXT,1);
    }
    sqlite3_finalize(q);
    for (int i=0;i<3;i++) ui_button(i*w,ui_h-48,w,48,i==0?"<":i==2?">":TR("Back","Назад"),i==1);
    present(0,0,ui_w,ui_h);
}

/* Join sparse touch samples. Only send the affected rectangle to X. */
static void stroke(int x, int y, int tx, int ty) {
    int r = !color ? 8 : thick ? 3 : 1;
    int x0 = (x < tx ? x : tx) - r, x1 = (x > tx ? x : tx) + r;
    int y0 = (y < ty ? y : ty) - r, y1 = (y > ty ? y : ty) + r;
    if (x0 < 0) x0 = 0;
    if (y0 < TOP) y0 = TOP;
    if (x1 >= ui_w) x1 = ui_w-1;
    if (y1 >= ui_h-BOTTOM) y1 = ui_h-BOTTOM-1;
    int dx = abs(tx-x), dy = -abs(ty-y), err = dx+dy;
    for (;;) {
        for (int j = -r; j <= r; j++)
            for (int i = -r; i <= r; i++) {
                if (i*i+j*j > r*r || x+i < x0 || x+i > x1 || y+j < y0 || y+j > y1)
                    continue;
                int n = (y+j)*ui_w + x+i;
                page[n] = color;
                ui_buf[n] = pixel(n);
            }
        if (x == tx && y == ty) break;
        int e = 2*err;
        if (e >= dy) { err += dy; x += x < tx ? 1 : -1; }
        if (e <= dx) { err += dx; y += y < ty ? 1 : -1; }
    }
    present(x0, y0, x1-x0+1, y1-y0+1);
}

static void little(uint8_t *p, unsigned v) {
    for (int i = 0; i < 4; i++) p[i] = v >> (8*i);
}

/* 8-bit BMP, both supported widths are multiples of four. */
static int save(int sd) {
    uint8_t header[54+4*COLORS] = {'B','M'};
    int h = ui_h-TOP-BOTTOM;
    little(header+2, sizeof(header)+ui_w*h);
    little(header+10, sizeof(header));
    little(header+14, 40);
    little(header+18, ui_w);
    little(header+22, h);
    header[26] = 1;
    header[28] = 8;
    little(header+46, COLORS);
    for (int i = 0; i < COLORS; i++)
        for (int j = 0; j < 3; j++)
            header[54+4*i+j] = palette[i][2-j];
    struct statvfs fs;
    const char *root=sd?"/sd":"/exchange";
    if (statvfs(root,&fs) || strcmp(fs.f_mntonname,root) || chdir(root)) return 0;
    if (mkdir("Sketches",0755) && errno!=EEXIST) return 0;
    char path[64];
    for (int i=1;i<=9999;i++) {
        snprintf(path,sizeof(path),"Sketches/INK%04d.BMP",i);
        int fd = open(path, O_WRONLY|O_CREAT|O_EXCL, 0644);
        if (fd < 0 && errno == EEXIST) continue;
        if (fd < 0) return 0;
        FILE *f = fdopen(fd, "wb");
        if (!f) { close(fd); unlink(path); return 0; }
        int ok = fwrite(header, sizeof(header), 1, f) == 1;
        for (int y = TOP+h-1; ok && y >= TOP; y--)
            ok = fwrite(page+y*ui_w, ui_w, 1, f) == 1;
        if (fflush(f) || fsync(fd)) ok = 0;
        if (fclose(f)) ok = 0;
        if (!ok) { unlink(path); return 0; }
        snprintf(note,sizeof(note),"%s/%s",root,path);
        return 1;
    }
    return 0;
}

int main(void) {
    ui_preferences();
    display = XOpenDisplay(NULL);
    if (!display) return 1;
    ui_font(display);
    int screen = DefaultScreen(display);
    load_flip();
    ui_set_portrait(read_position() == POS_TABLET);
    for (int i = 0; i < COLORS; i++)
        ink[i] = rgb(palette[i][0], palette[i][1], palette[i][2]);
    umask(077);
    sqlite3_stmt *q;
    last=0;
    if (sqlite3_open("/var/db/pda-pen.sqlite",&db)!=SQLITE_OK ||
        sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS pages(width INT,num INT,style INT,ink BLOB,preview BLOB,PRIMARY KEY(width,num))",NULL,NULL,NULL)!=SQLITE_OK ||
        sqlite3_prepare_v2(db,"SELECT max(num) FROM pages WHERE width=?",-1,&q,NULL)!=SQLITE_OK) return 1;
    sqlite3_bind_int(q,1,ui_w);
    if (sqlite3_step(q)==SQLITE_ROW) last=sqlite3_column_int(q,0);
    sqlite3_finalize(q);
    if (!load_page(last?last:1)) return 1;
    XSetWindowAttributes attr = { .override_redirect = True };
    win = XCreateWindow(display, DefaultRootWindow(display), 0, 0, SCREEN_W, SCREEN_H,
                        0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect, &attr);
    XStoreName(display, win, "Pen");
    gc = XCreateGC(display, win, 0, NULL);
    image = XCreateImage(display, DefaultVisual(display, screen), DefaultDepth(display, screen),
                         ZPixmap, 0, (char *)fb, SCREEN_W, SCREEN_H, 16, 0);
    if (!image || image->bits_per_pixel != 16) return 1;
    XSelectInput(display, win, ExposureMask|KeyPressMask|ButtonPressMask|
                 ButtonReleaseMask|Button1MotionMask);
    XMapRaised(display, win);
    XSetInputFocus(display, win, RevertToParent, CurrentTime);
    int asking=0;
    int down = 0, px = 0, py = 0;
    for (;;) {
        XEvent e;
        XNextEvent(display, &e);
        if (asking) {
            if (e.type==Expose) { repaint(); save_dialog(); present(0,0,ui_w,ui_h); }
            int choice=save_choice(&e);
            if (choice==SAVE_WAIT) continue;
            if (choice==SAVE_DISCARD || (choice==SAVE_WRITE && commit())) break;
            if (choice==SAVE_WRITE) strcpy(note,TR("Write failed. Check CF space","Ошибка записи на CF"));
            asking=0;
            repaint();
            continue;
        }
        if (close_requested(display,win,&e)) {
            if (!dirty) break;
            down=overview=0;
            asking=1;
            save_dialog();
            present(0,0,ui_w,ui_h);
            continue;
        }
        int action = -1;
        if (e.type==Expose) { if (overview) thumbnails(); else repaint(); continue; }
        if (e.type==ButtonPress) {
            int x=e.xbutton.x,y=e.xbutton.y;
            if (portrait) to_portrait(x,y,&x,&y);
            int cmd=window_hit(x,y,48);
            if (cmd==WIN_MIN) { down=0; minimize_window(display,win); continue; }
            if (cmd==WIN_CLOSE) {
                if (commit()) break;
                strcpy(note,TR("Write failed. Check CF space","Ошибка записи на CF"));
                overview=down=0; repaint(); continue;
            }
        }
        if (overview) {
            int n=0;
            if (e.type==ButtonPress) {
                int x=e.xbutton.x,y=e.xbutton.y;
                if (portrait) to_portrait(x,y,&x,&y);
                int col=x*3/ui_w;
                if (y>=ui_h-48) {
                    if (col==1) overview=0;
                    if (col==0 && overview>6) overview-=6;
                    if (col==2 && overview+6<=last) overview+=6;
                } else if (y>=50 && y<ui_h-50)
                    n=overview+col+3*((y-50)/((ui_h-100)/2));
            } else if (e.type==KeyPress) overview=0;
            else continue;
            if (n && n<=last && !load_page(n)) { overview=0; strcpy(note,"Read failed"); }
            if (overview) thumbnails(); else repaint();
            continue;
        }
        if (*note && (e.type==ButtonPress || e.type==KeyPress)) { note[0]=0; controls(); }
        if (e.type == KeyPress) {
            KeySym k = XLookupKeysym(&e.xkey, 0);
            if (k >= XK_1 && k <= XK_4) action = k-XK_1;
            else if (k == XK_w) action = 4;
            else if (k == XK_e) action = 5;
            else if (k == XK_u) action = 6;
            else if (k == XK_c) action = 7;
            else if (k == XK_s) action = 8;
            else if (k==XK_Left) action=10;
            else if (k==XK_Right) action=12;
            else if (k==XK_n) action=13;
            else if (k==XK_g) action=14;
            else if (k==XK_p) action=15;
            else if (k == XK_q || k == XK_Escape) action = 9;
            else continue;
        } else {
            int motion = e.type == MotionNotify;
            if (!motion && e.xbutton.button != Button1) continue;
            int x = motion ? e.xmotion.x : e.xbutton.x;
            int y = motion ? e.xmotion.y : e.xbutton.y;
            if (portrait) to_portrait(x, y, &x, &y);
            if (x < 0 || x >= ui_w || y < 0 || y >= ui_h) { down = 0; continue; }
            if (y>=ui_h-BOTTOM) {
                down=0;
                if (e.type!=ButtonPress) continue;
                action=10+x*7/ui_w;
            } else if (y < TOP) {
                down = 0;
                if (e.type != ButtonPress) continue;
                action = x/((ui_w-96)/9);
                if (action>=9) continue;
            } else {
                if (e.type == ButtonPress) {

                    checkpoint();
                    controls();
                    down = 1; px = x; py = y;
                }
                if (down) stroke(px, py, x, y);
                px = x; py = y;
                if (e.type == ButtonRelease) down = 0;
                continue;
            }
        }
        down = 0;

        if (action < 4) color = action+1;
        else if (action == 4) thick = !thick;
        else if (action == 5) color = 0;
        else if (action==6 && depth) {
            head=(head+HISTORY-1)%HISTORY;
            memcpy(page,history[head],sizeof(page));
            depth--; dirty=1;
            repaint();
        } else if (action==7) {
            checkpoint(); memset(page,0,sizeof(page)); repaint();
        } else if (action==14) {
            paper_type=(paper_type+1)%3; dirty=1; repaint();
        } else if (action>=8) {
            if (!commit()) strcpy(note,TR("Write failed. Check CF space","Ошибка записи на CF"));
            else if (action==9) break;
            else if (action==8 || action==16) {
                if (!save(action==16)) strcpy(note,TR("Check card and free space","Проверьте карту и место"));
                chdir("/");
            } else if (action==15 || action==11) {
                overview=(current-1)/6*6+1;
                thumbnails(); continue;
            } else {
                int n=action==13?last+1:current+(action==10?-1:1);
                if (n>0 && (n<=last || action==13) && !load_page(n)) strcpy(note,"Read failed");
                repaint();
            }
        }
        controls();
    }
    sqlite3_close(db);
    XCloseDisplay(display);
    return 0;
}
