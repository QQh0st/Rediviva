#include "bgm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#endif
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* The menu track is about 80 seconds. Stop a much longer file here. */
#define BGM_MAX_SECONDS 180

/* minimp3 does not trim gapless MP3s. Its filterbank delay was measured
   on this copy of the decoder: the audible PCM starts 529 samples after
   the encoder delay (the ISO layer III delay of 528, plus one sample,
   which is also what lines this decoder up with a gapless decode).
   The LAME tag does not include that 529. Because the stream is shifted
   later by the same amount, the tag's padding overstates the trailing
   discard by 529: those samples are the real ending, not padding. */
#define BGM_DECODER_DELAY 529

typedef struct GapTag {
    int present;
    int delay;
    int padding;
    int frame_samples;
} GapTag;

static int layer3_header(const uint8_t *h, int len)
{
    int ver;
    int layer;
    int br;
    int sr;
    if (len < 4)
        return 0;
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0)
        return 0;
    ver = (h[1] >> 3) & 3;
    layer = (h[1] >> 1) & 3;
    br = (h[2] >> 4) & 0xF;
    sr = (h[2] >> 2) & 3;
    /* Layer III only. MPEG version code 1 is reserved, and so are bitrate
       index 0 and 15 and sample-rate index 3. */
    if (ver == 1 || layer != 1 || br == 0 || br == 0xF || sr == 3)
        return 0;
    return 1;
}

static int layer3_samples(const uint8_t *h)
{
    int ver = (h[1] >> 3) & 3;
    /* MPEG1 layer III is 1152 samples per channel. MPEG2 and 2.5 are 576. */
    return ver == 3 ? 1152 : 576;
}

static int layer3_kbps(const uint8_t *h)
{
    static const int mpeg1[16] = {
        0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0
    };
    static const int mpeg2[16] = {
        0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0
    };
    int idx = (h[2] >> 4) & 0xF;
    int ver = (h[1] >> 3) & 3;
    return ver == 3 ? mpeg1[idx] : mpeg2[idx];
}

static int layer3_hz(const uint8_t *h)
{
    static const int base[4] = { 44100, 48000, 32000, 0 };
    int idx = (h[2] >> 2) & 3;
    int ver = (h[1] >> 3) & 3;
    int hz = base[idx];
    if (hz <= 0 || ver == 1)
        return 0;
    if (ver == 2)
        return hz / 2;
    if (ver == 0)
        return hz / 4;
    return hz;
}

static int layer3_frame_bytes(const uint8_t *h)
{
    int kbps = layer3_kbps(h);
    int hz = layer3_hz(h);
    int pad = (h[2] & 0x02) ? 1 : 0;
    if (kbps <= 0 || hz <= 0)
        return 0;
    return layer3_samples(h) * kbps * 125 / hz + pad;
}

static int side_info_bytes(const uint8_t *h)
{
    int ver = (h[1] >> 3) & 3;
    int mono = ((h[3] >> 6) & 3) == 3;
    if (ver == 3)
        return mono ? 17 : 32;
    return mono ? 9 : 17;
}

static int lame_encoder_name(const uint8_t *s)
{
    /* These encoders write delay and padding at the same place in the tag.
       "Lavc" is what encodes the shipped menu track. */
    if (memcmp(s, "LAME", 4) == 0 || memcmp(s, "Lavc", 4) == 0 ||
        memcmp(s, "Lavf", 4) == 0 || memcmp(s, "GoGo", 4) == 0)
        return 1;
    return 0;
}

static size_t id3v2_bytes(const uint8_t *data, size_t len)
{
    size_t size;
    if (len < 10 || data[0] != 'I' || data[1] != 'D' || data[2] != '3')
        return 0;
    /* Sync-safe size, not including the 10 byte header. */
    size = ((size_t)(data[6] & 0x7F) << 21) | ((size_t)(data[7] & 0x7F) << 14) |
           ((size_t)(data[8] & 0x7F) << 7) | (size_t)(data[9] & 0x7F);
    size += 10;
    if (data[5] & 0x10)
        size += 10; /* footer */
    if (size > len)
        return 0;
    return size;
}

/* The first frame of a LAME file is the Xing or Info header. minimp3 still
   turns that frame into a full frame of PCM, and the tag's frame count does
   not include it, so those samples sit in front of the encoder delay. */
static GapTag find_gapless(const uint8_t *data, size_t len)
{
    GapTag tag;
    size_t i;
    size_t start;
    memset(&tag, 0, sizeof(tag));
    start = id3v2_bytes(data, len);
    for (i = start; i + 4 < len; i++) {
        int frame_bytes;
        int xing;
        int crc;
        uint32_t flags;
        const uint8_t *p;
        const uint8_t *end;
        const uint8_t *lame;
        if (!layer3_header(data + i, (int)(len - i)))
            continue;
        frame_bytes = layer3_frame_bytes(data + i);
        if (frame_bytes < 4 || i + (size_t)frame_bytes > len)
            continue;
        /* Reject a sync that happens to appear in the middle of other data. */
        if (i + (size_t)frame_bytes + 4 <= len &&
            !layer3_header(data + i + frame_bytes, (int)(len - (i + (size_t)frame_bytes))))
            continue;
        crc = (data[i + 1] & 0x01) == 0;
        xing = 4 + (crc ? 2 : 0) + side_info_bytes(data + i);
        if (i + (size_t)xing + 8 > i + (size_t)frame_bytes)
            break;
        p = data + i + xing;
        if (memcmp(p, "Xing", 4) != 0 && memcmp(p, "Info", 4) != 0)
            break;
        flags = ((uint32_t)p[4] << 24) | ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
        p += 8;
        end = data + i + frame_bytes;
        if ((flags & 0x01) && p + 4 <= end)
            p += 4; /* frame count */
        if ((flags & 0x02) && p + 4 <= end)
            p += 4; /* byte count */
        if ((flags & 0x04) && p + 100 <= end)
            p += 100; /* seek table */
        if ((flags & 0x08) && p + 4 <= end)
            p += 4; /* quality */
        if (p + 24 > end)
            break;
        lame = p;
        if (!lame_encoder_name(lame))
            break;
        /* 12 bits of encoder delay, then 12 bits of padding. */
        tag.delay = (lame[21] << 4) | (lame[22] >> 4);
        tag.padding = ((lame[22] & 0x0F) << 8) | lame[23];
        tag.frame_samples = layer3_samples(data + i);
        /* A zero delay is an empty tag, not a request to trim. Padding has
           to cover the decoder delay or the tail math does not apply. */
        if (tag.delay > 0 && tag.padding >= BGM_DECODER_DELAY && tag.frame_samples > 0)
            tag.present = 1;
        break;
    }
    return tag;
}

static size_t trim_gapless(int16_t *pcm, size_t samples, int channels, GapTag tag)
{
    int start;
    int end;
    size_t frames;
    size_t keep;
    if (!tag.present || channels <= 0)
        return samples;
    /* Header frame, then the encoder's leading samples, then this
       decoder's own delay. The trailing cut gives the decoder delay back. */
    start = tag.frame_samples + tag.delay + BGM_DECODER_DELAY;
    end = tag.padding - BGM_DECODER_DELAY;
    frames = samples / (size_t)channels;
    if (start < 0 || end < 0 || (size_t)start + (size_t)end >= frames)
        return samples;
    keep = frames - (size_t)start - (size_t)end;
    memmove(pcm, pcm + (size_t)start * (size_t)channels,
            keep * (size_t)channels * sizeof(int16_t));
    return keep * (size_t)channels;
}

int bgm_decode_native(const char *path, BgmPcm *out)
{
    FILE *file;
    long length;
    uint8_t *data;
    size_t got;
    mp3dec_t dec;
    mp3dec_frame_info_t info;
    int offset = 0;
    int16_t *pcm = NULL;
    size_t pcm_samples = 0;
    size_t pcm_cap = 0;
    int hz = 0;
    int channels = 0;
    int first_samples = -1;
    GapTag gap;
    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (!path)
        return -1;
    file = fopen(path, "rb");
    if (!file)
        return -1;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) <= 0 ||
        length > 16L * 1024L * 1024L || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return -1;
    }
    data = malloc((size_t)length);
    if (!data) {
        fclose(file);
        return -1;
    }
    got = fread(data, 1, (size_t)length, file);
    fclose(file);
    if (got == 0) {
        free(data);
        return -1;
    }
    gap = find_gapless(data, got);
    mp3dec_init(&dec);
    memset(&info, 0, sizeof(info));
    while (offset < (int)got) {
        int16_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
        int samples;
        int remain = (int)got - offset;
        size_t need;
        if (remain <= 0)
            break;
        samples = mp3dec_decode_frame(&dec, data + offset, remain, frame, &info);
        if (info.frame_bytes <= 0)
            break;
        offset += info.frame_bytes;
        if (samples <= 0 || info.channels <= 0 || info.hz <= 0)
            continue;
        if (!hz) {
            hz = info.hz;
            channels = info.channels;
        }
        if (info.hz != hz || info.channels != channels)
            continue;
        if (first_samples < 0)
            first_samples = samples;
        need = (size_t)samples * (size_t)channels;
        if (pcm_samples + need > pcm_cap) {
            size_t cap = pcm_cap ? pcm_cap * 2 : 65536;
            int16_t *grown;
            while (cap < pcm_samples + need)
                cap *= 2;
            grown = realloc(pcm, cap * sizeof(int16_t));
            if (!grown)
                break;
            pcm = grown;
            pcm_cap = cap;
        }
        memcpy(pcm + pcm_samples, frame, need * sizeof(int16_t));
        pcm_samples += need;
        if (pcm_samples / (size_t)channels / (size_t)hz >= (size_t)BGM_MAX_SECONDS)
            break;
    }
    /* Trim only when the whole file was decoded. A file that hit the
       length cap does not end on the padding the tag describes. The
       header frame also has to come out as one full frame of PCM; that
       is what the skip below assumes. */
    if (pcm && gap.present && offset >= (int)got && first_samples == gap.frame_samples) {
        size_t trimmed = trim_gapless(pcm, pcm_samples, channels, gap);
        if (trimmed != pcm_samples) {
            pcm_samples = trimmed;
            out->gapless = 1;
            out->delay = gap.delay;
            out->padding = gap.padding;
        }
    }
    free(data);
    if (!pcm || hz <= 0 || channels <= 0 || pcm_samples == 0) {
        free(pcm);
        return -1;
    }
    out->samples = pcm;
    out->frames = (int)(pcm_samples / (size_t)channels);
    out->channels = channels;
    out->rate = hz;
    return 0;
}

int16_t *bgm_resample_loop(const int16_t *src, int src_frames, int channels, int hz, int *frames_out)
{
    int dst_frames;
    int whole;
    int16_t *dst;
    int i;
    if (!src || src_frames <= 0 || channels <= 0 || hz <= 0 || !frames_out)
        return NULL;
    *frames_out = 0;
    dst_frames = (int)((long long)src_frames * BGM_RATE / hz);
    whole = 1;
    if (dst_frames > BGM_RATE * BGM_MAX_SECONDS) {
        /* Keep the pitch and stop. This cut is not the musical loop point. */
        dst_frames = BGM_RATE * BGM_MAX_SECONDS;
        whole = 0;
    }
    if (dst_frames <= 0)
        return NULL;
    dst = malloc((size_t)dst_frames * BGM_CH * sizeof(int16_t));
    if (!dst)
        return NULL;
    for (i = 0; i < dst_frames; i++) {
        double pos;
        int i0;
        int i1;
        double frac;
        int c;
        if (whole)
            pos = (double)i * (double)src_frames / (double)dst_frames;
        else
            pos = (double)i * (double)hz / (double)BGM_RATE;
        i0 = (int)pos;
        if (i0 >= src_frames)
            i0 = src_frames - 1;
        if (i0 < 0)
            i0 = 0;
        i1 = i0 + 1;
        if (i1 >= src_frames)
            i1 = whole ? 0 : src_frames - 1;
        frac = pos - (double)i0;
        for (c = 0; c < BGM_CH; c++) {
            int sch = channels == 1 ? 0 : c;
            int s0;
            int s1;
            if (sch >= channels)
                sch = 0;
            s0 = src[i0 * channels + sch];
            s1 = src[i1 * channels + sch];
            dst[i * BGM_CH + c] = (int16_t)(s0 + (int)((double)(s1 - s0) * frac));
        }
    }
    *frames_out = dst_frames;
    return dst;
}

int16_t *bgm_decode_file(const char *path, int *frames_out)
{
    BgmPcm native;
    int16_t *play;
    if (!frames_out)
        return NULL;
    *frames_out = 0;
    if (bgm_decode_native(path, &native) != 0)
        return NULL;
    fprintf(stderr, "onion-launcher: menu sound decoded %d Hz %d ch\n", native.rate, native.channels);
    if (native.gapless) {
        fprintf(stderr, "onion-launcher: menu sound gapless delay %d padding %d\n",
                native.delay, native.padding);
    }
    play = bgm_resample_loop(native.samples, native.frames, native.channels, native.rate, frames_out);
    free(native.samples);
    return play;
}
