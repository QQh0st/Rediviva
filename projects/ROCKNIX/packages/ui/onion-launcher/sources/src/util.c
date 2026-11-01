#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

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
        if (scroll > selected || scroll + cols < scroll)
            break;
        scroll += cols;
    }
    return scroll;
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
