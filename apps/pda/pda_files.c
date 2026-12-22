/* Touch-friendly directory browser. nnn handles mutations in the active directory. */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "ui.h"
#include "document.h"

#define LIST_Y 124
#define ROW_H 36
#define MAX_ITEMS 1024
#define PLACES 6
static const char *places[] = {"/games", "/games/roms", "/games/saves", "/exchange", "/sd", "/root"};
static const char *labels[] = {"Games", "ROMs", "Saves", "Exchange", "SD", "/root"};
static const char *buttons[] = {"Refresh", "Parent", "PgUp", "PgDn", "Manage", "Open"};
static Display *g_dpy;
static Window g_win;
static GC g_gc;
static XImage *g_ximg;

typedef struct {
    char name[NAME_MAX + 1];
    mode_t mode;
    off_t size;
} Item;
static Item items[MAX_ITEMS];
static int count, selected, top, rows, bar_y, hidden, by_size;
static char cwd[PATH_MAX], message[96];

static int compare(const void *a, const void *b) {
    const Item *l = a, *r = b;
    if (S_ISDIR(l->mode) != S_ISDIR(r->mode))
        return S_ISDIR(l->mode) ? -1 : 1;
    if (by_size && !S_ISDIR(l->mode) && l->size != r->size)
        return l->size > r->size ? -1 : 1;
    return strcasecmp(l->name, r->name);
}

static void scroll_to_selected(void) {
    if (selected < 0 || count == 0) selected = 0;
    else if (selected >= count) selected = count - 1;
    if (top > selected) top = selected;
    if (selected >= top + rows) top = selected - rows + 1;
}

static void layout(void) {
    bar_y = ui_h - 50;
    rows = (bar_y - LIST_Y - 22) / ROW_H;
}

static void scan(const char *path) {
    char keep[NAME_MAX + 1] = "";
    if (!strcmp(path, ".") && count)
        strlcpy(keep, items[selected].name, sizeof(keep));
    else if (!strcmp(path, "..") && strrchr(cwd, '/'))
        strlcpy(keep, strrchr(cwd, '/') + 1, sizeof(keep));
    if (!strcmp(path, "/sd") || !strcmp(path, "/exchange")) {
        struct stat root, target;
        if (stat("/", &root) || stat(path, &target) || root.st_dev == target.st_dev) {
            strlcpy(message, "Card not mounted", sizeof(message));
            return;
        }
    }
    if (chdir(path) < 0) {
        snprintf(message, sizeof(message), "Cannot open folder: %.32s", strerror(errno));
        return;
    }
    message[0] = 0;
    count = top = selected = 0;
    if (!getcwd(cwd, sizeof(cwd))) strlcpy(cwd, "?", sizeof(cwd));
    if (cwd[0] == '/' && !strchr(cwd, '\n')) session_put("folder", cwd);
    DIR *dir = opendir(".");
    if (!dir) {
        strlcpy(message, "Cannot read directory", sizeof(message));
        return;
    }
    struct dirent *d;
    while ((d = readdir(dir))) {
        struct stat st;
        if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, "..") ||
            (!hidden && d->d_name[0] == '.'))
            continue;
        if (count == MAX_ITEMS) {
            strlcpy(message, "List limited to 1024 items. Manage shows all.", sizeof(message));
            break;
        }
        /* FFS supplies d_type. Only fetch sizes for visible rows unless
         * sorting by size. FAT and unknown types retain the lstat path. */
        if (d->d_type == DT_DIR) {
            st.st_mode = S_IFDIR;
            st.st_size = 0;
        } else if (!by_size && d->d_type == DT_REG) {
            st.st_mode = S_IFREG;
            st.st_size = -1;
        } else if (lstat(d->d_name, &st) < 0) continue;
        Item *e = &items[count++];
        strlcpy(e->name, d->d_name, sizeof(e->name));
        e->mode = st.st_mode;
        e->size = st.st_size;
    }
    closedir(dir);
    qsort(items, count, sizeof(Item), compare);
    for (int i = 0; i < count; i++)
        if (!strcmp(items[i].name, keep)) selected = i;
    scroll_to_selected();
}


static void render(void) {
    int bw = ui_w / PLACES;
    char buf[128];
    fill_rect(0, 0, ui_w, ui_h, UI_BG);
    ui_header("Files");
    snprintf(buf, sizeof(buf), "%d items  /  %s", count, by_size ? "Size" : "Name");
    int controls=ui_w-2*WIN_WIDTH;
    if (controls-8*(int)strlen(buf)>204)
        draw_string(controls-8-8*(int)strlen(buf),16,buf,UI_MINT,1);
    window_buttons(WIN_WIDTH);
    for (int i = 0; i < PLACES; i++) {
        int active = !strcmp(cwd, places[i]);
        fill_rect(i * bw + 4, 55, bw - 8, 34, active ? UI_ACCENT : UI_PANEL);
        snprintf(buf, sizeof(buf), "%d %s", i + 1, labels[i]);
        const char *label = portrait ? labels[i] : buf;
        draw_string(i * bw + (bw - 8 * (int)strlen(label)) / 2, 64,
                    label, active ? UI_BG : UI_TEXT, 1);
    }
    int cut = (int)strlen(cwd) - (ui_w - 64) / 8;
    draw_string(16, 98, cut > 0 ? "..." : "", UI_MUTED, 1);
    draw_string(cut > 0 ? 40 : 16, 98, cwd + (cut > 0 ? cut : 0), UI_TEXT, 1);
    if (!count) draw_string(16, LIST_Y + 10, "No visible files", UI_MUTED, 1);
    for (int r = 0; r < rows && top + r < count; r++) {
        Item *e = &items[top + r];
        if (e->size < 0) {
            struct stat st;
            if (lstat(e->name, &st) == 0) {
                e->mode = st.st_mode;
                e->size = st.st_size;
            } else e->mode = 0;
        }
        int y = LIST_Y + ROW_H * r, dir = S_ISDIR(e->mode), sel = top + r == selected;
        fill_rect(10, y, ui_w - 20, ROW_H - 2, sel ? UI_FOCUS : UI_PANEL);
        if (sel) fill_rect(10, y, 4, ROW_H - 2, UI_ACCENT);
        if (dir) {
            fill_rect(24, y + 10, 9, 3, UI_ACCENT);
            fill_rect(24, y + 13, 20, 12, UI_ACCENT);
        } else {
            draw_rect(26, y + 8, 15, 18, 2, UI_MINT);
            fill_rect(30, y + 14, 7, 2, UI_MINT);
        }
        int width = (ui_w - 190) / 8;
        snprintf(buf, sizeof(buf), "%.*s%s", width, e->name,
                 (int)strlen(e->name) > width ? "..." : "");
        draw_string(58, y + 9, buf, UI_TEXT, 1);
        if (!S_ISREG(e->mode))
            strlcpy(buf, dir ? ">" : "Manage", sizeof(buf));
        else if (e->size >= 1024 * 1024)
            snprintf(buf, sizeof(buf), "%lld MiB", (long long)e->size >> 20);
        else if (e->size >= 1024)
            snprintf(buf, sizeof(buf), "%lld KiB", (long long)e->size >> 10);
        else snprintf(buf, sizeof(buf), "%lld B", (long long)e->size);
        draw_string(ui_w - 26 - 8 * (int)strlen(buf), y + 9, buf, UI_MUTED, 1);
    }
    draw_string(16, bar_y - 21, message[0] ? message :
                (hidden ? "H Hide dots   S Sort   M Manage   R Refresh" :
                          "H Show dots   S Sort   M Manage   R Refresh"), UI_MUTED, 1);
    ui_footer(bar_y);
    for (int i = 0; i < 6; i++) {
        ui_button(i * bw, bar_y, bw, ui_h - bar_y, buttons[i], i == 5);
    }
}

static void open_item(int manage) {
    if (!manage && !count) return;
    Item *e = &items[selected];
    if (!manage && S_ISDIR(e->mode)) {
        scan(e->name);
        return;
    }
    if (!manage && !S_ISREG(e->mode)) manage = 1;
    pid_t child = fork();
    if (child < 0) {
        strlcpy(message, "Unable to open viewer", sizeof(message));
        return;
    }
    if (child == 0) {
        close(ConnectionNumber(g_dpy));
        if (manage)
            execl("/usr/bin/pda-term", "pda-term", "-title", "Manage", "-e",
                  "/usr/pkg/bin/nnn", ".", NULL);
        else {
            char file[NAME_MAX + 3];
            snprintf(file, sizeof(file), "./%s", e->name);
            setenv("LESSSECURE", "1", 1);
            execl("/usr/bin/pda-term", "pda-term", "-title", "View", "-e",
                  "/usr/bin/less", file, NULL);
        }
        _exit(1);
    }
    if (!manage) {
        char full[PATH_MAX];
        if (snprintf(full,sizeof(full),"%s/%s",cwd,e->name)<(int)sizeof(full))
            remember_document(full);
    }
    XUnmapWindow(g_dpy, g_win);
    XFlush(g_dpy);
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
    XMapRaised(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, RevertToParent, CurrentTime);
    scan(".");
}

static void show(void) {
    render();
    if (portrait)
        turn_rect(0, 0, SCREEN_W, SCREEN_H);
    ui_present(g_dpy, g_win, g_gc, g_ximg, 0, 0, SCREEN_W, SCREEN_H);
    XFlush(g_dpy);
}

/* 1 if the browser has to turn (folded or opened since it was drawn) */
static int check_position(void) {
    int on = read_position() == POS_TABLET;

    if (on == portrait)
        return 0;
    load_flip();                        /* pda_home's 180 button */
    ui_set_portrait(on);
    layout();
    scroll_to_selected();
    return 1;
}

static void open_document(const char *path) {
    char dir[DOC_LEN];
    if (!path || *path!='/' || strlen(path)>=sizeof(dir)) return;
    strlcpy(dir,path,sizeof(dir));
    char *file=strrchr(dir,'/');
    *file++=0;
    scan(*dir?dir:"/");
    if (!message[0]) for (int i=0;i<count;i++)
        if (!strcmp(items[i].name,file) && S_ISREG(items[i].mode)) {
            selected=i; scroll_to_selected(); open_item(0); return;
        }
    strlcpy(message,"Document unavailable",sizeof(message));
}

int main(void) {
    ui_preferences();
    int scr, running = 1;
    XSetWindowAttributes attr;
    XClassHint class_hint = { "pda_files", "pda_files" };

    if ((g_dpy = XOpenDisplay(NULL)) == NULL) {
        fprintf(stderr, "pda_files: cannot open X display\n");
        return 1;
    }
    ui_font(g_dpy);

    layout();
    check_position();
    if (getenv("PDA_RESTORE")) {
        FILE *f = fopen(!strcmp(getenv("PDA_RESTORE"),"sleep") ? SLEEP_SESSION :
            !strcmp(getenv("PDA_RESTORE"),"workspace") ? "/var/db/pda-workspace" : SAVED_SESSION, "r");
        char path[PATH_MAX + 1];
        if (f) {
            if (fgets(path, sizeof(path), f) && fgets(path, sizeof(path), f) &&
                path[0] == '/' && strchr(path, '\n')) {
                path[strcspn(path, "\n")] = 0;
                scan(path);
            }
            fclose(f);
        }
    }

    if (!cwd[0]) scan("/games");
    scr = DefaultScreen(g_dpy);
    g_win = XCreateSimpleWindow(g_dpy, RootWindow(g_dpy, scr), 0, 0, SCREEN_W, SCREEN_H, 0,
                                BlackPixel(g_dpy, scr), BlackPixel(g_dpy, scr));
    XStoreName(g_dpy, g_win, "pda_files");
    XSetClassHint(g_dpy, g_win, &class_hint);
    memset(&attr, 0, sizeof(attr));
    attr.override_redirect = True;      /* full screen, no window manager frame */
    XChangeWindowAttributes(g_dpy, g_win, CWOverrideRedirect, &attr);
    XSelectInput(g_dpy, g_win, KeyPressMask | ButtonPressMask | ExposureMask);
    XMapRaised(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, RevertToParent, CurrentTime);

    g_gc = XCreateGC(g_dpy, g_win, 0, NULL);
    g_ximg = XCreateImage(g_dpy, DefaultVisual(g_dpy, scr), DefaultDepth(g_dpy, scr), ZPixmap, 0,
                          (char *)fb, SCREEN_W, SCREEN_H, 16, 0);
    if (g_ximg == NULL) {
        fprintf(stderr, "pda_files: cannot create XImage\n");
        return 1;
    }
    open_document(getenv("PDA_DOCUMENT"));
    /* The initial Map generates Expose. Present once when visible. */
    XFlush(g_dpy);

    while (running) {
        XEvent ev;

        /* no event for 0.5 s: has the screen been folded or opened? */
        if (!XPending(g_dpy)) {
            fd_set fds;
            struct timeval tv = { 0, 500000 };
            if (read_position() == POS_CLOSED) tv = (struct timeval){ 1, 0 };

            FD_ZERO(&fds);
            FD_SET(ConnectionNumber(g_dpy), &fds);
            if (select(ConnectionNumber(g_dpy) + 1, &fds, NULL, NULL, &tv) == 0) {
                if (check_position())
                    show();
                continue;
            }
        }
        XNextEvent(g_dpy, &ev);

        char request[DOC_LEN];
        if (receive_document(g_dpy,g_win,&ev,request)) { open_document(request); show(); continue; }
        KeySym k = NoSymbol;
        if (ev.type == Expose) {
            if (!ev.xexpose.count) show();
            continue;
        } else if (ev.type == ButtonPress) {
            int x = ev.xbutton.x, y = ev.xbutton.y;
            if (portrait)
                to_portrait(x, y, &x, &y);
            int cmd=window_hit(x,y,WIN_WIDTH);
            if (cmd==WIN_CLOSE) break;
            if (cmd==WIN_MIN) { minimize_window(g_dpy,g_win); continue; }
            int col = x / (ui_w / 6);
            if (col >= 6) continue;
            if (y >= bar_y) {
                static const KeySym keys[] = {XK_r, XK_Left, XK_Prior, XK_Next, XK_m, XK_Return};
                k = keys[col];
            } else if (y >= 55 && y < 89) k = XK_1 + col;
            else if (y >= LIST_Y && y < LIST_Y + rows * ROW_H) {
                int i = top + (y - LIST_Y) / ROW_H;
                if (i >= count) continue;
                if (selected == i) k = XK_Return;
                else selected = i;
            }
        } else if (ev.type == KeyPress) {
            k = XLookupKeysym(&ev.xkey, 0);
            if (portrait && k == XK_Left) k = XK_q;
        } else continue;
        message[0] = 0;
        if (k >= XK_1 && k <= XK_6) scan(places[k - XK_1]);
        else switch (k) {
        case XK_q: case XK_Escape: running = 0; break;
        case XK_BackSpace: case XK_Left: scan(".."); break;
        case XK_Up: selected--; break;
        case XK_Down: selected++; break;
        case XK_Prior: selected -= rows; break;
        case XK_Next: selected += rows; break;
        case XK_h: hidden = !hidden; scan("."); break;
        case XK_s: by_size = !by_size; scan("."); break;
        case XK_r: scan("."); break;
        case XK_m: open_item(1); break;
        case XK_Right: case XK_Return: case XK_KP_Enter: open_item(0); break;
        }
        scroll_to_selected();
        if (running) show();
    }
    XCloseDisplay(g_dpy);
    return 0;
}
