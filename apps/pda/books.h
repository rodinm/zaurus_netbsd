/* Bounded UTF-8 reader. Text offsets stay stable across font and orientation changes. */
#ifndef PDA_BOOKS_H
#define PDA_BOOKS_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <expat.h>

enum { TEXT_LIMIT=4*1024*1024, MAX_PAGES=32768 };
static char *book;
static char fb_title[160],fb_author[160];
static int metadata_field,in_title_info;
static int length,body,overflow,starts[MAX_PAGES],pages;

static void add_text(const char *s,int n) {
    if (length+n>TEXT_LIMIT) { overflow=1; return; }
    memcpy(book+length,s,n);
    length+=n;
}
static const char *local_name(const char *s) {
    const char *p=strrchr(s,':');
    return p?p+1:s;
}
static void begin_tag(void *ctx,const char *s,const char **attrs) {
    (void)ctx; (void)attrs;
    s=local_name(s);
    if (!strcmp(s,"title-info")) in_title_info=1;
    if (in_title_info && !strcmp(s,"book-title")) metadata_field=1;
    if (in_title_info && (!strcmp(s,"first-name") || !strcmp(s,"last-name"))) {
        size_t len=strlen(fb_author);
        if (len && len<158) { fb_author[len]=' '; fb_author[len+1]=0; }
        metadata_field=2;
    }
    if (!strcmp(s,"body")) body=1;
    if (body && (!strcmp(s,"empty-line") || !strcmp(s,"br"))) add_text("\n",1);
}
static void end_tag(void *ctx,const char *s) {
    (void)ctx;
    s=local_name(s);
    metadata_field=0;
    if (!strcmp(s,"title-info")) in_title_info=0;
    if (body && (!strcmp(s,"p") || !strcmp(s,"v") || !strcmp(s,"title") ||
                 !strcmp(s,"div") || !strcmp(s,"li") || (s[0]=='h' && s[1]>='1' && s[1]<='6') || !strcmp(s,"subtitle") || !strcmp(s,"text-author"))) add_text("\n",1);
    if (!strcmp(s,"body")) body=0;
}
static void characters(void *ctx,const char *s,int n) {
    (void)ctx;
    if (!body && metadata_field) {
        char *out=metadata_field==1?fb_title:fb_author;
        size_t len=strlen(out);
        if (len+n<160) { memcpy(out+len,s,n); out[len+n]=0; }
    }
    if (!body) return;
    for (int i=0;i<n;i++) {
        if (s[i]=='\n' || s[i]=='\r' || s[i]=='\t' || s[i]==' ') {
            if (length && book[length-1]!=' ' && book[length-1]!='\n') add_text(" ",1);
        } else add_text(s+i,1);
    }
}
static void reject_dtd(void *ctx,const char *name,const char *sys,const char *pub,int subset) {
    (void)name; (void)sys; (void)pub; (void)subset;
    XML_StopParser(ctx,XML_FALSE);
}
static int normalize_text(void) {
    /* The built-in font has ASCII and Cyrillic. Normalize common book punctuation. */
    int out=0;
    for (int i=0;i<length;) {
        unsigned char c=book[i++];
        if (c<128) {
            if (c=='\t') c=' ';
            if (c>=32 || c=='\n') book[out++]=c;
            continue;
        }
        int n=c>=240?3:c>=224?2:1;
        unsigned cp=c & (127>>(n+1));
        if (c<194 || c>244 || i+n>length) return 0;
        for (int k=0;k<n;k++) {
            if ((book[i]&192)!=128) return 0;
            cp=cp*64+(book[i++]&63);
        }
        if (cp==0xfeff) continue;
        if (cp>=1024 && cp<1120) {
            book[out++]=192+(cp>>6); book[out++]=128+(cp&63);
        } else book[out++]=cp==160?' ':cp==171 || cp==187 || (cp>=8216 && cp<=8222)?'"':
            cp==8211 || cp==8212?'-':cp==8230?'.':'?';
    }
    length=out; book[out]=0;
    return out>0;
}

static int read_text(FILE *f,int fb2) {
    char chunk[8192];
    XML_Parser parser=NULL;
    length=overflow=body=metadata_field=in_title_info=0;
    fb_title[0]=fb_author[0]=0;
    if (fb2) {
        parser=XML_ParserCreate(NULL);
        if (!parser) return 0;
        XML_SetUserData(parser,parser);
        XML_SetElementHandler(parser,begin_tag,end_tag);
        XML_SetCharacterDataHandler(parser,characters);
        XML_SetStartDoctypeDeclHandler(parser,reject_dtd);
    }
    while (!overflow) {
        size_t n=fread(chunk,1,sizeof(chunk),f);
        if (parser) {
            if (XML_Parse(parser,chunk,n,!n)==XML_STATUS_ERROR) { overflow=1; break; }
        } else add_text(chunk,n);
        if (!n) break;
    }
    if (parser) XML_ParserFree(parser);
    if (overflow || ferror(f)) return 0;
    return normalize_text();
}

/* Shared by indexing and rendering, including hard breaks in long words. */
static int next_line(int at,int cols,char *line) {
    int start=at,space=-1;
    while (at<length && cols && book[at]!='\n') {
        if (book[at]==' ') space=at;
        at+=(unsigned char)book[at]>=128?2:1;
        cols--;
    }
    if (!cols && at<length && book[at]!='\n' && book[at]!=' ' && space>start) at=space;
    if (line) { memcpy(line,book+start,at-start); line[at-start]=0; }
    while (at<length && book[at]==' ') at++;
    if (at<length && book[at]=='\n') at++;
    return at;
}
static int paginate(int cols,int rows) {
    pages=0;
    for (int at=0;at<length;) {
        if (pages==MAX_PAGES) return 0;
        starts[pages++]=at;
        for (int i=0;i<rows && at<length;i++) at=next_line(at,cols,NULL);
    }
    return pages>0;
}
static int page_at(int at) {
    int i=0;
    while (i+1<pages && starts[i+1]<=at) i++;
    return i;
}
#endif
