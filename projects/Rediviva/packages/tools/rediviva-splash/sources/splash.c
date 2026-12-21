/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Rediviva boot animator.
 *
 * Draws the static ground and rock field, then plays the 96-frame Lewisia
 * rediviva bloom at 12 frames per second. The boot script starts this
 * process and does not wait for it. The picture is read from the system
 * image (the initramfs only carries this binary) and kept in memory so
 * switch_root can drop the initramfs out from under us.
 *
 * Pixels land in the visible framebuffer mapping. This program does not
 * call FBIOPAN_DISPLAY or FBIOPUT_VSCREENINFO, so it never page-flips.
 * The console owns the bottom band; those rows are not written.
 *
 * A missing or corrupt asset execs rediviva-wordmark-splash, which is the static
 * wordmark. SIGTERM (debug shell, error) stops without another paint.
 * SIGUSR1 (sway is about to take the display) paints the final frame and
 * exits, leaving that frame on screen.
 *
 * After the first painted frame, rumble.c follows the bloom on the H700
 * Gamepad. The motor stays off for the still rosette, rises from the bud,
 * and stops at 8 seconds even if the last frame is still held.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "dt_rotation.h"
#include "puff.h"
#include "rumble.h"
#include "rvbl.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PIDFILE "/run/rediviva-splash.pid"
#define ASSET_SYSROOT "/sysroot/usr/share/rediviva-splash/bloom.rvbl"
#define ASSET_ROOT "/usr/share/rediviva-splash/bloom.rvbl"
#define FRAME_NS (1000000000L / 12L)

static volatile sig_atomic_t g_final;
static const char *g_pidfile = PIDFILE;

static const char *asset_candidates[] = {ASSET_SYSROOT, ASSET_ROOT, NULL};

static uint32_t crc32_feed(uint32_t crc, const uint8_t *data, size_t length) {
    size_t i;
    int bit;

    for (i = 0; i < length; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

static uint32_t crc32_of(const uint8_t *data, size_t length) {
    return ~crc32_feed(0xFFFFFFFFu, data, length);
}

/* file_crc is bytes 64..67. The stored value is the crc of the file with those bytes zero. */
static uint32_t file_crc_of(const uint8_t *data, size_t length) {
    uint8_t zeros[4] = {0, 0, 0, 0};
    uint32_t crc = 0xFFFFFFFFu;

    if (length < RVBL_HEADER_BYTES) {
        return 0;
    }
    crc = crc32_feed(crc, data, 64);
    crc = crc32_feed(crc, zeros, 4);
    crc = crc32_feed(crc, data + 68, length - 68);
    return ~crc;
}

static void on_usr1(int signo) {
    (void)signo;
    g_final = 1;
}

static void on_term(int signo) {
    (void)signo;
    /* Debug shell and error paths must not leave the motor running. */
    rumble_stop();
    unlink(g_pidfile);
    _exit(0);
}

static void become_idle(void) {
    struct sched_param param;

    /* Absolute nice, not a relative bump. Failure is not fatal: the
     * animation still runs, it just does not yield as hard. */
    memset(&param, 0, sizeof(param));
    setpriority(PRIO_PROCESS, 0, 19);
    sched_setscheduler(0, SCHED_IDLE, &param);
}

static void become_normal(void) {
    struct sched_param param;

    memset(&param, 0, sizeof(param));
    setpriority(PRIO_PROCESS, 0, 0);
    sched_setscheduler(0, SCHED_OTHER, &param);
}

static void fallback_wordmark(void) {
    rumble_stop();
    unlink(g_pidfile);
    become_normal();
    execlp("rediviva-wordmark-splash", "rediviva-wordmark-splash", (char *)NULL);
    fprintf(stderr, "rediviva-splash: rediviva-wordmark-splash: %s\n", strerror(errno));
    _exit(1);
}

static void write_pidfile(void) {
    char text[32];
    int fd;
    int length;

    fd = open(g_pidfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return;
    }
    length = snprintf(text, sizeof(text), "%d\n", (int)getpid());
    if (length > 0) {
        if (write(fd, text, (size_t)length) != length) {
            /* the stop hook misses us; sway still starts */
        }
    }
    close(fd);
}

struct asset {
    uint8_t *file;
    size_t length;
    struct rvbl_header header;
    uint8_t *background;
};

static int rect_inside(unsigned x, unsigned y, unsigned w, unsigned h, unsigned limit_y) {
    if (w == 0 || h == 0) {
        return 0;
    }
    if (x > RVBL_ART_W || w > RVBL_ART_W - x) {
        return 0;
    }
    if (y > limit_y || h > limit_y - y) {
        return 0;
    }
    return 1;
}

static int stream_inside(const struct asset *asset, uint32_t offset, uint32_t size) {
    if (size == 0) {
        return offset == 0;
    }
    if (offset < RVBL_HEADER_BYTES) {
        return 0;
    }
    if ((size_t)offset + size > asset->length) {
        return 0;
    }
    return 1;
}

static int header_ok(struct asset *asset) {
    struct rvbl_header *header = &asset->header;
    uint32_t table;
    uint32_t index;

    if (asset->length < RVBL_HEADER_BYTES) {
        return 0;
    }
    memcpy(header, asset->file, sizeof(*header));
    if (memcmp(header->magic, RVBL_MAGIC, 4) != 0) {
        return 0;
    }
    if (header->version != RVBL_VERSION || header->header_bytes != RVBL_HEADER_BYTES) {
        return 0;
    }
    if (header->width != RVBL_ART_W || header->height != RVBL_ART_H) {
        return 0;
    }
    if (header->frames == 0 || header->frames > 256 || header->fps == 0) {
        return 0;
    }
    if (header->art_max_y == 0 || header->art_max_y > header->height) {
        return 0;
    }
    if (!rect_inside(header->bloom_x, header->bloom_y, header->bloom_w, header->bloom_h, header->art_max_y)) {
        return 0;
    }
    if (!rect_inside(header->word_x, header->word_y, header->word_w, header->word_h, header->art_max_y)) {
        return 0;
    }
    if (!rect_inside(header->redraw_x, header->redraw_y, header->redraw_w, header->redraw_h, header->art_max_y)) {
        return 0;
    }
    if (header->background_raw != (uint32_t)header->width * header->height * 3) {
        return 0;
    }
    if (header->background_comp == 0) {
        return 0;
    }
    table = header->frame_table;
    if (table < RVBL_HEADER_BYTES + header->background_comp) {
        return 0;
    }
    if ((size_t)table + (size_t)header->frames * RVBL_FRAME_BYTES > asset->length) {
        return 0;
    }
    if (file_crc_of(asset->file, asset->length) != header->file_crc) {
        return 0;
    }
    for (index = 0; index < header->frames; index++) {
        struct rvbl_frame frame;
        memcpy(&frame, asset->file + table + index * RVBL_FRAME_BYTES, sizeof(frame));
        if (!stream_inside(asset, frame.bloom_off, frame.bloom_comp)) {
            return 0;
        }
        if (!stream_inside(asset, frame.word_off, frame.word_comp)) {
            return 0;
        }
        if (frame.bloom_comp != 0 &&
            frame.bloom_raw != (uint32_t)header->bloom_w * header->bloom_h * 4) {
            return 0;
        }
        if (frame.word_comp != 0 &&
            frame.word_raw != (uint32_t)header->word_w * header->word_h * 4) {
            return 0;
        }
    }
    return 1;
}

static uint8_t *read_file(FILE *fp, size_t *length_out) {
    uint8_t *data;
    size_t used = 0;
    size_t cap = 4096;

    data = malloc(cap);
    if (!data) {
        return NULL;
    }
    for (;;) {
        size_t got;
        if (used == cap) {
            size_t next = cap * 2;
            uint8_t *grown = realloc(data, next);
            if (!grown) {
                free(data);
                return NULL;
            }
            data = grown;
            cap = next;
        }
        got = fread(data + used, 1, cap - used, fp);
        used += got;
        if (got == 0) {
            break;
        }
    }
    if (ferror(fp)) {
        free(data);
        return NULL;
    }
    *length_out = used;
    return data;
}

static int load_asset_at(const char *path, struct asset *asset) {
    FILE *fp;
    memset(asset, 0, sizeof(*asset));
    fp = fopen(path, "rb");
    if (!fp) {
        return 0;
    }
    asset->file = read_file(fp, &asset->length);
    fclose(fp);
    if (!asset->file) {
        return 0;
    }
    if (!header_ok(asset)) {
        free(asset->file);
        asset->file = NULL;
        return 0;
    }
    return 1;
}

static int load_asset(const char *path, struct asset *asset, int retry) {
    int attempt;

    if (path && path[0]) {
        return load_asset_at(path, asset);
    }
    path = getenv("REDIVIVA_SPLASH_ASSET");
    if (path && path[0]) {
        return load_asset_at(path, asset);
    }
    for (attempt = 0; attempt < (retry ? 50 : 1); attempt++) {
        int index;
        for (index = 0; asset_candidates[index]; index++) {
            if (load_asset_at(asset_candidates[index], asset)) {
                return 1;
            }
        }
        if (retry) {
            usleep(20000);
        }
    }
    return 0;
}

static void free_asset(struct asset *asset) {
    free(asset->file);
    free(asset->background);
    asset->file = NULL;
    asset->background = NULL;
}

static int inflate_exact(const uint8_t *source, uint32_t source_len, uint8_t *dest, uint32_t dest_len,
                         uint32_t expect_crc) {
    unsigned long out_len = dest_len;
    unsigned long in_len = source_len;
    int err;

    err = puff(dest, &out_len, source, &in_len);
    if (err != 0 || out_len != dest_len) {
        return 0;
    }
    if (crc32_of(dest, dest_len) != expect_crc) {
        return 0;
    }
    return 1;
}

static int load_background(struct asset *asset) {
    asset->background = malloc(asset->header.background_raw);
    if (!asset->background) {
        return 0;
    }
    return inflate_exact(asset->file + RVBL_HEADER_BYTES, asset->header.background_comp, asset->background,
                         asset->header.background_raw, asset->header.background_crc);
}

static int read_frame(const struct asset *asset, unsigned index, struct rvbl_frame *frame) {
    if (index >= asset->header.frames) {
        return 0;
    }
    memcpy(frame, asset->file + asset->header.frame_table + index * RVBL_FRAME_BYTES, sizeof(*frame));
    return 1;
}

static int load_delta(const struct asset *asset, uint32_t offset, uint32_t comp, uint32_t raw, uint32_t crc,
                      uint8_t *dest) {
    if (comp == 0) {
        return 1;
    }
    return inflate_exact(asset->file + offset, comp, dest, raw, crc);
}

struct screen {
    uint8_t *base;
    unsigned width;
    unsigned height;
    unsigned line_length;
    unsigned red;
    unsigned green;
    unsigned blue;
    int rotation;
};

static int snap_rotation(int rotation) {
    if (rotation < 0) {
        rotation = 0;
    }
    rotation = (rotation / 90) * 90;
    rotation %= 360;
    if (rotation != 90 && rotation != 180 && rotation != 270) {
        return 0;
    }
    return rotation;
}

/* Same clockwise-in-screen-space matrix as rocknix-splash rotate_svg_path. */
static void map_art(int ax, int ay, int rotation, int fb_w, int fb_h, int *sx, int *sy) {
    int dx = ax;
    int dy = ay;
    int box_w = RVBL_ART_W;
    int box_h = RVBL_ART_H;

    if (rotation == 90) {
        dx = (RVBL_ART_H - 1) - ay;
        dy = ax;
        box_w = RVBL_ART_H;
        box_h = RVBL_ART_W;
    } else if (rotation == 180) {
        dx = (RVBL_ART_W - 1) - ax;
        dy = (RVBL_ART_H - 1) - ay;
    } else if (rotation == 270) {
        dx = ay;
        dy = (RVBL_ART_W - 1) - ax;
        box_w = RVBL_ART_H;
        box_h = RVBL_ART_W;
    }
    *sx = (fb_w - box_w) / 2 + dx;
    *sy = (fb_h - box_h) / 2 + dy;
}

static unsigned protect_row(unsigned height) {
    unsigned band = height / 5;
    if (band < 96 && height > 96) {
        band = 96;
    }
    if (band >= height) {
        return 0;
    }
    return height - band;
}

static void put_pixel(struct screen *screen, int sx, int sy, uint8_t r, uint8_t g, uint8_t b) {
    uint32_t packed;
    uint8_t *cell;

    if (sx < 0 || sy < 0 || (unsigned)sx >= screen->width || (unsigned)sy >= screen->height) {
        return;
    }
    /* Console text lives in the bottom band. Leave it alone. */
    if ((unsigned)sy >= protect_row(screen->height)) {
        return;
    }
    packed = ((uint32_t)r << screen->red) | ((uint32_t)g << screen->green) | ((uint32_t)b << screen->blue);
    cell = screen->base + (unsigned)sy * screen->line_length + (unsigned)sx * 4;
    memcpy(cell, &packed, 4);
}

static void sample(const struct asset *asset, const uint8_t *bloom, const uint8_t *word, int ax, int ay,
                   uint8_t *r, uint8_t *g, uint8_t *b) {
    const struct rvbl_header *header = &asset->header;
    const uint8_t *bg = asset->background + ((size_t)ay * header->width + (size_t)ax) * 3;
    const uint8_t *delta;

    *r = bg[0];
    *g = bg[1];
    *b = bg[2];
    if (bloom && ax >= header->bloom_x && ay >= header->bloom_y && ax < header->bloom_x + header->bloom_w &&
        ay < header->bloom_y + header->bloom_h) {
        delta = bloom + (((size_t)(ay - header->bloom_y) * header->bloom_w) + (size_t)(ax - header->bloom_x)) * 4;
        if (delta[3] != 0) {
            *r = delta[0];
            *g = delta[1];
            *b = delta[2];
        }
    }
    if (word && ax >= header->word_x && ay >= header->word_y && ax < header->word_x + header->word_w &&
        ay < header->word_y + header->word_h) {
        delta = word + (((size_t)(ay - header->word_y) * header->word_w) + (size_t)(ax - header->word_x)) * 4;
        if (delta[3] != 0) {
            *r = delta[0];
            *g = delta[1];
            *b = delta[2];
        }
    }
}

/* The hold repeats the last frame. Keep its deltas so that repaint is a blit. */
static uint8_t *g_bloom;
static uint8_t *g_word;
static unsigned g_cached = (unsigned)-1;

static void drop_delta_cache(void) {
    free(g_bloom);
    free(g_word);
    g_bloom = NULL;
    g_word = NULL;
    g_cached = (unsigned)-1;
}

static int paint_frame(struct asset *asset, struct screen *screen, unsigned index) {
    struct rvbl_frame frame;
    uint8_t *bloom = NULL;
    uint8_t *word = NULL;
    unsigned row;
    int ok = 1;

    if (!read_frame(asset, index, &frame)) {
        return 0;
    }
    if (g_cached == index) {
        bloom = g_bloom;
        word = g_word;
    } else {
        if (frame.bloom_comp) {
            bloom = malloc(frame.bloom_raw);
            if (!bloom ||
                !load_delta(asset, frame.bloom_off, frame.bloom_comp, frame.bloom_raw, frame.bloom_crc, bloom)) {
                ok = 0;
            }
        }
        if (ok && frame.word_comp) {
            word = malloc(frame.word_raw);
            if (!word || !load_delta(asset, frame.word_off, frame.word_comp, frame.word_raw, frame.word_crc, word)) {
                ok = 0;
            }
        }
        if (!ok) {
            free(bloom);
            free(word);
            return 0;
        }
        drop_delta_cache();
        g_bloom = bloom;
        g_word = word;
        g_cached = index;
    }
    for (row = 0; row < asset->header.redraw_h; row++) {
        unsigned col;
        int ay = (int)asset->header.redraw_y + (int)row;
        for (col = 0; col < asset->header.redraw_w; col++) {
            int ax = (int)asset->header.redraw_x + (int)col;
            int sx, sy;
            uint8_t r, g, b;
            sample(asset, bloom, word, ax, ay, &r, &g, &b);
            map_art(ax, ay, screen->rotation, (int)screen->width, (int)screen->height, &sx, &sy);
            put_pixel(screen, sx, sy, r, g, b);
        }
    }
    return 1;
}

static int write_rgb_frame(struct asset *asset, unsigned index, uint8_t *rgb) {
    struct rvbl_frame frame;
    uint8_t *bloom = NULL;
    uint8_t *word = NULL;
    unsigned y;
    int ok = 1;

    if (!read_frame(asset, index, &frame)) {
        return 0;
    }
    memcpy(rgb, asset->background, asset->header.background_raw);
    if (frame.bloom_comp) {
        bloom = malloc(frame.bloom_raw);
        if (!bloom || !load_delta(asset, frame.bloom_off, frame.bloom_comp, frame.bloom_raw, frame.bloom_crc, bloom)) {
            ok = 0;
        }
    }
    if (ok && frame.word_comp) {
        word = malloc(frame.word_raw);
        if (!word || !load_delta(asset, frame.word_off, frame.word_comp, frame.word_raw, frame.word_crc, word)) {
            ok = 0;
        }
    }
    if (!ok) {
        free(bloom);
        free(word);
        return 0;
    }
    for (y = 0; y < asset->header.height; y++) {
        unsigned x;
        for (x = 0; x < asset->header.width; x++) {
            uint8_t r, g, b;
            uint8_t *dest = rgb + ((size_t)y * asset->header.width + x) * 3;
            sample(asset, bloom, word, (int)x, (int)y, &r, &g, &b);
            dest[0] = r;
            dest[1] = g;
            dest[2] = b;
        }
    }
    free(bloom);
    free(word);
    return 1;
}

static void add_frame_interval(struct timespec *when) {
    when->tv_nsec += FRAME_NS;
    if (when->tv_nsec >= 1000000000L) {
        when->tv_sec += 1;
        when->tv_nsec -= 1000000000L;
    }
}

static void sleep_until(const struct timespec *when) {
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, when, NULL) == EINTR) {
        if (g_final) {
            return;
        }
    }
}

struct fb {
    int fd;
    uint8_t *map;
    size_t map_len;
    struct screen screen;
};

/* 1 mapped, 0 could not open or map, -1 format the wordmark program can still try. */
/* Host stand-in. The device path below uses ioctl on /dev/fb0. */
static int open_file_fb(struct fb *fb, const char *path) {
    const char *geom = getenv("REDIVIVA_FB_GEOM");
    const char *rotation = getenv("REDIVIVA_FB_ROTATION");
    unsigned width = RVBL_ART_W;
    unsigned height = RVBL_ART_H;
    size_t bytes;

    if (geom && sscanf(geom, "%ux%u", &width, &height) != 2) {
        return 0;
    }
    if (width == 0 || height == 0 || width > 8192 || height > 8192) {
        return 0;
    }
    bytes = (size_t)width * height * 4;
    fb->fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fb->fd < 0) {
        return 0;
    }
    if (ftruncate(fb->fd, (off_t)bytes) != 0) {
        close(fb->fd);
        fb->fd = -1;
        return 0;
    }
    fb->map = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fb->fd, 0);
    if (fb->map == MAP_FAILED) {
        close(fb->fd);
        fb->fd = -1;
        fb->map = NULL;
        return 0;
    }
    fb->map_len = bytes;
    fb->screen.base = fb->map;
    fb->screen.width = width;
    fb->screen.height = height;
    fb->screen.line_length = width * 4;
    fb->screen.red = 16;
    fb->screen.green = 8;
    fb->screen.blue = 0;
    fb->screen.rotation = snap_rotation(rotation ? atoi(rotation) : 0);
    return 1;
}

static int open_fb(struct fb *fb) {
    struct fb_var_screeninfo variable;
    struct fb_fix_screeninfo fixed;
    size_t map_len;

    const char *file_fb = getenv("REDIVIVA_FB_FILE");

    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
    if (file_fb && file_fb[0]) {
        return open_file_fb(fb, file_fb);
    }
    fb->fd = open("/dev/fb0", O_RDWR);
    if (fb->fd < 0) {
        fprintf(stderr, "rediviva-splash: /dev/fb0: %s\n", strerror(errno));
        return 0;
    }
    if (ioctl(fb->fd, FBIOGET_VSCREENINFO, &variable) != 0 || ioctl(fb->fd, FBIOGET_FSCREENINFO, &fixed) != 0) {
        fprintf(stderr, "rediviva-splash: framebuffer ioctl: %s\n", strerror(errno));
        close(fb->fd);
        fb->fd = -1;
        return 0;
    }
    /* 32bpp with 8-bit channels. Anything else keeps the static wordmark. */
    if (variable.bits_per_pixel != 32 || variable.red.length != 8 || variable.green.length != 8 ||
        variable.blue.length != 8) {
        fprintf(stderr, "rediviva-splash: framebuffer is %u bpp, want 32\n", variable.bits_per_pixel);
        close(fb->fd);
        fb->fd = -1;
        return -1;
    }
    map_len = fixed.smem_len;
    if (map_len < (size_t)variable.yres_virtual * fixed.line_length) {
        map_len = (size_t)variable.yres_virtual * fixed.line_length;
    }
    /* Shared mapping of the visible scanout. No pan, no variable-screen write. */
    fb->map = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb->fd, 0);
    if (fb->map == MAP_FAILED) {
        fprintf(stderr, "rediviva-splash: mmap: %s\n", strerror(errno));
        close(fb->fd);
        fb->fd = -1;
        fb->map = NULL;
        return 0;
    }
    fb->map_len = map_len;
    fb->screen.base = fb->map + (size_t)variable.yoffset * fixed.line_length +
                      (size_t)variable.xoffset * (variable.bits_per_pixel / 8);
    fb->screen.width = variable.xres;
    fb->screen.height = variable.yres;
    fb->screen.line_length = fixed.line_length;
    fb->screen.red = variable.red.offset;
    fb->screen.green = variable.green.offset;
    fb->screen.blue = variable.blue.offset;
    fb->screen.rotation = snap_rotation(get_display_rotation());
    return 1;
}

static void close_fb(struct fb *fb) {
    if (fb->map) {
        munmap(fb->map, fb->map_len);
    }
    if (fb->fd >= 0) {
        close(fb->fd);
    }
}

static int play(const char *path) {
    struct asset asset;
    struct fb fb;
    struct timespec next;
    unsigned index = 0;
    unsigned last;
    int painted = 0;
    int fb_state;

    if (setsid() < 0) {
        /* already a session leader, or the console is not ours; keep going */
    }
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGUSR1, on_usr1);
    signal(SIGTERM, on_term);
    write_pidfile();

    /* Open the framebuffer before the slow asset work. init moves /dev and
     * /proc into /sysroot shortly after starting us, and this process keeps
     * the initramfs root, so a late open finds an empty /dev. The rumble
     * path keeps the /dev directory itself for the same reason: the pad
     * appears only after switch_root, when a path lookup of /dev/input
     * from this process no longer reaches the moved mount. */
    fb_state = open_fb(&fb);
    rumble_hold_boot();
    if (fb_state < 0) {
        fallback_wordmark();
    }
    if (fb_state == 0) {
        rumble_stop();
        unlink(g_pidfile);
        return 1;
    }
    if (!load_asset(path, &asset, 1) || !load_background(&asset)) {
        rumble_stop();
        close_fb(&fb);
        free_asset(&asset);
        fallback_wordmark();
    }
    if (fb_state == 0) {
        rumble_stop();
        free_asset(&asset);
        unlink(g_pidfile);
        /* /dev/fb0 is missing or would not map. The wordmark program needs it too. */
        return 1;
    }
    /* Host tests set REDIVIVA_SPLASH_NO_IDLE so a busy builder does not
     * starve the process. The boot path does not set it. */
    if (!getenv("REDIVIVA_SPLASH_NO_IDLE")) {
        become_idle();
    }
    last = asset.header.frames - 1;
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (;;) {
        unsigned show = g_final ? last : index;
        if (!paint_frame(&asset, &fb.screen, show)) {
            if (!painted) {
                rumble_stop();
                close_fb(&fb);
                free_asset(&asset);
                fallback_wordmark();
            }
            break;
        }
        painted = 1;
        /* Clock starts on the first painted frame, which is when the
         * rosette actually appears. Asset load and the initramfs wait
         * happen before that and stay silent. */
        rumble_begin();
        rumble_tick();
        if (g_final || index == last) {
            if (g_final) {
                break;
            }
            /* Hold the final frame and keep repainting so a console clear cannot stick. */
            add_frame_interval(&next);
            sleep_until(&next);
            continue;
        }
        index += 1;
        add_frame_interval(&next);
        sleep_until(&next);
    }
    rumble_stop();
    close_fb(&fb);
    drop_delta_cache();
    free_asset(&asset);
    unlink(g_pidfile);
    return 0;
}

static int cmd_check(const char *path) {
    struct asset asset;
    int ok = load_asset(path, &asset, 0);
    free_asset(&asset);
    return ok ? 0 : 1;
}

static int cmd_rects(const char *path) {
    struct asset asset;
    if (!load_asset(path, &asset, 0)) {
        fprintf(stderr, "rediviva-splash: asset failed the header check\n");
        return 1;
    }
    printf("frames %u\nfps %u\nart_max_y %u\n", asset.header.frames, asset.header.fps, asset.header.art_max_y);
    printf("bloom %u %u %u %u\n", asset.header.bloom_x, asset.header.bloom_y, asset.header.bloom_w,
           asset.header.bloom_h);
    printf("word %u %u %u %u\n", asset.header.word_x, asset.header.word_y, asset.header.word_w, asset.header.word_h);
    printf("redraw %u %u %u %u\n", asset.header.redraw_x, asset.header.redraw_y, asset.header.redraw_w,
           asset.header.redraw_h);
    printf("bytes %zu\n", asset.length);
    free_asset(&asset);
    return 0;
}

static int cmd_decode(const char *path, const char *outdir, int argc, char **argv) {
    struct asset asset;
    int arg;

    if (!load_asset(path, &asset, 0) || !load_background(&asset)) {
        fprintf(stderr, "rediviva-splash: decode failed\n");
        free_asset(&asset);
        return 1;
    }
    for (arg = 0; arg < argc; arg++) {
        unsigned index = (unsigned)strtoul(argv[arg], NULL, 10);
        uint8_t *rgb;
        char name[512];
        FILE *fp;

        if (index >= asset.header.frames) {
            fprintf(stderr, "rediviva-splash: frame %u is out of range\n", index);
            free_asset(&asset);
            return 1;
        }
        rgb = malloc(asset.header.background_raw);
        if (!rgb || !write_rgb_frame(&asset, index, rgb)) {
            fprintf(stderr, "rediviva-splash: frame %u did not inflate\n", index);
            free(rgb);
            free_asset(&asset);
            return 1;
        }
        snprintf(name, sizeof(name), "%s/frame_%03u.rgb", outdir, index);
        fp = fopen(name, "wb");
        if (!fp || fwrite(rgb, 1, asset.header.background_raw, fp) != asset.header.background_raw) {
            fprintf(stderr, "rediviva-splash: %s\n", name);
            if (fp) {
                fclose(fp);
            }
            free(rgb);
            free_asset(&asset);
            return 1;
        }
        fclose(fp);
        free(rgb);
    }
    free_asset(&asset);
    return 0;
}

static int cmd_blit(const char *path, unsigned index, const char *out, unsigned width, unsigned height,
                    int rotation) {
    struct asset asset;
    struct screen screen;
    uint8_t *fb;
    FILE *fp;
    size_t bytes;

    if (width == 0 || height == 0 || width > 8192 || height > 8192) {
        fprintf(stderr, "rediviva-splash: bad blit size\n");
        return 1;
    }
    if (!load_asset(path, &asset, 0) || !load_background(&asset)) {
        free_asset(&asset);
        return 1;
    }
    bytes = (size_t)width * height * 4;
    fb = malloc(bytes);
    if (!fb) {
        free_asset(&asset);
        return 1;
    }
    memset(fb, 0x11, bytes);
    memset(&screen, 0, sizeof(screen));
    screen.base = fb;
    screen.width = width;
    screen.height = height;
    screen.line_length = width * 4;
    /* Little-endian XRGB, the same packing rocknix-splash writes as a uint32. */
    screen.red = 16;
    screen.green = 8;
    screen.blue = 0;
    screen.rotation = snap_rotation(rotation);
    if (!paint_frame(&asset, &screen, index)) {
        free(fb);
        free_asset(&asset);
        return 1;
    }
    fp = fopen(out, "wb");
    if (!fp || fwrite(fb, 1, bytes, fp) != bytes) {
        if (fp) {
            fclose(fp);
        }
        free(fb);
        free_asset(&asset);
        return 1;
    }
    fclose(fp);
    free(fb);
    free_asset(&asset);
    return 0;
}

static int cmd_bench(const char *path) {
    struct asset asset;
    struct screen screen;
    uint8_t *fb;
    struct timespec start, stop;
    unsigned index;
    double inflate_ms, blit_ms;

    if (!load_asset(path, &asset, 0) || !load_background(&asset)) {
        free_asset(&asset);
        return 1;
    }
    fb = malloc((size_t)RVBL_ART_W * RVBL_ART_H * 4);
    if (!fb) {
        free_asset(&asset);
        return 1;
    }
    memset(&screen, 0, sizeof(screen));
    screen.base = fb;
    screen.width = RVBL_ART_W;
    screen.height = RVBL_ART_H;
    screen.line_length = RVBL_ART_W * 4;
    screen.red = 16;
    screen.green = 8;
    screen.blue = 0;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (index = 0; index < asset.header.frames; index++) {
        uint8_t *rgb = malloc(asset.header.background_raw);
        if (!rgb || !write_rgb_frame(&asset, index, rgb)) {
            free(rgb);
            free(fb);
            free_asset(&asset);
            return 1;
        }
        free(rgb);
    }
    clock_gettime(CLOCK_MONOTONIC, &stop);
    inflate_ms = (stop.tv_sec - start.tv_sec) * 1000.0 + (stop.tv_nsec - start.tv_nsec) / 1e6;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (index = 0; index < asset.header.frames; index++) {
        if (!paint_frame(&asset, &screen, index)) {
            free(fb);
            free_asset(&asset);
            return 1;
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &stop);
    blit_ms = (stop.tv_sec - start.tv_sec) * 1000.0 + (stop.tv_nsec - start.tv_nsec) / 1e6;
    printf("inflate_ms %.3f\nblit_ms %.3f\nframes %u\nbytes %zu\n", inflate_ms, blit_ms, asset.header.frames,
           asset.length);
    free(fb);
    free_asset(&asset);
    return 0;
}

static void usage(void) {
    fprintf(stderr,
            "usage: rediviva-splash [--check|--rects|--bench] [asset]\n"
            "       rediviva-splash --decode asset outdir frame...\n"
            "       rediviva-splash --blit asset frame out width height [rotation]\n"
            "       rediviva-splash --rumble-level milliseconds\n");
}

int main(int argc, char **argv) {
    const char *path = NULL;
    const char *pidfile = getenv("REDIVIVA_PIDFILE");

    if (pidfile && pidfile[0]) {
        g_pidfile = pidfile;
    }

    if (argc >= 2 && strcmp(argv[1], "--help") == 0) {
        usage();
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--check") == 0) {
        return cmd_check(argc >= 3 ? argv[2] : NULL);
    }
    if (argc >= 2 && strcmp(argv[1], "--rects") == 0) {
        return cmd_rects(argc >= 3 ? argv[2] : NULL);
    }
    if (argc >= 2 && strcmp(argv[1], "--bench") == 0) {
        return cmd_bench(argc >= 3 ? argv[2] : NULL);
    }
    if (argc >= 2 && strcmp(argv[1], "--rumble-level") == 0) {
        unsigned ms = 0;
        if (argc >= 3) {
            ms = (unsigned)strtoul(argv[2], NULL, 10);
        }
        printf("%u\n", rumble_magnitude_at_ms(ms));
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--decode") == 0) {
        if (argc < 5) {
            usage();
            return 1;
        }
        return cmd_decode(argv[2], argv[3], argc - 4, argv + 4);
    }
    if (argc >= 2 && strcmp(argv[1], "--blit") == 0) {
        unsigned index, width, height;
        int rotation = 0;
        if (argc < 7) {
            usage();
            return 1;
        }
        index = (unsigned)strtoul(argv[3], NULL, 10);
        width = (unsigned)strtoul(argv[5], NULL, 10);
        height = (unsigned)strtoul(argv[6], NULL, 10);
        if (argc >= 8) {
            rotation = (int)strtol(argv[7], NULL, 10);
        }
        return cmd_blit(argv[2], index, argv[4], width, height, rotation);
    }
    if (argc >= 2 && strncmp(argv[1], "--", 2) == 0) {
        usage();
        return 1;
    }
    path = argc >= 2 ? argv[1] : NULL;
    return play(path);
}
