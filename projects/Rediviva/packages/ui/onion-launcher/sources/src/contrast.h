#ifndef ONION_CONTRAST_H
#define ONION_CONTRAST_H

#include <stddef.h>

/* Packed 8-bit sRGB. Contrast uses the WCAG 2.x relative luminance formula. */
typedef struct Rgb {
    unsigned char r, g, b;
} Rgb;

double contrast_channel(unsigned char channel);
double contrast_luminance(Rgb color);
double contrast_ratio_rgb(Rgb a, Rgb b);
int contrast_passes_text(Rgb fg, Rgb bg);
int contrast_passes_ui(Rgb fg, Rgb bg);

/* Hue in degrees, 0 when the color is gray. */
double contrast_hue(Rgb color);

/* Keep hue. Move lightness until the pair clears 3:1, the non-text floor. */
Rgb contrast_adjust_ui(Rgb fill, Rgb background);

void contrast_hex(Rgb color, char *dst, size_t dst_len);
int contrast_parse_hex(const char *text, Rgb *color);

#endif
