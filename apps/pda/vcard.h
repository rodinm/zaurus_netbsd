/* Offline exchange. vCard 3.0, UTF-8, one number and one email per person. */
#ifndef PDA_VCARD_H
#define PDA_VCARD_H
#include <strings.h>

static void property(FILE *out,const char *key,const char *s) {
    if (!*s) return;
    int col=fprintf(out,"%s:",key);
    while (*s) {
        int bytes=1;
        while ((s[bytes]&0xc0)==0x80) bytes++;
        int escape=strchr("\\;,",*s)!=NULL;
        if (col+bytes+escape>75) { fputs("\r\n ",out); col=1; }
        if (escape) fputc('\\',out);
        fwrite(s,1,bytes,out);
        col+=bytes+escape;
        s+=bytes;
    }
    fputs("\r\n",out);
}
static int export_contacts(FILE *out) {
    Entry e;
    int n;
    for (int i=0;(n=entries(CONTACT,"",i,&e,1))==1;i++) {
        fputs("BEGIN:VCARD\r\nVERSION:3.0\r\n",out);
        property(out,"FN",e.text[NAME]);
        property(out,"N",e.text[NAME]);
        property(out,"TEL",e.text[INFO]);
        property(out,"EMAIL",e.text[GROUP]);
        property(out,"BDAY",e.text[DAY]);
        fputs("END:VCARD\r\n",out);
    }
    return n==0 && !fflush(out) && !ferror(out);
}

static int import_contacts(FILE *in) {
    char line[4096];
    Entry e;
    int active=0,added=0;
    if (sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK) return 0;
    while (fgets(line,sizeof(line),in)) {
        size_t len=strcspn(line,"\r\n");
        if (len>=sizeof(line)-1) goto fail;
        line[len]=0;
        int c;
        while ((c=fgetc(in))==' ' || c=='\t') {
            if (len>=sizeof(line)-2 || !fgets(line+len,sizeof(line)-len,in)) goto fail;
            len+=strcspn(line+len,"\r\n");
            if (len>=sizeof(line)-1) goto fail;
            line[len]=0;
        }
        if (c!=EOF) ungetc(c,in);
        if (!len) continue;
        if (!strcasecmp(line,"BEGIN:VCARD")) {
            if (active) goto fail;
            memset(&e,0,sizeof(e));
            e.kind=CONTACT;
            active=1;
            continue;
        }
        if (!active) goto fail;
        if (!strcasecmp(line,"END:VCARD")) {
            if (!store_entry(&e)) goto fail;
            active=0; added++;
            continue;
        }
        char *v=strchr(line,':');
        if (!v) goto fail;
        *v++=0;
        line[strcspn(line,";")]=0;
        int f=!strcasecmp(line,"FN")?NAME:!strcasecmp(line,"TEL")?INFO:
              !strcasecmp(line,"EMAIL")?GROUP:!strcasecmp(line,"BDAY")?DAY:-1;
        if (f<0 || *e.text[f]) continue;
        if (strlen(v)>=sizeof(e.text[f])) goto fail;
        char *p=e.text[f];
        while (*v) {
            if (*v=='\\' && v[1]) {
                v++;
                if (*v=='n' || *v=='N') *v=' ';
            }
            *p++=*v++;
        }
    }
    if (active || !added || ferror(in) || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK)
        goto fail;
    return 1;
fail:
    sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return 0;
}
#endif
