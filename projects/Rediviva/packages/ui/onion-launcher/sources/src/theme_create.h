#ifndef ONION_THEME_CREATE_H
#define ONION_THEME_CREATE_H

#include "contrast.h"
#include "theme.h"

#include <stddef.h>

#define THEME_BG_COUNT 12
#define THEME_ACCENT_COUNT 32
#define THEME_FONT_COUNT 9
#define THEME_CREATE_ROWS 12

typedef enum ThemeCreateRow {
    TC_NAME = 0,
    TC_BACKGROUND,
    TC_HIGHLIGHT,
    TC_LIST,
    TC_HINT,
    TC_FONT,
    TC_SIZE,
    TC_BATTERY,
    TC_CLOCK,
    TC_WIFI,
    TC_SAVE,
    TC_APPLY
} ThemeCreateRow;

typedef enum ThemeTextSize {
    THEME_SIZE_SMALL = 0,
    THEME_SIZE_MEDIUM,
    THEME_SIZE_LARGE
} ThemeTextSize;

typedef struct ThemeSwatch {
    const char *name;
    Rgb color;
} ThemeSwatch;

typedef struct ThemeDraft {
    char name[64];
    int bg_index;
    Rgb highlight;
    Rgb list;
    Rgb hint;
    int font_index;
    ThemeTextSize text_size;
    int battery_visible;
    int clock_visible;
    int wifi_visible;
} ThemeDraft;

typedef struct HexEdit {
    char digits[7];
    int slot;
    int role; /* TC_HIGHLIGHT, TC_LIST, or TC_HINT */
} HexEdit;

const ThemeSwatch *theme_backgrounds(void);
const ThemeSwatch *theme_accents(void);
const char *theme_font_label(int index);
const char *theme_size_label(ThemeTextSize size);
const char *theme_create_row_label(ThemeCreateRow row);
/* Named swatch for a packed color, or NULL when the color is custom. */
const char *theme_accent_name(Rgb color);

void theme_draft_defaults(ThemeDraft *draft, const char *state_dir);
int theme_accent_passes(Rgb accent, Rgb background);
int theme_filter_accents(Rgb background, int *out_index, int max_out);
int theme_nearest_passing(Rgb current, Rgb background);
void theme_draft_refilter(ThemeDraft *draft);
void theme_draft_cycle_bg(ThemeDraft *draft, int sign);
void theme_draft_cycle_accent(ThemeDraft *draft, int role, int sign);
void theme_draft_cycle_font(ThemeDraft *draft, int sign);
void theme_draft_cycle_size(ThemeDraft *draft, int sign);

void hex_edit_open(HexEdit *edit, int role, Rgb color);
void hex_edit_nudge(HexEdit *edit, int delta);
void hex_edit_move(HexEdit *edit, int delta);
Rgb hex_edit_color(const HexEdit *edit);
int hex_edit_warns(const HexEdit *edit, Rgb background);

void theme_draft_apply_theme(const ThemeDraft *draft, Theme *theme);
int theme_draft_write_json(const ThemeDraft *draft, const char *path);
int theme_draft_folder_name(const ThemeDraft *draft, char *dst, size_t dst_len);
/* Pick <state>/themes/<name>, appending a number on a clash. Never uses a
   bundled theme folder name under share_dir. */
int theme_draft_unique_dir(const ThemeDraft *draft, const char *state_dir, const char *share_dir,
                           char *dst, size_t dst_len);
int theme_next_custom_index(const char *state_dir);

/* Recolor one RGBA pixel from the Default 4-color palette. */
void theme_map_palette_pixel(unsigned char *rgba, Rgb background, Rgb highlight, Rgb hint, Rgb list);

Rgb theme_rgb_from(ThemeColor color, unsigned char r, unsigned char g, unsigned char b);
ThemeColor theme_color_from_rgb(Rgb color);

#endif
