/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "osd_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned crc_table[256];
static int crc_ready;

static void crc_init(void)
{
    unsigned i, c, k;
    for (i = 0; i < 256; i++) {
        c = i;
        for (k = 0; k < 8; k++)
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc_table[i] = c;
    }
    crc_ready = 1;
}

static unsigned crc32_bytes(const unsigned char *data, size_t len)
{
    unsigned c = 0xFFFFFFFFu;
    size_t i;
    if (!crc_ready)
        crc_init();
    for (i = 0; i < len; i++)
        c = crc_table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static unsigned adler32_bytes(const unsigned char *data, size_t len)
{
    unsigned a = 1, b = 0;
    size_t i;
    for (i = 0; i < len; i++) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

static void put_be32(unsigned char *p, unsigned value)
{
    p[0] = (unsigned char)((value >> 24) & 0xFFu);
    p[1] = (unsigned char)((value >> 16) & 0xFFu);
    p[2] = (unsigned char)((value >> 8) & 0xFFu);
    p[3] = (unsigned char)(value & 0xFFu);
}

static unsigned get_be32(const unsigned char *p)
{
    return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) |
           ((unsigned)p[2] << 8) | (unsigned)p[3];
}

static int write_chunk(FILE *file, const char type[4], const unsigned char *data, size_t len)
{
    unsigned char head[8];
    unsigned crc;
    unsigned char tail[4];
    put_be32(head, (unsigned)len);
    memcpy(head + 4, type, 4);
    if (fwrite(head, 1, 8, file) != 8)
        return -1;
    if (len && fwrite(data, 1, len, file) != len)
        return -1;
    crc = crc32_bytes((const unsigned char *)type, 4);
    /* Continue the CRC over the data. Recompute over type+data. */
    {
        unsigned char *buf = malloc(4 + len);
        if (!buf)
            return -1;
        memcpy(buf, type, 4);
        if (len)
            memcpy(buf + 4, data, len);
        crc = crc32_bytes(buf, 4 + len);
        free(buf);
    }
    put_be32(tail, crc);
    if (fwrite(tail, 1, 4, file) != 4)
        return -1;
    return 0;
}

int osd_png_write(const char *path, int width, int height, const unsigned char *rgba)
{
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t stride, raw_len, i, blocks, zlen, zpos;
    unsigned char *raw = NULL;
    unsigned char *zlib = NULL;
    unsigned char ihdr[13];
    unsigned adler;
    FILE *file;
    int y, rc = -1;

    if (!path || !rgba || width < 1 || height < 1 || width > 1024 || height > 1024)
        return -1;
    stride = (size_t)width * 4u;
    raw_len = (size_t)height * (stride + 1u);
    raw = malloc(raw_len);
    if (!raw)
        return -1;
    for (y = 0; y < height; y++) {
        raw[(size_t)y * (stride + 1u)] = 0;
        memcpy(raw + (size_t)y * (stride + 1u) + 1u, rgba + (size_t)y * stride, stride);
    }
    blocks = (raw_len + 65535u) / 65535u;
    zlen = 2u + blocks * 5u + raw_len + 4u;
    zlib = malloc(zlen);
    if (!zlib)
        goto out;
    zlib[0] = 0x78;
    zlib[1] = 0x01;
    zpos = 2;
    for (i = 0; i < blocks; i++) {
        size_t off = i * 65535u;
        size_t n = raw_len - off;
        int last = (i + 1u == blocks);
        if (n > 65535u)
            n = 65535u;
        zlib[zpos++] = (unsigned char)(last ? 1 : 0);
        zlib[zpos++] = (unsigned char)(n & 0xFFu);
        zlib[zpos++] = (unsigned char)((n >> 8) & 0xFFu);
        zlib[zpos++] = (unsigned char)((~n) & 0xFFu);
        zlib[zpos++] = (unsigned char)((~n >> 8) & 0xFFu);
        memcpy(zlib + zpos, raw + off, n);
        zpos += n;
    }
    adler = adler32_bytes(raw, raw_len);
    put_be32(zlib + zpos, adler);
    zpos += 4;

    put_be32(ihdr, (unsigned)width);
    put_be32(ihdr + 4, (unsigned)height);
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;

    file = fopen(path, "wb");
    if (!file)
        goto out;
    if (fwrite(sig, 1, 8, file) != 8 ||
        write_chunk(file, "IHDR", ihdr, 13) != 0 ||
        write_chunk(file, "IDAT", zlib, zpos) != 0 ||
        write_chunk(file, "IEND", NULL, 0) != 0) {
        fclose(file);
        remove(path);
        goto out;
    }
    if (fclose(file) != 0) {
        remove(path);
        goto out;
    }
    rc = 0;
out:
    free(raw);
    free(zlib);
    return rc;
}

static int inflate_stored(const unsigned char *src, size_t src_len, unsigned char **dst, size_t *dst_len)
{
    size_t pos, cap, used;
    unsigned char *out;
    unsigned expect, got, a, b, i;
    if (src_len < 6 || src[0] != 0x78)
        return -1;
    pos = 2;
    cap = 65536;
    used = 0;
    out = malloc(cap);
    if (!out)
        return -1;
    while (pos < src_len) {
        unsigned char header;
        size_t n;
        int last;
        if (pos + 5 > src_len)
            goto bad;
        header = src[pos++];
        last = header & 1u;
        if ((header & 6u) != 0)
            goto bad; /* only stored blocks */
        n = (size_t)src[pos] | ((size_t)src[pos + 1] << 8);
        if ((unsigned char)(~src[pos] & 0xFF) != src[pos + 2] ||
            (unsigned char)(~src[pos + 1] & 0xFF) != src[pos + 3])
            goto bad;
        pos += 4;
        if (pos + n > src_len)
            goto bad;
        if (used + n > cap) {
            size_t next = cap;
            unsigned char *grown;
            while (used + n > next)
                next *= 2;
            grown = realloc(out, next);
            if (!grown)
                goto bad;
            out = grown;
            cap = next;
        }
        memcpy(out + used, src + pos, n);
        used += n;
        pos += n;
        if (last)
            break;
    }
    if (pos + 4 > src_len)
        goto bad;
    expect = get_be32(src + pos);
    a = 1;
    b = 0;
    for (i = 0; i < used; i++) {
        a = (a + out[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    got = (b << 16) | a;
    if (got != expect)
        goto bad;
    *dst = out;
    *dst_len = used;
    return 0;
bad:
    free(out);
    return -1;
}

int osd_png_read(const char *path, int *width, int *height, unsigned char **rgba)
{
    FILE *file;
    unsigned char sig[8];
    unsigned char *idat = NULL;
    size_t idat_len = 0, idat_cap = 0;
    unsigned char *raw = NULL;
    size_t raw_len = 0;
    int w = 0, h = 0, saw_ihdr = 0, y;
    size_t stride, need;
    unsigned char *pixels = NULL;

    file = fopen(path, "rb");
    if (!file)
        return -1;
    if (fread(sig, 1, 8, file) != 8 ||
        memcmp(sig, "\211PNG\r\n\032\n", 8) != 0) {
        fclose(file);
        return -1;
    }
    for (;;) {
        unsigned char head[8];
        unsigned len, crc_file, crc;
        char type[5];
        unsigned char *data;
        if (fread(head, 1, 8, file) != 8)
            goto bad;
        len = get_be32(head);
        memcpy(type, head + 4, 4);
        type[4] = 0;
        if (len > 16u * 1024u * 1024u)
            goto bad;
        data = len ? malloc(len) : NULL;
        if (len && !data)
            goto bad;
        if (len && fread(data, 1, len, file) != len) {
            free(data);
            goto bad;
        }
        if (fread(head, 1, 4, file) != 4) {
            free(data);
            goto bad;
        }
        crc_file = get_be32(head);
        {
            unsigned char *buf = malloc(4u + len);
            if (!buf) {
                free(data);
                goto bad;
            }
            memcpy(buf, type, 4);
            if (len)
                memcpy(buf + 4, data, len);
            crc = crc32_bytes(buf, 4u + len);
            free(buf);
        }
        if (crc != crc_file) {
            free(data);
            goto bad;
        }
        if (strcmp(type, "IHDR") == 0) {
            if (len < 13 || saw_ihdr) {
                free(data);
                goto bad;
            }
            w = (int)get_be32(data);
            h = (int)get_be32(data + 4);
            if (w < 1 || h < 1 || w > 1024 || h > 1024 ||
                data[8] != 8 || data[9] != 6 || data[10] != 0 ||
                data[11] != 0 || data[12] != 0) {
                free(data);
                goto bad;
            }
            saw_ihdr = 1;
        } else if (strcmp(type, "IDAT") == 0) {
            unsigned char *grown;
            if (idat_len + len > idat_cap) {
                size_t cap = idat_cap ? idat_cap : 4096;
                while (idat_len + len > cap)
                    cap *= 2;
                grown = realloc(idat, cap);
                if (!grown) {
                    free(data);
                    goto bad;
                }
                idat = grown;
                idat_cap = cap;
            }
            if (len)
                memcpy(idat + idat_len, data, len);
            idat_len += len;
        } else if (strcmp(type, "IEND") == 0) {
            free(data);
            break;
        }
        free(data);
    }
    fclose(file);
    file = NULL;
    if (!saw_ihdr || !idat)
        goto bad;
    if (inflate_stored(idat, idat_len, &raw, &raw_len) != 0)
        goto bad;
    stride = (size_t)w * 4u;
    need = (size_t)h * (stride + 1u);
    if (raw_len < need)
        goto bad;
    pixels = malloc((size_t)w * (size_t)h * 4u);
    if (!pixels)
        goto bad;
    for (y = 0; y < h; y++) {
        if (raw[(size_t)y * (stride + 1u)] != 0)
            goto bad;
        memcpy(pixels + (size_t)y * stride, raw + (size_t)y * (stride + 1u) + 1u, stride);
    }
    free(raw);
    free(idat);
    *width = w;
    *height = h;
    *rgba = pixels;
    return 0;
bad:
    if (file)
        fclose(file);
    free(idat);
    free(raw);
    free(pixels);
    return -1;
}
