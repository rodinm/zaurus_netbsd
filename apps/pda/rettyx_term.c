/* Fixed-size X11 terminal for the C860. tmux owns the PTYs of individual tabs. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <util.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <vterm.h>
#include "window.h"

static Display *d;
static Window win;
static GC gc;
static Font font[2];
static int ascent, font_missing;

static int check_font(Display *display,XErrorEvent *err) {
    (void)display;
    (void)err;
    font_missing=1;
    return 0;
}
static int rows, cols, cw, ch, ox, oy, visible=1, master;
static unsigned char dirty[34];
static VTerm *vt;
static VTermScreen *screen;
static VTermPos cursor;
static char pending[8192];
static size_t queued;

static unsigned long rgb(unsigned r,unsigned g,unsigned b) {
    return ((r & 248)<<8) | ((g & 252)<<3) | (b>>3);
}

static unsigned long color(VTermColor c) {
    vterm_screen_convert_color_to_rgb(screen,&c);
    return rgb(c.rgb.red,c.rgb.green,c.rgb.blue);
}

static int damage(VTermRect r,void *unused) {
    (void)unused;
    for (int i=r.start_row;i<r.end_row;i++)
        if ((unsigned)i<(unsigned)rows) dirty[i]=1;
    return 1;
}

static int move_cursor(VTermPos p,VTermPos old,int show,void *unused) {
    (void)unused;
    if ((unsigned)old.row<(unsigned)rows) dirty[old.row]=1;
    if ((unsigned)p.row<(unsigned)rows) dirty[p.row]=1;
    cursor=p;
    visible=show;
    return 1;
}

static int prop(VTermProp key,VTermValue *value,void *unused) {
    if (key==VTERM_PROP_CURSORVISIBLE)
        return move_cursor(cursor,cursor,value->boolean,unused);
    return 1;
}

static const VTermScreenCallbacks callbacks={
    .damage=damage, .movecursor=move_cursor, .settermprop=prop
};

static void output(const char *s,size_t len,void *unused) {
    (void)unused;
    if (len>sizeof(pending)-queued) return;
    memcpy(pending+queued,s,len);
    queued+=len;
}

/* The tmux status line reserves 19 cells on the right. Keep the
 * remaining cells under tmux mouse control, including the tab strip. */
static char target[32];
static int prompt, swallow_release;
static int bar_left(void) { return ox+(cols-19)*cw; }
static int bar_slot(int x) { return (x-bar_left())*3/(19*cw); }

static void bar_text(int x,const char *label,unsigned long fg) {
    XSetFont(d,gc,font[1]);
    XSetForeground(d,gc,fg);
    XDrawString(d,win,gc,x,oy+ascent,label,strlen(label));
}
static void terminal_rect(int x,int y,int w,int h) {
    XFillRectangle(d,win,gc,x,y,w,h);
}
static void toolbar(void) {
    unsigned long mint=WIN_MINT, orange=WIN_ORANGE;
    if (prompt) {
        XSetForeground(d,gc,rgb(30,47,65));
        XFillRectangle(d,win,gc,0,0,640,oy+ch);
        bar_text(ox,"Close tab and stop its jobs?",orange);
        bar_text(640-24*cw,"[N Cancel]",mint);
        bar_text(640-11*cw,"[Y Close]",orange);
        return;
    }
    for (int i=0;i<3;i++) {
        int left=bar_left()+19*cw*i/3, right=bar_left()+19*cw*(i+1)/3;
        int x=(left+right)/2,y=oy+ch/2;
        XSetForeground(d,gc,WIN_DARK);
        XFillRectangle(d,win,gc,left,oy,right-left-1,ch);
        if (i==1 && !desktop_id()) continue;
        XSetForeground(d,gc,i==2?orange:mint);
        window_glyph(x,y,i,terminal_rect);
    }
}

/* Pin the window ID, not its renumberable tab index. Never send a
 * destructive keystroke to the shell or a program in the foreground. */
static void ask_close(void) {
    FILE *f=popen("/usr/bin/tmux -L pda display-message -p -t shell: '#{window_id}'","r");
    if (!f) return;
    int ok=fgets(target,sizeof(target),f)!=NULL;
    if (pclose(f)!=0 || !ok) return;
    target[strcspn(target,"\r\n")]=0;
    if (*target!='@' || !target[1] || target[1+strspn(target+1,"0123456789")]) return;
    prompt=dirty[0]=1;
}
static void answer(int yes) {
    prompt=0;
    dirty[0]=1;
    if (!yes) return;
    pid_t child=fork();
    if (child==0) {
        close(master);
        close(ConnectionNumber(d));
        execl("/usr/bin/tmux","tmux","-L","pda","kill-window","-t",target,(char *)NULL);
        _exit(127);
    }
    if (child>0) while (waitpid(child,NULL,0)<0 && errno==EINTR) {}
}

/* One X request per run with matching attributes, no full-screen bitmap. */
static void paint(void) {
    vterm_screen_flush_damage(screen);
    int redraw_bar=dirty[0];
    for (int y=0;y<rows;y++) {
        if (!dirty[y]) continue;
        dirty[y]=0;
        XChar2b text[92];
        unsigned long fg=0,bg=0;
        int bold=0,under=0,start=0;
        for (int x=0;x<=cols;x++) {
            VTermScreenCell cell={0};
            if (x<cols) vterm_screen_get_cell(screen,(VTermPos){y,x},&cell);
            int reverse=cell.attrs.reverse ^ (visible && cursor.row==y && cursor.col==x);
            unsigned long f=color(reverse ? cell.bg : cell.fg);
            unsigned long b=color(reverse ? cell.fg : cell.bg);
            if (x==cols || f!=fg || b!=bg || bold!=cell.attrs.bold || under!=cell.attrs.underline) {
                if (x>start) {
                    XSetForeground(d,gc,fg);
                    XSetBackground(d,gc,bg);
                    XSetFont(d,gc,font[bold]);
                    int left=ox+cw*start, top=oy+ch*y;
                    XDrawImageString16(d,win,gc,left,top+ascent,text,x-start);
                    if (under) XDrawLine(d,win,gc,left,top+ch-2,ox+cw*x-1,top+ch-2);
                }
                start=x; fg=f; bg=b; bold=cell.attrs.bold; under=cell.attrs.underline;
            }
            uint32_t c=cell.chars[0];
            if (!c || c==UINT32_MAX) c=' ';
            if (c>65535) c='?';
            text[x-start]=(XChar2b){c>>8,c&255};
        }
    }
    if (redraw_bar) toolbar();
    XFlush(d);
}

static void keyboard(XKeyEvent *ev) {
    KeySym k;
    char s[32];
    int n=XLookupString(ev,s,sizeof(s),&k,NULL);
    VTermModifier mods=(ev->state&ControlMask ? VTERM_MOD_CTRL : 0) |
        (ev->state&ShiftMask ? VTERM_MOD_SHIFT : 0) |
        (ev->state&Mod1Mask ? VTERM_MOD_ALT : 0);
    VTermKey key=VTERM_KEY_NONE;
    switch(k) {
    case XK_Return: case XK_KP_Enter: key=VTERM_KEY_ENTER; break;
    case XK_Tab: case XK_ISO_Left_Tab: key=VTERM_KEY_TAB; break;
    case XK_BackSpace: key=VTERM_KEY_BACKSPACE; break;
    case XK_Escape: key=VTERM_KEY_ESCAPE; break;
    case XK_Left: key=VTERM_KEY_LEFT; break;
    case XK_Right: key=VTERM_KEY_RIGHT; break;
    case XK_Up: key=VTERM_KEY_UP; break;
    case XK_Down: key=VTERM_KEY_DOWN; break;
    case XK_Delete: key=VTERM_KEY_DEL; break;
    case XK_Insert: key=VTERM_KEY_INS; break;
    case XK_Home: key=VTERM_KEY_HOME; break;
    case XK_End: key=VTERM_KEY_END; break;
    case XK_Page_Up: key=VTERM_KEY_PAGEUP; break;
    case XK_Page_Down: key=VTERM_KEY_PAGEDOWN; break;
    default:
        if (k>=XK_F1 && k<=XK_F12) key=VTERM_KEY_FUNCTION(k-XK_F1+1);
        else if ((k&0xff000000)==0x01000000)
            vterm_keyboard_unichar(vt,k&0xffffff,mods&VTERM_MOD_ALT);
        else if (n>0) {
            if (mods&VTERM_MOD_ALT) output("\033",1,NULL);
            output(s,n,NULL);
        }
    }
    if (key!=VTERM_KEY_NONE) vterm_keyboard_key(vt,key,mods);
}

static void events(void) {
    while (XPending(d)) {
        XEvent ev;
        XNextEvent(d,&ev);
        if (ev.type==Expose) memset(dirty,1,sizeof(dirty));
        if (ev.type==KeyPress && prompt) {
            KeySym k=XLookupKeysym(&ev.xkey,0);
            if (k==XK_y || k==XK_n || k==XK_Escape) answer(k==XK_y);
            continue;
        }
        if (ev.type==KeyPress) keyboard(&ev.xkey);
        if (ev.type==ButtonPress || ev.type==ButtonRelease) {
            int x=(ev.xbutton.x-ox)/cw, y=(ev.xbutton.y-oy)/ch;
            int px=ev.xbutton.x;
            if (ev.type==ButtonRelease && swallow_release) {
                swallow_release=0;
                continue;
            }
            if (ev.xbutton.button==Button1 && (prompt || (y==0 && px>=bar_left()))) {
                if (ev.type!=ButtonPress) continue;
                swallow_release=1;
                if (prompt) {
                    if (y==0 && px>=640-11*cw) answer(1);
                    else if (y==0 && px>=640-24*cw && px<640-14*cw) answer(0);
                } else {
                    int slot=bar_slot(px);
                    if (!slot) output("\024",1,NULL);
                    else if (slot==1) minimize_window(d,win);
                    else if (slot==2) ask_close();
                }
                continue;
            }
            if (prompt) continue;
            if (x>=0 && x<cols && y>=0 && y<rows) {
                vterm_mouse_move(vt,y,x,0);
                vterm_mouse_button(vt,ev.xbutton.button,ev.type==ButtonPress,0);
            }
        }
    }
}

static void serve(void) {
    struct pollfd fds[2]={{ConnectionNumber(d),POLLIN,0},{master,POLLIN,0}};
    for (;;) {
        events();
        paint();
        fds[1].events=POLLIN|(queued ? POLLOUT : 0);
        if (XPending(d)) continue;
        if (poll(fds,2,-1)<0) {
            if (errno==EINTR) continue;
            break;
        }
        if (fds[1].revents&POLLOUT) {
            ssize_t n=write(master,pending,queued);
            if (n>0) {
                queued-=n;
                memmove(pending,pending+n,queued);
            } else if (errno!=EAGAIN && errno!=EINTR) break;
        }
        if (fds[1].revents&(POLLIN|POLLERR|POLLHUP)) {
            char buf[8192];
            ssize_t n=read(master,buf,sizeof(buf));
            if (n>0) vterm_input_write(vt,buf,n);
            else if (n==0 || (errno!=EAGAIN && errno!=EINTR)) break;
        }
    }
}

int main(int argc,char **argv) {
    if (argc<5) return 125;
    d=XOpenDisplay(NULL);
    if (!d || DefaultDepth(d,DefaultScreen(d))!=16) return 125;
    /* Fixed ISO10646 PCF metrics from fonts/pda. QueryFont would
     * transfer a large table of individual glyphs on each startup. */
    if (!strcmp(argv[1],"pda7")) { cw=7; ch=14; ascent=12; }
    else if (!strcmp(argv[1],"pda9")) { cw=9; ch=18; ascent=14; }
    else if (!strcmp(argv[1],"pda10")) { cw=10; ch=20; ascent=16; }
    else return 125;
    XErrorHandler saved=XSetErrorHandler(check_font);
    font[0]=XLoadFont(d,argv[1]);
    font[1]=!strcmp(argv[1],argv[2]) ? font[0] : XLoadFont(d,argv[2]);
    XSync(d,False);
    XSetErrorHandler(saved);
    if (font_missing) return 125;
    cols=630/cw; rows=470/ch;
    ox=(640-cols*cw)/2; oy=(480-rows*ch)/2;
    vt=vterm_new(rows,cols);
    vterm_set_utf8(vt,1);
    screen=vterm_obtain_screen(vt);
    vterm_screen_set_callbacks(screen,&callbacks,NULL);
    vterm_screen_enable_altscreen(screen,1);
    vterm_screen_set_damage_merge(screen,VTERM_DAMAGE_ROW);
    vterm_output_set_callback(vt,output,NULL);
    VTermColor fg,bg;
    vterm_color_rgb(&fg,226,237,245);
    vterm_color_rgb(&bg,11,23,38);
    vterm_screen_set_default_colors(screen,&fg,&bg);
    vterm_screen_reset(screen,1);
    struct winsize ws={.ws_row=rows,.ws_col=cols,.ws_xpixel=cols*cw,.ws_ypixel=rows*ch};
    pid_t pid=forkpty(&master,NULL,NULL,&ws);
    if (pid<0) return 125;
    if (!pid) {
        close(ConnectionNumber(d));
        setenv("TERM","xterm-256color",1);
        execvp(argv[4],argv+4);
        _exit(127);
    }
    fcntl(master,F_SETFL,O_NONBLOCK);
    XSetWindowAttributes a={.override_redirect=True,.background_pixel=rgb(11,23,38)};
    win=XCreateWindow(d,DefaultRootWindow(d),0,0,640,480,0,CopyFromParent,InputOutput,
        CopyFromParent,CWOverrideRedirect|CWBackPixel,&a);
    XStoreName(d,win,argv[3]);
    gc=XCreateGC(d,win,0,NULL);
    XSelectInput(d,win,KeyPressMask|ExposureMask|ButtonPressMask|ButtonReleaseMask);
    XMapRaised(d,win);
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    serve();
    close(master);
    int status;
    while (waitpid(pid,&status,0)<0) if (errno!=EINTR) return 1;
    return WIFEXITED(status) && WEXITSTATUS(status)!=125 ? WEXITSTATUS(status) : 1;
}
