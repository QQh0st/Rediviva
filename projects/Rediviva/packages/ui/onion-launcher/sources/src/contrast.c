#include "contrast.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

double contrast_channel(unsigned char channel)
{
    double value = channel / 255.0;
    if (value <= 0.04045)
        return value / 12.92;
    return pow((value + 0.055) / 1.055, 2.4);
}

double contrast_luminance(Rgb color)
{
    return 0.2126 * contrast_channel(color.r) + 0.7152 * contrast_channel(color.g) +
           0.0722 * contrast_channel(color.b);
}

double contrast_ratio_rgb(Rgb a, Rgb b)
{
    double left = contrast_luminance(a);
    double right = contrast_luminance(b);
    double hi = left > right ? left : right;
    double lo = left > right ? right : left;
    return (hi + 0.05) / (lo + 0.05);
}

int contrast_passes_text(Rgb fg, Rgb bg)
{
    return contrast_ratio_rgb(fg, bg) >= 4.5;
}

int contrast_passes_ui(Rgb fg, Rgb bg)
{
    return contrast_ratio_rgb(fg, bg) >= 3.0;
}

double contrast_hue(Rgb color)
{
    double r = color.r / 255.0;
    double g = color.g / 255.0;
    double b = color.b / 255.0;
    double max = r > g ? (r > b ? r : b) : (g > b ? g : b);
    double min = r < g ? (r < b ? r : b) : (g < b ? g : b);
    double delta = max - min;
    double hue;

    if (delta < 1e-9)
        return 0.0;
    if (max == r)
        hue = 60.0 * fmod(((g - b) / delta), 6.0);
    else if (max == g)
        hue = 60.0 * (((b - r) / delta) + 2.0);
    else
        hue = 60.0 * (((r - g) / delta) + 4.0);
    if (hue < 0.0)
        hue += 360.0;
    return hue;
}

static unsigned char clamp_byte(double value)
{
    if (value < 0.0)
        return 0;
    if (value > 255.0)
        return 255;
    return (unsigned char)(value + 0.5);
}

/* HSL with h in degrees, s and l in 0-1. */
static void rgb_to_hsl(Rgb color, double *h, double *s, double *l)
{
    double r = color.r / 255.0;
    double g = color.g / 255.0;
    double b = color.b / 255.0;
    double max = r > g ? (r > b ? r : b) : (g > b ? g : b);
    double min = r < g ? (r < b ? r : b) : (g < b ? g : b);
    double delta = max - min;

    *h = contrast_hue(color);
    *l = (max + min) / 2.0;
    if (delta < 1e-9)
        *s = 0.0;
    else
        *s = delta / (1.0 - fabs(2.0 * (*l) - 1.0));
}

static double hue_to_rgb(double p, double q, double t)
{
    if (t < 0.0)
        t += 1.0;
    if (t > 1.0)
        t -= 1.0;
    if (t < 1.0 / 6.0)
        return p + (q - p) * 6.0 * t;
    if (t < 1.0 / 2.0)
        return q;
    if (t < 2.0 / 3.0)
        return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    return p;
}

static Rgb hsl_to_rgb(double h, double s, double l)
{
    Rgb out;
    double q, p, hk;

    if (s < 1e-9) {
        out.r = out.g = out.b = clamp_byte(l * 255.0);
        return out;
    }
    q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
    p = 2.0 * l - q;
    hk = h / 360.0;
    out.r = clamp_byte(hue_to_rgb(p, q, hk + 1.0 / 3.0) * 255.0);
    out.g = clamp_byte(hue_to_rgb(p, q, hk) * 255.0);
    out.b = clamp_byte(hue_to_rgb(p, q, hk - 1.0 / 3.0) * 255.0);
    return out;
}

Rgb contrast_adjust_ui(Rgb fill, Rgb background)
{
    double h, s, l;
    double step;
    int i;
    Rgb trial = fill;

    if (contrast_passes_ui(fill, background))
        return fill;

    rgb_to_hsl(fill, &h, &s, &l);
    /* Walk lightness away from the page. Dark pages lighten the fill;
       light pages darken it. Hue and saturation stay put. */
    step = contrast_luminance(background) > 0.5 ? -0.02 : 0.02;
    for (i = 0; i < 50; i++) {
        l += step;
        if (l < 0.0)
            l = 0.0;
        if (l > 1.0)
            l = 1.0;
        trial = hsl_to_rgb(h, s, l);
        if (contrast_passes_ui(trial, background))
            return trial;
        if (l <= 0.0 || l >= 1.0)
            break;
    }
    /* Last resort: black or white, whichever clears the page. */
    {
        Rgb black = {0, 0, 0};
        Rgb white = {255, 255, 255};
        if (contrast_ratio_rgb(black, background) >= contrast_ratio_rgb(white, background))
            return black;
        return white;
    }
}

void contrast_hex(Rgb color, char *dst, size_t dst_len)
{
    if (!dst || dst_len < 8)
        return;
    snprintf(dst, dst_len, "#%02X%02X%02X", color.r, color.g, color.b);
}

int contrast_parse_hex(const char *text, Rgb *color)
{
    unsigned int r, g, b;
    if (!text || !color || text[0] != '#')
        return -1;
    if (strlen(text) == 7 && sscanf(text, "#%02x%02x%02x", &r, &g, &b) == 3) {
        color->r = (unsigned char)r;
        color->g = (unsigned char)g;
        color->b = (unsigned char)b;
        return 0;
    }
    return -1;
}
