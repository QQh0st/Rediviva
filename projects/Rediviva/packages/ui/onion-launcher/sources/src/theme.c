#include "theme.h"

#include "json.h"
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static void osd_from_palette(Theme *theme);

static void color_set(ThemeColor *color, unsigned char r, unsigned char g, unsigned char b)
{
    color->r = r;
    color->g = g;
    color->b = b;
    color->set = 1;
}

static void role_defaults(ThemeFontRole *role, int size, unsigned char r, unsigned char g, unsigned char b)
{
    memset(role, 0, sizeof(*role));
    role->size = size;
    color_set(&role->color, r, g, b);
    color_set(&role->shadow.color, 0, 0, 0);
}

void theme_defaults(Theme *theme)
{
    memset(theme, 0, sizeof(*theme));
    str_copy(theme->name, sizeof(theme->name), "Default");
    theme->format = 1;
    role_defaults(&theme->title, 28, 0xF4, 0xEB, 0xDD);
    role_defaults(&theme->list, 24, 0xF4, 0xEB, 0xDD);
    theme->list.bold = 1;
    role_defaults(&theme->hint, 16, 0xD8, 0xBC, 0x7E);
    role_defaults(&theme->grid, 22, 0xF4, 0xEB, 0xDD);
    role_defaults(&theme->battery, 14, 0xD8, 0xBC, 0x7E);
    theme->grid1x4 = 22;
    theme->grid3x4 = 16;
    theme->battery_visible = 1;
    theme->clock_visible = 1;
    theme->wifi_visible = 1;
    theme->text_size = 1;
    theme->list_row_h = 60;
    theme->list_text_pad_x = 20;
    theme->home_icon_slots = 4;
    theme->systems_cols = 4;
    theme->systems_rows = 2;
    theme->footer_y = 450;
    str_copy(theme->asset_background, sizeof(theme->asset_background), "backgrounds/home.png");
    str_copy(theme->asset_list_row, sizeof(theme->asset_list_row), "backgrounds/list-row.png");
    str_copy(theme->asset_list_row_large, sizeof(theme->asset_list_row_large), "backgrounds/list-row-large.png");
    str_copy(theme->asset_topbar, sizeof(theme->asset_topbar), "backgrounds/topbar.png");
    str_copy(theme->asset_preview_frame, sizeof(theme->asset_preview_frame), "backgrounds/preview-frame.png");
    str_copy(theme->asset_footer, sizeof(theme->asset_footer), "backgrounds/footer.png");
    color_set(&theme->page_color, 0xD8, 0xBC, 0x7E);
    color_set(&theme->total_color, 0xD8, 0xBC, 0x7E);
    color_set(&theme->grid_color, 0xF4, 0xEB, 0xDD);
    color_set(&theme->grid_selected, 0x2B, 0x2A, 0x28);
    color_set(&theme->highlight, 0xE8, 0xA0, 0xCC);
    color_set(&theme->background, 0x2B, 0x2A, 0x28);
    /* The same greens, ambers, and reds the battery widget already draws. */
    color_set(&theme->battery_green, 139, 195, 74);
    color_set(&theme->battery_amber, 242, 193, 78);
    color_set(&theme->battery_red, 229, 96, 77);
    osd_from_palette(theme);
}

int theme_parse_color(const char *text, ThemeColor *color)
{
    unsigned int r, g, b;
    if (!text || text[0] != '#')
        return -1;
    if (strlen(text) == 7 && sscanf(text, "#%02x%02x%02x", &r, &g, &b) == 3) {
        color_set(color, (unsigned char)r, (unsigned char)g, (unsigned char)b);
        return 0;
    }
    if (strlen(text) == 4 && sscanf(text, "#%1x%1x%1x", &r, &g, &b) == 3) {
        color_set(color, (unsigned char)(r * 17), (unsigned char)(g * 17), (unsigned char)(b * 17));
        return 0;
    }
    return -1;
}

static void apply_color(const Json *object, const char *key, ThemeColor *color)
{
    const char *text = json_as_string(json_object_get(object, key));
    if (text)
        theme_parse_color(text, color);
}

/* Bar and glyph colors follow the palette that is in effect after `colors`
   and before a font role replaces a text color. `osd` then overrides. */
static void osd_from_palette(Theme *theme)
{
    theme->osd_fill = theme->highlight;
    theme->osd_track = theme->background;
    theme->osd_border = theme->hint.color;
    theme->osd_text = theme->title.color;
    if (theme->icon.set)
        theme->osd_icon = theme->icon;
    else
        theme->osd_icon = theme->hint.color;
    theme->osd_opacity = 85;
}

/* A whole number clamps to 0-100. Anything else (missing, a string, a
   fraction) leaves the current value, which is 85 unless a previous whole
   number set it. Values outside a 32-bit int are ignored. */
static void load_osd_opacity(const Json *osd, int *opacity)
{
    const Json *value = json_object_get(osd, "opacity");
    double num;
    int n;

    if (!value || value->type != JSON_NUMBER)
        return;
    num = value->num;
    if (num < -2147483648.0 || num > 2147483647.0)
        return;
    if (num != (double)(int)num)
        return;
    n = (int)num;
    if (n < 0)
        n = 0;
    if (n > 100)
        n = 100;
    *opacity = n;
}

static void load_osd(const Json *root, Theme *theme)
{
    const Json *osd = json_object_get(root, "osd");
    if (!osd || osd->type != JSON_OBJECT)
        return;
    apply_color(osd, "fill", &theme->osd_fill);
    apply_color(osd, "track", &theme->osd_track);
    apply_color(osd, "border", &theme->osd_border);
    apply_color(osd, "text", &theme->osd_text);
    apply_color(osd, "icon", &theme->osd_icon);
    load_osd_opacity(osd, &theme->osd_opacity);
}

static int font_name_ok(const char *name)
{
    if (!name || !name[0])
        return 0;
    if (name[0] == '/' || name[0] == '.')
        return 0;
    if (strchr(name, '/'))
        return 0;
    return 1;
}

static int try_font_path(const char *dir, const char *name, char *dst, size_t dst_len)
{
    char candidate[576];
    if (!dir || !dir[0] || !name || !name[0])
        return 0;
    snprintf(candidate, sizeof(candidate), "%s/%s", dir, name);
    if (!file_exists(candidate))
        return 0;
    str_copy(dst, dst_len, candidate);
    return 1;
}

/* Host tests point these at a temp tree. Unset, the image directories are used. */
static const char *font_dir(const char *env_name, const char *fallback)
{
    const char *value = getenv(env_name);
    if (value && value[0])
        return value;
    return fallback;
}

int theme_resolve_font(const char *theme_dir, const char *share_dir, const char *name,
                       char *dst, size_t dst_len)
{
    char share_fonts[576];
    const char *launcher_fonts;
    const char *liberation_fonts;
    const char *noto_fonts;

    dst[0] = '\0';
    if (!font_name_ok(name))
        return -1;
    launcher_fonts = font_dir("ONION_FONT_LAUNCHER", "/usr/share/onion-launcher/fonts");
    liberation_fonts = font_dir("ONION_FONT_LIBERATION", "/usr/share/fonts/liberation");
    noto_fonts = font_dir("ONION_FONT_NOTO", "/usr/share/fonts/truetype/noto-cjk");

    /* Named file, first hit wins:
       1. <theme>/fonts/<file>
       2. <theme>/<file>
       3. $ONION_SHARE/fonts/<file>
       4. launcher fonts (Roboto and Exo 2)
       5. Liberation
       6. Noto Sans CJK
       A name that is not a real file ends at Exo 2. Liberation is tried
       before Noto so a theme that names a Liberation file gets that file.
       A missing name is not replaced with Noto or with Liberation Sans Bold. */
    if (theme_dir && theme_dir[0]) {
        char fonts[576];
        snprintf(fonts, sizeof(fonts), "%s/fonts", theme_dir);
        if (try_font_path(fonts, name, dst, dst_len))
            return 0;
        if (try_font_path(theme_dir, name, dst, dst_len))
            return 0;
    }
    if (share_dir && share_dir[0]) {
        snprintf(share_fonts, sizeof(share_fonts), "%s/fonts", share_dir);
        if (try_font_path(share_fonts, name, dst, dst_len))
            return 0;
    }
    if (try_font_path(launcher_fonts, name, dst, dst_len))
        return 0;
    if (try_font_path(liberation_fonts, name, dst, dst_len))
        return 0;
    if (try_font_path(noto_fonts, name, dst, dst_len))
        return 0;
    if (strcmp(name, "Exo2-Bold.ttf") != 0 &&
        try_font_path(launcher_fonts, "Exo2-Bold.ttf", dst, dst_len))
        return 0;
    if (share_dir && share_dir[0]) {
        snprintf(share_fonts, sizeof(share_fonts), "%s/fonts", share_dir);
        if (try_font_path(share_fonts, "Exo2-Bold.ttf", dst, dst_len))
            return 0;
    }
    return -1;
}

static void sync_aliases(Theme *theme)
{
    str_copy(theme->title_font, sizeof(theme->title_font), theme->title.file);
    str_copy(theme->list_font, sizeof(theme->list_font), theme->list.file);
    str_copy(theme->hint_font, sizeof(theme->hint_font), theme->hint.file);
    str_copy(theme->grid_font, sizeof(theme->grid_font), theme->grid.file);
    str_copy(theme->font_file, sizeof(theme->font_file),
             theme->list.file[0] ? theme->list.file : theme->title.file);
    theme->title_size = theme->title.size;
    theme->list_size = theme->list.size;
    theme->hint_size = theme->hint.size;
    theme->title_color = theme->title.color;
    theme->hint_color = theme->hint.color;
    theme->list_color = theme->list.color;
    theme->battery_color = theme->battery.color;
}

static void load_shadow(const Json *object, ThemeShadow *shadow)
{
    const Json *node;
    if (!object || object->type != JSON_OBJECT)
        return;
    node = json_object_get(object, "shadow");
    if (!node || node->type != JSON_OBJECT)
        return;
    shadow->dx = json_as_int(json_object_get(node, "dx"), shadow->dx);
    shadow->dy = json_as_int(json_object_get(node, "dy"), shadow->dy);
    shadow->alpha = json_as_int(json_object_get(node, "alpha"), shadow->alpha);
    apply_color(node, "color", &shadow->color);
}

static void load_font_role(const Json *fonts, const char *key, ThemeFontRole *role,
                           const char *theme_dir, const char *share_dir)
{
    const Json *node;
    const char *file;
    if (!fonts || fonts->type != JSON_OBJECT)
        return;
    node = json_object_get(fonts, key);
    if (!node || node->type != JSON_OBJECT)
        return;
    file = json_as_string(json_object_get(node, "file"));
    if (file && file[0]) {
        str_copy(role->name, sizeof(role->name), file);
        if (font_name_ok(file)) {
            if (theme_resolve_font(theme_dir, share_dir, file, role->file, sizeof(role->file)) != 0)
                fprintf(stderr, "onion-launcher: theme font missing for %s: %s\n", key, file);
        } else {
            fprintf(stderr, "onion-launcher: rejecting absolute/relative font path for %s: %s\n", key, file);
            role->file[0] = '\0';
        }
    }
    role->size = json_as_int(json_object_get(node, "size"), role->size);
    role->bold = json_as_bool(json_object_get(node, "bold"), role->bold);
    role->outline = json_as_int(json_object_get(node, "outline"), role->outline);
    apply_color(node, "color", &role->color);
    load_shadow(node, &role->shadow);
}

static void load_string_field(const Json *object, const char *key, char *dst, size_t dst_len)
{
    const char *text;
    if (!object)
        return;
    text = json_as_string(json_object_get(object, key));
    if (text && text[0] && text[0] != '/')
        str_copy(dst, dst_len, text);
}

int theme_load(Theme *theme, const char *dir)
{
    char config_path[576];
    char *text;
    Json *root;
    const Json *colors;
    const Json *fonts;
    const Json *battery;
    const Json *layout;
    const Json *assets;
    const Json *hide;
    const char *name;
    const char *share;

    theme_defaults(theme);
    if (!dir || !dir[0])
        return -1;
    str_copy(theme->dir, sizeof(theme->dir), dir);
    snprintf(config_path, sizeof(config_path), "%s/%s", dir, THEME_MANIFEST);
    text = read_file(config_path, NULL);
    if (!text) {
        fprintf(stderr, "onion-launcher: skip theme without %s: %s\n", THEME_MANIFEST, dir);
        return -1;
    }
    root = json_parse(text);
    free(text);
    if (!root || root->type != JSON_OBJECT) {
        json_free(root);
        return -1;
    }

    theme->format = json_as_int(json_object_get(root, "format"), 1);
    name = json_as_string(json_object_get(root, "name"));
    if (name && name[0])
        str_copy(theme->name, sizeof(theme->name), name);

    colors = json_object_get(root, "colors");
    if (colors && colors->type == JSON_OBJECT) {
        apply_color(colors, "background", &theme->background);
        apply_color(colors, "highlight", &theme->highlight);
        apply_color(colors, "list", &theme->list.color);
        apply_color(colors, "listSelected", &theme->list.color);
        apply_color(colors, "title", &theme->title.color);
        apply_color(colors, "hint", &theme->hint.color);
        apply_color(colors, "page", &theme->page_color);
        apply_color(colors, "total", &theme->total_color);
        apply_color(colors, "battery", &theme->battery.color);
        apply_color(colors, "batteryGreen", &theme->battery_green);
        apply_color(colors, "batteryAmber", &theme->battery_amber);
        apply_color(colors, "batteryRed", &theme->battery_red);
        apply_color(colors, "grid", &theme->grid_color);
        apply_color(colors, "gridSelected", &theme->grid_selected);
        apply_color(colors, "icon", &theme->icon);
        theme->grid.color = theme->grid_color;
    }
    osd_from_palette(theme);
    load_osd(root, theme);

    share = getenv("ONION_SHARE");
    fonts = json_object_get(root, "fonts");
    load_font_role(fonts, "title", &theme->title, dir, share);
    load_font_role(fonts, "list", &theme->list, dir, share);
    load_font_role(fonts, "hint", &theme->hint, dir, share);
    load_font_role(fonts, "grid", &theme->grid, dir, share);
    load_font_role(fonts, "battery", &theme->battery, dir, share);

    /* Fill any unresolved role with Exo2 via resolver. */
    {
        ThemeFontRole *roles[] = {&theme->title, &theme->list, &theme->hint, &theme->grid, &theme->battery};
        int i;
        for (i = 0; i < 5; i++) {
            if (!roles[i]->file[0]) {
                theme_resolve_font(dir, share, "Exo2-Bold.ttf", roles[i]->file, sizeof(roles[i]->file));
                if (!roles[i]->name[0])
                    str_copy(roles[i]->name, sizeof(roles[i]->name), "Exo2-Bold.ttf");
            }
        }
    }

    battery = json_object_get(root, "battery");
    if (battery && battery->type == JSON_OBJECT)
        theme->battery_visible = json_as_bool(json_object_get(battery, "visible"), theme->battery_visible);
    {
        const Json *clock = json_object_get(root, "clock");
        const Json *wifi = json_object_get(root, "wifi");
        const char *text_size = json_as_string(json_object_get(root, "textSize"));
        if (clock && clock->type == JSON_OBJECT)
            theme->clock_visible = json_as_bool(json_object_get(clock, "visible"), theme->clock_visible);
        if (wifi && wifi->type == JSON_OBJECT)
            theme->wifi_visible = json_as_bool(json_object_get(wifi, "visible"), theme->wifi_visible);
        if (text_size) {
            if (strcmp(text_size, "small") == 0)
                theme->text_size = 0;
            else if (strcmp(text_size, "large") == 0)
                theme->text_size = 2;
            else
                theme->text_size = 1;
        }
    }

    layout = json_object_get(root, "layout");
    if (layout && layout->type == JSON_OBJECT) {
        theme->list_row_h = json_as_int(json_object_get(layout, "listRowH"), theme->list_row_h);
        theme->list_text_pad_x = json_as_int(json_object_get(layout, "listTextPadX"), theme->list_text_pad_x);
        theme->home_icon_slots = json_as_int(json_object_get(layout, "homeIconSlots"), theme->home_icon_slots);
        theme->systems_cols = json_as_int(json_object_get(layout, "systemsCols"), theme->systems_cols);
        theme->systems_rows = json_as_int(json_object_get(layout, "systemsRows"), theme->systems_rows);
        theme->footer_y = json_as_int(json_object_get(layout, "footerY"), theme->footer_y);
        theme->grid1x4 = json_as_int(json_object_get(layout, "grid1x4"), theme->grid1x4);
        theme->grid3x4 = json_as_int(json_object_get(layout, "grid3x4"), theme->grid3x4);
    }

    assets = json_object_get(root, "assets");
    if (assets && assets->type == JSON_OBJECT) {
        load_string_field(assets, "background", theme->asset_background, sizeof(theme->asset_background));
        load_string_field(assets, "listRow", theme->asset_list_row, sizeof(theme->asset_list_row));
        load_string_field(assets, "listRowLarge", theme->asset_list_row_large, sizeof(theme->asset_list_row_large));
        load_string_field(assets, "topbar", theme->asset_topbar, sizeof(theme->asset_topbar));
        load_string_field(assets, "previewFrame", theme->asset_preview_frame, sizeof(theme->asset_preview_frame));
        load_string_field(assets, "footer", theme->asset_footer, sizeof(theme->asset_footer));
    }

    hide = json_object_get(root, "hideLabels");
    if (hide && hide->type == JSON_OBJECT) {
        theme->hide_icon_labels = json_as_bool(json_object_get(hide, "icons"), 0);
        theme->hide_hints = json_as_bool(json_object_get(hide, "hints"), 0);
    }

    sync_aliases(theme);
    json_free(root);
    return 0;
}

int theme_asset(const Theme *theme, const char *name, char *dst, size_t dst_len)
{
    char candidate[576];
    if (!theme || !name || !dst)
        return 0;
    /* Prefer exact relative path from theme root. */
    snprintf(candidate, sizeof(candidate), "%s/%s", theme->dir, name);
    if (file_exists(candidate)) {
        str_copy(dst, dst_len, candidate);
        return 1;
    }
    snprintf(candidate, sizeof(candidate), "%s/icons/%s", theme->dir, name);
    if (file_exists(candidate)) {
        str_copy(dst, dst_len, candidate);
        return 1;
    }
    snprintf(candidate, sizeof(candidate), "%s/backgrounds/%s", theme->dir, name);
    if (file_exists(candidate)) {
        str_copy(dst, dst_len, candidate);
        return 1;
    }
    dst[0] = '\0';
    return 0;
}

int theme_asset_or_default(const Theme *theme, const char *share_dir, const char *name,
                           char *dst, size_t dst_len)
{
    char defdir[576];
    Theme fallback;
    if (theme_asset(theme, name, dst, dst_len))
        return 1;
    if (!share_dir || !share_dir[0] || !name || !name[0])
        return 0;
    snprintf(defdir, sizeof(defdir), "%s/themes/default", share_dir);
    if (theme && strcmp(theme->dir, defdir) == 0)
        return 0;
    memset(&fallback, 0, sizeof(fallback));
    str_copy(fallback.dir, sizeof(fallback.dir), defdir);
    return theme_asset(&fallback, name, dst, dst_len);
}

static void theme_label(const char *dir, const char *fallback, char *dst, size_t dst_len)
{
    char config[576];
    char *text;
    Json *root;
    const char *name;

    str_copy(dst, dst_len, fallback ? fallback : "");
    snprintf(config, sizeof(config), "%s/%s", dir, THEME_MANIFEST);
    text = read_file(config, NULL);
    if (!text)
        return;
    root = json_parse(text);
    free(text);
    name = json_as_string(json_object_get(root, "name"));
    if (name && name[0])
        str_copy(dst, dst_len, name);
    json_free(root);
}

static int theme_seen(const ThemeInfo *out, int count, const char *dir)
{
    struct stat st;
    int i;
    if (stat(dir, &st) != 0)
        return 0;
    for (i = 0; i < count; i++) {
        struct stat other;
        if (strcmp(out[i].dir, dir) == 0)
            return 1;
        if (stat(out[i].dir, &other) == 0 && other.st_dev == st.st_dev && other.st_ino == st.st_ino)
            return 1;
    }
    return 0;
}

static int discover_root(const char *root, ThemeInfo *out, int max_out, int count)
{
    DIR *dir;
    struct dirent *entry;
    if (!root || !dir_exists(root))
        return count;
    {
        char config[576];
        snprintf(config, sizeof(config), "%s/%s", root, THEME_MANIFEST);
        if (file_exists(config) && count < max_out && !theme_seen(out, count, root)) {
            const char *base = strrchr(root, '/');
            str_copy(out[count].dir, sizeof(out[count].dir), root);
            theme_label(root, base && base[1] ? base + 1 : root, out[count].name, sizeof(out[count].name));
            count++;
        }
    }
    dir = opendir(root);
    if (!dir)
        return count;
    while ((entry = readdir(dir)) != NULL && count < max_out) {
        char child[512];
        char config[576];
        if (entry->d_name[0] == '.')
            continue;
        snprintf(child, sizeof(child), "%s/%s", root, entry->d_name);
        if (!dir_exists(child))
            continue;
        snprintf(config, sizeof(config), "%s/%s", child, THEME_MANIFEST);
        if (!file_exists(config)) {
            /* Old Onion config.json themes are ignored on purpose. */
            continue;
        }
        if (theme_seen(out, count, child))
            continue;
        str_copy(out[count].dir, sizeof(out[count].dir), child);
        theme_label(child, entry->d_name, out[count].name, sizeof(out[count].name));
        count++;
    }
    closedir(dir);
    return count;
}

int theme_discover(const char *const *roots, int root_count, ThemeInfo *out, int max_out)
{
    int count = 0;
    int i;
    for (i = 0; i < root_count; i++)
        count = discover_root(roots[i], out, max_out, count);
    return count;
}

#define SETTINGS_ICON(label, slug) { label, "icon-" slug "-n.png", "icon-" slug "-f.png" }

static int label_matches(const char *label, const char *want)
{
    return label && want && strcasecmp(label, want) == 0;
}

int theme_settings_icon(const char *stem, const char *label, const char **normal, const char **focused)
{
    static const struct {
        const char *label;
        const char *normal;
        const char *focused;
    } table[] = {
        SETTINGS_ICON("Shutdown",                 "shutdown"),
        SETTINGS_ICON("Restart",                  "restart"),
        SETTINGS_ICON("Device",                   "device"),
        SETTINGS_ICON("System",                   "system"),
        SETTINGS_ICON("About",                    "about"),
        SETTINGS_ICON("Audio Output",             "audiooutput"),
        SETTINGS_ICON("System Upgrade",           "upgrade"),
        SETTINGS_ICON("Language",                 "language"),
        SETTINGS_ICON("Brightness",               "brightness"),
        SETTINGS_ICON("WIFI",                     "wifi"),
        SETTINGS_ICON("Menu sound",               "menusound"),
        SETTINGS_ICON("Sleep timer",              "sleeptimer"),
        SETTINGS_ICON("Rumble",                   "rumble"),
        SETTINGS_ICON("Clock",                    "clock"),
        SETTINGS_ICON("Themes",                   "themes"),
        SETTINGS_ICON("Stick LEDs",               "stickleds"),
        SETTINGS_ICON("Bluetooth",                "bluetooth"),
        SETTINGS_ICON("Services",                 "services"),
        SETTINGS_ICON("PortMaster",               "portmaster"),
        SETTINGS_ICON("File Manager",             "filemanager"),
        SETTINGS_ICON("Remove ._ Files",          "removedotfiles"),
        SETTINGS_ICON("Scan ScummVM Games",       "scanscummvm"),
        SETTINGS_ICON("Hidden Systems",           "system"),
        SETTINGS_ICON("Hide Ports",               "portmaster"),
        SETTINGS_ICON("Hide ScummVM",             "scummvm"),
        SETTINGS_ICON("Hide PICO-8",              "pico"),
        SETTINGS_ICON("Ports",                    "portmaster"),
        SETTINGS_ICON("ScummVM",                  "scummvm"),
        SETTINGS_ICON("PICO-8",                   "pico"),
    };
    size_t i;
    for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (label_matches(label, table[i].label) ||
            (stem && stem[0] && strcasecmp(stem, table[i].label) == 0)) {
            if (normal)
                *normal = table[i].normal;
            if (focused)
                *focused = table[i].focused;
            return 1;
        }
    }
    /* Stem slug match: "wifi" -> icon-wifi-*.png */
    if (stem && stem[0]) {
        for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
            if (table[i].normal && strstr(table[i].normal, stem)) {
                /* weaker match via stem contained in filename */
                char probe[96];
                snprintf(probe, sizeof(probe), "icon-%s-n.png", stem);
                if (strcasecmp(probe, table[i].normal) == 0) {
                    if (normal)
                        *normal = table[i].normal;
                    if (focused)
                        *focused = table[i].focused;
                    return 1;
                }
            }
        }
        {
            static char normal_buf[96];
            static char focused_buf[96];
            snprintf(normal_buf, sizeof(normal_buf), "icon-%s-n.png", stem);
            snprintf(focused_buf, sizeof(focused_buf), "icon-%s-f.png", stem);
            if (normal)
                *normal = normal_buf;
            if (focused)
                *focused = focused_buf;
            return 1;
        }
    }
    return 0;
}
