#ifndef ONION_THEME_H
#define ONION_THEME_H

#include <stddef.h>

#define THEME_MAX_DISCOVERED 256

typedef struct ThemeColor {
    unsigned char r, g, b;
    int set;
} ThemeColor;

typedef struct Theme {
    char name[128];
    char dir[512];
    char font_file[512];
    char title_font[512];
    char list_font[512];
    char hint_font[512];
    char grid_font[512];
    int title_size;
    int list_size;
    int hint_size;
    int grid1x4;
    int grid3x4;
    int battery_size;
    int battery_visible;
    int battery_offset_x;
    int battery_offset_y;
    int battery_align_right;
    int hide_icon_labels;
    int hide_hints;
    ThemeColor title_color;
    ThemeColor hint_color;
    ThemeColor list_color;
    ThemeColor grid_color;
    ThemeColor grid_selected;
    ThemeColor page_color;
    ThemeColor total_color;
    ThemeColor battery_color;
    ThemeColor highlight;
    ThemeColor background;
} Theme;

typedef struct ThemeInfo {
    char name[128];
    char dir[512];
} ThemeInfo;

void theme_defaults(Theme *theme);
int theme_load(Theme *theme, const char *dir);
int theme_asset(const Theme *theme, const char *name, char *dst, size_t dst_len);
int theme_discover(const char *const *roots, int root_count, ThemeInfo *out, int max_out);
int theme_parse_color(const char *text, ThemeColor *color);

#endif
