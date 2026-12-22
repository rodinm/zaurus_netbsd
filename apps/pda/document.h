#ifndef PDA_DOCUMENT_H
#define PDA_DOCUMENT_H
#include "session.h"
#include <string.h>
#include <X11/Xatom.h>
#define RECENT_FILE SESSION_DIR "/documents"
#define OPEN_ATOM "_RETTYX_OPEN_DOCUMENT"
#define DOC_LEN 512
/* Recent paths live on tmpfs. Never interpret a name as a command. */
static inline void remember_document(const char *path) {
    if (!session_dir() || path[0]!='/' || strpbrk(path,"\r\n") || strlen(path)>=DOC_LEN) return;
    char entries[6*DOC_LEN+8],old[DOC_LEN+2];
    strlcpy(entries,path,sizeof(entries));
    FILE *f=fopen(RECENT_FILE,"r");
    if (f) {
        for (int i=1;i<6 && fgets(old,sizeof(old),f);) {
            old[strcspn(old,"\r\n")]=0;
            if (*old!='/' || !strcmp(old,path)) continue;
            strlcat(entries,"\n",sizeof(entries));
            strlcat(entries,old,sizeof(entries));
            i++;
        }
        fclose(f);
    }
    session_put("documents",entries);
}

static inline int receive_document(Display *d, Window win, XEvent *e, char *path) {
    if (e->type!=ClientMessage || e->xclient.message_type!=XInternAtom(d,OPEN_ATOM,False)) return 0;
    Atom type;
    unsigned long n,left;
    unsigned char *data=NULL;
    int fmt;
    if (XGetWindowProperty(d,win,e->xclient.message_type,0,DOC_LEN/4,True,
            XA_STRING,&type,&fmt,&n,&left,&data)!=Success || !data) return 0;
    int valid=type==XA_STRING && fmt==8 && n>0 && n<DOC_LEN && !left;
    if (valid) { memcpy(path,data,n); path[n]=0; }
    XFree(data);
    return valid;
}
#endif
