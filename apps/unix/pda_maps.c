/* Web Mercator, 256 px raster MBTiles. The cache holds one viewport plus a margin. */
#include <math.h>
#include <dirent.h>
#include <strings.h>
#include <sqlite3.h>
#include <expat.h>
#include "screen.h"
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 512
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STB_IMAGE_IMPLEMENTATION
#include "../player/stb_image.h"

enum { CACHE=20, LIMIT=96, TRACK=20000, MAXZ=20, WORLD=256<<MAXZ };
typedef struct { int x,y,kind; } Point;
typedef struct { int x,y,z,age,valid; uint16_t pixels[256*256]; } Tile;
typedef struct { char file[512]; int gpx; } Source;
static Source sources[LIMIT];
static Tile tiles[CACHE];
static Point route[TRACK];
static int ns,active,route_id=-1,nt,age,z,low,high,cx,cy,origin_x,origin_y,origin_z,xyz;
static int menu,selected,pin,quit,dirty;
static sqlite3 *mapdb,*db;
static sqlite3_stmt *get;
static const char *message;
static int world(void) { return 256<<z; }
static int wrap(int n,int size) { return (n%size+size)%size; }
static int clip(int v,int min,int max) { return v<min?min:v>max?max:v; }
static const char *name(int i) { return strrchr(sources[i].file,'/')+1; }
static void move_to(int x,int y) {
    cx=wrap(x,world()); cy=clip(y,0,world()-1); dirty=1;
}
static Point project(double lon,double lat,int kind) {
    if (lat>85.05112878) lat=85.05112878;
    if (lat< -85.05112878) lat=-85.05112878;
    return (Point){(int)((lon+180)*WORLD/360),
        clip((int)((1-asinh(tan(lat*M_PI/180))/M_PI)*WORLD/2),0,WORLD-1),kind};
}
static void scan(const char *path) {
    DIR *d=opendir(path);
    if (!d) return;
    struct dirent *e;
    while (ns<LIMIT && (e=readdir(d))) {
        const char *s=e->d_name,*ext=strrchr(s,'.');
        if (*s=='.' || !ext || (strcasecmp(ext,".mbtiles") && strcasecmp(ext,".gpx"))) continue;
        if (snprintf(sources[ns].file,512,"%s/%s",path,s)>=512) continue;
        sources[ns++].gpx=!strcasecmp(ext,".gpx");
    }
    closedir(d);
}
static void save_view(void) {
    if (!mapdb || !dirty) return;
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO viewstate VALUES(1,?,?,?,?)",-1,&s,NULL)!=SQLITE_OK) return;
    sqlite3_bind_text(s,1,sources[active].file,-1,SQLITE_STATIC);
    sqlite3_bind_int(s,2,z); sqlite3_bind_int(s,3,cx); sqlite3_bind_int(s,4,cy);
    if (sqlite3_step(s)==SQLITE_DONE) dirty=0;
    sqlite3_finalize(s);
}
static int open_map(int i) {
    sqlite3 *m=NULL;
    sqlite3_stmt *s=NULL,*q=NULL;
    int lo=0,hi=0,start=0,scheme=0,has_center=0;
    double lon=0,lat=0;
    if (sqlite3_open_v2(sources[i].file,&m,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK) goto bad;
    sqlite3_limit(m,SQLITE_LIMIT_LENGTH,1100000);
    sqlite3_exec(m,"PRAGMA cache_size=-384; PRAGMA trusted_schema=OFF",NULL,NULL,NULL);
    if (sqlite3_prepare_v2(m,"SELECT zoom_level FROM tiles ORDER BY zoom_level LIMIT 1",-1,&s,NULL)!=SQLITE_OK ||
        sqlite3_step(s)!=SQLITE_ROW) goto bad;
    lo=sqlite3_column_int(s,0);
    sqlite3_finalize(s); s=NULL;
    if (sqlite3_prepare_v2(m,"SELECT zoom_level FROM tiles ORDER BY zoom_level DESC LIMIT 1",-1,&s,NULL)!=SQLITE_OK ||
        sqlite3_step(s)!=SQLITE_ROW) goto bad;
    hi=sqlite3_column_int(s,0);
    sqlite3_finalize(s); s=NULL;
    if (lo<0 || hi<lo || hi>MAXZ) goto bad;
    start=lo;
    if (sqlite3_prepare_v2(m,"SELECT name,value FROM metadata WHERE name IN ('center','scheme','format')",-1,&s,NULL)==SQLITE_OK) {
        while (sqlite3_step(s)==SQLITE_ROW) {
            const char *k=(void*)sqlite3_column_text(s,0),*v=(void*)sqlite3_column_text(s,1);
            if (!k || !v) continue;
            if (!strcmp(k,"center") && sscanf(v,"%lf,%lf,%d",&lon,&lat,&start)>=2 &&
                fabs(lon)<=180 && fabs(lat)<=90) has_center=1;
            if (!strcmp(k,"scheme")) scheme=!strcasecmp(v,"xyz");
            if (!strcmp(k,"format") && !strcasecmp(v,"pbf")) goto bad;
        }
    }
    sqlite3_finalize(s); s=NULL;
    if (sqlite3_prepare_v2(m,"SELECT tile_data FROM tiles WHERE zoom_level=? AND tile_column=? AND tile_row=?",-1,&q,NULL)!=SQLITE_OK) goto bad;
    Point center={0};
    if (has_center) center=project(lon,lat,0);
    else {
        start=lo;
        if (sqlite3_prepare_v2(m,"SELECT tile_column,tile_row FROM tiles WHERE zoom_level=? LIMIT 1",-1,&s,NULL)!=SQLITE_OK) goto bad;
        sqlite3_bind_int(s,1,lo);
        if (sqlite3_step(s)!=SQLITE_ROW) goto bad;
        int x=sqlite3_column_int(s,0),y=sqlite3_column_int(s,1);
        if (x<0 || y<0 || x>=1<<lo || y>=1<<lo) goto bad;
        center.x=(x*256+128)<<(MAXZ-lo);
        center.y=((scheme?y:(1<<lo)-1-y)*256+128)<<(MAXZ-lo);
        sqlite3_finalize(s);
    }
    save_view();
    sqlite3_finalize(get); sqlite3_close(mapdb);
    get=q; mapdb=m; low=lo; high=hi; xyz=scheme; active=i;
    z=origin_z=clip(start,lo,hi);
    origin_x=center.x>>(MAXZ-z); origin_y=center.y>>(MAXZ-z);
    move_to(origin_x,origin_y);
    for (int j=0;j<CACHE;j++) tiles[j].age=0;
    return 1;
bad:
    sqlite3_finalize(s); sqlite3_finalize(q); sqlite3_close(m);
    return 0;
}
static Tile *tile(int x,int y) {
    int count=1<<z;
    if (y<0 || y>=count) return NULL;
    x=wrap(x,count);
    Tile *t=tiles;
    for (int i=0;i<CACHE;i++) {
        Tile *a=tiles+i;
        if (a->age && a->x==x && a->y==y && a->z==z) { a->age=++age; return a; }
        if (a->age<t->age) t=a;
    }
    t->x=x; t->y=y; t->z=z; t->age=++age; t->valid=0;
    sqlite3_bind_int(get,1,z); sqlite3_bind_int(get,2,x); sqlite3_bind_int(get,3,xyz?y:count-1-y);
    if (sqlite3_step(get)==SQLITE_ROW) {
        const unsigned char *data=sqlite3_column_blob(get,0);
        int size=sqlite3_column_bytes(get,0),w,h,n;
        if (data && size>0 && size<=1048576 && stbi_info_from_memory(data,size,&w,&h,&n) &&
            w==h && (w==256 || w==512)) {
            unsigned char *b=stbi_load_from_memory(data,size,&w,&h,&n,3);
            if (b) {
                for (int j=0;j<256;j++) for (int i=0;i<256;i++) {
                    unsigned char *c=b+3*((j*w/256)*w+i*w/256);
                    t->pixels[j*256+i]=rgb(c[0],c[1],c[2]);
                }
                t->valid=1;
                stbi_image_free(b);
            }
        }
    }
    sqlite3_reset(get);
    return t;
}

/* Keep GPX segment boundaries. Reject bad coordinates and oversized tracks
 * before replacing the currently displayed route. */
typedef struct { Point *points; int n,cut,bad; XML_Parser xml; } GPX;
static void gpx_start(void *arg,const char *tag,const char **a) {
    GPX *g=arg;
    const char *colon=strrchr(tag,':');
    if (colon) tag=colon+1;
    if (!strcmp(tag,"trkseg") || !strcmp(tag,"rte")) g->cut=1;
    int wp=!strcmp(tag,"wpt");
    if (!wp && strcmp(tag,"trkpt") && strcmp(tag,"rtept")) return;
    double lat=999,lon=999;
    for (;*a;a+=2) {
        char *end;
        double v=strtod(a[1],&end);
        if (end==a[1] || *end) continue;
        if (!strcmp(*a,"lat")) lat=v;
        if (!strcmp(*a,"lon")) lon=v;
    }
    if (g->n>=TRACK || !(fabs(lat)<=90 && fabs(lon)<=180)) {
        g->bad=1; XML_StopParser(g->xml,XML_FALSE); return;
    }
    g->points[g->n++]=project(lon,lat,wp?2:g->cut);
    g->cut=wp;
}
static void gpx_dtd(void *arg,const char *s,const char *sys,const char *pub,int subset) {
    (void)s;(void)sys;(void)pub;(void)subset;
    XML_StopParser(((GPX*)arg)->xml,XML_FALSE);
}
static int load_track(int i) {
    FILE *f=fopen(sources[i].file,"rb");
    if (!f) return 0;
    GPX g={.points=malloc(sizeof(route)),.cut=1,.xml=XML_ParserCreate(NULL)};
    if (!g.xml || !g.points) g.bad=1;
    if (!g.bad) {
        XML_SetUserData(g.xml,&g);
        XML_SetStartElementHandler(g.xml,gpx_start);
        XML_SetStartDoctypeDeclHandler(g.xml,gpx_dtd);
        char buf[8192];
        int budget=8*1024*1024;
        for (;;) {
            int n=fread(buf,1,sizeof(buf),f);
            if (ferror(f) || (budget-=n)<0 || XML_Parse(g.xml,buf,n,!n)==XML_STATUS_ERROR) { g.bad=1; break; }
            if (!n) break;
        }
    }
    fclose(f);
    if (g.xml) XML_ParserFree(g.xml);
    if (!g.bad && g.n) {
        nt=g.n; route_id=i; memcpy(route,g.points,nt*sizeof(Point));
        move_to(route[0].x>>(MAXZ-z),route[0].y>>(MAXZ-z));
    }
    free(g.points);
    return !g.bad && g.n;
}
static int sx(int x) { return ui_w/2+wrap((x>>(MAXZ-z))-cx+world()/2,world())-world()/2; }
static int sy(int y) { return ui_h/2+(y>>(MAXZ-z))-cy; }
static void segment(int x,int y,int u,int v) {
    /* Clip before rasterization so a distant GPX point never draws millions of pixels. */
    if (abs(x-u)>world()/2) return;
    int dx=u-x,dy=v-y;
    int p[]={-dx,dx,-dy,dy},q[]={x,ui_w-1-x,y,ui_h-1-y};
    double a=0,b=1;
    for (int i=0;i<4;i++) if (q[i]<0 || p[i]>0) {
        if (!p[i]) return;
        double t=(double)q[i]/p[i];
        if (p[i]<0 && t>a) a=t;
        if (p[i]>0 && t<b) b=t;
        if (a>b) return;
    }
    u=x+(int)(dx*b); v=y+(int)(dy*b);
    x+=(int)(dx*a); y+=(int)(dy*a);
    dx=abs(u-x); dy=-abs(v-y);
    int err=dx+dy;
    for (;;) {
        fill_rect(x-1,y-1,3,3,rgb(178,30,126));
        if (x==u && y==v) break;
        int e=2*err;
        if (e>=dy) { err+=dy; x+=x<u?1:-1; }
        if (e<=dx) { err+=dx; y+=y<v?1:-1; }
    }
}
static void map_draw(void) {
    int x0=cx-ui_w/2,y0=cy-ui_h/2,loaded=0;
    fill_rect(0,0,ui_w,ui_h,UI_PANEL);
    for (int y=-wrap(y0,256);y<ui_h;y+=256) for (int x=-wrap(x0,256);x<ui_w;x+=256) {
        Tile *t=tile((x0+x)/256,(y0+y)/256);
        if (!t || !t->valid) continue;
        loaded++;
        int l=x<0?-x:0,r=x+256>ui_w?ui_w-x:256;
        for (int j=0;j<256;j++) if (y+j>=0 && y+j<ui_h)
            memcpy(ui_buf+(y+j)*ui_w+(x+l),t->pixels+j*256+l,(r-l)*2);
    }
    int u=0,v=0;
    for (int i=0;i<nt;i++) {
        int x=sx(route[i].x),y=sy(route[i].y);
        if (!route[i].kind) segment(u,v,x,y);
        else fill_rect(x-4,y-4,9,9,rgb(178,30,126));
        u=x; v=y;
    }
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(db,"SELECT x,y,id FROM pins",-1,&s,NULL)==SQLITE_OK) {
        while (sqlite3_step(s)==SQLITE_ROW) {
            int x=sx(sqlite3_column_int(s,0)),y=sy(sqlite3_column_int(s,1));
            fill_rect(x-6,y-12,13,13,rgb(228,77,26));
            draw_rect(x-7,y-13,15,15,2,UI_BG);
        }
        sqlite3_finalize(s);
    }
    int x=ui_w/2,y=ui_h/2;
    fill_rect(x-10,y,21,1,UI_BG); fill_rect(x,y-10,1,21,UI_BG);
    fill_rect(0,0,ui_w,46,UI_BAR);
    char buf[128];
    snprintf(buf,sizeof(buf),"Z%d  %s",z,name(active));
    label(12,14,ui_w-210,buf,UI_MINT);
    window_buttons(WIN_WIDTH);
    double lat=atan(sinh(M_PI*(1-2.0*cy/world())))*180/M_PI;
    snprintf(buf,sizeof(buf),"%.5f, %.5f   %s",lat,360.0*cx/world()-180,nt?name(route_id):"");
    ui_footer(ui_h-72);
    label(12,ui_h-68,ui_w-24,message?message:!loaded?TR("No tiles here. R resets","Нет тайлов. R вернёт карту"):buf,UI_MINT);
    const char *buttons[]={"-","+",TR("Maps","Карты"),TR("+ Pin","+ Точка"),TR("Pins","Точки"),nt?"GPX x":TR("Reset","Центр")};
    for (int i=0;i<6;i++) ui_button(i*ui_w/6,ui_h-48,ui_w/6,48,buttons[i],i==2);
}
static int rows(void) { return (ui_h-100)/44; }
static int count(void) {
    if (menu==1) return ns;
    sqlite3_stmt *s;
    int n=0;
    if (sqlite3_prepare_v2(db,"SELECT count(*) FROM pins",-1,&s,NULL)==SQLITE_OK) {
        if (sqlite3_step(s)==SQLITE_ROW) n=sqlite3_column_int(s,0);
        sqlite3_finalize(s);
    }
    return n;
}
static void menu_draw(void) {
    fill_rect(0,0,ui_w,ui_h,UI_BG);
    ui_header(menu==1?TR("Maps + GPX","Карты + GPX"):TR("Saved points","Мои точки"));
    ui_button(ui_w-184,0,88,46,TR("Back","Назад"),0);
    window_buttons(48);
    int start=selected/rows()*rows();
    if (!count()) draw_string(12,92,TR("No pins yet","Нет точек"),UI_MUTED,1);
    sqlite3_stmt *s=NULL;
    if (menu==2) {
        if (sqlite3_prepare_v2(db,"SELECT id,x,y FROM pins ORDER BY id DESC LIMIT ? OFFSET ?",-1,&s,NULL)!=SQLITE_OK) return;
        sqlite3_bind_int(s,1,rows()); sqlite3_bind_int(s,2,start);
    }
    for (int i=0;i<rows();i++) {
        char buf[560];
        int k=start+i;
        if (menu==1) {
            if (k>=ns) break;
            snprintf(buf,sizeof(buf),"%s  %s",sources[k].gpx?"GPX":"MAP",sources[k].file);
        } else {
            if (sqlite3_step(s)!=SQLITE_ROW) break;
            int id=sqlite3_column_int(s,0);
            if (k==selected) pin=id;
            snprintf(buf,sizeof(buf),"#%d   %.5f, %.5f",id,atan(sinh(M_PI*(1-2.0*sqlite3_column_int(s,2)/WORLD)))*180/M_PI,
                     360.0*sqlite3_column_int(s,1)/WORLD-180);
        }
        int y=52+44*i;
        fill_rect(8,y,ui_w-16,41,k==selected?UI_FOCUS:UI_PANEL);
        label(20,y+12,ui_w-40,buf,k==selected?UI_MINT:UI_TEXT);
    }
    sqlite3_finalize(s);
    ui_button(0,ui_h-48,ui_w/3,48,"<",0);
    ui_button(ui_w/3,ui_h-48,ui_w/3,48,TR("Open","Открыть"),1);
    ui_button(2*ui_w/3,ui_h-48,ui_w/3,48,">",0);
}
static void choose(void) {
    if (!count()) return;
    if (menu==1) {
        if (!(sources[selected].gpx?load_track(selected):open_map(selected)))
            message=TR("Cannot open map or GPX","Ошибка карты или GPX");
    } else {
        sqlite3_stmt *s;
        if (sqlite3_prepare_v2(db,"SELECT x,y FROM pins ORDER BY id DESC LIMIT 1 OFFSET ?",-1,&s,NULL)==SQLITE_OK) {
            sqlite3_bind_int(s,1,selected);
            if (sqlite3_step(s)==SQLITE_ROW)
                move_to(sqlite3_column_int(s,0)>>(MAXZ-z),sqlite3_column_int(s,1)>>(MAXZ-z));
            sqlite3_finalize(s);
        }
    }
    menu=0;
}
static void action(int k) {
    if (k==0 || k==1) {
        int nz=clip(z+(k?1:-1),low,high);
        if (nz!=z) { z=nz; move_to(k?cx*2:cx/2,k?cy*2:cy/2); }
    }
    if (k==2 || k==4) { menu=k==2?1:2; selected=0; }
    if (k==3) {
        sqlite3_stmt *s;
        if (sqlite3_prepare_v2(db,"INSERT INTO pins(x,y) VALUES(?,?)",-1,&s,NULL)!=SQLITE_OK) return;
        sqlite3_bind_int(s,1,cx<<(MAXZ-z)); sqlite3_bind_int(s,2,cy<<(MAXZ-z));
        message=sqlite3_step(s)==SQLITE_DONE?TR("Pin saved","Точка сохранена"):TR("Write failed","Ошибка записи");
        sqlite3_finalize(s);
    }
    if (k==5 && nt) { nt=0; route_id=-1; }
    else if (k==5 || k==6) { z=origin_z; move_to(origin_x,origin_y); }
}
int main(int argc,char **argv) {
    umask(077);
    if (sqlite3_open("/var/db/pda-maps.sqlite",&db)!=SQLITE_OK ||
        sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS pins(id INTEGER PRIMARY KEY,x INT,y INT);"
            "CREATE TABLE IF NOT EXISTS viewstate(id INTEGER PRIMARY KEY,file TEXT,z INT,x INT,y INT)",NULL,NULL,NULL)!=SQLITE_OK) return 1;
    scan("/exchange/Maps"); scan("/sd/Maps");
    for (int i=1;i<ns;i++) if (!strcasecmp(sources[i].file,"/exchange/Maps/World.mbtiles")) {
        Source tmp=sources[0]; sources[0]=sources[i]; sources[i]=tmp; break;
    }
    if (!ns || !open_map(0)) {
        int i=0;
        while (i<ns && (sources[i].gpx || !open_map(i))) i++;
        if (i==ns) return 1;
    }
    dirty=0;
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(db,"SELECT file,z,x,y FROM viewstate",-1,&s,NULL)==SQLITE_OK) {
        if (sqlite3_step(s)==SQLITE_ROW) {
            for (int i=0;i<ns;i++) if (!strcmp(sources[i].file,(const char*)sqlite3_column_text(s,0)) && open_map(i)) {
                z=clip(sqlite3_column_int(s,1),low,high);
                move_to(sqlite3_column_int(s,2),sqlite3_column_int(s,3)); break;
            }
        }
        sqlite3_finalize(s);
    }
    if (!screen_open("Maps",argc>1?argv[1]:NULL)) return 1;
    int down=0,px=0,py=0,ox=0,oy=0;
    while (!quit) {
        if (menu) menu_draw(); else map_draw();
        screen_show();
        XEvent e;
        XNextEvent(display,&e);
        if (close_requested(display,window,&e)) break;
        while (e.type==MotionNotify && XPending(display)) {
            XEvent next;
            XPeekEvent(display,&next);
            if (next.type!=MotionNotify) break;
            XNextEvent(display,&e);
        }
        message=NULL;
        if (e.type==Expose || e.type==VisibilityNotify) continue;
        if (e.type==KeyPress) {
            KeySym k=XLookupKeysym(&e.xkey,0);
            if (k==XK_q || k==XK_Escape) { if (menu) menu=0; else quit=1; }
            else if (menu) {
                int n=count();
                if (k==XK_Return) choose();
                if (n && k==XK_Up) selected=wrap(selected-1,n);
                if (n && k==XK_Down) selected=wrap(selected+1,n);
                if (menu==2 && n && k==XK_d) {
                    char sql[80]; snprintf(sql,sizeof(sql),"DELETE FROM pins WHERE id=%d",pin);
                    sqlite3_exec(db,sql,NULL,NULL,NULL); selected=0;
                }
            } else {
                if (k==XK_Left) move_to(cx-96,cy);
                if (k==XK_Right) move_to(cx+96,cy);
                if (k==XK_Up) move_to(cx,cy-96);
                if (k==XK_Down) move_to(cx,cy+96);
                if (k==XK_minus || k==XK_o) action(0);
                if (k==XK_equal || k==XK_i) action(1);
                if (k==XK_m) action(2);
                if (k==XK_p) action(3);
                if (k==XK_b) action(4);
                if (k==XK_r) action(6);
            }
            continue;
        }
        int x=e.type==MotionNotify?e.xmotion.x:e.xbutton.x;
        int y=e.type==MotionNotify?e.xmotion.y:e.xbutton.y;
        if (portrait) to_portrait(x,y,&x,&y);
        if (e.type==ButtonPress) {
            down=0;
            int cmd=window_hit(x,y,menu?48:WIN_WIDTH);
            if (cmd==WIN_MIN) { save_view(); screen_home(); continue; }
            if (cmd==WIN_CLOSE) break;
            if (menu) {
                if (y<48) menu=0;
                else if (y>=ui_h-48) {
                    int n=count(),c=x*3/ui_w;
                    if (c==1) choose();
                    else if (n) selected=clip(selected+(c?rows():-rows()),0,n-1);
                } else if (y>=52) {
                    int i=selected/rows()*rows()+(y-52)/44;
                    if (i<count()) { selected=i; choose(); }
                }
            } else if (y<46) continue;
            else if (y>=ui_h-48) action(x*6/ui_w);
            else { down=1; px=x; py=y; ox=cx; oy=cy; }
        } else if (down) {
            move_to(ox+px-x,oy+py-y);
            if (e.type==ButtonRelease) down=0;
        }
    }
    save_view();
    sqlite3_finalize(get); sqlite3_close(mapdb); sqlite3_close(db);
    XCloseDisplay(display);
    return 0;
}
