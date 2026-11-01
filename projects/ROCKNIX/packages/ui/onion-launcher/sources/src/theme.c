#include "theme.h"

#include "json.h"
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static void color_set(ThemeColor *color, unsigned char r, unsigned char g, unsigned char b)
{
    color->r = r;
    color->g = g;
    color->b = b;
    color->set = 1;
}

void theme_defaults(Theme *theme)
{
    memset(theme, 0, sizeof(*theme));
    str_copy(theme->name, sizeof(theme->name), "Builtin");
    theme->title_size = 28;
    theme->list_size = 24;
    theme->hint_size = 16;
    theme->grid1x4 = 22;
    theme->grid3x4 = 16;
    theme->battery_size = 14;
    theme->battery_visible = 1;
    theme->battery_align = BATTERY_ALIGN_CENTER;
    color_set(&theme->title_color, 255, 255, 255);
    color_set(&theme->hint_color, 255, 255, 255);
    color_set(&theme->list_color, 255, 255, 255);
    color_set(&theme->grid_color, 255, 255, 255);
    color_set(&theme->page_color, 255, 255, 255);
    color_set(&theme->total_color, 180, 186, 196);
    color_set(&theme->battery_color, 255, 255, 255);
    color_set(&theme->grid_selected, 255, 255, 255);
    color_set(&theme->highlight, 122, 78, 214);
    color_set(&theme->background, 18, 22, 32);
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

static int font_candidate(const char *dir, const char *base, char *dst, size_t dst_len)
{
    char candidate[576];
    if (!dir || !dir[0] || !base || !base[0])
        return 0;
    snprintf(candidate, sizeof(candidate), "%s/%s", dir, base);
    if (!file_exists(candidate))
        return 0;
    str_copy(dst, dst_len, candidate);
    return 1;
}

static void resolve_font(const Theme *theme, const char *ref, char *dst, size_t dst_len)
{
    char bundled[576];
    const char *base;
    const char *share;
    dst[0] = '\0';
    if (!ref || !ref[0])
        return;
    if (ref[0] == '/' && file_exists(ref)) {
        str_copy(dst, dst_len, ref);
        return;
    }
    if (font_candidate(theme->dir, ref, dst, dst_len))
        return;
    {
        char skin[576];
        snprintf(skin, sizeof(skin), "%s/skin", theme->dir);
        if (font_candidate(skin, ref, dst, dst_len))
            return;
    }
    base = strrchr(ref, '/');
    base = base ? base + 1 : ref;
    if (font_candidate(theme->dir, base, dst, dst_len))
        return;
    {
        char skin[576];
        snprintf(skin, sizeof(skin), "%s/skin", theme->dir);
        if (font_candidate(skin, base, dst, dst_len))
            return;
    }
    share = getenv("ONION_SHARE");
    if (share && share[0]) {
        snprintf(bundled, sizeof(bundled), "%s/fonts", share);
        if (font_candidate(bundled, base, dst, dst_len))
            return;
    }
    if (font_candidate("/usr/share/onion-launcher/fonts", base, dst, dst_len))
        return;
    if (font_candidate("/mnt/SDCARD/miyoo/app", base, dst, dst_len))
        return;
    if (font_candidate("/storage/roms/themes", base, dst, dst_len))
        return;
    if (font_candidate("/storage/games-internal/roms/themes", base, dst, dst_len))
        return;
    if (font_candidate("/storage/games-external/roms/themes", base, dst, dst_len))
        return;
    str_copy(dst, dst_len, ref);
}

int theme_load(Theme *theme, const char *dir)
{
    char config_path[576];
    char *text;
    Json *root;
    const Json *battery;
    const Json *title;
    const Json *hint;
    const Json *grid;
    const Json *list;
    const Json *hide;
    const char *name;
    const char *font;

    theme_defaults(theme);
    if (!dir || !dir[0])
        return -1;
    str_copy(theme->dir, sizeof(theme->dir), dir);
    snprintf(config_path, sizeof(config_path), "%s/config.json", dir);
    text = read_file(config_path, NULL);
    if (!text)
        return -1;
    root = json_parse(text);
    free(text);
    if (!root || root->type != JSON_OBJECT) {
        json_free(root);
        return -1;
    }

    name = json_as_string(json_object_get(root, "name"));
    if (name && name[0])
        str_copy(theme->name, sizeof(theme->name), name);
    {
        const char *highlight = json_as_string(json_object_get(root, "highlight"));
        const char *background = json_as_string(json_object_get(root, "background"));
        if (highlight)
            theme_parse_color(highlight, &theme->highlight);
        if (background)
            theme_parse_color(background, &theme->background);
    }

    battery = json_object_get(root, "batteryPercentage");
    if (battery && battery->type == JSON_OBJECT) {
        theme->battery_visible = json_as_bool(json_object_get(battery, "visible"), theme->battery_visible);
        theme->battery_size = json_as_int(json_object_get(battery, "size"), theme->battery_size);
        theme->battery_offset_x = json_as_int(json_object_get(battery, "offsetX"), 0);
        theme->battery_offset_y = json_as_int(json_object_get(battery, "offsetY"), 0);
        {
            const char *align = json_as_string(json_object_get(battery, "textAlign"));
            if (align && strcasecmp(align, "right") == 0)
                theme->battery_align = BATTERY_ALIGN_RIGHT;
            else if (align && strcasecmp(align, "center") == 0)
                theme->battery_align = BATTERY_ALIGN_CENTER;
            else if (align && strcasecmp(align, "left") == 0)
                theme->battery_align = BATTERY_ALIGN_LEFT;
        }
        font = json_as_string(json_object_get(battery, "font"));
        if (font && font[0])
            resolve_font(theme, font, theme->battery_font, sizeof(theme->battery_font));
        apply_color(battery, "color", &theme->battery_color);
    }

    title = json_object_get(root, "title");
    if (title && title->type == JSON_OBJECT) {
        theme->title_size = json_as_int(json_object_get(title, "size"), theme->title_size);
        apply_color(title, "color", &theme->title_color);
        font = json_as_string(json_object_get(title, "font"));
        resolve_font(theme, font, theme->title_font, sizeof(theme->title_font));
    }

    hint = json_object_get(root, "hint");
    if (hint && hint->type == JSON_OBJECT) {
        theme->hint_size = json_as_int(json_object_get(hint, "size"), theme->hint_size);
        apply_color(hint, "color", &theme->hint_color);
        font = json_as_string(json_object_get(hint, "font"));
        resolve_font(theme, font, theme->hint_font, sizeof(theme->hint_font));
    }

    list = json_object_get(root, "list");
    if (list && list->type == JSON_OBJECT) {
        theme->list_size = json_as_int(json_object_get(list, "size"), theme->list_size);
        apply_color(list, "color", &theme->list_color);
        font = json_as_string(json_object_get(list, "font"));
        resolve_font(theme, font, theme->list_font, sizeof(theme->list_font));
    }

    grid = json_object_get(root, "grid");
    if (grid && grid->type == JSON_OBJECT) {
        theme->grid1x4 = json_as_int(json_object_get(grid, "grid1x4"), theme->grid1x4);
        theme->grid3x4 = json_as_int(json_object_get(grid, "grid3x4"), theme->grid3x4);
        apply_color(grid, "color", &theme->grid_color);
        apply_color(grid, "selectedcolor", &theme->grid_selected);
        font = json_as_string(json_object_get(grid, "font"));
        resolve_font(theme, font, theme->grid_font, sizeof(theme->grid_font));
        if (!theme->list_font[0])
            resolve_font(theme, font, theme->list_font, sizeof(theme->list_font));
    }

    apply_color(json_object_get(root, "currentpage"), "color", &theme->page_color);
    apply_color(json_object_get(root, "total"), "color", &theme->total_color);

    hide = json_object_get(root, "hideLabels");
    if (hide && hide->type == JSON_OBJECT) {
        theme->hide_icon_labels = json_as_bool(json_object_get(hide, "icons"), 0);
        theme->hide_hints = json_as_bool(json_object_get(hide, "hints"), 0);
    }

    if (!theme->font_file[0]) {
        if (theme->list_font[0])
            str_copy(theme->font_file, sizeof(theme->font_file), theme->list_font);
        else if (theme->title_font[0])
            str_copy(theme->font_file, sizeof(theme->font_file), theme->title_font);
    }
    json_free(root);
    return 0;
}

int theme_asset(const Theme *theme, const char *name, char *dst, size_t dst_len)
{
    char candidate[576];
    if (!theme || !name || !dst)
        return 0;
    snprintf(candidate, sizeof(candidate), "%s/skin/%s", theme->dir, name);
    if (file_exists(candidate)) {
        str_copy(dst, dst_len, candidate);
        return 1;
    }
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
    dst[0] = '\0';
    return 0;
}

static void theme_label(const char *dir, const char *fallback, char *dst, size_t dst_len)
{
    char config[576];
    char *text;
    Json *root;
    const char *name;

    str_copy(dst, dst_len, fallback ? fallback : "");
    snprintf(config, sizeof(config), "%s/config.json", dir);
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
        snprintf(config, sizeof(config), "%s/config.json", root);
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
        snprintf(config, sizeof(config), "%s/config.json", child);
        if (!file_exists(config) || theme_seen(out, count, child))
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

static void icon_names(const char **primary, const char **alternate, const char *first, const char *second)
{
    if (primary)
        *primary = first;
    if (alternate)
        *alternate = second;
}

typedef struct {
    const char *label;
    const char *normal;
    const char *focused;
} SettingsIcon;

#define SETTINGS_ICON(label, slug) { label, "icon-" slug "-n.png", "icon-" slug "-f.png" }

static const SettingsIcon settings_icons[] = {
    SETTINGS_ICON("Shutdown",                 "shutdown"),
    SETTINGS_ICON("Restart",                  "restart"),
    SETTINGS_ICON("Language",                 "language"),
    SETTINGS_ICON("Brightness",               "brightness"),
    SETTINGS_ICON("WIFI",                     "wifi"),
    SETTINGS_ICON("Menu sound",               "menusound"),
    SETTINGS_ICON("Sleep timer",              "sleeptimer"),
    SETTINGS_ICON("Themes",                   "themes"),
    SETTINGS_ICON("Bluetooth",                "bluetooth"),
    SETTINGS_ICON("Services",                 "services"),
    SETTINGS_ICON("Start RetroArch (32-bit)", "retroarch32"),
    SETTINGS_ICON("Start RetroArch (64-bit)", "retroarch64"),
    SETTINGS_ICON("Start ScummVM",            "scummvm"),
    SETTINGS_ICON("PortMaster",               "portmaster"),
    SETTINGS_ICON("File Manager",             "filemanager"),
    SETTINGS_ICON("RCLONE Backup",            "rclonebackup"),
    SETTINGS_ICON("RCLONE Restore",           "rclonerestore"),
    SETTINGS_ICON("Mount NFS",                "mountnfs"),
    SETTINGS_ICON("Remove ._ Files",          "removedotfiles"),
    SETTINGS_ICON("Scan id Tech Games",       "scanidtech"),
    SETTINGS_ICON("Scan ScummVM Games",       "scanscummvm"),
};

/* Tool scripts can show up with their file extension ("Bluetooth.sh"),
   so a label matches when it equals the key, ignoring case, optionally
   followed by a short extension with no spaces in it. */
static int label_matches(const char *label, const char *key)
{
    size_t key_len = strlen(key);
    const char *rest;
    if (strncasecmp(label, key, key_len) != 0)
        return 0;
    rest = label + key_len;
    if (*rest == '\0')
        return 1;
    if (*rest != '.' || rest[1] == '\0' || strlen(rest) > 5)
        return 0;
    return strchr(rest, ' ') == NULL;
}

/* Settings rows are matched by their visible label. normal is the
   unselected icon; focused is the icon drawn on the highlight bar. */
int theme_settings_icon(const char *stem, const char *label, const char **normal, const char **focused)
{
    size_t i;
    (void)stem;
    icon_names(normal, focused, NULL, NULL);
    if (!label || !label[0])
        return 0;
    for (i = 0; i < sizeof(settings_icons) / sizeof(settings_icons[0]); i++) {
        if (label_matches(label, settings_icons[i].label)) {
            icon_names(normal, focused, settings_icons[i].normal, settings_icons[i].focused);
            return 1;
        }
    }
    return 0;
}
