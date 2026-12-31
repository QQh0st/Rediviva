#ifndef ONION_THEME_H
#define ONION_THEME_H

#include <stddef.h>

#define THEME_MAX_DISCOVERED 256
#define THEME_MANIFEST "theme.json"

typedef struct ThemeColor {
    unsigned char r, g, b;
    int set;
} ThemeColor;

typedef struct ThemeShadow {
    int dx;
    int dy;
    int alpha; /* 0 = disabled */
    ThemeColor color;
} ThemeShadow;

typedef struct ThemeFontRole {
    char file[512]; /* resolved absolute path after load */
    char name[128]; /* basename from theme.json */
    int size;
    int bold;
    int outline; /* 0 = none; passed to TTF_SetFontOutline */
    ThemeShadow shadow;
    ThemeColor color;
} ThemeFontRole;

typedef struct Theme {
    char name[128];
    char dir[512];
    int format;

    ThemeFontRole title;
    ThemeFontRole list;
    ThemeFontRole hint;
    ThemeFontRole grid;
    ThemeFontRole battery;

    /* Legacy-sized grid metrics (layout). */
    int grid1x4;
    int grid3x4;

    int battery_visible;
    int clock_visible;
    int wifi_visible;
    /* 0 small, 1 medium, 2 large. Large applies to list views and Game Info. */
    int text_size;

    int hide_icon_labels;
    int hide_hints;

    int list_row_h;
    int list_text_pad_x;
    int home_icon_slots;
    int systems_cols;
    int systems_rows;
    int footer_y;

    /* Relative asset paths inside the theme dir (may include subdirs). */
    char asset_background[256];
    char asset_list_row[256];
    char asset_list_row_large[256];
    char asset_topbar[256];
    char asset_preview_frame[256];
    char asset_footer[256];

    ThemeColor page_color;
    ThemeColor total_color;
    ThemeColor grid_color;
    ThemeColor grid_selected;
    ThemeColor highlight;
    ThemeColor background;
    ThemeColor icon; /* optional; unset keeps the historical glyph color */

    /* Volume and brightness bars, and the other mako popups. Colors are
       opaque #RRGGBB. opacity is 0-100 and is applied when the popup is
       shown. Missing keys keep the fallbacks filled in by theme_load. */
    ThemeColor osd_fill;
    ThemeColor osd_track;
    ThemeColor osd_border;
    ThemeColor osd_text;
    ThemeColor osd_icon;
    int osd_opacity;

    /* Compatibility aliases used widely in ui.c (point at role paths/sizes/colors). */
    char title_font[512];
    char list_font[512];
    char hint_font[512];
    char grid_font[512];
    char font_file[512];
    int title_size;
    int list_size;
    int hint_size;
    ThemeColor title_color;
    ThemeColor hint_color;
    ThemeColor list_color;
    ThemeColor battery_color;

    /* Battery fill. The rating label uses these same keys: green for the
       three positive tiers, amber for Mixed, red for the two negative tiers. */
    ThemeColor battery_green;
    ThemeColor battery_amber;
    ThemeColor battery_red;
} Theme;

typedef struct ThemeInfo {
    char name[128];
    char dir[512];
} ThemeInfo;

void theme_defaults(Theme *theme);
int theme_load(Theme *theme, const char *dir);
int theme_asset(const Theme *theme, const char *name, char *dst, size_t dst_len);
/* Active theme first, then <share>/themes/default. Fonts fall back through
   the share directory the same way. Returns 0 when neither copy exists. */
int theme_asset_or_default(const Theme *theme, const char *share_dir, const char *name,
                           char *dst, size_t dst_len);
int theme_discover(const char *const *roots, int root_count, ThemeInfo *out, int max_out);
int theme_parse_color(const char *text, ThemeColor *color);
/* Resolve a font basename: theme fonts/, share fonts/, launcher fonts,
   Liberation, Noto, then Exo 2 for a name that is not a real file. */
int theme_resolve_font(const char *theme_dir, const char *share_dir, const char *name,
                       char *dst, size_t dst_len);

int theme_settings_icon(const char *stem, const char *label, const char **normal, const char **focused);

#endif
