/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Short haptic pulse for hotkeys, sleep, and wake.
 *
 * 0.20 seconds at 50% strength. Magnitude 32768 of 65535 is written to
 * both strong_magnitude and weak_magnitude, matching the boot splash.
 * The boot splash itself is unchanged.
 *
 * The effect asks for a 200 ms replay. The H700 joypad driver uses the
 * kernel memless force-feedback timer, but that path is not verified on
 * hardware here. After play, this process waits 0.20 seconds and stops
 * the motor. Callers that must not block, such as input_sense, start
 * this program in the background. Sleep passes --wait so the pulse can
 * finish before suspend.
 *
 * rumble.enabled missing means on, matching 020-rumble and the splash.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PULSE_MS 200
#define PULSE_LEVEL 32768u
#define GAMEPAD_NAME "H700 Gamepad"
#define PID_PATH "/run/rediviva-rumble-pulse.pid"
#define RUMBLE_ENABLE_NAME "rumble_enable"

static int g_fd = -1;
static int g_effect_id = -1;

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
    const char *forced = getenv("REDIVIVA_RUMBLE_CFG");
    static const char *paths[] = {
        "/storage/.config/system/configs/system.cfg",
        NULL,
    };
    static const char *keys[] = {"rumble.enabled", "global.rumble.enabled", "system.rumble.enabled", NULL};
    char value[32];
    int p;
    int k;

    if (forced && forced[0]) {
        paths[0] = forced;
    }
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

static int find_rumble_enable(char *out, size_t out_len) {
    const char *forced = getenv("REDIVIVA_RUMBLE_SYSFS");
    DIR *dir;
    struct dirent *entry;

    if (forced && forced[0]) {
        snprintf(out, out_len, "%s", forced);
        return access(out, F_OK) == 0;
    }
    dir = opendir("/sys/devices/platform");
    if (!dir) {
        return 0;
    }
    while ((entry = readdir(dir)) != NULL) {
        char path[512];

        if (entry->d_name[0] == '.') {
            continue;
        }
        snprintf(path, sizeof(path), "/sys/devices/platform/%s/%s", entry->d_name, RUMBLE_ENABLE_NAME);
        if (access(path, F_OK) == 0) {
            snprintf(out, out_len, "%s", path);
            closedir(dir);
            return 1;
        }
    }
    closedir(dir);
    return 0;
}

static int sysfs_rumble_enabled(void) {
    char path[512];
    char value[8];
    FILE *fp;

    if (!find_rumble_enable(path, sizeof(path))) {
        /* The joypad has not probed yet, or this host has no such node. */
        return 1;
    }
    fp = fopen(path, "r");
    if (!fp) {
        return 1;
    }
    if (!fgets(value, sizeof(value), fp)) {
        fclose(fp);
        return 1;
    }
    fclose(fp);
    return value[0] != '0';
}

static int rumble_allowed(void) {
    const char *force = getenv("REDIVIVA_RUMBLE");

    if (force && force[0] == '0' && force[1] == '\0') {
        return 0;
    }
    if (!cfg_rumble_enabled()) {
        return 0;
    }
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

static int open_gamepad(void) {
    const char *forced = getenv("REDIVIVA_RUMBLE_DEVICE");
    DIR *dir;
    struct dirent *entry;
    char name[256];
    int fd;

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
    dir = opendir("/dev/input");
    if (!dir) {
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

static int upload_pulse(void) {
    struct ff_effect effect;
    struct input_event play;

    memset(&effect, 0, sizeof(effect));
    effect.type = FF_RUMBLE;
    effect.id = -1;
    /* Strong is consulted first. Weak is the same level so a zero strong
     * field cannot drop the motor onto a different magnitude. */
    effect.u.rumble.strong_magnitude = (uint16_t)PULSE_LEVEL;
    effect.u.rumble.weak_magnitude = (uint16_t)PULSE_LEVEL;
    effect.replay.length = PULSE_MS;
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

static void write_pid(void) {
    FILE *fp = fopen(PID_PATH, "w");

    if (!fp) {
        return;
    }
    fprintf(fp, "%d\n", (int)getpid());
    fclose(fp);
}

static void clear_pid_if_ours(void) {
    FILE *fp;
    int pid = 0;

    fp = fopen(PID_PATH, "r");
    if (!fp) {
        return;
    }
    if (fscanf(fp, "%d", &pid) != 1) {
        pid = 0;
    }
    fclose(fp);
    if (pid == (int)getpid()) {
        unlink(PID_PATH);
    }
}

/* A second pulse replaces the first. The previous process is asked to
 * stop so two waiters cannot fight over the motor. */
static void replace_previous(void) {
    FILE *fp;
    int pid = 0;

    fp = fopen(PID_PATH, "r");
    if (!fp) {
        return;
    }
    if (fscanf(fp, "%d", &pid) != 1) {
        pid = 0;
    }
    fclose(fp);
    if (pid > 1 && pid != (int)getpid()) {
        kill(pid, SIGTERM);
    }
}

static void on_term(int sig) {
    (void)sig;
    stop_effect();
    if (g_fd >= 0) {
        close(g_fd);
        g_fd = -1;
    }
    clear_pid_if_ours();
    _exit(0);
}

static void wait_pulse(void) {
    struct timespec req;

    req.tv_sec = 0;
    req.tv_nsec = (long)PULSE_MS * 1000000L;
    while (nanosleep(&req, &req) < 0 && errno == EINTR) {
        /* Retry the remaining time after a signal that is not SIGTERM. */
    }
}

int main(int argc, char **argv) {
    int wait_mode = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--wait") == 0) {
            wait_mode = 1;
        }
    }
    (void)wait_mode;

    if (!rumble_allowed()) {
        return 0;
    }

    replace_previous();
    write_pid();
    signal(SIGTERM, on_term);

    g_fd = open_gamepad();
    if (g_fd < 0) {
        clear_pid_if_ours();
        return 0;
    }
    if (!upload_pulse()) {
        stop_effect();
        close(g_fd);
        g_fd = -1;
        clear_pid_if_ours();
        return 0;
    }

    /* Hold the fd open for the pulse. Closing it early can drop the
     * effect even when the replay length is honored. Then stop the
     * motor in case the driver left it running. */
    wait_pulse();
    stop_effect();
    close(g_fd);
    g_fd = -1;
    clear_pid_if_ours();
    return 0;
}
