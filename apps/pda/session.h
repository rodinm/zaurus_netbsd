#ifndef PDA_SESSION_H
#define PDA_SESSION_H
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#define SESSION_DIR "/tmp/pda-state"
#define SAVED_SESSION "/var/db/pda-session"

/* The live state is on tmpfs. Never follow a pre-existing directory symlink. */
static inline int session_dir(void) {
    struct stat sb;
    mkdir(SESSION_DIR, 0700);
    return lstat(SESSION_DIR, &sb) == 0 && S_ISDIR(sb.st_mode) &&
        sb.st_uid == 0 && !(sb.st_mode & 0077);
}

static inline void session_put(const char *name, const char *value) {
    char path[96], tmp[104];
    if (!session_dir()) return;
    snprintf(path, sizeof(path), SESSION_DIR "/%s", name);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    int ok = fprintf(f, "%s\n", value) >= 0;
    if (fclose(f) == 0 && ok) rename(tmp, path);
    else unlink(tmp);
}
#endif
