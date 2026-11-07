/* Stand-in for /dev/fb0 so the splash binary can be rendered off hardware.
 * The splash sources themselves are unchanged. This only intercepts the
 * framebuffer syscalls the binary already makes.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

enum { FB_W = 640, FB_H = 480 };

static int (*real_open)(const char *, int, ...);
static int (*real_ioctl)(int, unsigned long, ...);
static ssize_t (*real_read)(int, void *, size_t);
static ssize_t (*real_write)(int, const void *, size_t);
static int (*real_access)(const char *, int);
static int fb_fd = -1;
static unsigned char *frame;
static size_t frame_len;
static int resolving;

static void resolve(void) {
    if (real_open) {
        return;
    }
    resolving = 1;
    real_open = dlsym(RTLD_NEXT, "open");
    real_ioctl = dlsym(RTLD_NEXT, "ioctl");
    real_read = dlsym(RTLD_NEXT, "read");
    real_write = dlsym(RTLD_NEXT, "write");
    real_access = dlsym(RTLD_NEXT, "access");
    resolving = 0;
}

static void ensure_frame(void) {
    if (frame) {
        return;
    }
    frame_len = (size_t)FB_W * FB_H * 4;
    frame = calloc(1, frame_len);
}

int access(const char *path, int mode) {
    resolve();
    if (!resolving && path && strcmp(path, "/dev/fb0") == 0) {
        return 0;
    }
    return real_access(path, mode);
}

int open(const char *path, int flags, ...) {
    mode_t mode = 0;
    va_list ap;

    resolve();
    if (flags & O_CREAT) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if (!resolving && path && strcmp(path, "/dev/fb0") == 0) {
        int fd = memfd_create("fb0", 0);
        if (fd < 0) {
            return -1;
        }
        ensure_frame();
        if (ftruncate(fd, (off_t)frame_len) != 0) {
            close(fd);
            return -1;
        }
        fb_fd = fd;
        return fd;
    }
    return real_open(path, flags, mode);
}

int ioctl(int fd, unsigned long request, ...) {
    va_list ap;
    void *arg;

    resolve();
    va_start(ap, request);
    arg = va_arg(ap, void *);
    va_end(ap);
    if (!resolving && fd == fb_fd && fb_fd >= 0) {
        if (request == FBIOGET_VSCREENINFO) {
            struct fb_var_screeninfo *info = arg;
            memset(info, 0, sizeof(*info));
            info->xres = info->xres_virtual = FB_W;
            info->yres = info->yres_virtual = FB_H;
            info->bits_per_pixel = 32;
            return 0;
        }
        if (request == FBIOGET_FSCREENINFO) {
            struct fb_fix_screeninfo *info = arg;
            memset(info, 0, sizeof(*info));
            info->line_length = FB_W * 4;
            return 0;
        }
        errno = ENOTTY;
        return -1;
    }
    return real_ioctl(fd, request, arg);
}

ssize_t read(int fd, void *buf, size_t count) {
    resolve();
    if (!resolving && fd == fb_fd && fb_fd >= 0) {
        if (count > frame_len) {
            count = frame_len;
        }
        memset(buf, 0, count);
        return (ssize_t)count;
    }
    return real_read(fd, buf, count);
}

ssize_t write(int fd, const void *buf, size_t count) {
    const char *out;
    FILE *fp;

    resolve();
    if (!resolving && fd == fb_fd && fb_fd >= 0) {
        ensure_frame();
        if (count > frame_len) {
            count = frame_len;
        }
        memcpy(frame, buf, count);
        out = getenv("SPLASH_FRAMEBUFFER");
        if (out) {
            fp = fopen(out, "wb");
            if (fp) {
                fwrite(frame, 1, frame_len, fp);
                fclose(fp);
            }
        }
        return (ssize_t)count;
    }
    return real_write(fd, buf, count);
}
