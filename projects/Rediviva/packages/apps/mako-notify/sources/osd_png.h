/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OSD_PNG_H
#define OSD_PNG_H

/* 8-bit RGBA PNG, non-interlaced, filter 0, zlib stored blocks.
   The glyph templates and the recolored cache use only this subset. */

int osd_png_write(const char *path, int width, int height, const unsigned char *rgba);
int osd_png_read(const char *path, int *width, int *height, unsigned char **rgba);

#endif
