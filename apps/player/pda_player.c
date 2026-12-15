/*
 * Sharp Zaurus SL-C860 Audio Player (NetBSD 10.2): pda_player, the player of
 * card 4 (media_menu.sh). Sound goes to /dev/audio (WM8731 codec on the
 * SL-C860), which resamples it to the codec's rate.
 *
 *   MP3  minimp3, read in pieces of up to 64 KB: never the whole file (64 MB
 *        of RAM), an ID3v2 tag at the start (titles, a picture) is skipped.
 *   WAV  the RIFF chunks are walked: "fmt " and "data" are found wherever they
 *        are, others (LIST, bext, JUNK...) skipped, and only "data" is played.
 *        PCM 8/16/24/32-bit and 32-bit float, mono or stereo (more channels:
 *        the first two), made 16-bit here.
 *
 *   pda_player [-l playlist] [-s first] [file ...]   play (playlist: a path a line)
 *   pda_player --test                                a test tone
 *   pda_player --bench file.mp3                      MP3 decoding speed: minimp3
 *                                                    computes in floating point,
 *                                                    which the PXA255 emulates
 *
 * Keys while playing (on a terminal): Space pause, N or Right next, P or Left
 * previous, Q or Esc (Cancel) stop. pda_idle does not power off while it runs.
 */

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <strings.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <sys/fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/audioio.h>
#include <math.h>
#include "xmp.h"
#include "remote.h"
static int remote,resume_seconds;
static long long cursor,resume_offset;

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"

#define AUDIO_DEVICE "/dev/audio"
#define MP3_BUF      (64 * 1024)
#define MP3_REFILL   (16 * 1024)        /* less left than this: read more */
#define WAV_FRAMES   1024               /* frames per piece of a WAV file */

/* how a track ended */
enum { PLAY_END, PLAY_NEXT, PLAY_PREV, PLAY_STOP, PLAY_ERROR };

static int audio_fd = -1;
static int cur_rate, cur_channels;      /* the format /dev/audio is set to */
static struct termios tty_saved;
static int tty_raw;

/* the track shown on the status line */
static const char *track_name;
static int track_no, track_count, track_rate, last_shown;
static long long track_frames, frames_played;   /* track_frames 0: unknown */

static void tty_restore(void) {
    if (tty_raw) {
        tcsetattr(STDIN_FILENO, TCSANOW, &tty_saved);
        tty_raw = 0;
    }
}

static void on_signal(int sig) {
    tty_restore();
    if (audio_fd >= 0)
        ioctl(audio_fd, AUDIO_FLUSH);
    _exit(128 + sig);
}

/* keys one at a time, unechoed, without waiting */
static void tty_setup(void) {
    struct termios t;

    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &tty_saved) == -1)
        return;
    t = tty_saved;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &t) == -1)
        return;
    tty_raw = 1;
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);
}

/* a key pressed: ' ', 'n', 'p', 'q', or 0 */
static int key(void) {
    unsigned char c[8];
    ssize_t n;

    if (remote) {
        n=read(STDIN_FILENO,c,1);
        return n==1?c[0]:n==0?'q':0;
    }
    if (!tty_raw || (n = read(STDIN_FILENO, c, sizeof(c))) <= 0)
        return 0;
    if (c[0] == 0x1b) {                 /* Esc, or an arrow: ESC [ C */
        if (n == 1) {
            struct pollfd p = { STDIN_FILENO, POLLIN, 0 };
            ssize_t m;
            if (poll(&p, 1, 30) <= 0 || (m = read(STDIN_FILENO, c + 1, sizeof(c) - 1)) <= 0)
                return 'q';
            n += m;
        }
        if (n >= 3 && (c[1] == '[' || c[1] == 'O'))
            return c[2] == 'C' ? 'n' : c[2] == 'D' ? 'p' : 0;
        return 0;
    }
    switch (c[0]) {
    case ' ':           return ' ';
    case 'n': case 'N': return 'n';
    case 'p': case 'P': return 'p';
    case 'q': case 'Q': return 'q';
    }
    return 0;
}

static void show_line(int paused) {
    int sec = track_rate > 0 ? (int)(frames_played / track_rate) : 0;

    if (!paused && sec == last_shown)
        return;
    last_shown = sec;
    if (remote) {
        Playback state={cursor,sec,track_rate?(int)(track_frames/track_rate):0,paused};
        if (write(STDOUT_FILENO,&state,sizeof(state))<0 && errno==EPIPE) _exit(0);
        return;
    }
    printf("\r[%d/%d] %.44s  %d:%02d", track_no, track_count, track_name, sec / 60, sec % 60);
    if (track_frames > 0 && track_rate > 0) {
        int total = (int)(track_frames / track_rate);
        printf(" / %d:%02d", total / 60, total % 60);
    }
    printf(paused ? "  paused " : "         ");
    fflush(stdout);
}

/* Space: paused until the next key, which is returned if it is not Space */
static int pause_play(void) {
    struct pollfd p = { STDIN_FILENO, POLLIN, 0 };
    audio_info_t info;
    int k;

    AUDIO_INITINFO(&info);
    info.play.pause = 1;
    ioctl(audio_fd, AUDIO_SETINFO, &info);
    show_line(1);
    do {
        if (poll(&p, 1, -1) > 0 && (p.revents & (POLLHUP | POLLERR)))
            k = 'q';                    /* the terminal is gone */
        else
            k = key();
    } while (k == 0);
    AUDIO_INITINFO(&info);
    info.play.pause = 0;
    ioctl(audio_fd, AUDIO_SETINFO, &info);
    last_shown = -1;
    return k == ' ' ? 0 : k;
}

/* the keys, after each piece of sound: PLAY_NEXT/PREV/STOP, or -1 to go on */
static int control(void) {
    int k = key();

    if (k == ' ')
        k = pause_play();
    switch (k) {
    case 'n': return PLAY_NEXT;
    case 'p': return PLAY_PREV;
    case 'q': return PLAY_STOP;
    }
    return -1;
}

static int set_format(int rate, int channels) {
    audio_info_t info;

    if (rate == cur_rate && channels == cur_channels)
        return 0;
    ioctl(audio_fd, AUDIO_DRAIN);       /* the last track's end at its own rate */
    AUDIO_INITINFO(&info);
    info.play.sample_rate = rate;
    info.play.channels = channels;
    info.play.precision = 16;
    info.play.encoding = AUDIO_ENCODING_SLINEAR_LE;
    if (ioctl(audio_fd, AUDIO_SETINFO, &info) == -1) {
        fprintf(stderr, "\npda_player: %d Hz, %d channel(s): %s\n", rate, channels, strerror(errno));
        return -1;
    }
    cur_rate = rate;
    cur_channels = channels;
    return 0;
}

/* 16-bit frames of cur_channels to the codec */
static int put(const int16_t *pcm, int frames) {
    const char *p = (const char *)pcm;
    size_t len = (size_t)frames * cur_channels * sizeof(int16_t);

    while (len > 0) {
        ssize_t n = write(audio_fd, p, len);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            fprintf(stderr, "\npda_player: %s: %s\n", AUDIO_DEVICE, strerror(errno));
            return -1;
        }
        p += n;
        len -= (size_t)n;
    }
    frames_played += frames;
    show_line(0);
    return 0;
}

/* Synthetic retro beep sequence for testing the sound hardware */
static int play_test_tone(void) {
    int rate = 44100, n = rate / 4;     /* 250 ms per tone */
    int freqs[] = { 440, 554, 659, 880, 1108, 1318, 1760 }; /* A major arpeggio */
    int16_t *buf = malloc((size_t)n * 2 * sizeof(int16_t));

    if (buf == NULL || set_format(rate, 2) == -1)
        return PLAY_ERROR;
    track_name = "test tone";
    track_rate = rate;
    track_frames = (long long)n * (sizeof(freqs) / sizeof(freqs[0]));
    for (size_t f = 0; f < sizeof(freqs) / sizeof(freqs[0]); f++) {
        int half = rate / freqs[f] / 2;
        for (int i = 0; i < n; i++)     /* square wave */
            buf[2 * i] = buf[2 * i + 1] = (i / half) % 2 ? -8000 : 8000;
        if (put(buf, n) == -1) {
            free(buf);
            return PLAY_ERROR;
        }
    }
    free(buf);
    return PLAY_END;
}

static uint16_t le16(const uint8_t *b) { return (uint16_t)(b[0] | b[1] << 8); }
static uint32_t le32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

/* one sample of a WAV file as 16 bits */
static int16_t wav_sample(const uint8_t *s, int format, int bits) {
    if (format == 3) {                  /* IEEE float */
        float x;
        memcpy(&x, s, sizeof(x));
        x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x;
        return (int16_t)(x * 32767.0f);
    }
    switch (bits) {
    case 8:  return (int16_t)((s[0] - 128) << 8);   /* unsigned */
    case 16: return (int16_t)le16(s);
    case 24: return (int16_t)le16(s + 1);           /* the top 16 bits */
    default: return (int16_t)le16(s + 2);
    }
}

static int wav_error(FILE *f, const char *path, const char *why) {
    fclose(f);
    fprintf(stderr, "\npda_player: %s: %s\n", path, why);
    return PLAY_ERROR;
}

static int play_wav(const char *path) {
    uint8_t head[12], chunk[8], fmt[40], raw[WAV_FRAMES * 8 * 4];
    int16_t pcm[WAV_FRAMES * 2];
    int format = 0, channels = 0, rate = 0, bits = 0, have_fmt = 0, out, bpf, r;
    uint32_t size, n;
    long long left;
    FILE *f = fopen(path, "rb");

    if (f == NULL) {
        fprintf(stderr, "\npda_player: %s: %s\n", path, strerror(errno));
        return PLAY_ERROR;
    }
    if (fread(head, 1, 12, f) != 12 || memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0)
        return wav_error(f, path, "not a WAV file");

    /* the chunks up to "data": the format in "fmt ", the rest skipped */
    for (;;) {
        if (fread(chunk, 1, 8, f) != 8)
            return wav_error(f, path, "no sound in it (no data chunk)");
        size = le32(chunk + 4);
        if (memcmp(chunk, "data", 4) == 0)
            break;
        n = 0;
        if (memcmp(chunk, "fmt ", 4) == 0) {
            n = size < sizeof(fmt) ? size : sizeof(fmt);
            if (n < 16 || fread(fmt, 1, n, f) != n)
                return wav_error(f, path, "damaged format chunk");
            format = le16(fmt);
            channels = le16(fmt + 2);
            rate = (int)le32(fmt + 4);
            bits = le16(fmt + 14);
            if (format == 0xfffe && n >= 26) /* WAVE_FORMAT_EXTENSIBLE: its sub-format */
                format = le16(fmt + 24);
            have_fmt = 1;
        }
        /* chunks are padded to an even size */
        if (fseeko(f, (off_t)(size - n) + (size & 1), SEEK_CUR) == -1)
            return wav_error(f, path, "damaged file");
    }
    if (!have_fmt)
        return wav_error(f, path, "no format chunk");
    if (!((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) ||
          (format == 3 && bits == 32)) || channels < 1 || channels > 8 || rate < 4000 || rate > 192000) {
        char why[96];
        snprintf(why, sizeof(why), "unsupported format %#x, %d-bit, %d channel(s), %d Hz",
                 format, bits, channels, rate);
        return wav_error(f, path, why);
    }
    out = channels > 2 ? 2 : channels;
    bpf = channels * bits / 8;
    /* the size is 0 or ~0 in a WAV written while recording: up to the end */
    left = size == 0 || size == 0xffffffff ? -1 : (long long)(size / (uint32_t)bpf);
    track_frames = left > 0 ? left : 0;
    track_rate = rate;
    if (set_format(rate, out) == -1) {
        fclose(f);
        return PLAY_ERROR;
    }
    if (resume_offset>0 && resume_offset<left &&
        fseeko(f,resume_offset*bpf,SEEK_CUR)==0) {
        left-=resume_offset;
        frames_played=resume_offset;
    }
    while (left != 0) {
        size_t want = left > 0 && left < WAV_FRAMES ? (size_t)left : WAV_FRAMES;
        size_t got = fread(raw, (size_t)bpf, want, f);
        if (got == 0)
            break;
        for (size_t i = 0; i < got; i++)
            for (int c = 0; c < out; c++)
                pcm[i * out + c] = wav_sample(raw + i * bpf + c * (bits / 8), format, bits);
        cursor=frames_played+got;
        if (put(pcm, (int)got) == -1) {
            fclose(f);
            return PLAY_ERROR;
        }
        if (left > 0)
            left -= (long long)got;
        if ((r = control()) >= 0) {
            fclose(f);
            return r;
        }
    }
    fclose(f);
    return PLAY_END;
}

/* decoded and played, or only decoded (bench: *bench_frames counts them) */
static int play_mp3(const char *path, long long *bench_frames) {
    static uint8_t buf[MP3_BUF];
    static mp3dec_t dec;
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t info;
    size_t pos = 0, end, n;
    int eof = 0, more = 0, samples, r;
    FILE *f = fopen(path, "rb");

    if (f == NULL) {
        fprintf(stderr, "\npda_player: %s: %s\n", path, strerror(errno));
        return PLAY_ERROR;
    }
    /* an ID3v2 tag at the start is skipped rather than searched for frames */
    end = fread(buf, 1, 10, f);
    if (end == 10 && memcmp(buf, "ID3", 3) == 0) {
        off_t tag = 10 + ((buf[6] & 0x7f) << 21 | (buf[7] & 0x7f) << 14 |
                          (buf[8] & 0x7f) << 7 | (buf[9] & 0x7f)) + (buf[5] & 0x10 ? 10 : 0);
        if (fseeko(f, tag, SEEK_SET) == -1) {
            fclose(f);
            fprintf(stderr, "\npda_player: %s: damaged ID3 tag\n", path);
            return PLAY_ERROR;
        }
        end = 0;
    }
    if (resume_offset>0 && fseeko(f,resume_offset,SEEK_SET)==0) end=0;
    mp3dec_init(&dec);
    track_frames = 0;
    for (;;) {
        if (!eof && (more || end - pos < MP3_REFILL)) {
            memmove(buf, buf + pos, end - pos);
            end -= pos;
            pos = 0;
            n = fread(buf + end, 1, sizeof(buf) - end, f);
            end += n;
            eof = n == 0;
            more = 0;
        }
        if (pos >= end)
            break;
        samples = mp3dec_decode_frame(&dec, buf + pos, (int)(end - pos), pcm, &info);
        if (info.frame_bytes == 0) {    /* the rest of a frame is not read yet */
            if (eof)
                break;
            more = 1;
            continue;
        }
        pos += (size_t)info.frame_bytes;
        if (samples <= 0)               /* skipped: not sound */
            continue;
        if (bench_frames != NULL) {
            *bench_frames += samples;
            track_rate = info.hz;
            continue;
        }
        if (info.hz != cur_rate || info.channels != cur_channels) {
            track_rate = info.hz;
            if (set_format(info.hz, info.channels) == -1) {
                fclose(f);
                return PLAY_ERROR;
            }
        }
        if (!frames_played && resume_seconds) frames_played=(long long)resume_seconds*track_rate;
        if (remote) cursor=ftello(f)-(end-pos);
        if (put(pcm, samples) == -1) {
            fclose(f);
            return PLAY_ERROR;
        }
        if ((r = control()) >= 0) {
            fclose(f);
            return r;
        }
    }
    fclose(f);
    return PLAY_END;
}

static int play_module(const char *path) {
    xmp_context ctx=xmp_create_context();
    int r=PLAY_ERROR;
    if (!ctx) return r;
    if (xmp_load_module(ctx,path)==0) {
        track_rate=22050;
        if (set_format(track_rate,1)==0 && !xmp_start_player(ctx,track_rate,XMP_FORMAT_MONO)) {
            xmp_set_player(ctx,XMP_PLAYER_INTERP,XMP_INTERP_NEAREST);
            if (resume_seconds) xmp_seek_time(ctx,resume_seconds*1000);
            for (;;) {
                struct xmp_frame_info info;
                int result=xmp_play_frame(ctx);
                if (result) { r=result==-XMP_END?PLAY_END:PLAY_ERROR; break; }
                xmp_get_frame_info(ctx,&info);
                if (info.loop_count) { r=PLAY_END; break; }
                cursor=info.time;
                track_frames=(long long)info.total_time*track_rate/1000;
                frames_played=cursor*track_rate/1000;
                if (put(info.buffer,info.buffer_size/2)<0) { r=PLAY_ERROR; break; }
                if ((r=control())>=0) break;
            }
            xmp_end_player(ctx);
        }
        xmp_release_module(ctx);
    }
    xmp_free_context(ctx);
    return r;
}

static int module(const char *path) {
    const char *p=strrchr(path,'.');
    return p && (!strcasecmp(p,".mod") || !strcasecmp(p,".xm") ||
                 !strcasecmp(p,".it") || !strcasecmp(p,".s3m"));
}

static int is_mp3(const char *path) {
    const char *ext = strrchr(path, '.');
    return ext != NULL && strcasecmp(ext, ".mp3") == 0;
}

/* --bench: how fast MP3 decodes here (needs > 1x to play) */
static int bench(const char *path) {
    long long frames = 0;
    clock_t start = clock();
    double cpu, sound;

    track_rate = 0;
    if (play_mp3(path, &frames) == PLAY_ERROR)
        return 1;
    cpu = (double)(clock() - start) / CLOCKS_PER_SEC;
    sound = track_rate > 0 ? (double)frames / track_rate : 0;
    printf("%s: %.1f s of sound decoded in %.1f s of CPU: %.2fx real time\n",
           path, sound, cpu, cpu > 0 ? sound / cpu : 0);
    return 0;
}

/* the paths of a playlist file, one a line, added to *files */
static int read_list(const char *list, char ***files, int *nfiles) {
    FILE *f = fopen(list, "r");
    char line[1024];

    if (f == NULL) {
        fprintf(stderr, "pda_player: %s: %s\n", list, strerror(errno));
        return -1;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0')
            continue;
        if ((*files = realloc(*files, (size_t)(*nfiles + 1) * sizeof(**files))) == NULL ||
            ((*files)[*nfiles] = strdup(line)) == NULL) {
            fclose(f);
            return -1;
        }
        (*nfiles)++;
    }
    fclose(f);
    return 0;
}

static void usage(void) {
    printf("Sharp Zaurus Audio Player (NetBSD 10.2): MP3 and WAV\n");
    printf("Usage: pda_player [-l playlist] [-s first] [file ...]\n");
    printf("       pda_player --test | --bench file.mp3\n");
    printf("Keys: Space pause, N/Right next, P/Left previous, Q/Esc stop\n");
}

int main(int argc, char **argv) {
    char **files = NULL;
    int nfiles = 0, first = 1, test = 0, errors = 0, i, r;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--test") == 0 || strcmp(argv[i], "-t") == 0) {
            test = 1;
        } else if (!strcmp(argv[i],"--remote") && i+2<argc) {
            remote=1;
            resume_offset=strtoll(argv[++i],NULL,10);
            resume_seconds=atoi(argv[++i]);
            if (resume_seconds<0 || resume_seconds>2000000) return 1;
            fcntl(STDIN_FILENO,F_SETFL,O_NONBLOCK);
            fcntl(STDOUT_FILENO,F_SETFL,O_NONBLOCK);
        } else if (strcmp(argv[i], "--bench") == 0 && i + 1 < argc) {
            return bench(argv[i + 1]);
        } else if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
            if (read_list(argv[++i], &files, &nfiles) == -1)
                return 1;
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            first = atoi(argv[++i]);
        } else if (argv[i][0] == '-') {
            usage();
            return 1;
        } else {
            if ((files = realloc(files, (size_t)(nfiles + 1) * sizeof(*files))) == NULL)
                return 1;
            files[nfiles++] = argv[i];
        }
    }
    if (!test && nfiles == 0) {
        usage();
        return 0;
    }
    if (first < 1 || first > nfiles)
        first = 1;

    audio_fd = open(AUDIO_DEVICE, O_WRONLY);
    if (audio_fd < 0 && (audio_fd = open("/dev/sound0", O_WRONLY)) < 0) {
        fprintf(stderr, "pda_player: cannot open %s or /dev/sound0: %s\n", AUDIO_DEVICE, strerror(errno));
        return 1;
    }
    tty_setup();

    if (test) {
        track_no = track_count = 1;
        errors = play_test_tone() == PLAY_ERROR;
        if (!remote) printf("\n");
    }
    for (i = first - 1; i < nfiles; ) {
        const char *slash = strrchr(files[i], '/');

        track_name = slash != NULL ? slash + 1 : files[i];
        track_no = i + 1;
        track_count = nfiles;
        track_rate = 0;
        track_frames = frames_played = 0;
        last_shown = -1;
        r = module(files[i]) ? play_module(files[i]) : is_mp3(files[i]) ? play_mp3(files[i], NULL) : play_wav(files[i]);
        if (!remote) printf("\n");
        if (r != PLAY_END && r != PLAY_ERROR)
            ioctl(audio_fd, AUDIO_FLUSH);   /* stop what is queued now */
        if (r == PLAY_ERROR)
            errors++;
        if (r == PLAY_STOP)
            break;
        i = r == PLAY_PREV ? (i > 0 ? i - 1 : 0) : i + 1;
    }
    tty_restore();
    close(audio_fd);                    /* waits for the queued sound */
    return errors ? 1 : 0;
}
