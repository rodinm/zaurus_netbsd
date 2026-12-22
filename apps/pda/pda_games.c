/*
 * pda_games — game catalog for the Sharp Zaurus desktop (opened from pda_home, card 1).
 *
 * Lists the games described by the .game files in /usr/share/pda/games (Doom,
 * Fallout ...) and every NES ROM in /games/roms (*.nes, picked up by
 * themselves: copy a ROM there or into inbox/ on the FAT partition), marks
 * games that have a save, and starts the chosen game; the catalog comes back
 * when it exits.
 * Game output goes to /var/log/games.log.
 *
 * A .game file has "key = value" lines:
 *   name     shown in the list            info     the line below it
 *   run      program and arguments        dir      made and entered first
 *   need     files the game needs, "a|b" for either: until they are all
 *            there the game is grey and "missing" says how to get them
 *   save     a pattern (glob) of its saves, for the SAVE mark
 * The file's name without .game is the game's key in /games/.state.
 *
 * Favourites (F key, or a tap on the right end of the selected row) come
 * first, then the last games played, then the rest, grey games last; both are
 * kept in /games/.state ("fav <game>", "recent <game>" lines).
 *
 * Keys: Up/Down = select, Left/Right or PgUp/PgDn = page, Enter = play,
 *       F = favourite on/off, Esc (Cancel) or Q = back to pda_home.
 * Touch: tap a game to select it, tap it again to play; buttons in the bottom bar.
 * Folded with the screen up (tablet) the list is turned upright like pda_home:
 * jog = select, OK (Right) = play, Cancel (Left) = back.
 */

#include <dirent.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/event.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "ui.h"
#include "game_activity.h"
#include "document.h"
#include "../../experimental/w100/game_video.h"
static int video_mode;

#define GAME_DIR  "/usr/share/pda/games"      /* *.game descriptions */
#define ROM_DIR   "/games/roms"
#define SAVE_DIR  "/games/saves"
#define NES_BIN   "/games/nes/nes"            /* InfoNES: fast */
#define NES_ACCURATE_BIN "/games/nes/nes-accurate"  /* PeakRacing/nes: more mappers, slower */
#define LOG_FILE  "/var/log/games.log"
#define STATE_FILE "/games/.state"
#define MAX_RECENT 5

#define MAX_GAMES 512
#define LIST_Y    54
#define ROW_H     48
#define BAR_H     48

enum { KIND_NES, KIND_PC };

typedef struct {
    int kind;
    char key[64];             /* /games/.state name: .game file name, ROM path for NES */
    char name[64];            /* shown: file name without extension, '_' as spaces */
    char info[96];            /* the line below the name */
    char file[256];           /* ROM path (NES) */
    char base[128];           /* ROM file name without extension: save file names */
    char run[256];            /* PC: program and arguments */
    char dir[128];            /* PC: working directory */
    char save[256];           /* PC: glob pattern of the saves */
    char missing[96];         /* PC: what to do while a needed file is not there */
    int ok;                   /* can start (grey otherwise) */
    int has_save;
    int fav;                  /* in the favourites */
    int recent;               /* 1 = played last, ... MAX_RECENT; 0 = not lately */
} Game;

static Game games[MAX_GAMES];
static int n_games, selected, top;
static char status_line[128];

static Display *g_dpy;
static Window g_win;
static GC g_gc;
static XImage *g_ximg;

/* favourites and recently played games, by key */
static char favs[MAX_GAMES][256];
static int n_favs;
static char recents[MAX_RECENT][256];
static int n_recents;

/* the layout: the list rows and the bottom bar, landscape or portrait */
static int rows, bar_y, btn_w;

static void layout(void) {
    bar_y = ui_h - BAR_H;
    rows = (bar_y - 42 - LIST_Y) / ROW_H;     /* a status line above the bar */
    btn_w = ui_w / 6;
}

static const char *game_key(const Game *g) {
    return g->kind == KIND_PC ? g->key : g->file;
}

struct game_pref { char key[256]; int mode; };
static struct game_pref prefs[MAX_GAMES];
static int nprefs;

static int pref_index(const Game *g) {
    for (int i=0; i<nprefs; i++)
        if (!strcmp(prefs[i].key,game_key(g))) return i;
    return -1;
}

static int game_mode_for(const Game *g) {
    int i=pref_index(g);
    return i<0 ? video_mode : prefs[i].mode;
}

static void load_state(void) {
    FILE *f;
    char line[300];

    nprefs = n_favs = n_recents = 0;
    video_mode = GV_CLASSIC;
    if ((f = fopen(STATE_FILE, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\n")] = '\0';
        if (!strncmp(line, "video ", 6))
            video_mode = gv_parse(line + 6);
        else if (!strncmp(line,"gamevideo ",10) && nprefs<MAX_GAMES) {
            char *key=strchr(line+10,' ');
            if (!key || !key[1]) continue;
            *key++=0;
            int mode=gv_parse(line+10);
            if (strcmp(gv_names[mode],line+10)) continue;
            strlcpy(prefs[nprefs].key,key,sizeof(prefs[0].key));
            prefs[nprefs++].mode=mode;
        } else if (strncmp(line, "fav ", 4) == 0 && n_favs < MAX_GAMES)
            strlcpy(favs[n_favs++], line + 4, sizeof(favs[0]));
        else if (strncmp(line, "recent ", 7) == 0 && n_recents < MAX_RECENT)
            strlcpy(recents[n_recents++], line + 7, sizeof(recents[0]));
    }
    fclose(f);
}

static void save_state(void) {
    FILE *f;

    if ((f = fopen(STATE_FILE ".new", "w")) == NULL)
        return;
    fprintf(f, "video %s\n", gv_names[video_mode]);
    for (int i=0; i<nprefs; i++)
        fprintf(f,"gamevideo %s %s\n",gv_names[prefs[i].mode],prefs[i].key);
    for (int i = 0; i < n_favs; i++)
        fprintf(f, "fav %s\n", favs[i]);
    for (int i = 0; i < n_recents; i++)
        fprintf(f, "recent %s\n", recents[i]);
    if (fclose(f) == 0)
        rename(STATE_FILE ".new", STATE_FILE);
}

static void toggle_fav(const Game *g) {
    for (int i = 0; i < n_favs; i++)
        if (strcmp(favs[i], game_key(g)) == 0) {
            memmove(favs[i], favs[i + 1], (size_t)(n_favs - i - 1) * sizeof(favs[0]));
            n_favs--;
            save_state();
            return;
        }
    if (n_favs < MAX_GAMES)
        strlcpy(favs[n_favs++], game_key(g), sizeof(favs[0]));
    save_state();
}

static void played(const Game *g) {
    int i;

    for (i = 0; i < n_recents && strcmp(recents[i], game_key(g)) != 0; i++)
        ;
    if (i == n_recents && n_recents < MAX_RECENT)
        n_recents++;
    if (i >= n_recents)
        i = n_recents - 1;
    memmove(recents[1], recents[0], (size_t)i * sizeof(recents[0]));
    strlcpy(recents[0], game_key(g), sizeof(recents[0]));
    save_state();
}

static void mark_state(Game *g) {
    g->fav = g->recent = 0;
    for (int i = 0; i < n_favs; i++)
        if (strcmp(favs[i], game_key(g)) == 0)
            g->fav = 1;
    for (int i = 0; i < n_recents; i++)
        if (strcmp(recents[i], game_key(g)) == 0)
            g->recent = i + 1;
}

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static int game_cmp(const void *a, const void *b) {
    const Game *x = a, *y = b;
    if (x->ok != y->ok)
        return x->ok ? -1 : 1;                    /* grey games last */
    if (x->fav != y->fav)
        return x->fav ? -1 : 1;                   /* favourites first */
    if (!x->fav && (x->recent || y->recent) && x->recent != y->recent)
        return !y->recent ? -1 : !x->recent ? 1 : x->recent - y->recent;
    if (x->kind != y->kind)
        return x->kind == KIND_PC ? -1 : 1;       /* PC games first */
    return strcasecmp(x->name, y->name);
}

static void check_save(Game *g) {
    char path[512];

    if (g->kind == KIND_PC) {
        glob_t gl;
        g->has_save = g->save[0] && glob(g->save, 0, NULL, &gl) == 0;
        if (g->save[0])
            globfree(&gl);
        return;
    }
    snprintf(path, sizeof(path), SAVE_DIR "/%s.sav", g->base);
    g->has_save = file_exists(path);
    snprintf(path, sizeof(path), SAVE_DIR "/%s.nessave", g->base);
    g->has_save |= file_exists(path);
    snprintf(path, sizeof(path), SAVE_DIR "/%s.state", g->base);   /* InfoNES save state */
    g->has_save |= file_exists(path);
}

/* all the "need" files there: each word a path, "a|b" either of them */
static int needs_met(char *need) {
    for (char *w = strtok(need, " \t"); w != NULL; w = strtok(NULL, " \t")) {
        int found = 0;
        for (char *alt = w, *bar; alt != NULL && !found; alt = bar) {
            if ((bar = strchr(alt, '|')) != NULL)
                *bar++ = '\0';
            found = file_exists(alt);
        }
        if (!found)
            return 0;
    }
    return 1;
}

/* a game from a .game file; 0 if it has no name or nothing to run */
static int read_game(Game *g, const char *dir, const char *file) {
    char path[512], line[512], need[512] = "", *k, *v, *e;
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s", dir, file);
    if ((f = fopen(path, "r")) == NULL)
        return 0;
    memset(g, 0, sizeof(*g));
    g->kind = KIND_PC;
    strlcpy(g->key, file, sizeof(g->key));
    g->key[strlen(g->key) - 5] = '\0';            /* without ".game" */
    while (fgets(line, sizeof(line), f) != NULL) {
        if (line[0] == '#' || (v = strchr(line, '=')) == NULL)
            continue;
        *v++ = '\0';
        for (k = line; *k == ' ' || *k == '\t'; k++)
            ;
        for (e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t'); )
            *--e = '\0';
        while (*v == ' ' || *v == '\t')
            v++;
        for (e = v + strlen(v); e > v && (e[-1] == '\n' || e[-1] == ' ' || e[-1] == '\t'); )
            *--e = '\0';
        if (strcmp(k, "name") == 0)         strlcpy(g->name, v, sizeof(g->name));
        else if (strcmp(k, "info") == 0)    strlcpy(g->info, v, sizeof(g->info));
        else if (strcmp(k, "run") == 0)     strlcpy(g->run, v, sizeof(g->run));
        else if (strcmp(k, "dir") == 0)     strlcpy(g->dir, v, sizeof(g->dir));
        else if (strcmp(k, "need") == 0)    strlcpy(need, v, sizeof(need));
        else if (strcmp(k, "save") == 0)    strlcpy(g->save, v, sizeof(g->save));
        else if (strcmp(k, "missing") == 0) strlcpy(g->missing, v, sizeof(g->missing));
    }
    fclose(f);
    if (!g->name[0] || !g->run[0])
        return 0;
    g->ok = needs_met(need);
    if (!g->missing[0])
        strlcpy(g->missing, "Files of this game are missing", sizeof(g->missing));
    return 1;
}

static void scan_games(void) {
    DIR *d;
    struct dirent *de;
    char key[256] = "";

    if (selected < n_games)                       /* keep the selection on its game */
        strlcpy(key, game_key(&games[selected]), sizeof(key));
    load_state();

    n_games = 0;
    if ((d = opendir(GAME_DIR)) != NULL) {
        while ((de = readdir(d)) != NULL && n_games < MAX_GAMES) {
            size_t len = strlen(de->d_name);
            if (len > 5 && de->d_name[0] != '.' && strcmp(de->d_name + len - 5, ".game") == 0 &&
                read_game(&games[n_games], GAME_DIR, de->d_name))
                n_games++;
        }
        closedir(d);
    }
    if ((d = opendir(ROM_DIR)) != NULL) {
        while ((de = readdir(d)) != NULL && n_games < MAX_GAMES) {
            size_t len = strlen(de->d_name);
            Game *g;
            if (len < 5 || de->d_name[0] == '.' || strcasecmp(de->d_name + len - 4, ".nes") != 0)
                continue;
            g = &games[n_games++];
            memset(g, 0, sizeof(*g));
            g->kind = KIND_NES;
            g->ok = 1;
            snprintf(g->file, sizeof(g->file), ROM_DIR "/%s", de->d_name);
            strlcpy(g->base, de->d_name, sizeof(g->base));
            if (len - 4 < sizeof(g->base))
                g->base[len - 4] = '\0';
            strlcpy(g->name, g->base, sizeof(g->name));
            for (char *p = g->name; *p; p++)
                if (*p == '_') *p = ' ';
            strlcpy(g->info, "NES / Famicom", sizeof(g->info));
        }
        closedir(d);
    }
    for (int i = 0; i < n_games; i++)
        mark_state(&games[i]);
    qsort(games, (size_t)n_games, sizeof(Game), game_cmp);
    for (int i = 0; i < n_games; i++) {
        check_save(&games[i]);
        if (key[0] && strcmp(game_key(&games[i]), key) == 0)
            selected = i;
    }
    if (selected >= n_games) selected = n_games ? n_games - 1 : 0;
}

/* Keep the selected game inside the visible rows. */
static void scroll_to_selected(void) {
    if (selected < top) top = selected;
    if (selected >= top + rows) top = selected - rows + 1;
    if (top > n_games - rows) top = n_games - rows;
    if (top < 0) top = 0;
}

/* s cut to at most n characters (into buf) */
static const char *fit(char *buf, size_t len, const char *s, int n) {
    snprintf(buf, len, "%.*s", n < 0 ? 0 : n, s);
    return buf;
}

/* the status line, wrapped at a space into two lines if it is too long */
static void draw_status(const char *s, uint16_t col) {
    int n = (ui_w - 32) / 8, len = (int)strlen(s), cut = len;
    char buf[160];

    if (len > n) {
        for (cut = n; cut > 0 && s[cut] != ' '; cut--)
            ;
        if (cut == 0)
            cut = n;
    }
    draw_string(16, bar_y - 38, fit(buf, sizeof(buf), s, cut), col, 1);
    if (cut < len)
        draw_string(16, bar_y - 20, fit(buf, sizeof(buf), s + cut + (s[cut] == ' '), n), col, 1);
}

static void render(void) {
    uint16_t c_bg     = UI_BG;
    uint16_t c_row    = UI_PANEL;
    uint16_t c_sel    = UI_FOCUS;
    uint16_t c_border = UI_BORDER;
    uint16_t c_text   = UI_TEXT;
    uint16_t c_dim    = UI_MUTED;
    uint16_t c_grey   = rgb(100, 116, 139);
    uint16_t c_orange = UI_ACCENT;
    uint16_t c_cyan   = rgb(56, 189, 248);
    uint16_t c_green  = rgb(16, 185, 129);
    int row_w = ui_w - 44, chars = (row_w - 70 - (ui_w - 160 > 400 ? 160 : 112)) / 8;
    char buf[160];

    fill_rect(0, 0, ui_w, ui_h, c_bg);

    /* header */
    int custom=n_games && pref_index(&games[selected])>=0;
    snprintf(buf,sizeof(buf),"Games / %s %s",custom ? "Game" : "All",
        gv_names[custom ? game_mode_for(&games[selected]) : video_mode]);
    ui_header(buf);
    window_buttons(portrait?48:WIN_WIDTH);
    if (!portrait && n_games > rows) {
        snprintf(buf, sizeof(buf), "%d-%d of %d", top + 1,
                 top + rows < n_games ? top + rows : n_games, n_games);
        draw_string(ui_w - 202 - 8 * (int)strlen(buf), 15, buf, c_dim, 1);
    }


    if (n_games == 0) {
        draw_string(40, 120, "No games found.", c_text, 2);
        draw_string(24, 180, "Copy .nes ROM files into " ROM_DIR, c_dim, 1);
        draw_string(24, 200, "or into the inbox/ folder on the CF", c_dim, 1);
        draw_string(24, 220, "card's FAT partition (ZAURUS): they", c_dim, 1);
        draw_string(24, 240, "are moved here at the next boot.", c_dim, 1);
    }

    for (int r = 0; r < rows && top + r < n_games; r++) {
        const Game *g = &games[top + r];
        int y = LIST_Y + r * ROW_H, sel = (top + r == selected);
        uint16_t accent = !g->ok ? c_grey : g->kind == KIND_PC ? c_orange : c_cyan;

        fill_rect(16, y, row_w, ROW_H - 6, sel ? c_sel : c_row);
        draw_rect(16, y, row_w, ROW_H - 6, sel ? 2 : 1, sel ? accent : c_border);
        fill_rect(16, y, 6, ROW_H - 6, accent);

        /* system badge */
        fill_rect(32, y + 10, 40, 20, sel ? accent : c_border);
        draw_string(g->kind == KIND_PC ? 44 : 40, y + 12, g->kind == KIND_PC ? "PC" : "NES",
                    sel ? rgb(0, 0, 0) : g->ok ? c_text : c_grey, 1);

        draw_string(86, y + 4, fit(buf, sizeof(buf), g->name, chars),
                    !g->ok ? c_grey : sel ? rgb(255, 255, 255) : rgb(226, 232, 240), 1);
        draw_string(86, y + 21, fit(buf, sizeof(buf), g->ok ? g->info : g->missing, chars),
                    g->ok ? c_dim : c_grey, 1);
        if (g->has_save) {
            fill_rect(ui_w - 92, y + 10, 52, 20, c_green);
            draw_string(ui_w - 86, y + 12, "SAVE", rgb(0, 0, 0), 1);
        }
        if (g->fav) {
            fill_rect(ui_w - 148, y + 10, 44, 20, rgb(234, 179, 8));
            draw_string(ui_w - 142, y + 12, "FAV", rgb(0, 0, 0), 1);
        } else if (g->recent) {
            draw_rect(ui_w - 156, y + 10, 52, 20, 1, c_dim);
            draw_string(ui_w - 150, y + 12, "LAST", c_dim, 1);
        }
    }

    /* scroll bar */
    if (n_games > rows) {
        int track = rows * ROW_H - 6;
        int h = track * rows / n_games, y = LIST_Y + track * top / n_games;
        fill_rect(ui_w - 20, LIST_Y, 6, track, c_row);
        fill_rect(ui_w - 20, y, 6, h < 12 ? 12 : h, c_dim);
    }

    if (status_line[0])
        draw_status(status_line, (strstr(status_line," FPS ") || !strncmp(status_line,"Default:",8)) ? UI_MINT : rgb(244, 63, 94));
    else if (n_games && !games[selected].ok)
        draw_status(games[selected].missing, c_dim);
    else if (n_games)
        draw_status(portrait ? "Jog: choose  OK: play  Cancel: back" :
                    "F: favourite   V: default video   G: game video", c_dim);

    /* touch buttons */
    static const char *labels[2][6] = {
        { "Back [Q]", "Page up", "Page down", "All [V]", "Game [G]", "Play" },
        { "Back", "Up", "Down", "All", "Game", "Play" },
    };
    fill_rect(0, bar_y - 1, ui_w, 1, c_border);
    ui_footer(bar_y);
    for (int i = 0; i < 6; i++) {
        ui_button(i * btn_w, bar_y, btn_w, ui_h - bar_y, labels[portrait][i], i == 5);
    }
}

static void cycle_video(void) {
    video_mode = (video_mode + 1) % GV_COUNT;
    snprintf(status_line,sizeof(status_line),"Default: %s    G: override for one game",gv_names[video_mode]);
    save_state();
}

static void cycle_game(void) {
    if (!n_games) return;
    status_line[0]=0;
    int i=pref_index(&games[selected]);
    if (i<0) {
        if (nprefs==MAX_GAMES) return;
        i=nprefs++;
        strlcpy(prefs[i].key,game_key(&games[selected]),sizeof(prefs[i].key));
        prefs[i].mode=GV_CLASSIC;
    } else if (++prefs[i].mode==GV_COUNT) {
        prefs[i]=prefs[--nprefs];
    }
    save_state();
}

static void show(void) {
    render();
    if (portrait)
        turn_rect(0, 0, SCREEN_W, SCREEN_H);
    ui_present(g_dpy, g_win, g_gc, g_ximg, 0, 0, SCREEN_W, SCREEN_H);
    XFlush(g_dpy);
}

/* 1 if the catalog has to turn (folded or opened since it was drawn) */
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

/* Start the game (nes_bin for NES ROMs) and wait for it; returns its wait status. */
static int run(const Game *g, const char *nes_bin) {
    pid_t pid;
    int status = 0;

    int mode=game_mode_for(g);
    int stats[2];
    int collect=pipe(stats)==0;
    pid = fork();
    if (pid == 0) {
        /* A separate group includes any launcher, game and helper processes. */
        if (setpgid(0, 0) < 0) _exit(126);
        int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) {
            dup2(fd, 1);
            dup2(fd, 2);
            close(fd);
        }
        close(ConnectionNumber(g_dpy));
        if (collect) {
            char id[24];
            close(stats[0]);
            snprintf(id,sizeof(id),"%d",stats[1]);
            setenv("RETTYX_STATS_FD",id,1);
        }
        fprintf(stderr,"reTTYx: requested %s\n",gv_names[mode]);
        setenv("ZAURUS_VIDEO", gv_names[mode], 1);
        setenv("SDL_ZAURUS_W100", mode ? "1" : "0", 1);
        setenv("SDL_VIDEODRIVER", "x11", 0);
        if (g->kind == KIND_PC) {
            char cmd[256], *argv[16];
            int argc = 0;

            fprintf(stderr, "pda_games: starting %s\n", g->name);
            /* games keep their config and saves in the current directory */
            if (g->dir[0]) {
                mkdir(g->dir, 0755);
                if (chdir(g->dir) != 0)
                    perror(g->dir);
            }
            strlcpy(cmd, g->run, sizeof(cmd));
            for (char *w = strtok(cmd, " \t"); w != NULL && argc < 15; w = strtok(NULL, " \t"))
                argv[argc++] = w;
            argv[argc] = NULL;
            execv(argv[0], argv);
        } else {
            fprintf(stderr, "pda_games: starting %s with %s\n", g->file, nes_bin);
            execl(nes_bin, "nes", g->file, (char *)NULL);
        }
        perror("pda_games: exec");
        _exit(127);
    }
    if (collect) close(stats[1]);
    if (pid < 0) {
        if (collect) close(stats[0]);
        return -1;
    }
    /* Only signal our own unreaped child's group. The catalog, X server
     * and music player are outside it. A failed sensor read resumes play. */
    int hold = game_hold();
    int paused = 0, queue = kqueue();
    struct kevent ev;
    if (queue >= 0) {
        EV_SET(&ev, pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
        if (kevent(queue, &ev, 1, NULL, 0, NULL) < 0) {
            close(queue);
            queue = -1;
        }
    }
    for (;;) {
        pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) break;
        if (done < 0) {
            if (errno == EINTR) continue;
            status = -1;
            break;
        }
        int closed = read_position() == POS_CLOSED;
        if (paused != closed && kill(-pid, closed ? SIGSTOP : SIGCONT) == 0) {
            paused = closed;
            fprintf(stderr, "pda_games: lid %s, group %d %s\n",
                    closed ? "closed" : "open", (int)pid, paused ? "paused" : "resumed");
        }
        struct timespec timeout = { 1, 0 };
        if (queue < 0 || kevent(queue, NULL, 0, &ev, 1, &timeout) < 0)
            usleep(250000);
    }
    if (hold >= 0) close(hold);
    if (queue >= 0) close(queue);
    if (collect) {
        if (!fcntl(stats[0],F_SETFL,O_NONBLOCK)) {
            ssize_t count=read(stats[0],status_line,sizeof(status_line)-1);
            if (count>0) status_line[count]=0;
        }
        close(stats[0]);
    }
    if (mode) gv_restore();
    return status;
}

/* Run the game and wait for it; the catalog window is hidden meanwhile. */
static void play(const Game *g) {
    int status;

    status_line[0] = '\0';
    if (!g->ok) {
        strlcpy(status_line, g->missing, sizeof(status_line));
        show();
        return;
    }
    played(g);
    XUnmapWindow(g_dpy, g_win);
    XFlush(g_dpy);
    status = run(g, NES_BIN);
    /* exit status 3: InfoNES does not know the mapper; the slower emulator does more */
    if (g->kind == KIND_NES && status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 3 &&
        access(NES_ACCURATE_BIN, X_OK) == 0)
        status = run(g, NES_ACCURATE_BIN);
    if (status == -1)
        snprintf(status_line, sizeof(status_line), "Cannot start a game: out of memory?");
    else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        snprintf(status_line, sizeof(status_line), "%.30s did not start or crashed, see " LOG_FILE,
                 g->name);

    /* drop input that was meant for the game */
    XSync(g_dpy, False);
    while (XPending(g_dpy)) {
        XEvent ev;
        XNextEvent(g_dpy, &ev);
    }
    XMapRaised(g_dpy, g_win);
    XSetInputFocus(g_dpy, g_win, RevertToParent, CurrentTime);
    scan_games();                       /* new saves, ROMs added meanwhile */
    check_position();                   /* folded or opened meanwhile */
    show();
}

static void move(int delta) {
    if (n_games == 0) return;
    status_line[0] = '\0';
    selected += delta;
    if (selected < 0) selected = 0;
    if (selected >= n_games) selected = n_games - 1;
    scroll_to_selected();
}

static void select_game(const char *target) {
    if (!target) return;
    for (int i=0;i<n_games;i++)
        if (!strcmp(game_key(&games[i]),target)) { move(i-selected); break; }
}

int main(void) {
    ui_preferences();
    int scr, running = 1;
    XSetWindowAttributes attr;
    XClassHint class_hint = { "pda_games", "pda_games" };

    if ((g_dpy = XOpenDisplay(NULL)) == NULL) {
        fprintf(stderr, "pda_games: cannot open X display\n");
        return 1;
    }
    ui_font(g_dpy);
    mkdir(SAVE_DIR, 0755);
    layout();
    check_position();
    scan_games();
    select_game(getenv("PDA_DOCUMENT"));

    scr = DefaultScreen(g_dpy);
    g_win = XCreateSimpleWindow(g_dpy, RootWindow(g_dpy, scr), 0, 0, SCREEN_W, SCREEN_H, 0,
                                BlackPixel(g_dpy, scr), BlackPixel(g_dpy, scr));
    XStoreName(g_dpy, g_win, "pda_games");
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
        fprintf(stderr, "pda_games: cannot create XImage\n");
        return 1;
    }
    scroll_to_selected();
    show();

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

        char target[DOC_LEN];
        if (receive_document(g_dpy,g_win,&ev,target)) {
            select_game(target);
            show();
        } else if (ev.type == Expose) {
            show();
        } else if (ev.type == ButtonPress) {
            int x = ev.xbutton.x, y = ev.xbutton.y;
            if (portrait)
                to_portrait(x, y, &x, &y);
            int cmd=window_hit(x,y,portrait?48:WIN_WIDTH);
            if (cmd==WIN_CLOSE) break;
            if (cmd==WIN_MIN) { minimize_window(g_dpy,g_win); continue; }
            if (y >= bar_y) {
                switch (x / btn_w) {
                case 0: running = 0; break;
                case 1: move(-rows); break;
                case 2: move(rows); break;
                case 3: cycle_video(); break;
                case 4: cycle_game(); break;
                default: if (n_games) { show(); play(&games[selected]); continue; } break;
                }
            } else if (y >= LIST_Y && y < LIST_Y + rows * ROW_H && x < ui_w - 28) {
                int i = top + (y - LIST_Y) / ROW_H;
                if (i < n_games) {
                    if (i == selected && x >= ui_w - 160) {
                        toggle_fav(&games[i]);
                        scan_games();           /* re-sorted: the selection follows the game */
                        scroll_to_selected();
                    } else if (i == selected) {
                        play(&games[i]);
                        continue;
                    } else {
                        status_line[0] = '\0';
                        selected = i;
                    }
                }
            }
            if (running) show();
        } else if (ev.type == KeyPress) {
            KeySym k = XLookupKeysym(&ev.xkey, 0);
            /* tablet: the keys beside the screen, OK is Right and Cancel Left */
            if (portrait && (k == XK_Right || k == XK_Left))
                k = k == XK_Right ? XK_Return : XK_Escape;
            switch (k) {
            case XK_v: cycle_video(); break;
            case XK_g: cycle_game(); break;
            case XK_Up:    move(-1); break;
            case XK_Down:  move(1); break;
            case XK_Left: case XK_Prior: move(-rows); break;
            case XK_Right: case XK_Next: move(rows); break;
            case XK_Home:  move(-n_games); break;
            case XK_End:   move(n_games); break;
            case XK_Return: case XK_KP_Enter: case XK_space:
                if (n_games) { play(&games[selected]); continue; }
                break;
            case XK_f:
                if (n_games) {
                    toggle_fav(&games[selected]);
                    scan_games();
                    scroll_to_selected();
                }
                break;
            case XK_Escape: case XK_q: case XK_BackSpace:
                running = 0;
                break;
            default:
                continue;
            }
            if (running) show();
        }
    }
    XCloseDisplay(g_dpy);
    return 0;
}
