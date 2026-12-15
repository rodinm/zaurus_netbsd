/* Graphical media shelf. Audio runs in a separate, idle-aware player. */
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/audioio.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <sqlite3.h>
#include <X11/keysym.h>
#include "ui.h"
#include "photo.h"
#include "../player/remote.h"

enum { MUSIC, QUEUE, PHOTOS, MOVIES, MAX_FILES=512 };
typedef struct { char path[512]; int type; int star; } Item;
static Item items[MAX_FILES];
static int total,mode,order[MAX_FILES],count,sel,playing=-1,channel=-1,events=-1;
static int viewer,zoom=1,dx,dy,slide,hidden,quitting;
static pid_t pid;
static Playback state;
static sqlite3 *db;
static Display *d;
static Window win,home;
static Photo photo,cover;
static char song[160],artist[160];
static const char *notice;
static time_t deadline;
static FILE *movie;
static int sound=-1,paused;
static unsigned short frame[320*240];
static const char *base(int i) { return strrchr(items[i].path,'/')+1; }
static int cmp(const void *a,const void *b) { return strcasecmp(((const Item*)a)->path,((const Item*)b)->path); }

static void scan(const char *dir,int depth) {
    DIR *dp=opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while (total<MAX_FILES && (e=readdir(dp))) {
        char path[512];
        struct stat st;
        if (e->d_name[0]=='.' || snprintf(path,sizeof(path),"%s/%s",dir,e->d_name)>=(int)sizeof(path) ||
            lstat(path,&st)) continue;
        if (S_ISDIR(st.st_mode) && depth<5) { scan(path,depth+1); continue; }
        const char *ext=strrchr(e->d_name,'.');
        if (!S_ISREG(st.st_mode) || !ext) continue;
        int type;
        if (!strcasecmp(ext,".mp3") || !strcasecmp(ext,".wav") || !strcasecmp(ext,".mod") ||
            !strcasecmp(ext,".xm") || !strcasecmp(ext,".it") || !strcasecmp(ext,".s3m")) type=MUSIC;
        else if (!strcasecmp(ext,".jpg") || !strcasecmp(ext,".jpeg") ||
                 !strcasecmp(ext,".bmp") || !strcasecmp(ext,".png")) type=PHOTOS;
        else if (!strcasecmp(ext,".zav")) type=MOVIES;
        else continue;
        items[total].type=type;
        strcpy(items[total++].path,path);
    }
    closedir(dp);
}
static void list(int tab) {
    mode=tab; count=sel=0;
    for (int i=0;i<total;i++)
        if (items[i].type==mode || (mode==QUEUE && items[i].star)) order[count++]=i;
}
static void persist(int i,int progress) {
    sqlite3_stmt *q;
    const char *sql=progress?"UPDATE tracks SET at=?2,sec=?3 WHERE path=?1":
        "INSERT INTO tracks(path,star) VALUES(?1,?2) ON CONFLICT(path) DO UPDATE SET star=?2";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) return;
    sqlite3_bind_text(q,1,items[i].path,-1,SQLITE_STATIC);
    sqlite3_bind_int64(q,2,progress?state.offset:items[i].star);
    if (progress) sqlite3_bind_int(q,3,state.seconds);
    if (sqlite3_step(q)!=SQLITE_DONE) notice=TR("Storage error","Ошибка записи");
    sqlite3_finalize(q);
}
static void metadata(int i) {
    char path[544];
    snprintf(path,sizeof(path),"%s",items[i].path);
    char *name=strrchr(path,'/')+1;
    strcpy(name,"cover.jpg");
    if (!load_photo(&cover,path)) { strcpy(name,"cover.png"); load_photo(&cover,path); }
    strlcpy(song,base(i),sizeof(song)); artist[0]=0;
    FILE *f=fopen(items[i].path,"rb");
    if (!f) return;
    unsigned char b[128];
    if (!fseeko(f,-128,SEEK_END) && fread(b,1,128,f)==128 && !memcmp(b,"TAG",3)) {
        if (b[3]) snprintf(song,sizeof(song),"%.30s",b+3);
        snprintf(artist,sizeof(artist),"%.30s",b+33);
    }
    rewind(f);
    if (fread(b,1,10,f)==10 && !memcmp(b,"ID3",3) && (b[3]==3 || b[3]==4)) {
        int bits=b[3]==4?7:8;
        for (int j=0;j<100 && fread(b,1,10,f)==10 && b[0];j++) {
            unsigned n=0;
            for (int k=4;k<8;k++) n=(n<<bits)|b[k];
            if (!n || n>4*1024*1024) break;
            char *dest=!memcmp(b,"TIT2",4)?song:!memcmp(b,"TPE1",4)?artist:NULL;
            if (dest && n<160 && n>1) {
                int encoding=fgetc(f);
                if (encoding==0 || encoding==3) {
                    if (fread(dest,1,n-1,f)!=n-1) break;
                    dest[n-1]=0; continue;
                }
                n--;
            }
            if (fseeko(f,n,SEEK_CUR)) break;
        }
    }
    fclose(f);
}
static void stop_audio(int finished) {
    if (playing<0) return;
    if (pid>0) {
        write(channel,"q",1);
        close(channel);
        while (waitpid(pid,NULL,0)<0 && errno==EINTR) {}
    } else close(channel);
    close(events);
    if (finished) memset(&state,0,sizeof(state));
    persist(playing,1);
    pid=0; playing=events=channel=-1;
    release_photo(&cover);
}
static void start_audio(int i) {
    stop_audio(0);
    persist(i,0);
    memset(&state,0,sizeof(state));
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"SELECT at,sec FROM tracks WHERE path=?",-1,&q,NULL)==SQLITE_OK) {
        sqlite3_bind_text(q,1,items[i].path,-1,SQLITE_STATIC);
        if (sqlite3_step(q)==SQLITE_ROW) {
            state.offset=sqlite3_column_int64(q,0); state.seconds=sqlite3_column_int(q,1);
        }
        sqlite3_finalize(q);
    }
    metadata(i);
    int in[2],out[2];
    if (pipe(in)) return;
    if (pipe(out)) { close(in[0]); close(in[1]); return; }
    pid=fork();
    if (pid==0) {
        char pos[32],sec[32];
        snprintf(pos,sizeof(pos),"%lld",state.offset);
        snprintf(sec,sizeof(sec),"%d",state.seconds);
        dup2(in[0],0); dup2(out[1],1); closefrom(3);
        execl("/usr/bin/pda_player","pda_player","--remote",pos,sec,items[i].path,(char*)NULL);
        _exit(127);
    }
    close(in[0]); close(out[1]);
    if (pid<0) { close(in[1]); close(out[0]); return; }
    playing=i; channel=in[1]; events=out[0];
    fcntl(events,F_SETFL,O_NONBLOCK);
}
static int playlist;
static void step(int direction,int automatic) {
    int i=playing;
    if (automatic) stop_audio(1);
    for (i+=direction;i>=0 && i<total;i+=direction)
        if (items[i].type==MUSIC && (!playlist || items[i].star)) {
            start_audio(i); return;
        }
}
static void close_viewer(void) {
    if (movie) fclose(movie);
    if (sound>=0) close(sound);
    movie=NULL; sound=-1; paused=slide=viewer=0;
    release_photo(&photo);
}
static void open_item(void) {
    if (!count) return;
    int i=order[sel];
    if (mode<=QUEUE) { playlist=mode==QUEUE; start_audio(i); return; }
    if (mode==PHOTOS) {
        zoom=1; dx=dy=0; deadline=time(NULL)+5;
        viewer=load_photo(&photo,items[i].path);
        if (!viewer) { slide=0; notice=TR("Unsupported or too large","Ошибка или больше 2,4 Мп"); }
        return;
    }
    stop_audio(0);
    movie=fopen(items[i].path,"rb");
    char magic[4];
    if (!movie || fread(magic,1,4,movie)!=4 || memcmp(magic,"ZAV1",4) ||
        (sound=open("/dev/audio",O_WRONLY))<0) goto fail;
    audio_info_t info;
    AUDIO_INITINFO(&info);
    info.play.sample_rate=22050; info.play.channels=1;
    info.play.precision=16; info.play.encoding=AUDIO_ENCODING_SLINEAR_LE;
    if (ioctl(sound,AUDIO_SETINFO,&info)) goto fail;
    viewer=1;
    memset(frame,0,sizeof(frame));
    return;
fail:
    close_viewer(); notice=TR("Video or audio error","Ошибка видео или звука");
}
static void movie_tick(void) {
    char pcm[4410];
    if (fread(frame,1,sizeof(frame),movie)!=sizeof(frame) || fread(pcm,1,sizeof(pcm),movie)!=sizeof(pcm)) {
        close_viewer(); return;
    }
    for (size_t i=0;i<sizeof(pcm);) {
        ssize_t n=write(sound,pcm+i,sizeof(pcm)-i);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) { close_viewer(); return; }
        i+=n;
    }
}
static void label(int x,int y,int w,const char *s,uint16_t c) {
    char b[180];
    int n=0;
    while (*s && w>=8 && n<170) {
        b[n++]=*s++;
        if ((((unsigned char)b[n-1])==208 || (unsigned char)b[n-1]==209) && *s) b[n++]=*s++;
        w-=8;
    }
    b[n]=0; draw_string(x,y,b,c,1);
}
static int rows(void) { return (ui_h-250)/44; }
static void bar(int i,int n,const char *s,int on) {
    ui_button(i*ui_w/n,ui_h-48,ui_w/n,48,s,on);
}
static uint16_t thumbs[6][96*72];
static int thumb_id[6];
static void gallery(void) {
    int w=ui_w/3,h=(ui_h-150)/2;
    for (int i=0;i<6 && sel/6*6+i<count;i++) {
        int k=order[sel/6*6+i],x=i%3*w,y=96+i/3*h;
        if (thumb_id[i]!=k+1) {
            Photo p={0};
            fill_rect(0,0,96,72,UI_PANEL);
            if (load_photo(&p,items[k].path)) blit_photo(&p,0,0,96,72,1,0,0);
            release_photo(&p);
            for (int j=0;j<72;j++) memcpy(thumbs[i]+j*96,ui_buf+j*ui_w,192);
            thumb_id[i]=k+1;
        }
        fill_rect(x+5,y+4,w-10,h-8,UI_PANEL);
        for (int j=0;j<72;j++) memcpy(ui_buf+(y+18+j)*ui_w+x+(w-96)/2,thumbs[i]+j*96,192);
        label(x+12,y+h-34,w-24,base(k),UI_TEXT);
        if (k==order[sel]) draw_rect(x+5,y+4,w-10,h-8,2,UI_MINT);
    }
}
static void render(void) {
    fill_rect(0,0,ui_w,ui_h,UI_BG);
    if (viewer) {
        if (movie) {
            int factor=ui_w>=640?2:1;
            for (int y=0;y<240*factor;y++) for (int x=0;x<320*factor;x++)
                ui_buf[((ui_h-240*factor)/2+y)*ui_w+(ui_w-320*factor)/2+x]=frame[y/factor*320+x/factor];
            if (paused) draw_string(10,10,"II   Q / Back",UI_MINT,1);
        } else {
            blit_photo(&photo,0,0,ui_w,ui_h-48,zoom,dx,dy);
            bar(0,5,"<",0); bar(1,5,">",0); bar(2,5,"Zoom",zoom>1);
            bar(3,5,TR("Slides","Слайды"),slide); bar(4,5,TR("Back","Назад"),0);
        }
        return;
    }
    if (mode==PHOTOS) {
        gallery();
        /* Thumbnails use the top-left 96x72 pixels as a scratch surface. */
        fill_rect(0,0,96,72,UI_BG);
    }
    ui_header(TR("Media","Медиа"));
    ui_button(ui_w-182,0,92,46,TR("Home","Домой"),0);
    ui_button(ui_w-90,0,90,46,TR("Exit","Выход"),0);
    const char *tabs[]={TR("Music","Музыка"),TR("Playlist","Плейлист"),TR("Photos","Фото"),TR("Video","Видео")};
    for (int i=0;i<4;i++) ui_button(i*ui_w/4,48,ui_w/4,46,tabs[i],mode==i);
    if (!count) draw_string(14,128,mode==QUEUE?TR("Use + in Music","Нажмите + в Музыке"):
        TR("No files. Add media to CF or SD","Добавьте файлы на CF или SD"),UI_MUTED,1);
    if (mode!=PHOTOS) {
        int v=rows();
        for (int r=0;r<v && sel/v*v+r<count;r++) {
            int n=sel/v*v+r,i=order[n],y=98+r*44;
            fill_rect(8,y,ui_w-16,41,n==sel?UI_FOCUS:UI_PANEL);
            label(20,y+12,ui_w-94,base(i),n==sel?UI_MINT:UI_TEXT);
            if (mode<=QUEUE) ui_button(ui_w-72,y,62,42,items[i].star?"*":"+",items[i].star);
        }
        int y=ui_h-148;
        fill_rect(8,y,ui_w-16,96,UI_BAR);
        if (playing>=0) {
            if (!cover.data) {
                fill_rect(16,y+8,80,80,UI_FOCUS);
                for (int j=0;j<7;j++) {
                    int h=16+((j*17+playing*13)%46);
                    fill_rect(23+j*10,y+76-h,6,h,j==3?UI_ACCENT:UI_MINT);
                }
            }
            blit_photo(&cover,14,y+5,86,86,1,0,0);
            char b[96];
            snprintf(b,sizeof(b),"%s  %d:%02d",state.paused?"II":">",state.seconds/60,state.seconds%60);
            label(112,y+10,ui_w-132,song,UI_TEXT);
            label(112,y+31,ui_w-132,artist,UI_MUTED);
            label(112,y+57,138,b,UI_MINT);
            if (state.total>0) fill_rect(246,y+63,(ui_w-270)*(long long)state.seconds/state.total,4,UI_MINT);
        } else label(24,y+36,ui_w-44,TR("Select a track or film   /   Ctrl+Tab  Home","Выберите запись   /   Ctrl+Tab  Домой"),UI_MUTED);
    }
    bar(0,5,"<",0); bar(1,5,">",0); bar(2,5,TR("Open","Открыть"),1);
    bar(3,5,state.paused?TR("Resume","Дальше"):TR("Pause","Пауза"),0);
    bar(4,5,TR("Stop","Стоп"),0);
    if (notice) {
        fill_rect(8,ui_h-100,ui_w-16,42,UI_BAR);
        label(20,ui_h-86,ui_w-40,notice,UI_ACCENT);
    }
}
static void command(int n) {
    notice=NULL;
    if (viewer) {
        if (n==4 || n==6) close_viewer();
        else if (movie) paused=!paused;
        else if (n==0 || n==1) { sel=(sel+count+(n?1:-1))%count; open_item(); }
        else if (n==2) { zoom=zoom==1?2:1; dx=dy=0; }
        else if (n==3) { slide=!slide; deadline=time(NULL)+5; }
        return;
    }
    if (n>=10 && n<=13) list(n-10);
    if (n==0 || n==1) {
        int v=mode==PHOTOS?6:rows();
        sel+=n?v:-v;
        if (sel>=count) sel=count-1;
        if (sel<0) sel=0;
    }
    if (n==2) open_item();
    if (n==3 && playing>=0) write(channel," ",1);
    if (n==4) stop_audio(0);
    if (n==5 && home) {
        XEvent e={0};
        e.xclient.type=ClientMessage; e.xclient.window=home;
        e.xclient.message_type=XInternAtom(d,"PDA_HOME",False); e.xclient.format=32;
        XSendEvent(d,home,False,NoEventMask,&e);
    }
    if (n==6) quitting=1;
    if (n==7 && count && mode<=QUEUE) {
        int i=order[sel]; items[i].star^=1; persist(i,0);
        if (mode==QUEUE) list(QUEUE);
    }
    if (n==8 && playing>=0) step(1,0);
    if (n==9 && playing>=0) step(-1,0);
}
static void input(XEvent *e) {
    if (e->type==VisibilityNotify) {
        hidden=e->xvisibility.state==VisibilityFullyObscured;
        if (hidden && movie) paused=1;
        return;
    }
    if (e->type==ClientMessage && e->xclient.message_type==XInternAtom(d,"PDA_MEDIA",False)) {
        if (playing>=0 && e->xclient.data.l[0]==3) write(channel," ",1);
        if (playing>=0 && e->xclient.data.l[0]==8) step(1,0);
        return;
    }
    if (e->type==KeyPress) {
        KeySym k=XLookupKeysym(&e->xkey,0);
        if (k==XK_Escape || k==XK_q) command(6);
        else if (k==XK_Left) command(0);
        else if (k==XK_Right) command(1);
        else if (k==XK_Return) command(2);
        else if (k==XK_space) command(3);
        else if (!viewer) {
            if (k>=XK_1 && k<=XK_4) command(10+k-XK_1);
            if (k==XK_f) command(7);
            if (k==XK_n) command(8);
            if (k==XK_p) command(9);
            if (k==XK_s) command(4);
            if (k==XK_Up && sel) sel--;
            if (k==XK_Down && sel+1<count) sel++;
        }
    }
    if (e->type!=ButtonPress) return;
    int x=e->xbutton.x,y=e->xbutton.y;
    if (portrait) to_portrait(x,y,&x,&y);
    if (viewer && movie) { command(y>=ui_h-48?4:3); return; }
    if (y>=ui_h-48) command(x*5/ui_w);
    else if (viewer && zoom>1) { dx=ui_w/2-x; dy=(ui_h-48)/2-y; }
    else if (y<46 && x>=ui_w-182) command(x>=ui_w-90?6:5);
    else if (y>=48 && y<94) command(10+x*4/ui_w);
    else if (y>=98) {
        int v=mode==PHOTOS?6:rows();
        int row=mode==PHOTOS?(y-96)/((ui_h-150)/2)*3+x*3/ui_w:(y-98)/44;
        int i=sel/v*v+row;
        if (row<v && i<count) { sel=i; command(mode<=QUEUE && x>=ui_w-72?7:2); }
    }
}
int main(int argc,char **argv) {
    umask(077); signal(SIGPIPE,SIG_IGN);
    if (argc>1) home=strtoul(argv[1],NULL,10);
    if (sqlite3_open("/var/db/pda-media.sqlite",&db)!=SQLITE_OK ||
        sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS tracks(path TEXT PRIMARY KEY,star INT,at INTEGER DEFAULT 0,sec INT DEFAULT 0)",NULL,NULL,NULL)!=SQLITE_OK) return 1;
    const char *dirs[]={"/exchange/music","/sd/music","/games/music","/sd/Photos","/exchange/Photos","/exchange/Sketches","/sd/Sketches","/sd/Video","/exchange/Video"};
    for (size_t i=0;i<sizeof(dirs)/sizeof(*dirs);i++) scan(dirs[i],0);
    qsort(items,total,sizeof(items[0]),cmp);
    sqlite3_stmt *q;
    if (sqlite3_prepare_v2(db,"SELECT path FROM tracks WHERE star=1",-1,&q,NULL)==SQLITE_OK) {
        while (sqlite3_step(q)==SQLITE_ROW)
            for (int i=0;i<total;i++) if (!strcmp(items[i].path,(const char*)sqlite3_column_text(q,0))) items[i].star=1;
        sqlite3_finalize(q);
    }
    list(MUSIC);
    d=XOpenDisplay(NULL);
    if (!d) return 1;
    ui_preferences(); ui_font(d); load_flip(); ui_set_portrait(read_position()==POS_TABLET);
    int screen=DefaultScreen(d);
    XSetWindowAttributes attr={.override_redirect=True};
    win=XCreateWindow(d,DefaultRootWindow(d),0,0,SCREEN_W,SCREEN_H,0,CopyFromParent,
        InputOutput,CopyFromParent,CWOverrideRedirect,&attr);
    XStoreName(d,win,"Media");
    XImage *img=XCreateImage(d,DefaultVisual(d,screen),DefaultDepth(d,screen),
        ZPixmap,0,(char*)fb,SCREEN_W,SCREEN_H,16,0);
    if (!img || img->bits_per_pixel!=16) return 1;
    XSelectInput(d,win,ExposureMask|KeyPressMask|ButtonPressMask|VisibilityChangeMask);
    XMapRaised(d,win); XSetInputFocus(d,win,RevertToParent,CurrentTime);
    while (!quitting) {
        if (movie && !paused && !hidden) movie_tick();
        if (slide && !hidden && time(NULL)>=deadline) command(1);
        if (!hidden) {
            render();
            if (portrait) turn_rect(0,0,SCREEN_W,SCREEN_H);
            XPutImage(d,win,DefaultGC(d,screen),img,0,0,0,0,SCREEN_W,SCREEN_H);
        }
        XFlush(d);
        if (!XPending(d) && !(movie && !paused && !hidden)) {
            int x=ConnectionNumber(d);
            fd_set fds; FD_ZERO(&fds); FD_SET(x,&fds);
            if (events>=0) FD_SET(events,&fds);
            struct timeval tv={1,0};
            if (select((events>x?events:x)+1,&fds,NULL,NULL,slide && !hidden?&tv:NULL)<0) continue;
            if (events>=0 && FD_ISSET(events,&fds)) {
                Playback p;
                ssize_t n=read(events,&p,sizeof(p));
                if (n==sizeof(p)) {
                    state=p;
                    if (p.paused || (p.seconds && p.seconds%30==0)) persist(playing,1);
                } else if (!n) {
                    int status=0;
                    waitpid(pid,&status,0); pid=0;
                    if (status) { stop_audio(0); notice=TR("Playback failed","Ошибка воспроизведения"); }
                    else step(1,1);
                }
            }
        }
        if (XPending(d)) { XEvent e; XNextEvent(d,&e); input(&e); }
    }
    stop_audio(0); close_viewer(); sqlite3_close(db); XCloseDisplay(d);
    return 0;
}
