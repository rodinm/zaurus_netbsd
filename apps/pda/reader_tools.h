/* English and Russian map to one byte per cell for prefix/substring matching. */
#include "note_schema.h"
static int ru_input,hit=-1,first_line=-1,last_line=-1;
static char credit[336];
static Window home;
static Display *display;
static int fold(const char **p) {
    unsigned char a=*(*p)++;
    if (a<128) return a>='A' && a<='Z'?a+32:a;
    if (!**p) return '?';
    int cp=(a&31)*64+(*(*p)++&63);
    if (cp==1025 || cp==1105) cp=1077;
    if (cp>=1040 && cp<=1071) cp+=32;
    return cp-1024+128;
}
static int matches(const char *s,const char *query) {
    while (*query) if (!*s || fold(&s)!=fold(&query)) return 0;
    return 1;
}
#include "reference.h"
static int find_text(int from) {
    if (!*search) return -1;
    for (int at=from;at<length;at+=(unsigned char)book[at]>=128?2:1)
        if (matches(book+at,search)) return at;
    return -1;
}
static void find_next(void) {
    if (reference) {
        if (!lookup(*previous_key!=0)) notice=TR("No match","Нет совпадений");
        return;
    }
    int n=hit<0?0:hit+((unsigned char)book[hit]>=128?2:1);
    hit=find_text(n);
    if (hit<0 && n) hit=find_text(0);
    if (hit>=0) index_page=page_at(hit);
    else notice=TR("Not found","Не найдено");
}
static void search_key(KeySym k,char *key,int size) {
    int len=strlen(search);
    if (k==XK_Escape) searching=0;
    else if (k==XK_Tab) ru_input=!ru_input;
    else if (k==XK_Return) { searching=0; hit=-1; previous_key[0]=0; find_next(); }
    else if (k==XK_BackSpace && len) {
        do { len--; } while (len && (search[len]&192)==128);
        search[len]=0;
    } else if (size==1 && key[0]>=32 && key[0]<127 && len<61) {
        const char *en="qwertyuiop[]asdfghjkl;'zxcvbnm,.";
        const char *ru="йцукенгшщзхъфывапролджэячсмитьбю";
        const char *p=strchr(en,tolower((unsigned char)key[0]));
        if (ru_input && p) { memcpy(search+len,ru+2*(p-en),2); search[len+2]=0; }
        else { search[len]=key[0]; search[len+1]=0; }
    }
}
static int line_start(int r) {
    int at=starts[index_page];
    while (r-->0 && at<length) at=next_line(at,cols(),NULL);
    return at;
}
static int quote(void) {
    sqlite3 *notes=NULL;
    sqlite3_stmt *q=NULL;
    int start=line_start(first_line<0?0:first_line);
    int end=line_start(last_line<0?1:last_line+1);
    int ok=0;
    if (end<=start || end-start>=1024) return 0;
    if (sqlite3_open("/var/db/pda-personal.sqlite",&notes)==SQLITE_OK &&
        sqlite3_exec(notes,note_schema,NULL,NULL,NULL)==SQLITE_OK &&
        sqlite3_prepare_v2(notes,"INSERT INTO items(kind,marked,name,info,category,day,cents)"
            " VALUES(0,0,?,?,'Library','',0)",-1,&q,NULL)==SQLITE_OK) {
        char text[1024],name[320];
        snprintf(name,sizeof(name),"%s  /  %d",names[selected],index_page+1);
        for (int i=start;i<end;i++) text[i-start]=book[i]=='\n'?' ':book[i];
        sqlite3_bind_text(q,1,name,-1,SQLITE_TRANSIENT);
        sqlite3_bind_text(q,2,text,end-start,SQLITE_TRANSIENT);
        ok=sqlite3_step(q)==SQLITE_DONE;
    }
    sqlite3_finalize(q); sqlite3_close(notes);
    return ok;
}
static void go_home(void) {
    if (!home) return;
    XEvent e={0};
    e.xclient.type=ClientMessage; e.xclient.window=home;
    e.xclient.message_type=XInternAtom(display,"PDA_HOME",False); e.xclient.format=32;
    XSendEvent(display,home,False,NoEventMask,&e);
}
