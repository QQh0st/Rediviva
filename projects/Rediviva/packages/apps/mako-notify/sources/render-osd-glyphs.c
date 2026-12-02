/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Build-host glyph templates for the volume and brightness OSD.
 *
 * The input must be Noto Emoji monochrome (TrueType glyf outlines).
 * Noto Color Emoji is rejected: a CBDT, CBLC, COLR, CPAL, or SVG table
 * fails the run, and so does a family name that contains "Color".
 *
 * Code points, by file name:
 *   volume.png         U+1F50A  speaker with three sound waves
 *   volume-muted.png   U+1F507  speaker with cancellation stroke
 *   brightness.png     U+2600   black sun with rays
 *
 * Pixels are black (RGB 0,0,0) with the rasterizer's coverage in alpha.
 * The font file is not installed. osd-recolor tints these templates later.
 */

#include "osd_png.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CANVAS 128
#define FIT 104

static const unsigned k_points[] = {0x1F50A, 0x1F507, 0x2600};
static const char *k_files[] = {"volume.png", "volume-muted.png", "brightness.png"};

static unsigned be32(const unsigned char *p)
{
    return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) |
           ((unsigned)p[2] << 8) | (unsigned)p[3];
}

static unsigned be16(const unsigned char *p)
{
    return ((unsigned)p[0] << 8) | (unsigned)p[1];
}

static int find_table(const unsigned char *data, size_t size, const char tag[4],
                      unsigned *offset, unsigned *length)
{
    unsigned count, i;
    if (size < 12)
        return 0;
    count = be16(data + 4);
    if (12u + count * 16u > size)
        return 0;
    for (i = 0; i < count; i++) {
        const unsigned char *rec = data + 12u + i * 16u;
        if (memcmp(rec, tag, 4) == 0) {
            *offset = be32(rec + 8);
            *length = be32(rec + 12);
            if ((size_t)*offset + (size_t)*length > size)
                return 0;
            return 1;
        }
    }
    return 0;
}

static int has_table(const unsigned char *data, size_t size, const char tag[4])
{
    unsigned offset, length;
    return find_table(data, size, tag, &offset, &length);
}

/* Windows Unicode name, BMP only. Returns a malloc'd C string or NULL. */
static char *name_string(const unsigned char *name, unsigned length, int name_id)
{
    unsigned count, string_offset, i;
    const unsigned char *best = NULL;
    unsigned best_len = 0;
    char *out;
    unsigned n, o;

    if (length < 6)
        return NULL;
    count = be16(name + 2);
    string_offset = be16(name + 4);
    if (6u + count * 12u > length)
        return NULL;
    for (i = 0; i < count; i++) {
        const unsigned char *rec = name + 6u + i * 12u;
        unsigned platform = be16(rec);
        unsigned encoding = be16(rec + 2);
        unsigned id = be16(rec + 6);
        unsigned len = be16(rec + 8);
        unsigned off = be16(rec + 10);
        if (id != (unsigned)name_id || platform != 3 || encoding != 1)
            continue;
        if (string_offset + off + len > length)
            continue;
        best = name + string_offset + off;
        best_len = len;
        if (be16(rec + 4) == 0x0409)
            break;
    }
    if (!best)
        return NULL;
    out = calloc((size_t)best_len + 1u, 1);
    if (!out)
        return NULL;
    o = 0;
    for (n = 0; n + 1 < best_len; n += 2) {
        unsigned cp = be16(best + n);
        if (cp < 128)
            out[o++] = (char)cp;
        else
            out[o++] = '?';
    }
    out[o] = '\0';
    return out;
}

static int font_ok(const unsigned char *data, size_t size, char **family, char **style, char **version)
{
    static const char *banned[] = {"CBDT", "CBLC", "COLR", "CPAL", "SVG "};
    unsigned offset, length, i;
    const unsigned char *name;
    char *fam;

    *family = NULL;
    *style = NULL;
    *version = NULL;
    if (size < 12 || be32(data) != 0x00010000u) {
        fprintf(stderr, "render-osd-glyphs: not a TrueType glyf font\n");
        return -1;
    }
    for (i = 0; i < sizeof(banned) / sizeof(banned[0]); i++) {
        if (has_table(data, size, banned[i])) {
            fprintf(stderr, "render-osd-glyphs: color font table %.4s is not Noto Emoji monochrome\n",
                    banned[i]);
            return -1;
        }
    }
    if (!has_table(data, size, "glyf") || !has_table(data, size, "cmap") ||
        !find_table(data, size, "name", &offset, &length)) {
        fprintf(stderr, "render-osd-glyphs: font is missing glyf, cmap, or name\n");
        return -1;
    }
    name = data + offset;
    fam = name_string(name, length, 1);
    if (!fam) {
        fprintf(stderr, "render-osd-glyphs: font has no family name\n");
        return -1;
    }
    if (strstr(fam, "Color") != NULL) {
        fprintf(stderr, "render-osd-glyphs: family \"%s\" is not monochrome Noto Emoji\n", fam);
        free(fam);
        return -1;
    }
    *family = fam;
    *style = name_string(name, length, 2);
    *version = name_string(name, length, 5);
    return 0;
}

static int render_one(stbtt_fontinfo *font, unsigned cp, const char *path)
{
    float scale;
    int x0, y0, x1, y1, w, h, xoff, yoff, gw, gh;
    int ox, oy, x, y, ink;
    unsigned char *bitmap;
    unsigned char *rgba;

    if (stbtt_FindGlyphIndex(font, (int)cp) == 0) {
        fprintf(stderr, "render-osd-glyphs: U+%04X is missing\n", cp);
        return -1;
    }
    scale = stbtt_ScaleForPixelHeight(font, FIT);
    stbtt_GetCodepointBitmapBox(font, (int)cp, scale, scale, &x0, &y0, &x1, &y1);
    gw = x1 - x0;
    gh = y1 - y0;
    if (gw > FIT || gh > FIT) {
        float fit = (float)FIT / (float)(gw > gh ? gw : gh);
        scale *= fit;
    }
    bitmap = stbtt_GetCodepointBitmap(font, scale, scale, (int)cp, &w, &h, &xoff, &yoff);
    if (!bitmap || w < 1 || h < 1) {
        fprintf(stderr, "render-osd-glyphs: U+%04X did not rasterize\n", cp);
        if (bitmap)
            stbtt_FreeBitmap(bitmap, NULL);
        return -1;
    }
    rgba = calloc((size_t)CANVAS * CANVAS * 4u, 1);
    if (!rgba) {
        stbtt_FreeBitmap(bitmap, NULL);
        return -1;
    }
    ox = (CANVAS - w) / 2;
    oy = (CANVAS - h) / 2;
    if (ox < 0)
        ox = 0;
    if (oy < 0)
        oy = 0;
    ink = 0;
    for (y = 0; y < h && oy + y < CANVAS; y++) {
        for (x = 0; x < w && ox + x < CANVAS; x++) {
            unsigned char a = bitmap[y * w + x];
            unsigned char *px = rgba + (((size_t)(oy + y) * CANVAS) + (size_t)(ox + x)) * 4u;
            px[0] = 0;
            px[1] = 0;
            px[2] = 0;
            px[3] = a;
            if (a > 16)
                ink++;
        }
    }
    stbtt_FreeBitmap(bitmap, NULL);
    if (ink < 30) {
        fprintf(stderr, "render-osd-glyphs: U+%04X raster is empty\n", cp);
        free(rgba);
        return -1;
    }
    if (osd_png_write(path, CANVAS, CANVAS, rgba) != 0) {
        fprintf(stderr, "render-osd-glyphs: cannot write %s\n", path);
        free(rgba);
        return -1;
    }
    free(rgba);
    printf("glyph U+%04X %s\n", cp, path);
    return 0;
}

static void usage(const char *argv0)
{
    fprintf(stderr, "Usage: %s --font FILE --out DIR\n", argv0);
    fprintf(stderr, "       %s --font FILE --check\n", argv0);
}

int main(int argc, char **argv)
{
    const char *font_path = NULL;
    const char *out_dir = NULL;
    int check_only = 0;
    int have_extra = 0;
    unsigned extra = 0;
    int i;
    unsigned char *data = NULL;
    FILE *file;
    long length;
    char *family = NULL;
    char *style = NULL;
    char *version = NULL;
    stbtt_fontinfo info;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--font") == 0 && i + 1 < argc)
            font_path = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)
            out_dir = argv[++i];
        else if (strcmp(argv[i], "--check") == 0)
            check_only = 1;
        else if (strcmp(argv[i], "--require") == 0 && i + 1 < argc) {
            extra = (unsigned)strtoul(argv[++i], NULL, 16);
            have_extra = 1;
        } else {
            usage(argv[0]);
            return 1;
        }
    }
    if (!font_path || (!check_only && !out_dir)) {
        usage(argv[0]);
        return 1;
    }
    file = fopen(font_path, "rb");
    if (!file) {
        perror(font_path);
        return 1;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return 1;
    }
    length = ftell(file);
    if (length < 12 || length > 32 * 1024 * 1024) {
        fclose(file);
        fprintf(stderr, "render-osd-glyphs: unexpected font size\n");
        return 1;
    }
    rewind(file);
    data = malloc((size_t)length);
    if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return 1;
    }
    fclose(file);
    if (font_ok(data, (size_t)length, &family, &style, &version) != 0) {
        free(data);
        return 1;
    }
    printf("name=%s\n", family);
    printf("style=%s\n", style ? style : "");
    printf("version=%s\n", version ? version : "");
    if (!stbtt_InitFont(&info, data, 0)) {
        fprintf(stderr, "render-osd-glyphs: stbtt_InitFont failed\n");
        free(family);
        free(style);
        free(version);
        free(data);
        return 1;
    }
    for (i = 0; i < 3; i++) {
        int index = stbtt_FindGlyphIndex(&info, (int)k_points[i]);
        if (index == 0) {
            fprintf(stderr, "render-osd-glyphs: U+%04X is missing from %s\n", k_points[i], family);
            free(family);
            free(style);
            free(version);
            free(data);
            return 1;
        }
        printf("cmap U+%04X %d\n", k_points[i], index);
        if (!check_only) {
            char path[512];
            int n = snprintf(path, sizeof(path), "%s/%s", out_dir, k_files[i]);
            if (n < 0 || (size_t)n >= sizeof(path) || render_one(&info, k_points[i], path) != 0) {
                free(family);
                free(style);
                free(version);
                free(data);
                return 1;
            }
        }
    }
    if (have_extra) {
        int index = stbtt_FindGlyphIndex(&info, (int)extra);
        if (index == 0) {
            fprintf(stderr, "render-osd-glyphs: U+%04X is missing from %s\n", extra, family);
            free(family);
            free(style);
            free(version);
            free(data);
            return 1;
        }
        printf("cmap U+%04X %d\n", extra, index);
    }
    free(family);
    free(style);
    free(version);
    free(data);
    return 0;
}
