/* On-disk prefix lookup; read just one dictionary/encyclopedia entry into RAM. */
static sqlite3 *reference;
static char previous_key[512];
static int lookup(int next) {
    char prefix[128];
    const char *s=search;
    int n=0;
    while (*s) {
        unsigned c=fold(&s);
        if (c>=128) {
            c+=1024-128;
            prefix[n++]=192+(c>>6); prefix[n++]=128+(c&63);
        } else prefix[n++]=c;
    }
    prefix[n]=0;
    sqlite3_stmt *q;
    const char *sql=next?"SELECT k,title,body FROM entries WHERE k>? ORDER BY k LIMIT 1":
                         "SELECT k,title,body FROM entries WHERE k>=? ORDER BY k LIMIT 1";
    if (sqlite3_prepare_v2(reference,sql,-1,&q,NULL)!=SQLITE_OK) return 0;
    sqlite3_bind_text(q,1,next?previous_key:prefix,-1,SQLITE_TRANSIENT);
    int ok=0;
    if (sqlite3_step(q)==SQLITE_ROW) {
        const char *key=(const char*)sqlite3_column_text(q,0);
        const char *title=(const char*)sqlite3_column_text(q,1);
        const char *body_text=(const char*)sqlite3_column_text(q,2);
        if (key && title && body_text && !strncmp(key,prefix,n) &&
            strlen(key)<sizeof(previous_key) && strlen(title)+strlen(body_text)<TEXT_LIMIT-4) {
            char *old=book;
            int old_length=length;
            book=malloc(TEXT_LIMIT+1);
            if (book) {
                length=snprintf(book,TEXT_LIMIT,"%s\n\n%s",title,body_text);
                ok=normalize_text() && paginate(cols(),rows());
            }
            if (ok) {
                free(old); strcpy(previous_key,key);
                index_page=0; first_line=last_line=hit=-1;
            } else { free(book); book=old; length=old_length; if (length) paginate(cols(),rows()); }
        }
    }
    sqlite3_finalize(q);
    return ok;
}
