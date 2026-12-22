/* Pocket Unix. Small X11 bindings for the built-in Lua 5.4 interpreter. */
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/select.h>
#include <archive.h>
#include <archive_entry.h>
#include "screen.h"

static int arg(lua_State *L,int i) { return (int)luaL_checkinteger(L,i); }
static int header(lua_State *L) {
    fill_rect(0,0,ui_w,ui_h,UI_BG);
    ui_header(luaL_checkstring(L,1));
    return 0;
}
static int controls(lua_State *L) {
    (void)L;
    window_buttons(WIN_WIDTH);
    return 0;
}
static int button(lua_State *L) {
    ui_button(arg(L,1),arg(L,2),arg(L,3),arg(L,4),luaL_checkstring(L,5),lua_toboolean(L,6));
    return 0;
}
static int text(lua_State *L) {
    label(arg(L,1),arg(L,2),luaL_optinteger(L,5,ui_w),luaL_checkstring(L,3),luaL_optinteger(L,4,UI_TEXT));
    return 0;
}
static int box(lua_State *L) {
    int x=arg(L,1),y=arg(L,2),w=arg(L,3),h=arg(L,4),c=arg(L,5);
    if (lua_toboolean(L,6)) draw_rect(x,y,w,h,2,c);
    else fill_rect(x,y,w,h,c);
    return 0;
}
static int home(lua_State *L) { (void)L; screen_home(); return 0; }
static int event(lua_State *L) {
    int ms=luaL_optinteger(L,1,-1);
    screen_show();
    for (;;) {
        if (ms>=0 && !XPending(display)) {
            int fd=ConnectionNumber(display);
            fd_set fds; FD_ZERO(&fds); FD_SET(fd,&fds);
            struct timeval tv={ms/1000,(ms%1000)*1000};
            if (select(fd+1,&fds,NULL,NULL,&tv)<=0) { lua_pushliteral(L,"timer"); return 1; }
        }
        XEvent e;
        XNextEvent(display,&e);
        if (close_requested(display,window,&e)) {
            lua_pushliteral(L,"key"); lua_pushliteral(L,"close");
            lua_pushliteral(L,""); lua_pushboolean(L,0); return 4;
        }
        if (e.type==VisibilityNotify) {
            lua_pushstring(L,e.xvisibility.state==VisibilityFullyObscured?"hidden":"visible");
            return 1;
        }
        if (e.type==Expose) { lua_pushliteral(L,"draw"); return 1; }
        if (e.type==ButtonPress) {
            int x=e.xbutton.x,y=e.xbutton.y;
            if (portrait) to_portrait(x,y,&x,&y);
            lua_pushliteral(L,"tap"); lua_pushinteger(L,x); lua_pushinteger(L,y); return 3;
        }
        if (e.type==KeyPress) {
            char s[32]; KeySym k;
            int n=XLookupString(&e.xkey,s,sizeof(s),&k,NULL);
            const char *name=XKeysymToString(XLookupKeysym(&e.xkey,0));
            lua_pushliteral(L,"key"); lua_pushstring(L,name?name:"");
            lua_pushlstring(L,s,n); lua_pushboolean(L,e.xkey.state&ControlMask);
            return 4;
        }
    }
}
static int files(lua_State *L) {
    const char *path=luaL_checkstring(L,1);
    lua_newtable(L);
    DIR *dir=opendir(path);
    if (!dir) return 1;
    struct dirent *e;
    int count=0;
    while (count<256 && (e=readdir(dir))) {
        char file[1024]; struct stat st;
        if (e->d_name[0]=='.' || strpbrk(e->d_name,"\n\r") ||
            snprintf(file,sizeof(file),"%s/%s",path,e->d_name)>=(int)sizeof(file) ||
            lstat(file,&st) || !S_ISREG(st.st_mode)) continue;
        lua_pushstring(L,e->d_name); lua_rawseti(L,-2,++count);
    }
    closedir(dir);
    return 1;
}
static int save(lua_State *L) {
    size_t size;
    const char *name=luaL_checkstring(L,1),*s=luaL_checklstring(L,2,&size);
    char tmp[]=".draft.XXXXXX";
    int fd=mkstemp(tmp);
    if (fd<0) { lua_pushboolean(L,0); return 1; }
    size_t done=0;
    while (done<size) {
        ssize_t n=write(fd,s+done,size-done);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        done+=n;
    }
    int ok=done==size && !fsync(fd);
    if (close(fd) || !ok || rename(tmp,name)) { unlink(tmp); ok=0; }
    lua_pushboolean(L,ok); return 1;
}
/* Only signal the exact process selected by the user, after confirmation. */
static int finish(lua_State *L) {
    int pid=arg(L,1);
    lua_pushboolean(L,pid>1 && pid!=getpid() && !kill(pid,SIGTERM));
    return 1;
}
static int terminal(lua_State *L) {
    const char *args[20]={"pda-term","-title","Pocket Unix","-e"};
    int count=lua_gettop(L);
    if (count<1 || count>14) return luaL_error(L,"bad argument count");
    for (int i=0;i<count;i++) args[4+i]=luaL_checkstring(L,1+i);
    XUnmapWindow(display,window); XSync(display,False);
    pid_t pid=fork();
    if (!pid) {
        closefrom(3);
        execv("/usr/bin/pda-term",(char *const*)args);
        _exit(127);
    }
    if (pid>0) while (waitpid(pid,NULL,0)<0 && errno==EINTR) {}
    XMapRaised(display,window);
    XSetInputFocus(display,window,RevertToParent,CurrentTime);
    return 0;
}
/* Single-file archives. No entry can choose a destination outside the project. */
static int pack(lua_State *L) {
    const char *source=luaL_checkstring(L,1),*dest=luaL_checkstring(L,2);
    const char *name=strrchr(source,'/');
    name=name?name+1:source;
    FILE *f=fopen(source,"rb");
    struct stat st;
    int out=-1,ok=0;
    if (f && !fstat(fileno(f),&st) && S_ISREG(st.st_mode))
        out=open(dest,O_CREAT|O_EXCL|O_WRONLY,0600);
    if (out>=0) {
        struct archive *a=archive_write_new();
        struct archive_entry *e=archive_entry_new();
        if (lua_toboolean(L,3)) archive_write_set_format_zip(a);
        else {
            archive_write_set_format_pax_restricted(a);
            if (lua_toboolean(L,4)) archive_write_add_filter_gzip(a);
        }
        archive_entry_set_pathname(e,name);
        archive_entry_set_filetype(e,AE_IFREG);
        archive_entry_set_perm(e,0600);
        archive_entry_set_size(e,st.st_size);
        if (archive_write_open_fd(a,out)==ARCHIVE_OK && archive_write_header(a,e)==ARCHIVE_OK) {
            char buf[8192]; size_t n; off_t bytes=0;
            while ((n=fread(buf,1,sizeof(buf),f))) {
                if (archive_write_data(a,buf,n)!=(ssize_t)n) break;
                bytes+=n;
            }
            ok=bytes==st.st_size && !ferror(f);
        }
        if (archive_write_close(a)!=ARCHIVE_OK) ok=0;
        archive_entry_free(e); archive_write_free(a);
        if (close(out)) ok=0;
        if (!ok) unlink(dest);
    }
    if (f) fclose(f);
    lua_pushboolean(L,ok); return 1;
}
static int unpack(lua_State *L) {
    const char *path=luaL_checkstring(L,1);
    int wanted=luaL_optinteger(L,2,0),n=0;
    struct archive *a=archive_read_new();
    struct archive_entry *e;
    archive_read_support_filter_gzip(a); archive_read_support_format_tar(a); archive_read_support_format_zip(a);
    lua_newtable(L);
    if (archive_read_open_filename(a,path,16384)==ARCHIVE_OK) {
        while (n<256 && archive_read_next_header(a,&e)==ARCHIVE_OK) {
            const char *name=archive_entry_pathname(e);
            if (!name || archive_entry_filetype(e)!=AE_IFREG || archive_entry_hardlink(e)) continue;
            const char *p=strrchr(name,'/'); if (p) name=p+1;
            if (!*name || name[0]=='.' || strpbrk(name,"\n\r")) continue;
            n++;
            if (!wanted) { lua_pushstring(L,name); lua_rawseti(L,-2,n); continue; }
            if (wanted!=n) continue;
            int fd=open(name,O_WRONLY|O_CREAT|O_EXCL,0600);
            if (fd<0) break;
            char buf[8192]; ssize_t r; long total=0;
            while ((r=archive_read_data(a,buf,sizeof(buf)))>0) {
                if ((total+=r)>16*1024*1024 || write(fd,buf,r)!=r) break;
            }
            if (close(fd) || r!=0) unlink(name);
            else { lua_pushstring(L,name); lua_rawseti(L,-2,1); }
            break;
        }
    }
    archive_read_free(a);
    return 1;
}
static const luaL_Reg methods[]={
    {"controls",controls},{"header",header},{"button",button},{"text",text},{"box",box},{"home",home},{"event",event},
    {"files",files},{"save",save},{"finish",finish},{"terminal",terminal},{"pack",pack},{"unpack",unpack},
    {NULL,NULL}
};
static void field(lua_State *L,const char *name,int v) {
    lua_pushinteger(L,v); lua_setfield(L,-2,name);
}
int main(int argc,char **argv) {
    umask(077);
    const char *dir="/root/Pocket";
    if ((mkdir(dir,0700) && errno!=EEXIST) || chdir(dir)) return 1;
    const char *script="/usr/share/pocket/unix.lua";
    if (argc==3 && !strcmp(argv[1],"--run")) script=argv[2];
    if (!screen_open("Pocket Unix",argc==2?argv[1]:NULL)) return 1;
    lua_State *L=luaL_newstate();
    if (!L) return 1;
    luaL_openlibs(L);
    luaL_newlib(L,methods);
    field(L,"w",ui_w); field(L,"h",ui_h); field(L,"bg",UI_BG); field(L,"fg",UI_TEXT);
    field(L,"muted",UI_MUTED); field(L,"panel",UI_PANEL); field(L,"focus",UI_FOCUS);
    field(L,"mint",UI_MINT); field(L,"orange",UI_ACCENT);
    lua_pushboolean(L,russian); lua_setfield(L,-2,"ru");
    lua_pushinteger(L,WIN_WIDTH); lua_setfield(L,-2,"control_width");
    lua_pushboolean(L,launcher!=0); lua_setfield(L,-2,"desktop");
    lua_setglobal(L,"screen");
    lua_getglobal(L,"package");
    lua_pushliteral(L,"/usr/share/pocket/?.lua;./?.lua"); lua_setfield(L,-2,"path");
    lua_pop(L,1);
    int failed=luaL_dofile(L,script);
    if (failed) fprintf(stderr,"Pocket: %s\n",lua_tostring(L,-1));
    lua_close(L); XCloseDisplay(display);
    return failed?1:0;
}
