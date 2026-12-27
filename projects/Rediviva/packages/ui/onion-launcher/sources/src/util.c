#include "util.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <limits.h>
#include <unistd.h>

int grid_page_scroll(int selected, int scroll, int page, int cols)
{
    if (cols < 1)
        cols = 1;
    if (page < 1)
        page = 1;
    if (selected < 0)
        return 0;
    if (scroll < 0)
        scroll = 0;
    scroll -= scroll % cols;
    if (selected < scroll)
        scroll = selected - (selected % cols);
    /* Flooring a scroll that landed one cell into the next row hides that
       row. Step whole rows until the selection is inside the page. */
    while (selected >= scroll + page) {
        if (scroll > selected || cols > INT_MAX - scroll)
            break;
        scroll += cols;
    }
    return scroll;
}

OnionRect onion_title_rect(int text_w, int text_h, int max_w)
{
    OnionRect rect;
    int y;

    if (text_w < 0)
        text_w = 0;
    if (text_h < 0)
        text_h = 0;
    y = 30 - text_h / 2;
    if (y < 2)
        y = 2;
    if (max_w > 0 && text_w > max_w)
        text_w = max_w;
    rect.x = 16;
    rect.y = y;
    rect.w = text_w;
    rect.h = text_h;
    return rect;
}

int onion_footer_top(int screen_h)
{
    return screen_h - 26;
}

void recents_page(int count, int selected, int *scroll, int *page, int *pages)
{
    int pages_n = 0;
    int page_n = 0;
    int scroll_n = 0;
    if (count < 0)
        count = 0;
    if (count > 0) {
        if (selected < 0)
            selected = 0;
        if (selected >= count)
            selected = count - 1;
        pages_n = (count + 1) / 2;
        scroll_n = (selected / 2) * 2;
        page_n = scroll_n / 2 + 1;
    }
    if (scroll)
        *scroll = scroll_n;
    if (page)
        *page = page_n;
    if (pages)
        *pages = pages_n;
}

static int page_settle(int selected, int count, int direction,
                       int (*skippable)(int index, void *user), void *user)
{
    int step = direction < 0 ? -1 : 1;
    int i;
    if (!skippable || count <= 0)
        return selected;
    if (selected < 0)
        selected = 0;
    if (selected >= count)
        selected = count - 1;
    for (i = selected; i >= 0 && i < count; i += step) {
        if (!skippable(i, user))
            return i;
    }
    for (i = selected - step; i >= 0 && i < count; i -= step) {
        if (!skippable(i, user))
            return i;
    }
    return selected;
}

void list_page_move(int *selected, int *scroll, int count, int page, int direction,
                    int (*skippable)(int index, void *user), void *user)
{
    int next;
    if (!selected || !scroll)
        return;
    if (page < 1)
        page = 1;
    if (count < 0)
        count = 0;
    if (count == 0) {
        *selected = 0;
        *scroll = 0;
        return;
    }
    if (*selected < 0)
        *selected = 0;
    if (*selected >= count)
        *selected = count - 1;
    if (*scroll < 0)
        *scroll = 0;
    if (direction == 0)
        return;
    if (direction > 0)
        direction = 1;
    else
        direction = -1;

    if (count <= page) {
        *scroll = 0;
        *selected = direction > 0 ? count - 1 : 0;
    } else if (direction > 0) {
        next = *selected + page;
        if (next >= count) {
            *selected = count - 1;
            if (*selected >= *scroll + page)
                *scroll = *selected - page + 1;
        } else {
            *selected = next;
            *scroll += page;
        }
    } else {
        next = *selected - page;
        if (next < 0) {
            *selected = 0;
            *scroll = 0;
        } else {
            *selected = next;
            *scroll -= page;
        }
    }
    if (*scroll < 0)
        *scroll = 0;
    *selected = page_settle(*selected, count, direction, skippable, user);
    if (*selected < *scroll)
        *scroll = *selected;
    if (*selected >= *scroll + page)
        *scroll = *selected - page + 1;
    if (*scroll < 0)
        *scroll = 0;
    if (*scroll > count - 1)
        *scroll = count - 1;
}

void list_reveal_trailing(int selected, int *scroll, int count, int page,
                          int (*skippable)(int index, void *user), void *user)
{
    int last;
    int last_sel;
    int i;
    if (!scroll || count <= 0)
        return;
    if (page < 1)
        page = 1;
    last = count - 1;
    last_sel = last;
    if (skippable) {
        last_sel = -1;
        for (i = last; i >= 0; i--) {
            if (!skippable(i, user)) {
                last_sel = i;
                break;
            }
        }
    }
    /* Nothing selectable, or the cursor is not on the last choosable row. */
    if (last_sel < 0 || selected != last_sel)
        return;
    if (last < *scroll + page)
        return;
    *scroll = last - page + 1;
    if (*scroll < 0)
        *scroll = 0;
    if (selected < *scroll)
        *scroll = selected;
}

void str_copy(char *dst, size_t dst_len, const char *src)
{
    size_t i;
    if (!dst || dst_len == 0)
        return;
    if (!src)
        src = "";
    for (i = 0; i + 1 < dst_len && src[i]; i++)
        dst[i] = src[i];
    dst[i] = '\0';
}

void str_tolower_copy(char *dst, size_t dst_len, const char *src)
{
    size_t i;
    if (!dst || dst_len == 0)
        return;
    if (!src)
        src = "";
    for (i = 0; i + 1 < dst_len && src[i]; i++)
        dst[i] = (char)tolower((unsigned char)src[i]);
    dst[i] = '\0';
}

int str_ends_with_ci(const char *text, const char *suffix)
{
    size_t text_len;
    size_t suffix_len;
    size_t i;
    if (!text || !suffix)
        return 0;
    text_len = strlen(text);
    suffix_len = strlen(suffix);
    if (suffix_len > text_len)
        return 0;
    for (i = 0; i < suffix_len; i++) {
        unsigned char a = (unsigned char)text[text_len - suffix_len + i];
        unsigned char b = (unsigned char)suffix[i];
        if (tolower(a) != tolower(b))
            return 0;
    }
    return 1;
}

char *read_file(const char *path, size_t *out_len)
{
    FILE *file;
    long size;
    char *buf;
    if (out_len)
        *out_len = 0;
    file = fopen(path, "rb");
    if (!file)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    size = ftell(file);
    if (size < 0) {
        fclose(file);
        return NULL;
    }
    rewind(file);
    buf = malloc((size_t)size + 1);
    if (!buf) {
        fclose(file);
        return NULL;
    }
    if (size > 0 && fread(buf, 1, (size_t)size, file) != (size_t)size) {
        free(buf);
        fclose(file);
        return NULL;
    }
    buf[size] = '\0';
    fclose(file);
    if (out_len)
        *out_len = (size_t)size;
    return buf;
}

int file_exists(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int dir_exists(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int path_stamp(const char *path, FileStamp *out)
{
    struct stat st;
    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (!path || stat(path, &st) != 0 || !S_ISREG(st.st_mode))
        return 0;
    out->sec = st.st_mtime;
    out->size = st.st_size;
#if defined(__APPLE__)
    out->nsec = st.st_mtimespec.tv_nsec;
#else
    out->nsec = st.st_mtim.tv_nsec;
#endif
    return 1;
}

int path_stamp_equal(const FileStamp *a, const FileStamp *b)
{
    if (!a || !b)
        return 0;
    return a->sec == b->sec && a->nsec == b->nsec && a->size == b->size;
}

void note_ui_ready(void)
{
    static int done;
    const char *path;
    FILE *uptime;
    FILE *out;
    char uptime_line[64];
    char kmsg_line[96];
    int kmsg;

    if (done)
        return;
    done = 1;

    path = getenv("REDIVIVA_UI_READY_PATH");
    if (!path || !path[0])
        path = "/run/rediviva-ui-ready";

    uptime = fopen("/proc/uptime", "r");
    if (!uptime)
        return;
    if (!fgets(uptime_line, sizeof(uptime_line), uptime)) {
        fclose(uptime);
        return;
    }
    fclose(uptime);

    out = fopen(path, "w");
    if (out) {
        fputs(uptime_line, out);
        fclose(out);
    }

    /* Optional journal line. Ignore a missing or unwritable /dev/kmsg. */
    kmsg = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (kmsg >= 0) {
        snprintf(kmsg_line, sizeof(kmsg_line), "rediviva_boot: ui_ready %s",
                 uptime_line);
        if (write(kmsg, kmsg_line, strlen(kmsg_line)) < 0) {
            /* ignored */
        }
        close(kmsg);
    }
}
