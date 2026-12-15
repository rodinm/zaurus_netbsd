#ifndef PERSONAL_H
#define PERSONAL_H
#include <sqlite3.h>
#include "note_schema.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <math.h>

enum { NOTE, EVENT, TASK, CONTACT, CALCULATOR, WATCH, COST };
enum { NAME, INFO, GROUP, DAY, AMOUNT, FIELDS };
typedef struct {
    int id, kind, marked;
    char text[FIELDS][1024];
} Entry;
static sqlite3 *db;
static char day[11];

static int storage(const char *path) {
    if (sqlite3_open(path, &db) != SQLITE_OK) return 0;
    sqlite3_busy_timeout(db, 1500);
    return sqlite3_exec(db,
        "PRAGMA cache_size=-256;",
        NULL,NULL,NULL)==SQLITE_OK && sqlite3_exec(db,note_schema,
        NULL,NULL,NULL) == SQLITE_OK;
}

static int parse_day(const char *s, struct tm *t) {
    int y,m,d;
    char buf[16];
    if (strlen(s)!=10 || sscanf(s,"%4d-%2d-%2d",&y,&m,&d)!=3 ||
        y < 1900 || y > 9999 || m<1 || m>12 || d<1 || d>31) return 0;
    *t=(struct tm){.tm_year=y-1900,.tm_mon=m-1,.tm_mday=d,.tm_hour=12,.tm_isdst=-1};
    if (mktime(t)==(time_t)-1) return 0;
    strftime(buf,sizeof(buf),"%Y-%m-%d",t);
    return !strcmp(s,buf);
}

static void today(void) {
    time_t now=time(NULL);
    strftime(day,sizeof(day),"%Y-%m-%d",localtime(&now));
}

static void advance(char *s, int days, int months) {
    struct tm t;
    if (!parse_day(s,&t)) return;
    t.tm_mday+=days;
    if (months) { t.tm_mon+=months; t.tm_mday=1; }
    if (mktime(&t)!=(time_t)-1 && t.tm_year>=0 && t.tm_year<=8099)
        strftime(s,11,"%Y-%m-%d",&t);
}

/* Never round a binary floating point value to store money. */
static int64_t cents(const char *s) {
    if (*s<'0' || *s>'9') return -1;
    int64_t n=0;
    while (*s>='0' && *s<='9') {
        n=n*10+*s++-'0';
        if (n>999999999) return -1;
    }
    n*=100;
    if (*s=='.' || *s==',') {
        s++;
        if (*s<'0'||*s>'9') return -1;
        n+=10*(*s++-'0');
        if (*s>='0' && *s<='9') n+=*s++-'0';
    }
    return *s ? -1 : n;
}

static void money(char *s, size_t size, int64_t n) {
    snprintf(s,size,"%lld.%02d",(long long)(n/100),(int)(n%100));
}

static int store_entry(Entry *e) {
    sqlite3_stmt *q=NULL;
    struct tm date;
    if (e->kind==TASK && *e->text[AMOUNT] &&
        (!*e->text[DAY] || strlen(e->text[AMOUNT])>3 ||
         strspn(e->text[AMOUNT],"0123456789")!=strlen(e->text[AMOUNT]) ||
         atoi(e->text[AMOUNT])<1 || atoi(e->text[AMOUNT])>365)) return 0;
    int64_t value=e->kind==COST ? cents(e->text[AMOUNT]) :
        e->kind==TASK ? atoi(e->text[AMOUNT]) : 0;
    if (!*e->text[NAME] || value<0 ||
        ((e->kind==COST || e->kind==EVENT || *e->text[DAY]) &&
          !parse_day(e->text[DAY],&date))) return 0;
    const char *sql=e->id ?
        "UPDATE items SET name=?1,info=?2,category=?3,day=?4,cents=?5,marked=?6 WHERE kind=?7 AND id=?8" :
        "INSERT INTO items(name,info,category,day,cents,marked,kind) VALUES(?1,?2,?3,?4,?5,?6,?7)";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) return 0;
    for (int i=0;i<4;i++) sqlite3_bind_text(q,i+1,e->text[i],-1,SQLITE_STATIC);
    sqlite3_bind_int64(q,5,value);
    sqlite3_bind_int(q,6,e->marked);
    sqlite3_bind_int(q,7,e->kind);
    if (e->id) sqlite3_bind_int(q,8,e->id);
    int ok=sqlite3_step(q)==SQLITE_DONE && sqlite3_changes(db)==1;
    sqlite3_finalize(q);
    if (ok && !e->id) e->id=sqlite3_last_insert_rowid(db);
    return ok;
}

static int remove_entry(const Entry *e) {
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"DELETE FROM items WHERE id=? AND kind=?",-1,&q,NULL)!=SQLITE_OK)
        return 0;
    sqlite3_bind_int(q,1,e->id);
    sqlite3_bind_int(q,2,e->kind);
    int ok=sqlite3_step(q)==SQLITE_DONE && sqlite3_changes(db)==1;
    sqlite3_finalize(q);
    return ok;
}

static int toggle(Entry *e) {
    if (e->kind==TASK && *e->text[AMOUNT] && *e->text[DAY]) {
        char before[11];
        strcpy(before,e->text[DAY]);
        advance(e->text[DAY],atoi(e->text[AMOUNT]),0);
        if (!strcmp(before,e->text[DAY])) return 0;
    } else e->marked=!e->marked;
    return store_entry(e);
}

/* Only the visible rows are materialised, even for long notebooks. */
static int entries(int kind,const char *filter,int offset,Entry *list,int limit) {
    sqlite3_stmt *q=NULL;
    const char *sql=
        "SELECT id,kind,marked,name,info,category,day,cents FROM items WHERE "
        "((kind=?1 AND (?1!=1 OR day=?2) AND (?1!=6 OR substr(day,1,7)=substr(?2,1,7)))"
        " OR (?1=1 AND kind=3 AND substr(day,6)=substr(?2,6)))"
        " AND (?3='' OR instr(lower(name||' '||info||' '||category),lower(?3)))"
        " ORDER BY CASE WHEN kind=2 THEN marked ELSE -marked END,"
        " CASE WHEN kind=2 THEN category END, CASE WHEN kind=2 THEN coalesce(nullif(day,''),'9999') END,"
        " CASE WHEN kind=3 THEN name END COLLATE NOCASE,"
        " CASE WHEN kind=1 THEN category END,id DESC LIMIT ?4 OFFSET ?5";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) return -1;
    sqlite3_bind_int(q,1,kind);
    sqlite3_bind_text(q,2,day,-1,SQLITE_STATIC);
    sqlite3_bind_text(q,3,filter,-1,SQLITE_STATIC);
    sqlite3_bind_int(q,4,limit);
    sqlite3_bind_int(q,5,offset);
    int n=0,rc;
    while ((rc=sqlite3_step(q))==SQLITE_ROW) {
        Entry *e=&list[n++];
        e->id=sqlite3_column_int(q,0);
        e->kind=sqlite3_column_int(q,1);
        e->marked=sqlite3_column_int(q,2);
        for (int i=0;i<4;i++)
            snprintf(e->text[i],sizeof(e->text[i]),"%s",sqlite3_column_text(q,3+i));
        money(e->text[AMOUNT],sizeof(e->text[AMOUNT]),sqlite3_column_int64(q,7));
        if (kind==TASK) {
            int repeat=sqlite3_column_int(q,7);
            if (repeat) snprintf(e->text[AMOUNT],sizeof(e->text[AMOUNT]),"%d",repeat);
            else e->text[AMOUNT][0]=0;
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE ? n : -1;
}
#endif
