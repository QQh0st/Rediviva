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
    char battery_font[512];
    int title_size;
    int list_size;
    int hint_size;
    int grid1x4;
    int grid3x4;
    int battery_size;
    int battery_visible;
    int battery_offset_x;
    int battery_offset_y;
    int battery_align;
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

/* batteryPercentage textAlign. The percent is centered in the icon, then shifted. */
#define BATTERY_ALIGN_LEFT 0
#define BATTERY_ALIGN_CENTER 1
#define BATTERY_ALIGN_RIGHT 2

typedef struct ThemeInfo {
    char name[128];
    char dir[512];
} ThemeInfo;

void theme_defaults(Theme *theme);
int theme_load(Theme *theme, const char *dir);
int theme_asset(const Theme *theme, const char *name, char *dst, size_t dst_len);
int theme_discover(const char *const *roots, int root_count, ThemeInfo *out, int max_out);
int theme_parse_color(const char *text, ThemeColor *color);

/* Settings menu icon file names for a row label, e.g. "Shutdown" gives
   icon-shutdown-n.png (normal) and icon-shutdown-f.png (focused).
   Returns 1 when the label is a known Settings row, else 0. */
int theme_settings_icon(const char *stem, const char *label, const char **normal, const char **focused);

#endif
