#ifndef MEDIA_REMOTE_H
#define MEDIA_REMOTE_H
/* One atomic pipe write per second. MP3 positions are byte offsets, WAV
 * positions are frames, module positions are milliseconds. */
typedef struct {
    long long offset;
    int seconds, total, paused;
} Playback;
#endif
