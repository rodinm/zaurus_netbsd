/*
 * pda_dev.h — the speaker volume (mixer outputs.speaker) and the backlight
 * brightness (wsdisplay), shared by pda_home and pda_settings; pda_idle uses
 * the kept brightness (static inline: a program may use only some of these).
 */
#ifndef PDA_DEV_H
#define PDA_DEV_H

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/audioio.h>
#include <dev/wscons/wsconsio.h>

/* The mixer control outputs.speaker: its index and channel count, or -1 */
static inline int mixer_speaker(int fd, int *nch) {
    mixer_devinfo_t mi, cls;

    for (mi.index = 0; ioctl(fd, AUDIO_MIXER_DEVINFO, &mi) == 0; mi.index++) {
        if (mi.type != AUDIO_MIXER_VALUE || strcmp(mi.label.name, AudioNspeaker) != 0)
            continue;
        cls.index = mi.mixer_class;
        if (ioctl(fd, AUDIO_MIXER_DEVINFO, &cls) == 0 && strcmp(cls.label.name, AudioCoutputs) == 0) {
            *nch = mi.un.v.num_channels;
            return mi.index;
        }
    }
    return -1;
}

/* the speaker volume 0..255, changed by delta first (0: only read); -1 without a mixer */
static inline int pda_volume(int delta) {
    mixer_ctrl_t ct;
    int fd, idx, nch, v = -1;

    if ((fd = open("/dev/mixer", O_RDWR)) < 0)
        return -1;
    if ((idx = mixer_speaker(fd, &nch)) >= 0) {
        memset(&ct, 0, sizeof(ct));
        ct.dev = idx;
        ct.type = AUDIO_MIXER_VALUE;
        ct.un.value.num_channels = nch;
        if (ioctl(fd, AUDIO_MIXER_READ, &ct) == 0) {
            v = ct.un.value.level[0] + delta;
            v = v < 0 ? 0 : v > 255 ? 255 : v;
            if (delta != 0) {
                for (int i = 0; i < nch; i++)
                    ct.un.value.level[i] = (u_char)v;
                if (ioctl(fd, AUDIO_MIXER_WRITE, &ct) != 0)
                    v = ct.un.value.level[0];
            }
        }
    }
    close(fd);
    return v;
}

/*
 * The brightness the user chose, kept across reboots: written when it is
 * changed here and by pda_idle (which notices Fn+3/Fn+4 too: when it dims the
 * screen and when X stops), set again by pda_idle when X starts.
 */
#define PDA_LIGHT_FILE "/var/db/pda_brightness"

/* the kept brightness, or -1 */
static inline int pda_light_saved(void) {
    char buf[16];
    ssize_t n;
    int fd;

    if ((fd = open(PDA_LIGHT_FILE, O_RDONLY)) < 0)
        return -1;
    n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0 || buf[0] < '0' || buf[0] > '9')
        return -1;
    buf[n] = '\0';
    return atoi(buf);
}

/* keep v (only if it differs: the CF card is not written needlessly) */
static inline void pda_light_save(int v) {
    char buf[16];
    int fd, n, ok;

    if (v < 0 || v == pda_light_saved())
        return;
    n = snprintf(buf, sizeof(buf), "%d\n", v);
    if ((fd = open(PDA_LIGHT_FILE ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
        return;
    ok = write(fd, buf, (size_t)n) == n;
    if (close(fd) == 0 && ok)
        (void)rename(PDA_LIGHT_FILE ".new", PDA_LIGHT_FILE);
    else
        (void)unlink(PDA_LIGHT_FILE ".new");
}

/* the backlight brightness, changed by delta steps first (0: only read; a
 * change is kept), and its range in *min, *max; -1 if unknown */
static inline int pda_light(int delta, int *min, int *max) {
    struct wsdisplay_param p;
    int fd, v = -1;

    if ((fd = open("/dev/ttyE0", O_RDWR)) < 0)
        return -1;
    memset(&p, 0, sizeof(p));
    p.param = WSDISPLAYIO_PARAM_BRIGHTNESS;
    if (ioctl(fd, WSDISPLAYIO_GETPARAM, &p) == 0) {
        if (delta != 0) {
            p.curval += delta;
            p.curval = p.curval < p.min ? p.min : p.curval > p.max ? p.max : p.curval;
            if (ioctl(fd, WSDISPLAYIO_SETPARAM, &p) == 0)
                pda_light_save(p.curval);
        }
        v = p.curval;
        *min = p.min;
        *max = p.max;
    }
    close(fd);
    return v;
}

#endif
