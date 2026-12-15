#ifndef PDA_EPUB_H
#define PDA_EPUB_H
#include <archive.h>
#include <archive_entry.h>
#include <ctype.h>

/* Keep chapter text only. No extraction, network or external XML entities.
 * A single sequential ZIP pass works even on slow CF. */
enum { PARTS=1024, XML_BUDGET=16*1024*1024 };
typedef struct { char name[384],id[128]; int start,size; } Chapter;
typedef struct {
    Chapter chapters[PARTS],manifest[PARTS];
    char sequence[PARTS][128],opf[384],creator[160],title[160];
    int nc,nm,ns,field,bad;
} Package;
static const char *attr(const char **a,const char *name) {
    for (;*a;a+=2) if (!strcmp(*a,name)) return a[1];
    return "";
}
static void package_start(void *ctx,const char *s,const char **a) {
    Package *p=ctx;
    s=local_name(s);
    if (!strcmp(s,"item")) {
        const char *href=attr(a,"href");
        if (p->nm>=PARTS || strlen(href)>=384 || strlen(attr(a,"id"))>=128) { p->bad=1; return; }
        Chapter *m=&p->manifest[p->nm++];
        strcpy(m->id,attr(a,"id"));
        char *out=m->name;
        for (;*href && *href!='#';href++) {
            if (*href=='%' && isxdigit((unsigned char)href[1]) && isxdigit((unsigned char)href[2])) {
                char code[]={href[1],href[2],0};
                *out++=strtol(code,NULL,16); href+=2;
            } else *out++=*href;
        }
        *out=0;
    } else if (!strcmp(s,"itemref")) {
        if (p->ns>=PARTS || strlen(attr(a,"idref"))>=128) { p->bad=1; return; }
        strcpy(p->sequence[p->ns++],attr(a,"idref"));
    } else if (!strcmp(s,"creator") && !*p->creator) p->field=1;
    else if (!strcmp(s,"title") && !*p->title) p->field=2;
}
static void package_end(void *ctx,const char *s) {
    (void)s;
    ((Package*)ctx)->field=0;
}
static void package_text(void *ctx,const char *s,int n) {
    Package *p=ctx;
    if (!p->field) return;
    char *out=p->field==1?p->creator:p->title;
    size_t len=strlen(out);
    if (len+n<160) { memcpy(out+len,s,n); out[len+n]=0; }
}
static int xml_member(struct archive *a,Package *p,int opf,int *budget) {
    XML_Parser xml=XML_ParserCreate(NULL);
    if (!xml) return 0;
    XML_SetUserData(xml,p);
    XML_SetElementHandler(xml,opf?package_start:begin_tag,opf?package_end:end_tag);
    XML_SetCharacterDataHandler(xml,opf?package_text:characters);
    XML_SetParamEntityParsing(xml,XML_PARAM_ENTITY_PARSING_NEVER);
    char chunk[8192];
    int n,ok=1;
    body=metadata_field=in_title_info=0;
    do {
        n=archive_read_data(a,chunk,sizeof(chunk));
        if (n<0 || (*budget-=n)<0 || XML_Parse(xml,chunk,n,!n)==XML_STATUS_ERROR ||
            overflow || p->bad) { ok=0; break; }
    } while (n);
    XML_ParserFree(xml);
    return ok;
}
static int read_epub(const char *file,char *credit,size_t cap) {
    Package *p=calloc(1,sizeof(*p));
    struct archive *a=archive_read_new();
    struct archive_entry *e;
    int budget=XML_BUDGET,result=0,entries=0,status;
    length=overflow=0;
    if (!a || !p) goto done;
    archive_read_support_format_zip(a);
    if (archive_read_open_filename(a,file,16384)!=ARCHIVE_OK) goto done;
    while ((status=archive_read_next_header(a,&e))==ARCHIVE_OK) {
        const char *name=archive_entry_pathname(e);
        if (!name || ++entries>8192) goto done;
        const char *ext=strrchr(name,'.');
        if (!ext) continue;
        if (!strcasecmp(ext,".opf")) {
            if (*p->opf || strlen(name)>=384 || !xml_member(a,p,1,&budget)) goto done;
            strcpy(p->opf,name);
        } else if (!strcasecmp(ext,".xhtml") || !strcasecmp(ext,".html") || !strcasecmp(ext,".htm")) {
            if (p->nc==PARTS || strlen(name)>=384) goto done;
            Chapter *c=&p->chapters[p->nc++];
            strcpy(c->name,name);
            c->start=length;
            if (!xml_member(a,p,0,&budget)) goto done;
            c->size=length-c->start;
        }
    }
    if (status!=ARCHIVE_EOF || !p->ns || !length) goto done;
    char *prefix=strrchr(p->opf,'/');
    if (prefix) prefix[1]=0; else p->opf[0]=0;
    char *raw=book;
    book=malloc(TEXT_LIMIT+1);
    if (!book) { book=raw; goto done; }
    length=0;
    for (int i=0;i<p->ns;i++) {
        int found=0;
        for (int j=0;j<p->nm;j++) {
            Chapter *m=&p->manifest[j];
            if (strcmp(m->id,p->sequence[i])) continue;
            char full[768];
            const char *rel=m->name;
            while (!strncmp(rel,"./",2)) rel+=2;
            snprintf(full,sizeof(full),"%s%s",p->opf,rel);
            for (int k=0;k<p->nc;k++) {
                Chapter *c=&p->chapters[k];
                if (strcmp(full,c->name)) continue;
                add_text(raw+c->start,c->size);
                add_text("\n",1); found=1; break;
            }
            break;
        }
        if (!found || overflow) { overflow=1; break; }
    }
    free(raw);
    snprintf(credit,cap,"%s%s%s",p->title,*p->creator?" / ":"",p->creator);
    result=!overflow && normalize_text();
done:
    if (a) archive_read_free(a);
    free(p);
    return result;
}
#endif
