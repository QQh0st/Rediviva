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

static unsigned read_u32(const unsigned char *p)
{
    return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) | ((unsigned)p[2] << 8) | p[3];
}

static unsigned read_u16(const unsigned char *p)
{
    return ((unsigned)p[0] << 8) | p[1];
}

static void write_u32(unsigned char *p, unsigned value)
{
    p[0] = (unsigned char)(value >> 24);
    p[1] = (unsigned char)(value >> 16);
    p[2] = (unsigned char)(value >> 8);
    p[3] = (unsigned char)value;
}

int unpack_ttc_face(const char *src_path, const char *dst_path)
{
    unsigned char *data;
    size_t size = 0;
    unsigned nfonts;
    unsigned face_off;
    unsigned ntables;
    unsigned i;
    unsigned cursor;
    unsigned char *out;
    FILE *file;
    const unsigned char *dir;

    if (!src_path || !dst_path)
        return -1;
    data = (unsigned char *)read_file(src_path, &size);
    if (!data)
        return -1;
    if (size < 16 || memcmp(data, "ttcf", 4) != 0) {
        free(data);
        return -1;
    }
    nfonts = read_u32(data + 8);
    if (nfonts < 1 || 12 + (size_t)nfonts * 4 > size) {
        free(data);
        return -1;
    }
    face_off = read_u32(data + 12);
    if ((size_t)face_off + 12 > size) {
        free(data);
        return -1;
    }
    ntables = read_u16(data + face_off + 4);
    if (ntables < 1 || ntables > 64 || (size_t)face_off + 12 + (size_t)ntables * 16 > size) {
        free(data);
        return -1;
    }
    dir = data + face_off + 12;
    cursor = 12 + ntables * 16;
    for (i = 0; i < ntables; i++) {
        unsigned length = read_u32(dir + i * 16 + 12);
        unsigned src_off = read_u32(dir + i * 16 + 8);
        cursor = (cursor + 3u) & ~3u;
        if ((size_t)src_off + length > size || cursor + length < cursor) {
            free(data);
            return -1;
        }
        cursor += length;
    }
    out = calloc(1, cursor);
    if (!out) {
        free(data);
        return -1;
    }
    memcpy(out, data + face_off, 12);
    cursor = 12 + ntables * 16;
    for (i = 0; i < ntables; i++) {
        unsigned length = read_u32(dir + i * 16 + 12);
        unsigned src_off = read_u32(dir + i * 16 + 8);
        cursor = (cursor + 3u) & ~3u;
        memcpy(out + 12 + i * 16, dir + i * 16, 16);
        write_u32(out + 12 + i * 16 + 8, cursor);
        memcpy(out + cursor, data + src_off, length);
        cursor += length;
    }
    free(data);
    file = fopen(dst_path, "wb");
    if (!file) {
        free(out);
        return -1;
    }
    if (fwrite(out, 1, cursor, file) != cursor) {
        fclose(file);
        free(out);
        return -1;
    }
    free(out);
    fclose(file);
    return 0;
}
