#ifndef ONION_BGM_H
#define ONION_BGM_H

#include <stdint.h>

/* The menu-sound device is opened at this rate and channel count. */
#define BGM_RATE 44100
#define BGM_CH 2

/* One decoded MP3 after the gapless trim, still at the file's own rate.
   samples is interleaved and malloc'd. frames is the per-channel count.
   gapless is 1 when a LAME/Xing tag was present and those samples were
   removed. delay and padding are the tag's own values, before this
   decoder's delay is applied. */
typedef struct BgmPcm {
    int16_t *samples;
    int frames;
    int channels;
    int rate;
    int gapless;
    int delay;
    int padding;
} BgmPcm;

/* Decode path. On success returns 0 and fills out. On failure returns -1
   and out->samples is NULL. */
int bgm_decode_native(const char *path, BgmPcm *out);

/* Resample to BGM_RATE stereo for a loop. The read position runs across
   the whole source and the sample past the end is the first sample, so
   playback can wrap without a new gap. Returns a malloc'd buffer of
   *frames_out stereo frames, or NULL. */
int16_t *bgm_resample_loop(const int16_t *src, int src_frames, int channels, int rate,
                           int *frames_out);

/* Decode, trim, and resample for the menu-sound callback. */
int16_t *bgm_decode_file(const char *path, int *frames_out);

#endif
