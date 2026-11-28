/*
 * i_sound_zaurus.c — Doom's sound on the Zaurus, in place of doomgeneric's
 * i_sound.c (whose only sound module needs SDL_mixer): the sound effects are
 * mixed here, one channel per s_sound.c channel, with stereo separation, and
 * written to /dev/audio at 11025 Hz (the rate of the IWAD's DMX lumps), 16-bit
 * stereo. No music yet: it needs an OPL synthesizer (later, if the PXA255 has
 * time to spare).
 *
 * The mixing runs in I_UpdateSound, once per displayed frame: AUDIO_WSEEK
 * tells what the kernel still holds, and the queue is topped up to twice the
 * time between frames (60..250 ms), so a slow frame does not leave the codec
 * without data and a fast one adds little delay. The same scheme as the NES
 * emulator (apps/nes/infones_zaurus.cpp).
 *
 * -nosound, -nosfx or DOOM_NOSOUND=1: silent. At exit a line goes to stderr.
 */

#include <sys/audioio.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "deh_str.h"
#include "doomtype.h"
#include "i_sound.h"
#include "m_argv.h"
#include "m_config.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"

/* config variables of i_sound.c (default.cfg keeps them) */
int snd_samplerate = 44100;
int snd_cachesize = 64 * 1024 * 1024;
int snd_maxslicetime_ms = 28;
char *snd_musiccmd = "";
int snd_musicdevice = SNDDEVICE_SB;
int snd_sfxdevice = SNDDEVICE_SB;
static int snd_sbport, snd_sbirq, snd_sbdma, snd_mport;

#define RATE      11025
#define CHANNELS  16                /* s_sound.c uses snd_channels (8) */
#define MAX_MS    250

struct channel {
    const uint8_t *data;            /* unsigned 8-bit samples, or NULL: idle */
    uint32_t end, pos, step;        /* 16.16 fixed point, in samples */
    int left, right;                /* 0..254 */
};

static struct channel s_chan[CHANNELS];
static int s_fd = -1;
static boolean s_prefix;
static struct timeval s_last;
static int s_frame_ms = 30;         /* time between I_UpdateSound calls, smoothed */
static unsigned long s_updates, s_dry;

static void sound_report(void)
{
    fprintf(stderr, "doom: sound %d Hz stereo, %lu updates, the queue ran dry %lu times\n",
            RATE, s_updates, s_dry);
}

void I_InitSound(boolean use_sfx_prefix)
{
    audio_info_t info;

    if (M_CheckParm("-nosound") > 0 || M_CheckParm("-nosfx") > 0 ||
        getenv("DOOM_NOSOUND") != NULL || snd_sfxdevice == SNDDEVICE_NONE)
        return;
    if ((s_fd = open("/dev/audio", O_WRONLY | O_NONBLOCK)) == -1) {
        perror("doom: /dev/audio");
        return;
    }
    AUDIO_INITINFO(&info);
    info.mode = AUMODE_PLAY_ALL;    /* play every sample, no real-time skipping */
    info.play.sample_rate = RATE;
    info.play.channels = 2;
    info.play.precision = 16;
    info.play.encoding = AUDIO_ENCODING_SLINEAR_LE;
    if (ioctl(s_fd, AUDIO_SETINFO, &info) == -1) {
        perror("doom: AUDIO_SETINFO");
        close(s_fd);
        s_fd = -1;
        return;
    }
    s_prefix = use_sfx_prefix;
    atexit(sound_report);
}

void I_ShutdownSound(void)
{
    if (s_fd >= 0)
        close(s_fd);
    s_fd = -1;
}

int I_GetSfxLumpNum(sfxinfo_t *sfx)
{
    char name[9];

    if (s_fd < 0)
        return 0;
    if (sfx->link != NULL)
        sfx = sfx->link;
    if (s_prefix)
        M_snprintf(name, sizeof(name), "ds%s", DEH_String(sfx->name));
    else
        M_StringCopy(name, DEH_String(sfx->name), sizeof(name));
    return W_CheckNumForName(name);         /* -1: not in this IWAD (shareware) */
}

static void set_params(struct channel *c, int vol, int sep)
{
    if (vol < 0) vol = 0;
    if (vol > 127) vol = 127;
    if (sep < 0) sep = 0;
    if (sep > 254) sep = 254;
    c->left = (254 - sep) * vol / 127;
    c->right = sep * vol / 127;
}

void I_UpdateSoundParams(int handle, int vol, int sep)
{
    if (handle >= 0 && handle < CHANNELS)
        set_params(&s_chan[handle], vol, sep);
}

/* DMX lump: format 3, rate, length; the first and last 16 samples are
 * padding (as Chocolate Doom plays them) */
int I_StartSound(sfxinfo_t *sfx, int channel, int vol, int sep)
{
    struct channel *c;
    const uint8_t *d;
    uint32_t n;
    int len, rate;

    if (s_fd < 0 || channel < 0 || channel >= CHANNELS || sfx->lumpnum < 0)
        return -1;
    c = &s_chan[channel];
    c->data = NULL;
    len = W_LumpLength(sfx->lumpnum);
    d = W_CacheLumpNum(sfx->lumpnum, PU_STATIC);
    if (len < 8 || d[0] != 3 || d[1] != 0)
        return -1;
    rate = d[2] | d[3] << 8;
    n = d[4] | d[5] << 8 | d[6] << 16 | (uint32_t)d[7] << 24;
    if (n > (uint32_t)len - 8 || n <= 48 || rate == 0)
        return -1;
    c->pos = 0;
    c->end = (n - 32) << 16;
    c->step = (uint32_t)(((uint64_t)rate << 16) / RATE);
    set_params(c, vol, sep);
    c->data = d + 8 + 16;
    return channel;
}

void I_StopSound(int handle)
{
    if (handle >= 0 && handle < CHANNELS)
        s_chan[handle].data = NULL;
}

boolean I_SoundIsPlaying(int handle)
{
    return handle >= 0 && handle < CHANNELS && s_chan[handle].data != NULL;
}

static void mix(int16_t *out, int frames)
{
    static int32_t acc[2 * RATE * MAX_MS / 1000];
    int i, k;

    memset(acc, 0, (size_t)frames * 2 * sizeof(acc[0]));
    for (k = 0; k < CHANNELS; k++) {
        struct channel *c = &s_chan[k];

        if (c->data == NULL)
            continue;
        for (i = 0; i < frames && c->pos < c->end; i++, c->pos += c->step) {
            int s = c->data[c->pos >> 16] - 128;
            acc[2 * i] += s * c->left;
            acc[2 * i + 1] += s * c->right;
        }
        if (c->pos >= c->end)
            c->data = NULL;
    }
    for (i = 0; i < 2 * frames; i++)
        out[i] = acc[i] > 32767 ? 32767 : acc[i] < -32768 ? -32768 : (int16_t)acc[i];
}

void I_UpdateSound(void)
{
    static int16_t buf[2 * RATE * MAX_MS / 1000];
    struct timeval now;
    u_long queued;
    int want, frames, ms;

    if (s_fd < 0)
        return;
    gettimeofday(&now, NULL);
    if (s_last.tv_sec != 0) {
        ms = (int)((now.tv_sec - s_last.tv_sec) * 1000 + (now.tv_usec - s_last.tv_usec) / 1000);
        if (ms > MAX_MS)
            ms = MAX_MS;
        s_frame_ms += (ms - s_frame_ms) / 4;
    }
    s_last = now;
    want = 2 * s_frame_ms;
    if (want < 60)
        want = 60;
    if (want > MAX_MS)
        want = MAX_MS;
    if (ioctl(s_fd, AUDIO_WSEEK, &queued) == -1)
        return;
    queued /= 4;                    /* bytes -> stereo 16-bit frames */
    if (queued == 0 && s_updates > 0)
        s_dry++;
    frames = want * RATE / 1000 - (int)queued;
    if (frames <= 0)
        return;
    mix(buf, frames);
    (void)write(s_fd, buf, (size_t)frames * 4);
    s_updates++;
}

void I_PrecacheSounds(sfxinfo_t *sounds, int num_sounds)
{
    (void)sounds;
    (void)num_sounds;
}

/* music: none yet */
void I_InitMusic(void) { }
void I_ShutdownMusic(void) { }
void I_SetMusicVolume(int volume) { (void)volume; }
void I_PauseSong(void) { }
void I_ResumeSong(void) { }
void *I_RegisterSong(void *data, int len) { (void)data; (void)len; return NULL; }
void I_UnRegisterSong(void *handle) { (void)handle; }
void I_PlaySong(void *handle, boolean looping) { (void)handle; (void)looping; }
void I_StopSong(void) { }
boolean I_MusicIsPlaying(void) { return false; }

void I_BindSoundVariables(void)
{
    M_BindVariable("snd_musicdevice",     &snd_musicdevice);
    M_BindVariable("snd_sfxdevice",       &snd_sfxdevice);
    M_BindVariable("snd_sbport",          &snd_sbport);
    M_BindVariable("snd_sbirq",           &snd_sbirq);
    M_BindVariable("snd_sbdma",           &snd_sbdma);
    M_BindVariable("snd_mport",           &snd_mport);
    M_BindVariable("snd_maxslicetime_ms", &snd_maxslicetime_ms);
    M_BindVariable("snd_musiccmd",        &snd_musiccmd);
    M_BindVariable("snd_samplerate",      &snd_samplerate);
    M_BindVariable("snd_cachesize",       &snd_cachesize);
}
