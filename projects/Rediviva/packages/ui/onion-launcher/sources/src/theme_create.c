#include "theme_create.h"

#include "json.h"
#include "keyboard.h"
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static const ThemeSwatch BACKGROUNDS[THEME_BG_COUNT] = {
    {"Black", {0x00, 0x00, 0x00}},
    {"Oxblood", {0x2A, 0x12, 0x15}},
    {"Plum", {0x2A, 0x18, 0x30}},
    {"Navy", {0x14, 0x20, 0x38}},
    {"Forest", {0x14, 0x26, 0x1C}},
    {"Deep Teal", {0x0E, 0x2A, 0x2E}},
    {"Charcoal", {0x2B, 0x2A, 0x28}},
    {"Slate", {0x2E, 0x36, 0x42}},
    {"DMG Green", {0xC4, 0xCF, 0xA1}},
    {"Sand", {0xEA, 0xDC, 0xC2}},
    {"Cloud", {0xE6, 0xEB, 0xEF}},
    {"Paper", {0xF2, 0xEE, 0xE6}},
};

/* Hue order: light tier, then the matching dark tier at the same offset. */
static const ThemeSwatch ACCENTS[THEME_ACCENT_COUNT] = {
    {"Coral", {0xED, 0x96, 0x96}},
    {"Apricot", {0xE5, 0x9E, 0x6B}},
    {"Marigold", {0xD3, 0xA8, 0x25}},
    {"Lime", {0x95, 0xBB, 0x21}},
    {"Clover", {0x23, 0xC8, 0x23}},
    {"Mint", {0x23, 0xC5, 0x82}},
    {"Lagoon", {0x22, 0xC1, 0xB4}},
    {"Sky", {0x60, 0xB7, 0xE3}},
    {"Cornflower", {0x8F, 0xAE, 0xEB}},
    {"Lavender", {0xC0, 0x9F, 0xEE}},
    {"Fuchsia", {0xEB, 0x8B, 0xEB}},
    {"Rose", {0xEC, 0x93, 0xB8}},
    {"Ivory", {0xF4, 0xEB, 0xDD}},
    {"Orchid", {0xE8, 0xA0, 0xCC}},
    {"Champagne", {0xD8, 0xBC, 0x7E}},
    {"White", {0xFF, 0xFF, 0xFF}},
    {"Crimson", {0x8B, 0x1E, 0x1E}},
    {"Rust", {0x6E, 0x3B, 0x17}},
    {"Bronze", {0x57, 0x46, 0x13}},
    {"Olive", {0x3E, 0x4E, 0x11}},
    {"Pine", {0x12, 0x54, 0x12}},
    {"Evergreen", {0x11, 0x52, 0x37}},
    {"Peacock", {0x11, 0x51, 0x4C}},
    {"Ocean", {0x16, 0x4D, 0x69}},
    {"Cobalt", {0x1F, 0x44, 0x90}},
    {"Violet", {0x5C, 0x24, 0xAB}},
    {"Mulberry", {0x7C, 0x1A, 0x7C}},
    {"Raspberry", {0x87, 0x1D, 0x49}},
    {"Espresso", {0x24, 0x21, 0x1F}},
    {"Deep Orchid", {0xA8, 0x32, 0x6E}},
    {"Antique Gold", {0x5E, 0x4B, 0x2A}},
    {"Ink", {0x00, 0x00, 0x00}},
};

static const char *const FONT_LABELS[THEME_FONT_COUNT] = {
    "Roboto",
    "Exo 2",
    "Inter",
    "IBM Plex Mono",
    "Atkinson Hyperlegible",
    "Pixelify Sans",
    "Fredoka",
    "Barlow Condensed",
    "Lora",
};

static const Rgb PALETTE_BG = {0x2B, 0x2A, 0x28};
static const Rgb PALETTE_HI = {0xE8, 0xA0, 0xCC};
static const Rgb PALETTE_HINT = {0xD8, 0xBC, 0x7E};
static const Rgb PALETTE_LIST = {0xF4, 0xEB, 0xDD};

const ThemeSwatch *theme_backgrounds(void)
{
    return BACKGROUNDS;
}

const ThemeSwatch *theme_accents(void)
{
    return ACCENTS;
}

const char *theme_font_label(int index)
{
    if (index < 0 || index >= THEME_FONT_COUNT)
        return FONT_LABELS[0];
    return FONT_LABELS[index];
}

const char *theme_size_label(ThemeTextSize size)
{
    if (size == THEME_SIZE_SMALL)
        return "Small";
    if (size == THEME_SIZE_LARGE)
        return "Large";
    return "Medium";
}

const char *theme_create_row_label(ThemeCreateRow row)
{
    switch (row) {
    case TC_NAME:
        return "Name";
    case TC_BACKGROUND:
        return "Background";
    case TC_HIGHLIGHT:
        return "Highlight";
    case TC_LIST:
        return "List";
    case TC_HINT:
        return "Hint";
    case TC_FONT:
        return "Font";
    case TC_SIZE:
        return "Text size";
    case TC_BATTERY:
        return "Show Battery";
    case TC_CLOCK:
        return "Show Clock";
    case TC_WIFI:
        return "Show Wi-Fi";
    case TC_SAVE:
        return "Save";
    case TC_APPLY:
        return "Apply";
    default:
        return "";
    }
}

Rgb theme_rgb_from(ThemeColor color, unsigned char r, unsigned char g, unsigned char b)
{
    Rgb out;
    if (color.set) {
        out.r = color.r;
        out.g = color.g;
        out.b = color.b;
    } else {
        out.r = r;
        out.g = g;
        out.b = b;
    }
    return out;
}

ThemeColor theme_color_from_rgb(Rgb color)
{
    ThemeColor out;
    out.r = color.r;
    out.g = color.g;
    out.b = color.b;
    out.set = 1;
    return out;
}

int theme_accent_passes(Rgb accent, Rgb background)
{
    return contrast_passes_text(accent, background);
}

int theme_filter_accents(Rgb background, int *out_index, int max_out)
{
    int i;
    int n = 0;
    for (i = 0; i < THEME_ACCENT_COUNT; i++) {
        if (!theme_accent_passes(ACCENTS[i].color, background))
            continue;
        if (out_index && n < max_out)
            out_index[n] = i;
        n++;
    }
    return n;
}

static int rgb_equal(Rgb a, Rgb b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static int accent_index_of(Rgb color)
{
    int i;
    for (i = 0; i < THEME_ACCENT_COUNT; i++) {
        if (rgb_equal(ACCENTS[i].color, color))
            return i;
    }
    return -1;
}

int theme_nearest_passing(Rgb current, Rgb background)
{
    int filtered[THEME_ACCENT_COUNT];
    int n = theme_filter_accents(background, filtered, THEME_ACCENT_COUNT);
    int current_index = accent_index_of(current);
    int best = -1;
    int best_dist = THEME_ACCENT_COUNT + 1;
    int i;

    if (n <= 0)
        return 0;
    if (theme_accent_passes(current, background) && current_index >= 0)
        return current_index;
    if (current_index < 0)
        current_index = 0;
    for (i = 0; i < n; i++) {
        int dist = filtered[i] - current_index;
        int wrap;
        if (dist < 0)
            dist = -dist;
        wrap = THEME_ACCENT_COUNT - dist;
        if (wrap < dist)
            dist = wrap;
        if (dist < best_dist) {
            best_dist = dist;
            best = filtered[i];
        }
    }
    return best < 0 ? filtered[0] : best;
}

static Rgb draft_bg(const ThemeDraft *draft)
{
    int index = draft ? draft->bg_index : 6;
    if (index < 0 || index >= THEME_BG_COUNT)
        index = 6;
    return BACKGROUNDS[index].color;
}

static int color_used(Rgb color, const Rgb *used, int used_count)
{
    int i;
    for (i = 0; i < used_count; i++) {
        if (rgb_equal(color, used[i]))
            return 1;
    }
    return 0;
}

/* Light index i pairs with dark index i+16. */
static int parallel_accent(int index)
{
    if (index < 0 || index >= THEME_ACCENT_COUNT)
        return -1;
    return index < THEME_ACCENT_COUNT / 2 ? index + THEME_ACCENT_COUNT / 2
                                          : index - THEME_ACCENT_COUNT / 2;
}

/* Next passing swatch in hue order that no earlier row already took. */
static int next_passing_unused(Rgb background, int start, const Rgb *used, int used_count)
{
    int step;
    if (start < 0)
        start = 0;
    for (step = 0; step < THEME_ACCENT_COUNT; step++) {
        int index = (start + step) % THEME_ACCENT_COUNT;
        if (!theme_accent_passes(ACCENTS[index].color, background))
            continue;
        if (color_used(ACCENTS[index].color, used, used_count))
            continue;
        return index;
    }
    return 0;
}

/* Keep a passing unused color. A named swatch that fails moves to the same
   slot in the other tier. A later row that would collide walks hue order. */
static void remap_accent(Rgb *color, Rgb background, Rgb *used, int *used_count)
{
    int index;
    int other;
    int chosen;

    if (!color)
        return;
    index = accent_index_of(*color);
    if (theme_accent_passes(*color, background) && !color_used(*color, used, *used_count)) {
        used[(*used_count)++] = *color;
        return;
    }
    other = parallel_accent(index);
    if (other >= 0 && theme_accent_passes(ACCENTS[other].color, background) &&
        !color_used(ACCENTS[other].color, used, *used_count)) {
        chosen = other;
    } else {
        chosen = next_passing_unused(background, other >= 0 ? other : 0, used, *used_count);
    }
    *color = ACCENTS[chosen].color;
    used[(*used_count)++] = *color;
}

void theme_draft_refilter(ThemeDraft *draft)
{
    Rgb bg;
    Rgb used[3];
    int used_count = 0;

    if (!draft)
        return;
    bg = draft_bg(draft);
    remap_accent(&draft->highlight, bg, used, &used_count);
    remap_accent(&draft->list, bg, used, &used_count);
    remap_accent(&draft->hint, bg, used, &used_count);
}

const char *theme_accent_name(Rgb color)
{
    int index = accent_index_of(color);
    if (index < 0)
        return NULL;
    return ACCENTS[index].name;
}

int theme_next_custom_index(const char *state_dir)
{
    char root[576];
    DIR *dir;
    struct dirent *entry;
    int max_n = 0;

    if (!state_dir || !state_dir[0])
        return 1;
    snprintf(root, sizeof(root), "%s/themes", state_dir);
    dir = opendir(root);
    if (!dir)
        return 1;
    while ((entry = readdir(dir)) != NULL) {
        int n = 0;
        if (sscanf(entry->d_name, "Custom %d", &n) == 1 && n > max_n)
            max_n = n;
    }
    closedir(dir);
    return max_n + 1;
}

void theme_draft_defaults(ThemeDraft *draft, const char *state_dir)
{
    int n;
    if (!draft)
        return;
    memset(draft, 0, sizeof(*draft));
    n = theme_next_custom_index(state_dir);
    snprintf(draft->name, sizeof(draft->name), "Custom %d", n);
    draft->bg_index = 6; /* Charcoal, the Default page */
    draft->highlight = ACCENTS[13].color; /* Orchid */
    draft->list = ACCENTS[12].color;      /* Ivory */
    draft->hint = ACCENTS[14].color;      /* Champagne */
    draft->font_index = 0;
    draft->text_size = THEME_SIZE_MEDIUM;
    draft->battery_visible = 1;
    draft->clock_visible = 1;
    draft->wifi_visible = 1;
}

void theme_draft_cycle_bg(ThemeDraft *draft, int sign)
{
    if (!draft || sign == 0)
        return;
    draft->bg_index += sign > 0 ? 1 : -1;
    if (draft->bg_index < 0)
        draft->bg_index = THEME_BG_COUNT - 1;
    if (draft->bg_index >= THEME_BG_COUNT)
        draft->bg_index = 0;
    theme_draft_refilter(draft);
}

void theme_draft_cycle_accent(ThemeDraft *draft, int role, int sign)
{
    Rgb *color;
    Rgb bg;
    int filtered[THEME_ACCENT_COUNT];
    int n;
    int i;
    int at = 0;

    if (!draft || sign == 0)
        return;
    if (role == TC_HIGHLIGHT)
        color = &draft->highlight;
    else if (role == TC_LIST)
        color = &draft->list;
    else if (role == TC_HINT)
        color = &draft->hint;
    else
        return;
    bg = draft_bg(draft);
    n = theme_filter_accents(bg, filtered, THEME_ACCENT_COUNT);
    if (n <= 0)
        return;
    for (i = 0; i < n; i++) {
        if (rgb_equal(ACCENTS[filtered[i]].color, *color)) {
            at = i;
            break;
        }
    }
    at += sign > 0 ? 1 : -1;
    if (at < 0)
        at = n - 1;
    if (at >= n)
        at = 0;
    *color = ACCENTS[filtered[at]].color;
}

void theme_draft_cycle_font(ThemeDraft *draft, int sign)
{
    if (!draft || sign == 0)
        return;
    draft->font_index += sign > 0 ? 1 : -1;
    if (draft->font_index < 0)
        draft->font_index = THEME_FONT_COUNT - 1;
    if (draft->font_index >= THEME_FONT_COUNT)
        draft->font_index = 0;
}

void theme_draft_cycle_size(ThemeDraft *draft, int sign)
{
    int size;
    if (!draft || sign == 0)
        return;
    size = (int)draft->text_size + (sign > 0 ? 1 : -1);
    if (size < 0)
        size = 2;
    if (size > 2)
        size = 0;
    draft->text_size = (ThemeTextSize)size;
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return 0;
}

static char hex_digit(int value)
{
    value &= 15;
    return (char)(value < 10 ? '0' + value : 'A' + (value - 10));
}

void hex_edit_open(HexEdit *edit, int role, Rgb color)
{
    if (!edit)
        return;
    snprintf(edit->digits, sizeof(edit->digits), "%02X%02X%02X", color.r, color.g, color.b);
    edit->slot = 0;
    edit->role = role;
}

void hex_edit_nudge(HexEdit *edit, int delta)
{
    int value;
    if (!edit || edit->slot < 0 || edit->slot > 5)
        return;
    value = hex_nibble(edit->digits[edit->slot]) + delta;
    while (value < 0)
        value += 16;
    edit->digits[edit->slot] = hex_digit(value);
}

void hex_edit_move(HexEdit *edit, int delta)
{
    if (!edit)
        return;
    edit->slot += delta;
    if (edit->slot < 0)
        edit->slot = 5;
    if (edit->slot > 5)
        edit->slot = 0;
}

Rgb hex_edit_color(const HexEdit *edit)
{
    Rgb color = {0, 0, 0};
    if (!edit)
        return color;
    color.r = (unsigned char)((hex_nibble(edit->digits[0]) << 4) | hex_nibble(edit->digits[1]));
    color.g = (unsigned char)((hex_nibble(edit->digits[2]) << 4) | hex_nibble(edit->digits[3]));
    color.b = (unsigned char)((hex_nibble(edit->digits[4]) << 4) | hex_nibble(edit->digits[5]));
    return color;
}

int hex_edit_warns(const HexEdit *edit, Rgb background)
{
    return !contrast_passes_text(hex_edit_color(edit), background);
}

static void font_files_for(int index, const char **title, const char **body)
{
    switch (index) {
    case 1:
        *title = "Exo2-Bold.ttf";
        *body = "Exo2-Bold.ttf";
        break;
    case 2:
        *title = "Inter-Bold.ttf";
        *body = "Inter-Regular.ttf";
        break;
    case 3:
        *title = "IBMPlexMono-SemiBold.ttf";
        *body = "IBMPlexMono-Regular.ttf";
        break;
    case 4:
        *title = "AtkinsonHyperlegible-Bold.ttf";
        *body = "AtkinsonHyperlegible-Regular.ttf";
        break;
    case 5:
        *title = "PixelifySans[wght].ttf";
        *body = "PixelifySans[wght].ttf";
        break;
    case 6:
        *title = "Fredoka[wdth,wght].ttf";
        *body = "Fredoka[wdth,wght].ttf";
        break;
    case 7:
        *title = "BarlowCondensed-Medium.ttf";
        *body = "BarlowCondensed-Regular.ttf";
        break;
    case 8:
        *title = "Lora[wght].ttf";
        *body = "Lora[wght].ttf";
        break;
    default:
        *title = "Roboto-Medium.ttf";
        *body = "Roboto-Regular.ttf";
        break;
    }
}

static void sizes_for(ThemeTextSize size, int *title, int *list, int *hint, int *grid, int *grid3)
{
    if (size == THEME_SIZE_SMALL) {
        *title = 22;
        *list = 18;
        *hint = 13;
        *grid = 18;
        *grid3 = 14;
        return;
    }
    if (size == THEME_SIZE_LARGE) {
        /* Large is stored on the list roles. Home and the system grid keep
           the medium caption sizes written below. */
        *title = 34;
        *list = 30;
        *hint = 20;
        *grid = 22;
        *grid3 = 16;
        return;
    }
    *title = 28;
    *list = 24;
    *hint = 16;
    *grid = 22;
    *grid3 = 16;
}

void theme_draft_apply_theme(const ThemeDraft *draft, Theme *theme)
{
    const char *title_file;
    const char *body_file;
    int title_size, list_size, hint_size, grid_size, grid3;
    Rgb bg;
    char hex[8];

    if (!draft || !theme)
        return;
    theme_defaults(theme);
    str_copy(theme->name, sizeof(theme->name), draft->name);
    bg = draft_bg(draft);
    theme->background = theme_color_from_rgb(bg);
    theme->highlight = theme_color_from_rgb(draft->highlight);
    theme->list.color = theme_color_from_rgb(draft->list);
    theme->title.color = theme_color_from_rgb(draft->list);
    theme->grid_color = theme_color_from_rgb(draft->list);
    theme->grid.color = theme->grid_color;
    theme->hint.color = theme_color_from_rgb(draft->hint);
    theme->page_color = theme_color_from_rgb(draft->hint);
    theme->total_color = theme_color_from_rgb(draft->hint);
    theme->battery.color = theme_color_from_rgb(draft->hint);
    theme->icon = theme_color_from_rgb(draft->hint);
    theme->grid_selected = theme_color_from_rgb(bg);
    theme->battery_visible = draft->battery_visible;
    theme->clock_visible = draft->clock_visible;
    theme->wifi_visible = draft->wifi_visible;
    theme->text_size = (int)draft->text_size;
    sizes_for(draft->text_size, &title_size, &list_size, &hint_size, &grid_size, &grid3);
    theme->title.size = title_size;
    theme->list.size = list_size;
    theme->hint.size = hint_size;
    theme->battery.size = hint_size > 14 ? 14 : hint_size;
    theme->grid.size = grid_size;
    theme->grid1x4 = grid_size;
    theme->grid3x4 = grid3;
    font_files_for(draft->font_index, &title_file, &body_file);
    str_copy(theme->title.name, sizeof(theme->title.name), title_file);
    str_copy(theme->list.name, sizeof(theme->list.name), body_file);
    str_copy(theme->hint.name, sizeof(theme->hint.name), body_file);
    str_copy(theme->grid.name, sizeof(theme->grid.name), body_file);
    str_copy(theme->battery.name, sizeof(theme->battery.name), title_file);
    contrast_hex(bg, hex, sizeof(hex));
    (void)hex;
    theme->list.bold = 0;
    theme->title.bold = 0;
}

int theme_draft_write_json(const ThemeDraft *draft, const char *path)
{
    FILE *file;
    const char *title_file;
    const char *body_file;
    int title_size, list_size, hint_size, grid_size, grid3;
    char bg[8], hi[8], list[8], hint[8], name_esc[160];
    Rgb page;

    if (!draft || !path)
        return -1;
    page = draft_bg(draft);
    contrast_hex(page, bg, sizeof(bg));
    contrast_hex(draft->highlight, hi, sizeof(hi));
    contrast_hex(draft->list, list, sizeof(list));
    contrast_hex(draft->hint, hint, sizeof(hint));
    if (json_escape(name_esc, sizeof(name_esc), draft->name) != 0)
        return -1;
    font_files_for(draft->font_index, &title_file, &body_file);
    sizes_for(draft->text_size, &title_size, &list_size, &hint_size, &grid_size, &grid3);
    file = fopen(path, "w");
    if (!file)
        return -1;
    fprintf(file,
            "{\n"
            "  \"format\": 1,\n"
            "  \"name\": \"%s\",\n"
            "  \"textSize\": \"%s\",\n"
            "  \"colors\": {\n"
            "    \"background\": \"%s\",\n"
            "    \"highlight\": \"%s\",\n"
            "    \"list\": \"%s\",\n"
            "    \"title\": \"%s\",\n"
            "    \"hint\": \"%s\",\n"
            "    \"page\": \"%s\",\n"
            "    \"total\": \"%s\",\n"
            "    \"battery\": \"%s\",\n"
            "    \"grid\": \"%s\",\n"
            "    \"gridSelected\": \"%s\",\n"
            "    \"icon\": \"%s\"\n"
            "  },\n"
            "  \"fonts\": {\n"
            "    \"title\": { \"file\": \"%s\", \"size\": %d, \"bold\": false, \"outline\": 0 },\n"
            "    \"list\":  { \"file\": \"%s\", \"size\": %d, \"bold\": false, \"outline\": 0 },\n"
            "    \"hint\":  { \"file\": \"%s\", \"size\": %d, \"bold\": false, \"outline\": 0 },\n"
            "    \"battery\": { \"file\": \"%s\", \"size\": 14, \"bold\": false, \"outline\": 0 },\n"
            "    \"grid\": { \"file\": \"%s\", \"size\": %d, \"bold\": false, \"outline\": 0 }\n"
            "  },\n"
            "  \"battery\": { \"visible\": %s },\n"
            "  \"clock\": { \"visible\": %s },\n"
            "  \"wifi\": { \"visible\": %s },\n"
            "  \"layout\": {\n"
            "    \"listRowH\": 60,\n"
            "    \"listTextPadX\": 20,\n"
            "    \"homeIconSlots\": 4,\n"
            "    \"systemsCols\": 4,\n"
            "    \"systemsRows\": 2,\n"
            "    \"footerY\": 450,\n"
            "    \"grid1x4\": %d,\n"
            "    \"grid3x4\": %d\n"
            "  },\n"
            "  \"hideLabels\": { \"icons\": false, \"hints\": false }\n"
            "}\n",
            name_esc, draft->text_size == THEME_SIZE_SMALL ? "small" :
                          (draft->text_size == THEME_SIZE_LARGE ? "large" : "medium"),
            bg, hi, list, list, hint, hint, hint, hint, list, bg, hint, title_file, title_size,
            body_file, list_size, body_file, hint_size, title_file, body_file, grid_size,
            draft->battery_visible ? "true" : "false", draft->clock_visible ? "true" : "false",
            draft->wifi_visible ? "true" : "false", grid_size, grid3);
    fclose(file);
    return 0;
}

int theme_draft_folder_name(const ThemeDraft *draft, char *dst, size_t dst_len)
{
    if (!dst || dst_len == 0)
        return -1;
    keyboard_sanitize_name(dst, dst_len, draft ? draft->name : "");
    if (!dst[0])
        str_copy(dst, dst_len, "Custom");
    return 0;
}

static int bundled_theme_name(const char *share_dir, const char *folder)
{
    static const char *const bundled[] = {"default", "ink", "minimalist", "dot-matrix",
                                          "Default", "Ink", "Minimalist", "Dot Matrix"};
    size_t i;
    char path[576];
    for (i = 0; i < sizeof(bundled) / sizeof(bundled[0]); i++) {
        if (strcasecmp(folder, bundled[i]) == 0)
            return 1;
    }
    if (share_dir && share_dir[0]) {
        snprintf(path, sizeof(path), "%s/themes/%s/theme.json", share_dir, folder);
        if (file_exists(path))
            return 1;
    }
    return 0;
}

int theme_draft_unique_dir(const ThemeDraft *draft, const char *state_dir, const char *share_dir,
                           char *dst, size_t dst_len)
{
    char folder[80];
    char candidate[96];
    char path[576];
    int n = 2;

    if (!dst || dst_len == 0 || !state_dir)
        return -1;
    theme_draft_folder_name(draft, folder, sizeof(folder));
    str_copy(candidate, sizeof(candidate), folder);
    for (;;) {
        snprintf(path, sizeof(path), "%s/themes/%s", state_dir, candidate);
        if (!dir_exists(path) && !bundled_theme_name(share_dir, candidate)) {
            str_copy(dst, dst_len, path);
            return 0;
        }
        snprintf(candidate, sizeof(candidate), "%s %d", folder, n);
        n++;
        if (n > 999)
            return -1;
    }
}

static int dist2(Rgb a, Rgb b)
{
    int dr = (int)a.r - (int)b.r;
    int dg = (int)a.g - (int)b.g;
    int db = (int)a.b - (int)b.b;
    return dr * dr + dg * dg + db * db;
}

void theme_map_palette_pixel(unsigned char *rgba, Rgb background, Rgb highlight, Rgb hint, Rgb list)
{
    Rgb src[4];
    Rgb dst[4];
    Rgb pixel;
    double w[4];
    double sum = 0.0;
    double r = 0.0, g = 0.0, b = 0.0;
    int i;

    if (!rgba || rgba[3] == 0)
        return;
    pixel.r = rgba[0];
    pixel.g = rgba[1];
    pixel.b = rgba[2];
    src[0] = PALETTE_BG;
    src[1] = PALETTE_HI;
    src[2] = PALETTE_HINT;
    src[3] = PALETTE_LIST;
    dst[0] = background;
    dst[1] = highlight;
    dst[2] = hint;
    dst[3] = list;
    for (i = 0; i < 4; i++) {
        int d = dist2(pixel, src[i]);
        if (d == 0) {
            rgba[0] = dst[i].r;
            rgba[1] = dst[i].g;
            rgba[2] = dst[i].b;
            return;
        }
        w[i] = 1.0 / (double)d;
        sum += w[i];
    }
    for (i = 0; i < 4; i++) {
        double t = w[i] / sum;
        r += t * dst[i].r;
        g += t * dst[i].g;
        b += t * dst[i].b;
    }
    rgba[0] = (unsigned char)(r + 0.5);
    rgba[1] = (unsigned char)(g + 0.5);
    rgba[2] = (unsigned char)(b + 0.5);
}
