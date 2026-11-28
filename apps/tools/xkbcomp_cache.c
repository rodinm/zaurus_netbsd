/*
 * xkbcomp_cache — xkbcomp with a cache for the X server, installed as
 * /usr/X11R7/bin/xkbcomp (the compiler itself is xkbcomp.real); see
 * scripts/02_create_image.sh.
 *
 * The X server runs xkbcomp for each keyboard at every start (4-5 s on the
 * SL-C860): the keymap description on stdin ("-xkm -"), the compiled .xkm
 * named last. The result depends only on the arguments and the description,
 * so it is kept in /var/db/xkb/cache under their hash and copied from there
 * the next time (the cache is cleared by updates of /usr/X11R7,
 * exchange_update). Any other use goes straight to xkbcomp.real.
 *
 * A program rather than the shell script it replaces, which started six more
 * (mkdir, cat, cksum, cat, cp, rm) for each keyboard.
 */

#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define REAL  "/usr/X11R7/bin/xkbcomp.real"
#define CACHE "/var/db/xkb/cache"

static uint64_t fnv1a(uint64_t h, const void *p, size_t n) {
    const unsigned char *c = p;

    while (n--) {
        h ^= *c++;
        h *= 0x100000001b3ULL;
    }
    return h;
}

/* 0 if all of from was copied to to */
static int copy(const char *from, const char *to) {
    char buf[8192];
    ssize_t n;
    int in, out, err = 0;

    if ((in = open(from, O_RDONLY)) < 0)
        return -1;
    if ((out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
        close(in);
        return -1;
    }
    while ((n = read(in, buf, sizeof(buf))) > 0)
        if (write(out, buf, (size_t)n) != n) {
            err = -1;
            break;
        }
    if (n < 0)
        err = -1;
    close(in);
    if (close(out) != 0)
        err = -1;
    return err;
}

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[argc - 1] : "";
    size_t olen = strlen(out), cap = 4096, len = 0;
    char key[sizeof(CACHE) + 32], tmp[sizeof(key) + 16], *desc;
    uint64_t h = 0xcbf29ce484222325ULL;
    int server = 0, p[2], status;
    struct stat st;
    ssize_t n;
    pid_t pid;

    for (int i = 1; i + 2 < argc; i++)
        if (strcmp(argv[i], "-xkm") == 0 && strcmp(argv[i + 1], "-") == 0)
            server = 1;
    if (!server || olen < 4 || strcmp(out + olen - 4, ".xkm") != 0) {
        execv(REAL, argv);
        perror(REAL);
        return 1;
    }

    if ((desc = malloc(cap)) == NULL)
        return 1;
    while ((n = read(STDIN_FILENO, desc + len, cap - len)) > 0)
        if ((len += (size_t)n) == cap && (desc = realloc(desc, cap *= 2)) == NULL)
            return 1;

    /* the arguments but the output, then the description */
    for (int i = 1; i < argc - 1; i++)
        h = fnv1a(h, argv[i], strlen(argv[i]) + 1);
    h = fnv1a(h, desc, len);
    snprintf(key, sizeof(key), CACHE "/%016llx.xkm", (unsigned long long)h);
    if (stat(key, &st) == 0 && st.st_size > 0 && copy(key, out) == 0)
        return 0;

    /* not there: compile, the description through a pipe */
    signal(SIGPIPE, SIG_IGN);
    if (pipe(p) == -1 || (pid = fork()) == -1) {
        perror("xkbcomp");
        return 1;
    }
    if (pid == 0) {
        dup2(p[0], STDIN_FILENO);
        close(p[0]);
        close(p[1]);
        execv(REAL, argv);
        perror(REAL);
        _exit(127);
    }
    close(p[0]);
    for (size_t done = 0; done < len && (n = write(p[1], desc + done, len - done)) > 0; )
        done += (size_t)n;
    close(p[1]);
    while (waitpid(pid, &status, 0) == -1)
        ;
    if (!WIFEXITED(status))
        return 1;
    if (WEXITSTATUS(status) == 0 && stat(out, &st) == 0 && st.st_size > 0) {
        mkdir("/var/db/xkb", 0755);
        mkdir(CACHE, 0755);
        snprintf(tmp, sizeof(tmp), "%s.%d", key, (int)getpid());
        if (copy(out, tmp) == 0)
            rename(tmp, key);
        else
            unlink(tmp);
    }
    return WEXITSTATUS(status);
}
