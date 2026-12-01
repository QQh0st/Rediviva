/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Tint a black-on-transparent glyph template.
 * RGB becomes the theme color. Alpha is the template coverage scaled by
 * the opacity percent: round(coverage * opacity / 100).
 */

#include "osd_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_color(const char *text, unsigned char *r, unsigned char *g, unsigned char *b)
{
    unsigned rv, gv, bv;
    if (!text || text[0] != '#')
        return -1;
    if (strlen(text) == 7 && sscanf(text, "#%02x%02x%02x", &rv, &gv, &bv) == 3) {
        *r = (unsigned char)rv;
        *g = (unsigned char)gv;
        *b = (unsigned char)bv;
        return 0;
    }
    if (strlen(text) == 4 && sscanf(text, "#%1x%1x%1x", &rv, &gv, &bv) == 3) {
        *r = (unsigned char)(rv * 17u);
        *g = (unsigned char)(gv * 17u);
        *b = (unsigned char)(bv * 17u);
        return 0;
    }
    return -1;
}

static void usage(const char *argv0)
{
    fprintf(stderr, "Usage: %s --in SRC --out DST --color #RRGGBB --opacity 0-100\n", argv0);
}

int main(int argc, char **argv)
{
    const char *in_path = NULL;
    const char *out_path = NULL;
    const char *color = NULL;
    int opacity = 85;
    int have_opacity = 0;
    int sample_only = 0;
    int i, w, h, n;
    unsigned char *rgba = NULL;
    unsigned char cr, cg, cb;
    char tmp[768];

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--in") == 0 && i + 1 < argc)
            in_path = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)
            out_path = argv[++i];
        else if (strcmp(argv[i], "--color") == 0 && i + 1 < argc)
            color = argv[++i];
        else if (strcmp(argv[i], "--opacity") == 0 && i + 1 < argc) {
            opacity = atoi(argv[++i]);
            have_opacity = 1;
        } else if (strcmp(argv[i], "--sample") == 0) {
            sample_only = 1;
        } else {
            usage(argv[0]);
            return 1;
        }
    }
    if (!in_path || (!sample_only && (!out_path || !color || !have_opacity))) {
        usage(argv[0]);
        return 1;
    }
    if (sample_only) {
        int max_a = -1, max_i = 0;
        if (osd_png_read(in_path, &w, &h, &rgba) != 0) {
            fprintf(stderr, "osd-recolor: cannot read %s\n", in_path);
            return 1;
        }
        for (i = 0; i < w * h; i++) {
            if (rgba[i * 4 + 3] > max_a) {
                max_a = rgba[i * 4 + 3];
                max_i = i;
            }
        }
        printf("width=%d\nheight=%d\ncorner=%u\nmax_a=%d\nmax_r=%u\nmax_g=%u\nmax_b=%u\n",
               w, h, (unsigned)rgba[3], max_a,
               (unsigned)rgba[max_i * 4],
               (unsigned)rgba[max_i * 4 + 1],
               (unsigned)rgba[max_i * 4 + 2]);
        free(rgba);
        return 0;
    }
    if (opacity < 0)
        opacity = 0;
    if (opacity > 100)
        opacity = 100;
    if (parse_color(color, &cr, &cg, &cb) != 0) {
        fprintf(stderr, "osd-recolor: bad color %s\n", color);
        return 1;
    }
    if (osd_png_read(in_path, &w, &h, &rgba) != 0) {
        fprintf(stderr, "osd-recolor: cannot read %s\n", in_path);
        return 1;
    }
    n = w * h;
    for (i = 0; i < n; i++) {
        unsigned char *px = rgba + (size_t)i * 4u;
        unsigned a = ((unsigned)px[3] * (unsigned)opacity + 50u) / 100u;
        px[0] = cr;
        px[1] = cg;
        px[2] = cb;
        px[3] = (unsigned char)a;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", out_path) >= (int)sizeof(tmp)) {
        free(rgba);
        return 1;
    }
    if (osd_png_write(tmp, w, h, rgba) != 0) {
        free(rgba);
        fprintf(stderr, "osd-recolor: cannot write %s\n", tmp);
        return 1;
    }
    free(rgba);
    if (rename(tmp, out_path) != 0) {
        remove(tmp);
        perror(out_path);
        return 1;
    }
    return 0;
}
