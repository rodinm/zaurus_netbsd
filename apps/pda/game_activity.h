#ifndef PDA_GAME_ACTIVITY_H
#define PDA_GAME_ACTIVITY_H
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include "session.h"

#define GAME_LOCK SESSION_DIR "/game.lock"

/* Only the catalog parent holds this descriptor while waiting for the
 * game. The kernel drops the lock even if the catalog crashes. */
static inline int game_hold(void)
{
    if (!session_dir()) return -1;
    int fd = open(GAME_LOCK, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd >= 0 && flock(fd, LOCK_SH) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static inline int game_active(void)
{
    if (!session_dir()) return 0;
    int fd = open(GAME_LOCK, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return 0;
    int busy = flock(fd, LOCK_EX | LOCK_NB) < 0 && errno == EWOULDBLOCK;
    close(fd);
    return busy;
}
#endif
