/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Boot-splash rumble for the Lewisia rediviva bloom.
 *
 * Timeline, measured from the first painted frame:
 *   0.00-0.40 s  silent, frames 0-3 are the still green rosette
 *   0.40 s       bud appears (frame 5); start at 16000 of 65535
 *   0.40-2.70 s  slower rise while the bud comes up
 *   2.70-8.00 s  stronger swell while the petals open, 65535 at the end
 *   8.00 s       motor off. The fully open flower may still be held.
 *
 * 16000 is the floor because that is where the RG40XX V motor is easier
 * to feel than to hear. The driver uses strong_magnitude when it is not
 * zero, otherwise weak_magnitude. Both fields get the same level.
 *
 * The animator starts in the initramfs, before switch_root. This process
 * keeps that root. Init moves /dev to /sysroot/dev, then switch_root
 * makes /sysroot the new root and drops the old initramfs. A later path
 * lookup of /dev/input or /sysroot/dev/input from this process misses
 * the pad. The framebuffer still works because splash.c opens /dev/fb0
 * early and keeps that file. Rumble does the same with the /dev
 * directory: open it before the move, then find the pad with openat.
 * The joypad driver is a module, so /dev/input may not exist yet when
 * /dev is first opened. Later ticks look again through the kept fd.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "rumble.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define RUMBLE_BUD_MS 400u
#define RUMBLE_OPEN_MS 2700u
#define RUMBLE_END_MS 8000u
#define RUMBLE_FLOOR 16000u
#define RUMBLE_BUD_PEAK 28000u
#define RUMBLE_PEAK 65535u
#define RUMBLE_EFFECT_MS 250
#define GAMEPAD_NAME "H700 Gamepad"
#define RUMBLE_ENABLE_REL "devices/platform/rocknix-singleadc-joypad/rumble_enable"

static int g_started;
static int g_fd = -1;
static int g_dev_fd = -1;
static int g_sys_fd = -1;
static int g_effect_id = -1;
static int g_allowed = -1;
static unsigned g_last_level = (unsigned)-1;
static struct timespec g_origin;

static unsigned long long ts_ms(const struct timespec *ts) {
    return (unsigned long long)ts->tv_sec * 1000ull + (unsigned long long)ts->tv_nsec / 1000000ull;
}

unsigned rumble_magnitude_at_ms(unsigned ms) {
    unsigned span;
    unsigned u;
    unsigned mag;

    if (ms < RUMBLE_BUD_MS || ms >= RUMBLE_END_MS) {
        return 0;
    }
    if (ms < RUMBLE_OPEN_MS) {
        /* Linear, and a smaller share of the range, while the stem rises. */
        span = RUMBLE_OPEN_MS - RUMBLE_BUD_MS;
        u = ms - RUMBLE_BUD_MS;
        mag = RUMBLE_FLOOR + (RUMBLE_BUD_PEAK - RUMBLE_FLOOR) * u / span;
        return mag;
    }
    /* Ease-in while the petals open, so the last seconds climb faster. */
    span = RUMBLE_END_MS - RUMBLE_OPEN_MS;
    u = ms - RUMBLE_OPEN_MS;
    mag = RUMBLE_BUD_PEAK +
          (unsigned)(((unsigned long long)(RUMBLE_PEAK - RUMBLE_BUD_PEAK) * u * u) /
                     ((unsigned long long)span * span));
    if (mag > RUMBLE_PEAK) {
        mag = RUMBLE_PEAK;
    }
    return mag;
}

static int read_key(const char *path, const char *key, char *out, size_t out_len) {
    FILE *fp;
    char line[256];
    size_t key_len = strlen(key);

    fp = fopen(path, "r");
    if (!fp) {
        return 0;
    }
    while (fgets(line, sizeof(line), fp)) {
        char *value;
        size_t len;

        if (strncmp(line, key, key_len) != 0 || line[key_len] != '=') {
            continue;
        }
        value = line + key_len + 1;
        len = strlen(value);
        while (len > 0 && (value[len - 1] == '\n' || value[len - 1] == '\r')) {
            value[--len] = '\0';
        }
        snprintf(out, out_len, "%s", value);
        fclose(fp);
        return 1;
    }
    fclose(fp);
    return 0;
}

static int cfg_rumble_enabled(void) {
    static const char *paths[] = {
        "/storage/.config/system/configs/system.cfg",
        "/sysroot/storage/.config/system/configs/system.cfg",
        NULL,
    };
    static const char *keys[] = {"rumble.enabled", "global.rumble.enabled", "system.rumble.enabled", NULL};
    char value[32];
    int p;
    int k;

    for (p = 0; paths[p]; p++) {
        for (k = 0; keys[k]; k++) {
            if (read_key(paths[p], keys[k], value, sizeof(value))) {
                return strcmp(value, "0") != 0;
            }
        }
    }
    /* 020-rumble treats a missing setting as on. */
    return 1;
}

static int open_dir(const char *path) {
    return open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
}

void rumble_hold_boot(void) {
    /* Keep the mounts that init is about to move. A directory fd stays
     * on the original devtmpfs and sysfs after the path is gone. */
    if (g_dev_fd < 0) {
        g_dev_fd = open_dir("/dev");
    }
    if (g_sys_fd < 0) {
        g_sys_fd = open_dir("/sys");
    }
    /* Storage is still at /storage here. Cache the saved choice now. */
    if (g_allowed < 0) {
        g_allowed = cfg_rumble_enabled();
    }
}

static int read_fd_line(int fd, char *out, size_t out_len) {
    ssize_t n;

    if (fd < 0 || out_len == 0) {
        return 0;
    }
    n = read(fd, out, out_len - 1);
    if (n <= 0) {
        return 0;
    }
    out[n] = '\0';
    return 1;
}

static int sysfs_rumble_enabled(void) {
    int fd;
    char value[8];

    if (g_sys_fd < 0) {
        g_sys_fd = open_dir("/sys");
    }
    if (g_sys_fd < 0) {
        return 1;
    }
    fd = openat(g_sys_fd, RUMBLE_ENABLE_REL, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        /* The joypad has not probed yet, or this host has no such node. */
        return 1;
    }
    if (!read_fd_line(fd, value, sizeof(value))) {
        close(fd);
        return 1;
    }
    close(fd);
    return value[0] != '0';
}

static int rumble_allowed(void) {
    const char *force = getenv("REDIVIVA_RUMBLE");

    if (force && force[0] == '0' && force[1] == '\0') {
        return 0;
    }
    if (g_allowed < 0) {
        g_allowed = cfg_rumble_enabled();
    }
    if (!g_allowed) {
        return 0;
    }
    /* 020-rumble may already have written the saved choice. */
    return sysfs_rumble_enabled();
}

static int has_ff_rumble(int fd) {
    unsigned char evbit[(EV_MAX + 7) / 8];
    unsigned char ffbit[(FF_MAX + 7) / 8];

    memset(evbit, 0, sizeof(evbit));
    if (ioctl(fd, EVIOCGBIT(0, sizeof(evbit)), evbit) < 0) {
        return 0;
    }
    if (!(evbit[EV_FF / 8] & (1u << (EV_FF % 8)))) {
        return 0;
    }
    memset(ffbit, 0, sizeof(ffbit));
    if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ffbit)), ffbit) < 0) {
        return 0;
    }
    return (ffbit[FF_RUMBLE / 8] & (1u << (FF_RUMBLE % 8))) != 0;
}

static int open_gamepad_at(int input_fd) {
    DIR *dir;
    struct dirent *entry;
    char name[256];
    int fd;
    int scan_fd;

    /* fdopendir owns the fd it is given. Scan a duplicate so the caller
     * can keep input_fd, though this function closes the duplicate. */
    scan_fd = fcntl(input_fd, F_DUPFD_CLOEXEC, 0);
    if (scan_fd < 0) {
        return -1;
    }
    dir = fdopendir(scan_fd);
    if (!dir) {
        close(scan_fd);
        return -1;
    }
    while ((entry = readdir(dir)) != NULL) {
        if (strncmp(entry->d_name, "event", 5) != 0) {
            continue;
        }
        fd = openat(dirfd(dir), entry->d_name, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        memset(name, 0, sizeof(name));
        if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 && strcmp(name, GAMEPAD_NAME) == 0 &&
            has_ff_rumble(fd)) {
            closedir(dir);
            return fd;
        }
        close(fd);
    }
    closedir(dir);
    return -1;
}

static int open_gamepad(void) {
    const char *forced = getenv("REDIVIVA_RUMBLE_DEVICE");
    int fd;
    int input_fd;

    if (forced && forced[0]) {
        fd = open(forced, O_RDWR | O_CLOEXEC);
        if (fd >= 0 && has_ff_rumble(fd)) {
            return fd;
        }
        if (fd >= 0) {
            close(fd);
        }
        return -1;
    }
    if (g_dev_fd < 0) {
        rumble_hold_boot();
    }
    if (g_dev_fd < 0) {
        return -1;
    }
    /* input/ is created when the first event node appears. Keep g_dev_fd
     * and try again on the next tick if that directory is not there yet. */
    input_fd = openat(g_dev_fd, "input", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (input_fd < 0) {
        return -1;
    }
    fd = open_gamepad_at(input_fd);
    close(input_fd);
    return fd;
}

static void log_level(unsigned ms, unsigned level) {
    const char *path = getenv("REDIVIVA_RUMBLE_LOG");
    FILE *fp;

    if (!path || !path[0]) {
        return;
    }
    fp = fopen(path, "a");
    if (!fp) {
        return;
    }
    fprintf(fp, "%u %u\n", ms, level);
    fclose(fp);
}

static int upload_level(unsigned level) {
    struct ff_effect effect;
    struct input_event play;

    memset(&effect, 0, sizeof(effect));
    effect.type = FF_RUMBLE;
    effect.id = g_effect_id;
    /* Strong is consulted first. Weak is the same level so a zero strong
     * field cannot drop the motor onto a different magnitude. */
    effect.u.rumble.strong_magnitude = (uint16_t)level;
    effect.u.rumble.weak_magnitude = (uint16_t)level;
    effect.replay.length = RUMBLE_EFFECT_MS;
    effect.replay.delay = 0;
    if (ioctl(g_fd, EVIOCSFF, &effect) < 0) {
        return 0;
    }
    g_effect_id = effect.id;
    memset(&play, 0, sizeof(play));
    play.type = EV_FF;
    play.code = (unsigned short)g_effect_id;
    play.value = 1;
    if (write(g_fd, &play, sizeof(play)) != (ssize_t)sizeof(play)) {
        return 0;
    }
    return 1;
}

static void stop_effect(void) {
    struct input_event play;

    if (g_fd < 0) {
        return;
    }
    if (g_effect_id >= 0) {
        memset(&play, 0, sizeof(play));
        play.type = EV_FF;
        play.code = (unsigned short)g_effect_id;
        play.value = 0;
        if (write(g_fd, &play, sizeof(play)) != (ssize_t)sizeof(play)) {
            /* Closing the fd also drops the effect. */
        }
        ioctl(g_fd, EVIOCRMFF, g_effect_id);
        g_effect_id = -1;
    }
}

void rumble_begin(void) {
    if (g_started) {
        return;
    }
    clock_gettime(CLOCK_MONOTONIC, &g_origin);
    g_started = 1;
}

void rumble_stop(void) {
    stop_effect();
    if (g_fd >= 0) {
        close(g_fd);
        g_fd = -1;
    }
    g_last_level = (unsigned)-1;
}

void rumble_tick(void) {
    struct timespec now;
    unsigned ms;
    unsigned level;

    if (!g_started) {
        return;
    }
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (ts_ms(&now) < ts_ms(&g_origin)) {
        ms = 0;
    } else {
        unsigned long long delta = ts_ms(&now) - ts_ms(&g_origin);
        ms = delta > 0xffffffffull ? 0xffffffffu : (unsigned)delta;
    }
    level = rumble_magnitude_at_ms(ms);
    if (!rumble_allowed()) {
        level = 0;
    }
    log_level(ms, level);

    if (level == 0) {
        if (g_last_level != 0) {
            rumble_stop();
        }
        return;
    }
    if (g_fd < 0) {
        g_fd = open_gamepad();
        if (g_fd < 0) {
            return;
        }
        g_effect_id = -1;
    }
    /* Replay every tick. The effect length is longer than one frame, and
     * a missed update would otherwise leave the previous level running. */
    if (!upload_level(level)) {
        rumble_stop();
        return;
    }
    g_last_level = level;
}
