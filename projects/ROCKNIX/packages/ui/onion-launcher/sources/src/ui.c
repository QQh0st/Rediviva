#include "ui.h"

#include "catalog.h"
#include "lists.h"
#include "services.h"
#include "theme.h"
#include "util.h"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#endif
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define SCREEN_W 640
#define SCREEN_H 480
#define TOP_H 46
#define BOTTOM_H 34
#define LIST_ROW 52
/* MainUI's text lists: title band, then 56px rows, then the 60px tips bar. */
#define ONION_LIST_TOP 60
#define ONION_LIST_ROW 56
#define ONION_LIST_LIMIT 420
#define GRID_COLS 4
#define GRID_ROWS 3
#define UI_MAX_ITEMS 512

/* Onion's sleep row steps through these. 0 is Off. Left and right clamp. */
static const int SLEEP_CHOICES[] = {0, 1, 2, 5, 10, 15, 30};
static const int SLEEP_CHOICE_COUNT = 7;

typedef enum View {
    VIEW_HOME = 0,
    VIEW_GAMES,
    VIEW_RECENTS,
    VIEW_FAVORITES,
    VIEW_THEMES,
    VIEW_SETTINGS,
    VIEW_LANGUAGE,
    VIEW_SYSTEMS,
    VIEW_WIFI,
    VIEW_BLUETOOTH,
    VIEW_SERVICES,
    VIEW_KEYPAD,
    VIEW_NETINFO
} View;

typedef enum ItemKind {
    KIND_RECENTS = 0,
    KIND_FAVORITES,
    KIND_GAMES,
    KIND_SYSTEM,
    KIND_THEMES,
    KIND_SETTINGS,
    KIND_LANGUAGE,
    KIND_POWER,
    KIND_GAME,
    KIND_INFO,
    KIND_WIFI,
    KIND_BLUETOOTH,
    KIND_SERVICES,
    KIND_SERVICE,
    KIND_NET,
    KIND_BRIGHTNESS,
    KIND_MENUSOUND,
    KIND_SLEEP
} ItemKind;

typedef struct Item {
    ItemKind kind;
    int system_index;
    int game_index;
    int theme_index;
    char label[192];
    char icon_stem[64];
    char image[384];
    char badge[24];
} Item;

typedef struct TexCache {
    char key[512];
    SDL_Texture *tex;
} TexCache;

typedef struct App {
    Catalog catalog;
    Theme theme;
    GameList recents;
    GameList favorites;
    ThemeInfo themes[THEME_MAX_DISCOVERED];
    int theme_count;
    View view;
    View back_view;
    int home_index;
    int grid;
    Item items[UI_MAX_ITEMS];
    int item_count;
    int selected;
    int scroll;
    char title[160];
    char state_dir[512];
    char share_dir[512];
    char systems_path[512];
    char rom_prefix[512];
    const System *open_system;
    char open_dir[384];
    SDL_Window *window;
    SDL_Renderer *renderer;
    TTF_Font *font;
    TTF_Font *font_small;
    TTF_Font *font_grid;
    TTF_Font *font_grid3;
    TTF_Font *font_grid3_small;
    TTF_Font *font_title;
    TTF_Font *font_battery;
    char secret[80];
    char pending_id[128];
    int keypad_x;
    int keypad_y;
    TexCache cache[96];
    SDL_AudioDeviceID audio_dev;
    int audio_ready;
    Sint16 *bgm_pcm;
    int bgm_frames;
    int bgm_pos;
    int brightness_step;
    int menu_volume;
    int sleep_minutes;
    Uint32 last_input_ms;
    int display_asleep;
    int dump_mode;
} App;

static void mkdir_p(const char *path)
{
    char tmp[512];
    size_t len;
    size_t i;
    str_copy(tmp, sizeof(tmp), path);
    len = strlen(tmp);
    if (len == 0)
        return;
    if (tmp[len - 1] == '/')
        tmp[len - 1] = '\0';
    for (i = 1; tmp[i]; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

static int env_copy(char *dst, size_t dst_len, const char *name, const char *fallback)
{
    const char *value = getenv(name);
    if (value && value[0]) {
        str_copy(dst, dst_len, value);
        return 1;
    }
    str_copy(dst, dst_len, fallback ? fallback : "");
    return 0;
}

static SDL_Color color_of(ThemeColor color, unsigned char fallback_r, unsigned char fallback_g, unsigned char fallback_b)
{
    SDL_Color out;
    out.a = 255;
    if (color.set) {
        out.r = color.r;
        out.g = color.g;
        out.b = color.b;
    } else {
        out.r = fallback_r;
        out.g = fallback_g;
        out.b = fallback_b;
    }
    return out;
}

static double srgb_channel(unsigned char channel)
{
    double value = channel / 255.0;
    if (value <= 0.04045)
        return value / 12.92;
    return pow((value + 0.055) / 1.055, 2.4);
}

static double relative_luminance(SDL_Color color)
{
    return 0.2126 * srgb_channel(color.r) + 0.7152 * srgb_channel(color.g) + 0.0722 * srgb_channel(color.b);
}

static double contrast_ratio(SDL_Color a, SDL_Color b)
{
    double left = relative_luminance(a);
    double right = relative_luminance(b);
    double hi = left > right ? left : right;
    double lo = left > right ? right : left;
    return (hi + 0.05) / (lo + 0.05);
}

static SDL_Color sdl_rgb(unsigned char r, unsigned char g, unsigned char b)
{
    SDL_Color color;
    color.r = r;
    color.g = g;
    color.b = b;
    color.a = 255;
    return color;
}

/* Ink for text sitting on a solid fill. Prefer the theme color when it
   clears 4.5:1, then the alternate, then charcoal or ivory. */
static SDL_Color ink_on_fill(SDL_Color fill, SDL_Color preferred, SDL_Color alternate)
{
    SDL_Color charcoal = sdl_rgb(0x2B, 0x2A, 0x28);
    SDL_Color ivory = sdl_rgb(0xF4, 0xEB, 0xDD);
    if (contrast_ratio(preferred, fill) >= 4.5)
        return preferred;
    if (contrast_ratio(alternate, fill) >= 4.5)
        return alternate;
    return contrast_ratio(charcoal, fill) >= contrast_ratio(ivory, fill) ? charcoal : ivory;
}

static SDL_Color selected_ink(const App *app)
{
    SDL_Color fill = color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    SDL_Color preferred = color_of(app->theme.grid_selected, 0x2B, 0x2A, 0x28);
    SDL_Color alternate = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    return ink_on_fill(fill, preferred, alternate);
}

/* on_fill: the label sits on the highlight. Otherwise it sits on the page,
   and a gridSelected color that fails there (charcoal on charcoal) is skipped. */
static SDL_Color label_ink(const App *app, int selected, int on_fill)
{
    SDL_Color idle = color_of(app->theme.grid_color, 0xF4, 0xEB, 0xDD);
    SDL_Color page;
    SDL_Color marked;
    if (!selected)
        return idle;
    if (on_fill)
        return selected_ink(app);
    page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    marked = color_of(app->theme.grid_selected, 0x2B, 0x2A, 0x28);
    if (contrast_ratio(marked, page) >= 4.5)
        return marked;
    return idle;
}

/* gridSelected is the ink used on a highlight fill. On the Default page that
   color is charcoal on charcoal, so it cannot mark a system label. The system
   grid uses the highlight itself, and falls back to a contrasting ink when a
   custom highlight would disappear into the page. */
static SDL_Color focus_mark(const App *app)
{
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color mark = color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    SDL_Color idle = color_of(app->theme.grid_color, 0xF4, 0xEB, 0xDD);
    if (contrast_ratio(mark, page) >= 3.0)
        return mark;
    return ink_on_fill(page, mark, idle);
}

static SDL_Color icon_ink(const App *app)
{
    SDL_Color background = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color lavender = sdl_rgb(236, 232, 255);
    if (app->theme.icon.set) {
        SDL_Color ink = color_of(app->theme.icon, 0xD8, 0xBC, 0x7E);
        if (contrast_ratio(ink, background) >= 3.0)
            return ink;
    }
    return lavender;
}

static SDL_Color semantic_on(SDL_Color surface, SDL_Color on_dark, SDL_Color on_light)
{
    if (contrast_ratio(on_dark, surface) >= 4.5)
        return on_dark;
    if (contrast_ratio(on_light, surface) >= 4.5)
        return on_light;
    return ink_on_fill(surface, on_dark, on_light);
}

static SDL_Color row_surface(const App *app, int on_fill)
{
    if (on_fill)
        return color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    return color_of(app->theme.background, 0x2B, 0x2A, 0x28);
}

/* Solid selection: the fill is the pink (or theme highlight) shape, and a
   darker bar plus an edge mark the focus without relying on hue alone. */
static void draw_focus_fill(SDL_Renderer *renderer, SDL_Rect rect, SDL_Color fill, SDL_Color marker)
{
    SDL_Rect bar;
    SDL_Rect edge;
    int mark = rect.w >= 36 ? 4 : 3;
    SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, 255);
    SDL_RenderFillRect(renderer, &rect);
    if (contrast_ratio(marker, fill) < 3.0)
        return;
    SDL_SetRenderDrawColor(renderer, marker.r, marker.g, marker.b, 255);
    bar = rect;
    bar.w = mark;
    if (bar.w > rect.w)
        bar.w = rect.w;
    SDL_RenderFillRect(renderer, &bar);
    if (rect.h < 16 || rect.w <= mark + 8)
        return;
    edge.x = rect.x + mark;
    edge.y = rect.y;
    edge.w = rect.w - mark;
    edge.h = 2;
    SDL_RenderFillRect(renderer, &edge);
    edge.y = rect.y + rect.h - 2;
    SDL_RenderFillRect(renderer, &edge);
    edge.x = rect.x + rect.w - 2;
    edge.y = rect.y;
    edge.w = 2;
    edge.h = rect.h;
    SDL_RenderFillRect(renderer, &edge);
}

/* Four corner brackets. They sit on the page around the picture, so the
   focus is a shape even when the picture itself does not change. */
static void draw_focus_brackets(SDL_Renderer *renderer, SDL_Rect art, SDL_Color stroke)
{
    const int thick = 3;
    const int arm = 16;
    int corner;
    SDL_SetRenderDrawColor(renderer, stroke.r, stroke.g, stroke.b, 255);
    for (corner = 0; corner < 4; corner++) {
        int left = corner == 0 || corner == 2;
        int top = corner < 2;
        int x0 = left ? art.x - thick : art.x + art.w;
        int y0 = top ? art.y - thick : art.y + art.h - thick;
        SDL_Rect seg;
        seg.w = arm;
        seg.h = thick;
        seg.x = left ? x0 : x0 - arm + thick;
        seg.y = y0;
        SDL_RenderFillRect(renderer, &seg);
        seg.w = thick;
        seg.h = arm;
        seg.x = left ? x0 : x0;
        seg.y = top ? y0 : y0 - arm + thick;
        SDL_RenderFillRect(renderer, &seg);
    }
}

static int clamp_size(int size, int fallback, int cap)
{
    if (size < 10)
        size = fallback;
    if (size > cap)
        size = cap;
    return size;
}


static TTF_Font *open_font_simple(const char *path, int size, int bold, int outline)
{
    TTF_Font *font;
    if (!path || !path[0] || !file_exists(path))
        return NULL;
    font = TTF_OpenFont(path, size);
    if (!font)
        font = TTF_OpenFontIndex(path, size, 0);
    if (!font)
        return NULL;
    if (bold)
        TTF_SetFontStyle(font, TTF_STYLE_BOLD);
    if (outline > 0)
        TTF_SetFontOutline(font, outline);
    return font;
}

static TTF_Font *open_role_font(const ThemeFontRole *role, int size_override)
{
    int size = size_override > 0 ? size_override : role->size;
    return open_font_simple(role->file, size, role->bold, role->outline);
}

static void close_font(TTF_Font **font)
{
    if (font && *font) {
        TTF_CloseFont(*font);
        *font = NULL;
    }
}

static void open_fonts(App *app)
{
    int list_size = clamp_size(app->theme.list.size, 18, 36);
    int small_size = clamp_size(app->theme.hint.size, 12, 28);

    close_font(&app->font);
    close_font(&app->font_small);
    close_font(&app->font_grid);
    close_font(&app->font_grid3);
    close_font(&app->font_grid3_small);
    close_font(&app->font_title);
    close_font(&app->font_battery);

    app->font = open_role_font(&app->theme.list, list_size);
    if (!app->font)
        app->font = open_role_font(&app->theme.title, list_size);
    if (app->font) {
        const char *family = TTF_FontFaceFamilyName(app->font);
        fprintf(stderr, "onion-launcher: list font %s (%s) bold=%d outline=%d\n",
                family ? family : "unknown",
                app->theme.list.file[0] ? app->theme.list.file : "?",
                app->theme.list.bold, app->theme.list.outline);
    }

    app->font_small = open_role_font(&app->theme.hint, small_size);
    if (!app->font_small)
        app->font_small = open_role_font(&app->theme.list, small_size);

    app->font_grid = open_role_font(&app->theme.grid, clamp_size(app->theme.grid1x4, 14, 32));
    if (!app->font_grid)
        app->font_grid = open_role_font(&app->theme.list, clamp_size(app->theme.grid1x4, 14, 32));

    {
        int grid_size = clamp_size(app->theme.grid3x4, 12, 32);
        app->font_grid3 = open_role_font(&app->theme.grid, grid_size);
        if (!app->font_grid3)
            app->font_grid3 = open_role_font(&app->theme.title, grid_size);
        if (app->font_grid3 && grid_size > 18)
            app->font_grid3_small = open_font_simple(app->theme.grid.file[0] ? app->theme.grid.file : app->theme.title.file,
                                                    18, app->theme.grid.bold, app->theme.grid.outline);
    }

    app->font_title = open_role_font(&app->theme.title, clamp_size(app->theme.title.size, 14, 40));
    if (!app->font_title)
        app->font_title = open_role_font(&app->theme.list, clamp_size(app->theme.title.size, 14, 40));

    app->font_battery = open_role_font(&app->theme.battery, clamp_size(app->theme.battery.size, 12, 28));
    if (!app->font_battery)
        app->font_battery = open_role_font(&app->theme.title, clamp_size(app->theme.battery.size, 12, 28));
}

static void clear_cache(App *app)
{
    int i;
    for (i = 0; i < 96; i++) {
        if (app->cache[i].tex)
            SDL_DestroyTexture(app->cache[i].tex);
        app->cache[i].tex = NULL;
        app->cache[i].key[0] = '\0';
    }
}

static SDL_Texture *cached_texture(App *app, const char *path)
{
    int i;
    int slot = -1;
    if (!path || !path[0] || !file_exists(path))
        return NULL;
    for (i = 0; i < 96; i++) {
        if (app->cache[i].key[0] && strcmp(app->cache[i].key, path) == 0)
            return app->cache[i].tex;
        if (slot < 0 && !app->cache[i].key[0])
            slot = i;
    }
    if (slot < 0) {
        slot = 0;
        if (app->cache[slot].tex)
            SDL_DestroyTexture(app->cache[slot].tex);
        app->cache[slot].tex = NULL;
        app->cache[slot].key[0] = '\0';
    }
    app->cache[slot].tex = IMG_LoadTexture(app->renderer, path);
    if (!app->cache[slot].tex)
        return NULL;
    str_copy(app->cache[slot].key, sizeof(app->cache[slot].key), path);
    return app->cache[slot].tex;
}

static int system_has_content(const System *system)
{
    DIR *dir;
    struct dirent *entry;
    if (!system || !dir_exists(system->path))
        return 0;
    dir = opendir(system->path);
    if (!dir)
        return 0;
    while ((entry = readdir(dir)) != NULL) {
        char full[512];
        struct stat st;
        if (entry->d_name[0] == '.')
            continue;
        snprintf(full, sizeof(full), "%s/%s", system->path, entry->d_name);
        if (stat(full, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (strcasecmp(entry->d_name, "images") && strcasecmp(entry->d_name, "Imgs") &&
                strcasecmp(entry->d_name, "media")) {
                closedir(dir);
                return 1;
            }
        } else if (catalog_extension_matches(system->extensions, entry->d_name)) {
            closedir(dir);
            return 1;
        }
    }
    closedir(dir);
    return 0;
}

static void reset_selection(App *app)
{
    app->selected = 0;
    app->scroll = 0;
}

static int layout_grid(const App *app)
{
    /* The console picker stays a grid. Game lists stay text: Select used to
       flip them into an icon grid the Onion list font is not drawn for. */
    return app->view == VIEW_SYSTEMS;
}

static int theme_has_system_icons(const App *app);
static int theme_has_onion_list(const App *app);
static int use_onion_text_list(const App *app);
static void draw_keypad(App *app);
static void drain_input(void);
static void trim_text(char *text);
static void rocknix_set(const char *key, const char *value);
static int rocknix_get(const char *key, char *dst, size_t dst_len);
static void refresh_adjust_badges(App *app);
static int find_file_ci(const char *dir, const char *name, char *dst, size_t dst_len);
static void close_menu_audio(App *app);
static void open_menu_audio(App *app);
static void load_theme_bgm(App *app);
static void wake_display(App *app);
static void apply_brightness(App *app);

static int page_size(const App *app)
{
    if (app->view == VIEW_HOME)
        return 4;
    if (app->view == VIEW_SYSTEMS && theme_has_system_icons(app))
        return 8;
    if (use_onion_text_list(app))
        return (ONION_LIST_LIMIT - ONION_LIST_TOP) / ONION_LIST_ROW;
    if (layout_grid(app))
        return GRID_COLS * GRID_ROWS;
    return (SCREEN_H - TOP_H - BOTTOM_H) / LIST_ROW;
}

static int step_row(const App *app, int sign)
{
    if (app->view == VIEW_HOME)
        return sign;
    if (layout_grid(app))
        return sign * GRID_COLS;
    return sign;
}

static int step_col(const App *app, int sign)
{
    if (app->view == VIEW_HOME || layout_grid(app))
        return sign;
    return sign * page_size(app);
}

static void ensure_visible(App *app)
{
    int page = page_size(app);
    if (page < 1)
        page = 1;
    /* Onion's console list turns a full page of eight, rather than sliding one row. */
    if (app->view == VIEW_SYSTEMS && theme_has_system_icons(app)) {
        if (app->selected < 0)
            app->selected = 0;
        app->scroll = (app->selected / page) * page;
        return;
    }
    if (app->selected < app->scroll)
        app->scroll = app->selected;
    if (app->selected >= app->scroll + page)
        app->scroll = app->selected - page + 1;
    if (layout_grid(app))
        app->scroll = grid_page_scroll(app->selected, app->scroll, page, GRID_COLS);
}

static void add_item(App *app, ItemKind kind, const char *label, int system_index, const char *icon)
{
    Item *item;
    if (app->item_count >= (int)(sizeof(app->items) / sizeof(app->items[0])))
        return;
    item = &app->items[app->item_count++];
    memset(item, 0, sizeof(*item));
    item->kind = kind;
    item->system_index = system_index;
    item->game_index = -1;
    item->theme_index = -1;
    str_copy(item->label, sizeof(item->label), label);
    if (icon)
        str_copy(item->icon_stem, sizeof(item->icon_stem), icon);
}

static int is_tools_system(const System *system)
{
    const char *base;
    if (!system)
        return 0;
    if (strcasecmp(system->name, "tools") == 0 || strcasecmp(system->fullname, "tools") == 0)
        return 1;
    base = strrchr(system->path, '/');
    base = base ? base + 1 : system->path;
    return strcasecmp(base, "tools") == 0;
}

static void rebuild_home(App *app)
{
    int keep = app->home_index;
    app->view = VIEW_HOME;
    app->back_view = VIEW_HOME;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    app->title[0] = '\0';
    add_item(app, KIND_RECENTS, "Recents", -1, "recent");
    add_item(app, KIND_FAVORITES, "Favorites", -1, "favorite");
    add_item(app, KIND_GAMES, "Games", -1, "games");
    add_item(app, KIND_SETTINGS, "Settings", -1, "settings");
    if (keep < 0 || keep >= app->item_count)
        keep = 0;
    app->selected = keep;
    app->home_index = keep;
    app->scroll = 0;
}

/* The theme key wins over the icon stem. tg-cd and pce-cd share pcecd.png,
   and the label has to stay TG-CD on one and PC Engine CD on the other. */
static void system_names(const System *system, char *stem, size_t stem_len, char *label, size_t label_len)
{
    const char *key;
    if (stem && stem_len)
        stem[0] = '\0';
    if (label && label_len)
        label[0] = '\0';
    if (!system)
        return;
    key = system->theme[0] ? system->theme : system->name;
    catalog_onion_icon(key, stem, stem_len);
    catalog_onion_label(key, "", label, label_len);
    if (!label[0])
        catalog_onion_label(stem, system->fullname[0] ? system->fullname : system->name, label, label_len);
}

static void system_menu_title(const System *system, char *dst, size_t dst_len)
{
    char stem[64];
    if (!dst || dst_len == 0)
        return;
    system_names(system, stem, sizeof(stem), dst, dst_len);
}

static void open_systems(App *app)
{
    int i;
    int populated = 0;
    int shown = 0;
    app->view = VIEW_SYSTEMS;
    app->back_view = VIEW_HOME;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Games");
    for (i = 0; i < app->catalog.system_count; i++) {
        if (is_tools_system(&app->catalog.systems[i]))
            continue;
        if (system_has_content(&app->catalog.systems[i]))
            populated++;
    }
    for (i = 0; i < app->catalog.system_count; i++) {
        const System *system = &app->catalog.systems[i];
        char stem[64];
        char label[64];
        if (is_tools_system(system))
            continue;
        if (populated && !system_has_content(system))
            continue;
        system_names(system, stem, sizeof(stem), label, sizeof(label));
        add_item(app, KIND_SYSTEM, label, i, stem);
        shown++;
    }
    if (!shown)
        add_item(app, KIND_INFO,
                 app->catalog.system_count == 0 ? "No es_systems.cfg systems found" : "No systems with games yet",
                 -1, NULL);
    reset_selection(app);
}

static void append_scanned_games(App *app, int mark_files)
{
    int i;
    for (i = 0; i < app->catalog.game_count; i++) {
        Item *item;
        const Game *game = &app->catalog.games[i];
        if (app->item_count >= UI_MAX_ITEMS)
            break;
        item = &app->items[app->item_count++];
        memset(item, 0, sizeof(*item));
        item->kind = KIND_GAME;
        item->game_index = i;
        item->system_index = -1;
        item->theme_index = -1;
        if (!game->is_dir && !mark_files)
            catalog_display_name(game->name, item->label, sizeof(item->label));
        else
            str_copy(item->label, sizeof(item->label), game->name);
        str_copy(item->image, sizeof(item->image), game->image);
        if (!game->is_dir && (!item->image[0] || !file_exists(item->image)))
            catalog_find_image(game->path, item->image, sizeof(item->image));
        if (game->is_dir)
            str_copy(item->icon_stem, sizeof(item->icon_stem), "folder");
        else if (mark_files)
            str_copy(item->icon_stem, sizeof(item->icon_stem), "tool");
    }
}

static void fill_from_games(App *app)
{
    app->item_count = 0;
    append_scanned_games(app, app->back_view == VIEW_SETTINGS);
    if (app->item_count == 0)
        add_item(app, KIND_INFO, "Nothing in this list yet", -1, NULL);
    if (app->selected >= app->item_count)
        app->selected = 0;
    ensure_visible(app);
}

static void open_directory(App *app, const System *system, const char *directory, const char *title)
{
    app->view = VIEW_GAMES;
    app->open_system = system;
    str_copy(app->open_dir, sizeof(app->open_dir), directory);
    str_copy(app->title, sizeof(app->title), title);
    catalog_scan(&app->catalog, system, directory);
    reset_selection(app);
    fill_from_games(app);
}

static void open_saved_list(App *app, View view, const GameList *list, const char *title)
{
    int i;
    app->view = view;
    app->grid = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    app->item_count = 0;
    str_copy(app->title, sizeof(app->title), title);
    for (i = 0; i < list->count; i++) {
        Item *item;
        if (app->item_count >= (int)(sizeof(app->items) / sizeof(app->items[0])))
            break;
        item = &app->items[app->item_count++];
        memset(item, 0, sizeof(*item));
        item->kind = KIND_GAME;
        item->game_index = i;
        item->system_index = -1;
        item->theme_index = -1;
        catalog_display_name(list->entries[i].label, item->label, sizeof(item->label));
        str_copy(item->image, sizeof(item->image), list->entries[i].imgpath);
        if (!item->image[0] || !file_exists(item->image))
            catalog_find_image(list->entries[i].rompath, item->image, sizeof(item->image));
    }
    if (app->item_count == 0)
        add_item(app, KIND_INFO, view == VIEW_FAVORITES ? "Press Y on a game to keep it here" : "Games you launch show up here", -1, NULL);
    reset_selection(app);
}

static void reload_systems(App *app)
{
    int count = app->catalog.system_count;
    System copy[CATALOG_MAX_SYSTEMS];
    if (count > CATALOG_MAX_SYSTEMS)
        count = CATALOG_MAX_SYSTEMS;
    memcpy(copy, app->catalog.systems, (size_t)count * sizeof(System));
    catalog_free(&app->catalog);
    catalog_init(&app->catalog);
    memcpy(app->catalog.systems, copy, (size_t)count * sizeof(System));
    app->catalog.system_count = count;
}

static void open_themes(App *app)
{
    char share_themes[576];
    char user_themes[576];
    const char *roots[10];
    int i;
    app->view = VIEW_THEMES;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Themes");
    snprintf(share_themes, sizeof(share_themes), "%s/themes", app->share_dir);
    snprintf(user_themes, sizeof(user_themes), "%s/themes", app->state_dir);
    roots[0] = share_themes;
    roots[1] = user_themes;
    roots[2] = "/storage/roms/Themes";
    roots[3] = "/storage/roms/themes";
    roots[4] = "/storage/games-internal/roms/Themes";
    roots[5] = "/storage/games-internal/roms/themes";
    roots[6] = "/storage/games-external/roms/Themes";
    roots[7] = "/storage/games-external/roms/themes";
    roots[8] = "/storage/Themes";
    roots[9] = "/storage/themes";
    app->theme_count = theme_discover(roots, 10, app->themes, THEME_MAX_DISCOVERED);
    app->item_count = 0;
    for (i = 0; i < app->theme_count && app->item_count < UI_MAX_ITEMS; i++) {
        Item *item = &app->items[app->item_count++];
        memset(item, 0, sizeof(*item));
        item->kind = KIND_THEMES;
        item->theme_index = i;
        item->system_index = -1;
        item->game_index = -1;
        str_copy(item->label, sizeof(item->label), app->themes[i].name);
    }
    if (app->item_count == 0)
        add_item(app, KIND_INFO, "Copy theme folders to games-internal/roms/Themes", -1, NULL);
    reset_selection(app);
}

static const System *find_tools(const App *app)
{
    int i;
    for (i = 0; i < app->catalog.system_count; i++) {
        if (is_tools_system(&app->catalog.systems[i]))
            return &app->catalog.systems[i];
    }
    return NULL;
}

static void select_kind(App *app, ItemKind kind)
{
    int i;
    for (i = 0; i < app->item_count; i++) {
        if (app->items[i].kind == kind) {
            app->selected = i;
            ensure_visible(app);
            return;
        }
    }
}

static const struct {
    const char *label;
    const char *code;
} k_languages[] = {
    {"English", "en_US"},
    {"German", "de_DE"},
    {"Spanish", "es_ES"},
    {"French", "fr_FR"},
    {"Italian", "it_IT"},
    {"Portuguese", "pt_BR"},
    {"Dutch", "nl_NL"},
    {"Polish", "pl_PL"},
    {"Russian", "ru_RU"},
    {"Turkish", "tr_TR"},
    {"Japanese", "ja_JP"},
    {"Korean", "ko_KR"},
    {"Chinese", "zh_CN"},
};

static void read_language(char *dst, size_t len)
{
    FILE *file;
    char line[128];

    str_copy(dst, len, "en_US");
    file = fopen("/storage/.config/system/configs/system.cfg", "r");
    if (!file)
        return;
    while (fgets(line, sizeof(line), file)) {
        char *value;
        char *nl;
        if (strncmp(line, "system.language=", 16) != 0)
            continue;
        value = line + 16;
        nl = strchr(value, '\n');
        if (nl)
            *nl = '\0';
        if (value[0])
            str_copy(dst, len, value);
        break;
    }
    fclose(file);
}

static void apply_language(const char *code)
{
    pid_t pid;
    int status = 0;

    if (!code || !code[0])
        return;
    pid = fork();
    if (pid < 0)
        return;
    if (pid == 0) {
        execl("/usr/bin/systemd-run", "systemd-run", "--no-block", "--collect",
              "/usr/bin/onion-set-language", code, (char *)NULL);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0)
        ;
}

static void open_language(App *app)
{
    char current[32];
    int i;

    app->view = VIEW_LANGUAGE;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Language");
    app->item_count = 0;
    reset_selection(app);
    read_language(current, sizeof(current));
    for (i = 0; i < (int)(sizeof(k_languages) / sizeof(k_languages[0])); i++) {
        char label[64];
        Item *item;
        if (strcmp(current, k_languages[i].code) == 0)
            snprintf(label, sizeof(label), "%s  *", k_languages[i].label);
        else
            str_copy(label, sizeof(label), k_languages[i].label);
        add_item(app, KIND_LANGUAGE, label, -1, "settings");
        item = &app->items[app->item_count - 1];
        str_copy(item->image, sizeof(item->image), k_languages[i].code);
        if (strcmp(current, k_languages[i].code) == 0)
            app->selected = app->item_count - 1;
    }
    ensure_visible(app);
}

static void order_tools(App *app, int first)
{
    int i;
    if (first < 0)
        first = 0;
    for (i = first + 1; i < app->item_count; i++) {
        Item saved = app->items[i];
        int rank = catalog_tool_order(saved.label);
        int j = i;
        while (j > first && catalog_tool_order(app->items[j - 1].label) > rank) {
            app->items[j] = app->items[j - 1];
            j--;
        }
        app->items[j] = saved;
    }
    for (i = first; i < app->item_count; i++) {
        if (app->items[i].kind == KIND_GAME)
            catalog_tool_icon(app->items[i].label, app->items[i].icon_stem, sizeof(app->items[i].icon_stem));
    }
}

static void open_settings(App *app)
{
    const System *tools;
    int tools_at;
    app->view = VIEW_SETTINGS;
    app->back_view = VIEW_HOME;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Settings");
    add_item(app, KIND_POWER, "Shutdown", -1, "shutdown");
    add_item(app, KIND_POWER, "Restart", -1, "restart");
    add_item(app, KIND_LANGUAGE, "Language", -1, "settings");
    add_item(app, KIND_BRIGHTNESS, "Brightness", -1, "brightness");
    add_item(app, KIND_WIFI, "WIFI", -1, "wifi");
    add_item(app, KIND_MENUSOUND, "Menu sound", -1, "menusound");
    add_item(app, KIND_SLEEP, "Sleep timer", -1, "sleep");
    add_item(app, KIND_THEMES, "Themes", -1, "themes");
    add_item(app, KIND_BLUETOOTH, "Bluetooth", -1, "bluetooth");
    add_item(app, KIND_SERVICES, "Services", -1, "services");
    tools_at = app->item_count;
    tools = find_tools(app);
    if (tools) {
        catalog_scan(&app->catalog, tools, tools->path);
        app->open_system = tools;
        str_copy(app->open_dir, sizeof(app->open_dir), tools->path);
        append_scanned_games(app, 1);
        order_tools(app, tools_at);
    }
    refresh_adjust_badges(app);
    reset_selection(app);
}

static void request_power(const char *verb)
{
    pid_t pid = fork();
    int status = 0;
    if (pid < 0)
        return;
    if (pid == 0) {
        pid_t worker = fork();
        if (worker < 0)
            _exit(127);
        if (worker > 0)
            _exit(0);
        setsid();
        if (verb && strcmp(verb, "reboot") == 0) {
            execl("/usr/sbin/reboot", "reboot", (char *)NULL);
            execlp("systemctl", "systemctl", "reboot", (char *)NULL);
        } else {
            execl("/usr/sbin/poweroff", "poweroff", (char *)NULL);
            execlp("systemctl", "systemctl", "poweroff", (char *)NULL);
        }
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0)
        ;
}

static int load_theme_dir(App *app, const char *dir)
{
    if (!dir || !dir[0] || theme_load(&app->theme, dir) != 0)
        return -1;
    clear_cache(app);
    open_fonts(app);
    load_theme_bgm(app);
    return 0;
}

static void apply_theme_index(App *app, int index)
{
    char pointer[576];
    FILE *file;
    if (index < 0 || index >= app->theme_count)
        return;
    if (load_theme_dir(app, app->themes[index].dir) != 0)
        return;
    snprintf(pointer, sizeof(pointer), "%s/current-theme", app->state_dir);
    file = fopen(pointer, "w");
    if (file) {
        fprintf(file, "%s\n", app->themes[index].dir);
        fclose(file);
    }
}

static int path_looks_like_retired_theme(const char *path)
{
    return path && (strstr(path, "/themes/builtin") || strstr(path, "/themes/dusk") ||
                    strstr(path, "/themes/Builtin") || strstr(path, "/themes/Dusk"));
}

static void load_default_theme(App *app)
{
    char defpath[576];
    snprintf(defpath, sizeof(defpath), "%s/themes/default", app->share_dir);
    if (load_theme_dir(app, defpath) != 0) {
        theme_defaults(&app->theme);
        open_fonts(app);
    }
}

static void load_saved_theme(App *app)
{
    char pointer[576];
    char *text;
    snprintf(pointer, sizeof(pointer), "%s/current-theme", app->state_dir);
    text = read_file(pointer, NULL);
    if (text) {
        char *nl = strchr(text, '\n');
        if (nl)
            *nl = '\0';
        if (!path_looks_like_retired_theme(text) && load_theme_dir(app, text) == 0) {
            free(text);
            return;
        }
        fprintf(stderr, "onion-launcher: falling back to Default theme (saved path unusable: %s)\n", text);
        free(text);
    }
    load_default_theme(app);
}

static void import_onion_list(GameList *list, const char *onion_path)
{
    GameList imported;
    if (file_exists(list->path) || !file_exists(onion_path))
        return;
    gamelist_init(&imported, onion_path);
    gamelist_load(&imported);
    list->count = imported.count;
    if (list->count > LIST_MAX_ENTRIES)
        list->count = LIST_MAX_ENTRIES;
    memcpy(list->entries, imported.entries, (size_t)list->count * sizeof(ListEntry));
}


static int backlight_nodes(char *bright, size_t bright_len, char *max_path, size_t max_len, char *power, size_t power_len)
{
    DIR *dir;
    struct dirent *entry;
    if (bright && bright_len)
        bright[0] = '\0';
    if (max_path && max_len)
        max_path[0] = '\0';
    if (power && power_len)
        power[0] = '\0';
    dir = opendir("/sys/class/backlight");
    if (!dir)
        return -1;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.')
            continue;
        if (bright && bright_len)
            snprintf(bright, bright_len, "/sys/class/backlight/%s/brightness", entry->d_name);
        if (max_path && max_len)
            snprintf(max_path, max_len, "/sys/class/backlight/%s/max_brightness", entry->d_name);
        if (power && power_len)
            snprintf(power, power_len, "/sys/class/backlight/%s/bl_power", entry->d_name);
        closedir(dir);
        return 0;
    }
    closedir(dir);
    return -1;
}

static int read_sys_int(const char *path, int *out)
{
    FILE *file;
    int value = 0;
    if (!path || !path[0] || !out)
        return -1;
    file = fopen(path, "r");
    if (!file)
        return -1;
    if (fscanf(file, "%d", &value) != 1) {
        fclose(file);
        return -1;
    }
    fclose(file);
    *out = value;
    return 0;
}

static int write_sys_int(const char *path, int value)
{
    FILE *file;
    if (!path || !path[0])
        return -1;
    file = fopen(path, "w");
    if (!file)
        return -1;
    fprintf(file, "%d\n", value);
    fclose(file);
    return 0;
}

static int step_from_percent(int percent)
{
    int step;
    if (percent < 0)
        percent = 0;
    /* 5% is step 1 and 100% is step 20, matching the hotkey. */
    step = (percent + 2) / 5;
    if (step < 1)
        step = 1;
    if (step > 20)
        step = 20;
    return step;
}

static int read_backlight_percent(void)
{
    char bright[320];
    char max_path[320];
    int current = 0;
    int max_value = 0;
    int percent;
    if (backlight_nodes(bright, sizeof(bright), max_path, sizeof(max_path), NULL, 0) != 0)
        return -1;
    if (read_sys_int(max_path, &max_value) != 0 || max_value <= 0)
        max_value = 255;
    if (read_sys_int(bright, &current) != 0)
        return -1;
    if (current < 0)
        current = 0;
    percent = (current * 100 + max_value / 2) / max_value;
    if (percent > 100)
        percent = 100;
    return percent;
}

static int read_backlight_step(void)
{
    int percent = read_backlight_percent();
    if (percent < 0)
        return -1;
    return step_from_percent(percent);
}

static void apply_brightness_percent(App *app, int percent)
{
    char bright[320];
    char max_path[320];
    char power[320];
    int max_value = 255;
    int value;
    if (!app || app->dump_mode)
        return;
    if (percent < 5)
        percent = 5;
    if (percent > 100)
        percent = 100;
    app->brightness_step = step_from_percent(percent);
    if (backlight_nodes(bright, sizeof(bright), max_path, sizeof(max_path), power, sizeof(power)) != 0)
        return;
    if (read_sys_int(max_path, &max_value) != 0 || max_value <= 0)
        max_value = 255;
    value = percent * max_value / 100;
    if (value < 1)
        value = 1;
    if (value > max_value)
        value = max_value;
    write_sys_int(bright, value);
    if (!app->display_asleep && power[0])
        write_sys_int(power, 0);
}

static void apply_brightness(App *app)
{
    int step;
    if (!app)
        return;
    step = app->brightness_step;
    if (step < 1)
        step = 1;
    if (step > 20)
        step = 20;
    app->brightness_step = step;
    apply_brightness_percent(app, step * 5);
}

static void set_display_power(int off)
{
    char power[320];
    if (backlight_nodes(NULL, 0, NULL, 0, power, sizeof(power)) != 0 || !power[0])
        return;
    write_sys_int(power, off ? 4 : 0);
}

static void wake_display(App *app)
{
    if (!app || app->dump_mode || !app->display_asleep)
        return;
    set_display_power(0);
    app->display_asleep = 0;
}

static int sleep_index(int minutes)
{
    int i;
    int best = 0;
    int best_distance = 1000;
    for (i = 0; i < SLEEP_CHOICE_COUNT; i++) {
        int distance = minutes - SLEEP_CHOICES[i];
        if (distance < 0)
            distance = -distance;
        if (distance < best_distance) {
            best_distance = distance;
            best = i;
        }
    }
    return best;
}

static void format_adjust_badge(const App *app, Item *item)
{
    if (!app || !item)
        return;
    item->badge[0] = '\0';
    if (item->kind == KIND_BRIGHTNESS)
        snprintf(item->badge, sizeof(item->badge), "%02d/20", app->brightness_step);
    else if (item->kind == KIND_MENUSOUND)
        snprintf(item->badge, sizeof(item->badge), "%d/20", app->menu_volume);
    else if (item->kind == KIND_SLEEP) {
        if (app->sleep_minutes <= 0)
            str_copy(item->badge, sizeof(item->badge), "Off");
        else
            snprintf(item->badge, sizeof(item->badge), "%d min", app->sleep_minutes);
    }
}

static void refresh_adjust_badges(App *app)
{
    int i;
    if (!app)
        return;
    for (i = 0; i < app->item_count; i++)
        format_adjust_badge(app, &app->items[i]);
}

static void load_prefs(App *app)
{
    char buf[64];
    int derived;
    int restored = 0;
    app->brightness_step = 8;
    app->menu_volume = 10;
    app->sleep_minutes = 5;
    if (!app || app->dump_mode)
        return;
    buf[0] = '\0';
    /* display.brightness is the percent (5-100). The badge is that value
     * as a step from 1 to 20. backlight.level used to be Onion's 1-10. */
    if (rocknix_get("display.brightness", buf, sizeof(buf)) == 0 && buf[0]) {
        int percent = atoi(buf);
        if (percent >= 5 && percent <= 100) {
            apply_brightness_percent(app, percent);
            restored = 1;
        }
    }
    if (!restored) {
        buf[0] = '\0';
        if (rocknix_get("backlight.level", buf, sizeof(buf)) == 0 && buf[0]) {
            int step = atoi(buf);
            if (step >= 1 && step <= 10) {
                app->brightness_step = step * 2;
                apply_brightness(app);
                restored = 1;
            } else if (step >= 11 && step <= 20) {
                app->brightness_step = step;
                apply_brightness(app);
                restored = 1;
            }
        }
    }
    if (!restored) {
        derived = read_backlight_step();
        if (derived >= 1 && derived <= 20)
            app->brightness_step = derived;
    }
    buf[0] = '\0';
    if (rocknix_get("audio.menu", buf, sizeof(buf)) == 0 && buf[0]) {
        int volume = atoi(buf);
        if (volume < 0)
            volume = 0;
        if (volume > 20)
            volume = 20;
        app->menu_volume = volume;
    }
    buf[0] = '\0';
    if (rocknix_get("system.sleep.minutes", buf, sizeof(buf)) == 0 && buf[0])
        app->sleep_minutes = SLEEP_CHOICES[sleep_index(atoi(buf))];
}

static int app_init(App *app, int dump_mode)
{
    char recent_path[576];
    char favorite_path[576];
    memset(app, 0, sizeof(*app));
    app->dump_mode = dump_mode;
    catalog_init(&app->catalog);
    theme_defaults(&app->theme);
    env_copy(app->state_dir, sizeof(app->state_dir), "ONION_STATE_DIR", "/storage/.config/onion-launcher");
    env_copy(app->share_dir, sizeof(app->share_dir), "ONION_SHARE", "/usr/share/onion-launcher");
    env_copy(app->systems_path, sizeof(app->systems_path), "ONION_SYSTEMS", "/storage/.config/emulationstation/es_systems.cfg");
    env_copy(app->rom_prefix, sizeof(app->rom_prefix), "ONION_ROM_PREFIX", "");
    if (!file_exists(app->systems_path)) {
        const char *fallback = "/usr/config/emulationstation/es_systems.cfg";
        if (file_exists(fallback))
            str_copy(app->systems_path, sizeof(app->systems_path), fallback);
    }
    mkdir_p(app->state_dir);
    snprintf(recent_path, sizeof(recent_path), "%s/recentlist.json", app->state_dir);
    snprintf(favorite_path, sizeof(favorite_path), "%s/favourite.json", app->state_dir);
    gamelist_init(&app->recents, recent_path);
    gamelist_init(&app->favorites, favorite_path);
    gamelist_load(&app->recents);
    gamelist_load(&app->favorites);
    if (app->recents.count == 0)
        import_onion_list(&app->recents, "/storage/roms/recentlist.json");
    if (app->favorites.count == 0)
        import_onion_list(&app->favorites, "/storage/roms/favourite.json");
    catalog_load(&app->catalog, app->systems_path, app->rom_prefix[0] ? app->rom_prefix : NULL);
    load_saved_theme(app);
    load_prefs(app);
    app->grid = 1;
    rebuild_home(app);
    return 0;
}

static void app_shutdown(App *app)
{
    clear_cache(app);
    if (app->font)
        TTF_CloseFont(app->font);
    if (app->font_small)
        TTF_CloseFont(app->font_small);
    if (app->font_grid)
        TTF_CloseFont(app->font_grid);
    if (app->font_grid3)
        TTF_CloseFont(app->font_grid3);
    if (app->font_grid3_small)
        TTF_CloseFont(app->font_grid3_small);
    if (app->font_title)
        TTF_CloseFont(app->font_title);
    if (app->font_battery)
        TTF_CloseFont(app->font_battery);
    if (app->audio_ready)
        SDL_CloseAudioDevice(app->audio_dev);
    app->audio_ready = 0;
    free(app->bgm_pcm);
    app->bgm_pcm = NULL;
    catalog_free(&app->catalog);
    if (app->renderer)
        SDL_DestroyRenderer(app->renderer);
    if (app->window)
        SDL_DestroyWindow(app->window);
}

static const ThemeShadow *shadow_for_font(const App *app, TTF_Font *font)
{
    if (!app || !font)
        return NULL;
    if (font == app->font)
        return &app->theme.list.shadow;
    if (font == app->font_small)
        return &app->theme.hint.shadow;
    if (font == app->font_title)
        return &app->theme.title.shadow;
    if (font == app->font_battery)
        return &app->theme.battery.shadow;
    if (font == app->font_grid || font == app->font_grid3 || font == app->font_grid3_small)
        return &app->theme.grid.shadow;
    return &app->theme.list.shadow;
}

static void blit_text_surface(App *app, SDL_Surface *surface, int x, int y)
{
    SDL_Texture *texture;
    SDL_Rect dest;
    if (!surface)
        return;
    texture = SDL_CreateTextureFromSurface(app->renderer, surface);
    if (!texture)
        return;
    dest.x = x;
    dest.y = y;
    dest.w = surface->w;
    dest.h = surface->h;
    SDL_RenderCopy(app->renderer, texture, NULL, &dest);
    SDL_DestroyTexture(texture);
}

static void draw_text(App *app, TTF_Font *font, const char *text, int x, int y, SDL_Color color, int max_w)
{
    SDL_Surface *surface;
    char clipped[192];
    const ThemeShadow *shadow;
    if (!font || !text || !text[0])
        return;
    str_copy(clipped, sizeof(clipped), text);
    if (max_w > 0) {
        int width = 0;
        int height = 0;
        while (clipped[0] && TTF_SizeUTF8(font, clipped, &width, &height) == 0 && width > max_w) {
            size_t len = strlen(clipped);
            if (len < 2)
                break;
            clipped[len - 1] = '\0';
        }
    }
    shadow = shadow_for_font(app, font);
    if (shadow && shadow->alpha > 0) {
        SDL_Color sc = {
            shadow->color.set ? shadow->color.r : 0,
            shadow->color.set ? shadow->color.g : 0,
            shadow->color.set ? shadow->color.b : 0,
            (Uint8)(shadow->alpha > 255 ? 255 : shadow->alpha)
        };
        surface = TTF_RenderUTF8_Blended(font, clipped, sc);
        if (surface) {
            blit_text_surface(app, surface, x + shadow->dx, y + shadow->dy);
            SDL_FreeSurface(surface);
        }
    }
    surface = TTF_RenderUTF8_Blended(font, clipped, color);
    if (!surface)
        return;
    blit_text_surface(app, surface, x, y);
    SDL_FreeSurface(surface);
}

static int battery_percent(void)
{
    static const char *paths[] = {
        "/sys/class/power_supply/battery/capacity",
        "/sys/class/power_supply/BAT0/capacity",
        "/sys/class/power_supply/BAT1/capacity",
        NULL
    };
    const char *fake = getenv("ONION_BATTERY");
    int i;
    if (fake && fake[0]) {
        int value = atoi(fake);
        if (value >= 0 && value <= 100)
            return value;
    }
    for (i = 0; paths[i]; i++) {
        FILE *file = fopen(paths[i], "r");
        int value = -1;
        if (!file)
            continue;
        if (fscanf(file, "%d", &value) != 1)
            value = -1;
        fclose(file);
        if (value >= 0 && value <= 100)
            return value;
    }
    return -1;
}

static int find_file_ci(const char *dir, const char *name, char *dst, size_t dst_len)
{
    DIR *folder;
    struct dirent *entry;
    if (!dir || !name || !name[0] || !dir_exists(dir))
        return 0;
    folder = opendir(dir);
    if (!folder)
        return 0;
    while ((entry = readdir(folder)) != NULL) {
        if (strcasecmp(entry->d_name, name) != 0)
            continue;
        snprintf(dst, dst_len, "%s/%s", dir, entry->d_name);
        closedir(folder);
        return file_exists(dst);
    }
    closedir(folder);
    return 0;
}

static int icon_file_ci(const App *app, const char *filename, char *dst, size_t dst_len)
{
    char dir[576];
    snprintf(dir, sizeof(dir), "%s/icons", app->theme.dir);
    if (find_file_ci(dir, filename, dst, dst_len))
        return 1;
    return find_file_ci(app->theme.dir, filename, dst, dst_len);
}

static void icon_path_for_item(App *app, const Item *item, int selected, char *dst, size_t dst_len)
{
    char name[128];
    dst[0] = '\0';
    if (!item->icon_stem[0])
        return;
    /* Settings / chrome: icon-<slug>-n|f.png under icons/. */
    if (app->view == VIEW_SETTINGS) {
        const char *normal;
        const char *focused;
        if (theme_settings_icon(item->icon_stem, item->label, &normal, &focused)) {
            if (selected && theme_asset(&app->theme, focused, dst, dst_len))
                return;
            if (theme_asset(&app->theme, normal, dst, dst_len))
                return;
            dst[0] = '\0';
        }
    }
    if (strcmp(item->icon_stem, "recent") == 0) {
        theme_asset(&app->theme, selected ? "ic-recent-f.png" : "ic-recent-n.png", dst, dst_len);
        return;
    }
    if (strcmp(item->icon_stem, "favorite") == 0) {
        theme_asset(&app->theme, selected ? "ic-favorite-f.png" : "ic-favorite-n.png", dst, dst_len);
        return;
    }
    if (strcmp(item->icon_stem, "folder") == 0) {
        if (selected && theme_asset(&app->theme, "icon-folder-f.png", dst, dst_len))
            return;
        theme_asset(&app->theme, "icon-folder.png", dst, dst_len);
        return;
    }
    /* Systems / generic: prefer <id>-n|f.png then <id>.png under icons/. */
    if (selected) {
        snprintf(name, sizeof(name), "%s-f.png", item->icon_stem);
        if (theme_asset(&app->theme, name, dst, dst_len))
            return;
    }
    snprintf(name, sizeof(name), "%s-n.png", item->icon_stem);
    if (theme_asset(&app->theme, name, dst, dst_len))
        return;
    snprintf(name, sizeof(name), "%s.png", item->icon_stem);
    if (theme_asset(&app->theme, name, dst, dst_len))
        return;
    if (!icon_file_ci(app, name, dst, dst_len))
        dst[0] = '\0';
}

static void ring(SDL_Renderer *renderer, int cx, int cy, int radius, int thick, int gap_up)
{
    int y;
    int outer = radius * radius;
    int inner_r = radius - thick;
    int inner = inner_r > 0 ? inner_r * inner_r : 0;
    for (y = -radius; y <= radius; y++) {
        int x;
        for (x = -radius; x <= radius; x++) {
            int d = x * x + y * y;
            if (d > outer || d < inner)
                continue;
            if (gap_up && y < -radius / 5 && abs(x) * 2 < -y)
                continue;
            SDL_RenderDrawPoint(renderer, cx + x, cy + y);
        }
    }
}

static void disc(SDL_Renderer *renderer, int cx, int cy, int radius)
{
    int y;
    for (y = -radius; y <= radius; y++) {
        int span = (int)(sqrt((double)radius * radius - (double)y * y) + 0.5);
        SDL_RenderDrawLine(renderer, cx - span, cy + y, cx + span, cy + y);
    }
}

static int inside_poly(int x, int y, const int *px, const int *py, int n)
{
    int inside = 0;
    int i;
    int j = n - 1;
    for (i = 0; i < n; j = i++) {
        if ((py[i] > y) != (py[j] > y)) {
            double xcross = (double)(px[j] - px[i]) * (double)(y - py[i]) / (double)(py[j] - py[i]) + px[i];
            if (x < xcross)
                inside = !inside;
        }
    }
    return inside;
}

static void fill_poly(SDL_Renderer *renderer, const int *px, const int *py, int n, int minx, int miny, int maxx, int maxy)
{
    int y;
    int x;
    for (y = miny; y <= maxy; y++) {
        for (x = minx; x <= maxx; x++) {
            if (inside_poly(x, y, px, py, n))
                SDL_RenderDrawPoint(renderer, x, y);
        }
    }
}

static void star(SDL_Renderer *renderer, int cx, int cy, int outer)
{
    int px[10];
    int py[10];
    int i;
    int inner = outer * 2 / 5;
    for (i = 0; i < 10; i++) {
        double ang = -1.57079632679 + i * 0.62831853071;
        int rad = (i % 2 == 0) ? outer : inner;
        px[i] = cx + (int)(cos(ang) * rad);
        py[i] = cy + (int)(sin(ang) * rad);
    }
    fill_poly(renderer, px, py, 10, cx - outer, cy - outer, cx + outer, cy + outer);
}

static void thick_line(SDL_Renderer *renderer, int x1, int y1, int x2, int y2, int thick)
{
    int i;
    for (i = -thick / 2; i <= thick / 2; i++)
        SDL_RenderDrawLine(renderer, x1 + i, y1, x2 + i, y2);
    for (i = -thick / 2; i <= thick / 2; i++)
        SDL_RenderDrawLine(renderer, x1, y1 + i, x2, y2 + i);
}

static void abbreviate(const char *label, char *dst, size_t dst_len)
{
    char words[2];
    int word_count = 0;
    int fresh = 1;
    const char *cursor;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!label)
        return;
    for (cursor = label; *cursor && word_count < 2; cursor++) {
        unsigned char c = (unsigned char)*cursor;
        if (!isalnum(c)) {
            fresh = 1;
            continue;
        }
        if (fresh) {
            words[word_count++] = (char)toupper(c);
            fresh = 0;
        }
    }
    if (word_count >= 2 && dst_len > 2) {
        dst[0] = words[0];
        dst[1] = words[1];
        dst[2] = '\0';
        return;
    }
    for (cursor = label; *cursor && strlen(dst) + 1 < dst_len && strlen(dst) < 2; cursor++) {
        unsigned char c = (unsigned char)*cursor;
        if (isalnum(c)) {
            size_t n = strlen(dst);
            dst[n] = (char)toupper(c);
            dst[n + 1] = '\0';
        }
    }
}

static void draw_glyph(App *app, const char *stem, const char *label, SDL_Rect box, SDL_Color ink)
{
    int cx = box.x + box.w / 2;
    int cy = box.y + box.h / 2;
    int side = box.w < box.h ? box.w : box.h;
    int radius = side / 2 - 2;
    int thick = side >= 48 ? 3 : 2;
    if (radius < 6)
        radius = 6;
    SDL_SetRenderDrawColor(app->renderer, ink.r, ink.g, ink.b, ink.a);
    if (strcmp(stem, "recent") == 0) {
        ring(app->renderer, cx, cy, radius, thick, 0);
        thick_line(app->renderer, cx, cy, cx, cy - radius + thick + 2, thick);
        thick_line(app->renderer, cx, cy, cx + radius / 2, cy, thick);
    } else if (strcmp(stem, "favorite") == 0) {
        star(app->renderer, cx, cy + 1, radius);
    } else if (strcmp(stem, "themes") == 0) {
        int gap = thick + 1;
        int cell = (radius * 2 - gap) / 2;
        SDL_Rect tile;
        tile.w = cell;
        tile.h = cell;
        tile.x = cx - gap / 2 - cell;
        tile.y = cy - gap / 2 - cell;
        SDL_RenderDrawRect(app->renderer, &tile);
        tile.x = cx + gap / 2;
        SDL_RenderDrawRect(app->renderer, &tile);
        tile.y = cy + gap / 2;
        SDL_RenderDrawRect(app->renderer, &tile);
        tile.x = cx - gap / 2 - cell;
        SDL_RenderDrawRect(app->renderer, &tile);
    } else if (strcmp(stem, "settings") == 0) {
        int i;
        ring(app->renderer, cx, cy, radius * 2 / 3, thick, 0);
        for (i = 0; i < 8; i++) {
            double ang = i * 0.78539816339;
            SDL_Rect tooth;
            int reach = radius - thick;
            tooth.w = thick + 3;
            tooth.h = tooth.w;
            tooth.x = cx + (int)(cos(ang) * reach) - tooth.w / 2;
            tooth.y = cy + (int)(sin(ang) * reach) - tooth.h / 2;
            SDL_RenderFillRect(app->renderer, &tooth);
        }
    } else if (strcmp(stem, "shutdown") == 0) {
        ring(app->renderer, cx, cy, radius, thick, 1);
        thick_line(app->renderer, cx, cy - radius - 1, cx, cy + 1, thick);
    } else if (strcmp(stem, "restart") == 0) {
        int px[3];
        int py[3];
        ring(app->renderer, cx, cy, radius, thick, 0);
        px[0] = cx + radius - thick;
        py[0] = cy - radius / 2;
        px[1] = cx + radius + thick + 2;
        py[1] = cy - radius / 5;
        px[2] = cx + radius / 3;
        py[2] = cy - thick;
        fill_poly(app->renderer, px, py, 3, cx, cy - radius, cx + radius + thick + 2, cy);
    } else if (strcmp(stem, "folder") == 0) {
        SDL_Rect tab;
        SDL_Rect body;
        tab.x = cx - radius;
        tab.y = cy - radius + 2;
        tab.w = radius;
        tab.h = radius / 2;
        body.x = cx - radius;
        body.y = cy - radius / 3;
        body.w = radius * 2;
        body.h = radius + radius / 3;
        SDL_RenderDrawRect(app->renderer, &tab);
        SDL_RenderDrawRect(app->renderer, &body);
    } else if (strcmp(stem, "games") == 0) {
        SDL_Rect body;
        SDL_Rect screen;
        body.x = cx - radius;
        body.y = cy - radius;
        body.w = radius * 2;
        body.h = radius * 2;
        screen.x = body.x + thick + 2;
        screen.y = body.y + thick + 2;
        screen.w = body.w - (thick + 2) * 2;
        screen.h = body.h / 2;
        SDL_RenderDrawRect(app->renderer, &body);
        SDL_RenderDrawRect(app->renderer, &screen);
        disc(app->renderer, cx - radius / 2, cy + radius / 3, thick + 1);
        disc(app->renderer, cx + radius / 3, cy + radius / 3, thick);
    } else if (strcmp(stem, "services") == 0) {
        int row;
        for (row = -1; row <= 1; row++) {
            int y = cy + row * (radius / 2);
            thick_line(app->renderer, cx - radius + 2, y, cx + radius - 2, y, thick);
        }
    } else if (strcmp(stem, "brightness") == 0) {
        int ray;
        disc(app->renderer, cx, cy, radius / 3);
        for (ray = 0; ray < 8; ray++) {
            double ang = ray * 0.78539816339;
            int x0 = cx + (int)(cos(ang) * (radius / 2));
            int y0 = cy + (int)(sin(ang) * (radius / 2));
            int x1 = cx + (int)(cos(ang) * (radius - 1));
            int y1 = cy + (int)(sin(ang) * (radius - 1));
            thick_line(app->renderer, x0, y0, x1, y1, thick);
        }
    } else if (strcmp(stem, "menusound") == 0) {
        SDL_Rect body;
        int px[3];
        int py[3];
        body.x = cx - radius + 2;
        body.y = cy - radius / 3;
        body.w = radius / 2;
        body.h = radius * 2 / 3;
        SDL_RenderDrawRect(app->renderer, &body);
        px[0] = body.x + body.w;
        py[0] = body.y;
        px[1] = cx + 1;
        py[1] = cy - radius + 3;
        px[2] = cx + 1;
        py[2] = cy + radius - 3;
        fill_poly(app->renderer, px, py, 3, body.x, cy - radius, cx + 2, cy + radius);
        thick_line(app->renderer, cx + radius / 3, cy - radius / 3, cx + radius - 2, cy - radius + 3, thick);
        thick_line(app->renderer, cx + radius / 3, cy + radius / 3, cx + radius - 2, cy + radius - 3, thick);
    } else if (strcmp(stem, "sleep") == 0) {
        int y;
        int hole = radius - 2;
        int shift = radius / 3;
        for (y = -radius; y <= radius; y++) {
            int x;
            for (x = -radius; x <= radius; x++) {
                int in_moon = x * x + y * y <= radius * radius;
                int in_cut = (x - shift) * (x - shift) + y * y <= hole * hole;
                if (in_moon && !in_cut)
                    SDL_RenderDrawPoint(app->renderer, cx + x, cy + y);
            }
        }
    } else if (strcmp(stem, "bluetooth") == 0) {
        thick_line(app->renderer, cx, cy - radius + 1, cx, cy + radius - 1, thick);
        thick_line(app->renderer, cx, cy - radius + 1, cx + radius * 2 / 3, cy - radius / 3, thick);
        thick_line(app->renderer, cx + radius * 2 / 3, cy - radius / 3, cx, cy, thick);
        thick_line(app->renderer, cx, cy, cx + radius * 2 / 3, cy + radius / 3, thick);
        thick_line(app->renderer, cx + radius * 2 / 3, cy + radius / 3, cx, cy + radius - 1, thick);
        thick_line(app->renderer, cx - radius / 3, cy - radius / 2, cx + radius / 2, cy + radius / 2, thick);
        thick_line(app->renderer, cx - radius / 3, cy + radius / 2, cx + radius / 2, cy - radius / 2, thick);
    } else if (strcmp(stem, "rclone") == 0) {
        int px[3];
        int py[3];
        thick_line(app->renderer, cx - radius + 2, cy - radius / 3, cx + radius - 6, cy - radius / 3, thick);
        px[0] = cx + radius - 8;
        py[0] = cy - radius / 3 - 6;
        px[1] = cx + radius;
        py[1] = cy - radius / 3;
        px[2] = cx + radius - 8;
        py[2] = cy - radius / 3 + 6;
        fill_poly(app->renderer, px, py, 3, cx, cy - radius, cx + radius, cy);
        thick_line(app->renderer, cx + radius - 2, cy + radius / 3, cx - radius + 6, cy + radius / 3, thick);
        px[0] = cx - radius + 8;
        py[0] = cy + radius / 3 - 6;
        px[1] = cx - radius;
        py[1] = cy + radius / 3;
        px[2] = cx - radius + 8;
        py[2] = cy + radius / 3 + 6;
        fill_poly(app->renderer, px, py, 3, cx - radius, cy, cx, cy + radius);
    } else if (strcmp(stem, "nfs") == 0) {
        int ax = cx;
        int ay = cy - radius + 4;
        int bx = cx - radius + 3;
        int by = cy + radius / 2;
        int dx = cx + radius - 3;
        thick_line(app->renderer, ax, ay, bx, by, thick);
        thick_line(app->renderer, ax, ay, dx, by, thick);
        thick_line(app->renderer, bx, by, dx, by, thick);
        disc(app->renderer, ax, ay, thick + 2);
        disc(app->renderer, bx, by, thick + 2);
        disc(app->renderer, dx, by, thick + 2);
    } else if (strcmp(stem, "scan") == 0) {
        ring(app->renderer, cx - 2, cy - 2, radius * 2 / 3, thick, 0);
        thick_line(app->renderer, cx + radius / 5, cy + radius / 5, cx + radius - 1, cy + radius - 1, thick + 1);
    } else if (strcmp(stem, "clean") == 0) {
        SDL_Rect body;
        thick_line(app->renderer, cx - radius + 2, cy - radius / 2, cx + radius - 2, cy - radius / 2, thick);
        thick_line(app->renderer, cx - radius / 3, cy - radius + 2, cx + radius / 3, cy - radius + 2, thick);
        body.x = cx - radius + 4;
        body.y = cy - radius / 2;
        body.w = radius * 2 - 8;
        body.h = radius;
        SDL_RenderDrawRect(app->renderer, &body);
        thick_line(app->renderer, cx - 3, body.y + 3, cx - 3, body.y + body.h - 3, thick);
        thick_line(app->renderer, cx + 3, body.y + 3, cx + 3, body.y + body.h - 3, thick);
    } else if (strcmp(stem, "tool") == 0) {
        thick_line(app->renderer, cx - radius + 2, cy + radius - 2, cx + radius - 2, cy - radius + 2, thick);
        disc(app->renderer, cx - radius / 2, cy + radius / 2, thick + 2);
        disc(app->renderer, cx + radius / 2, cy - radius / 2, thick + 2);
    } else {
        SDL_Rect shell;
        char abbrev[3];
        int text_w = 0;
        int text_h = 0;
        shell.x = cx - radius;
        shell.y = cy - radius + 2;
        shell.w = radius * 2;
        shell.h = radius * 2 - 4;
        SDL_RenderDrawRect(app->renderer, &shell);
        abbreviate(label && label[0] ? label : stem, abbrev, sizeof(abbrev));
        if (abbrev[0] && app->font_small && TTF_SizeUTF8(app->font_small, abbrev, &text_w, &text_h) == 0) {
            draw_text(app, app->font_small, abbrev, cx - text_w / 2, cy - text_h / 2, ink, shell.w - 4);
        } else {
            disc(app->renderer, cx, cy, thick + 1);
        }
    }
}

static void draw_background(App *app)
{
    char path[576];
    SDL_Texture *texture;
    SDL_Color bg = color_of(app->theme.background, 18, 22, 32);
    SDL_SetRenderDrawColor(app->renderer, bg.r, bg.g, bg.b, 255);
    SDL_RenderClear(app->renderer);
    if (theme_asset(&app->theme, "background.png", path, sizeof(path))) {
        texture = cached_texture(app, path);
        if (texture)
            SDL_RenderCopy(app->renderer, texture, NULL, NULL);
    }
}

static int blit_asset(App *app, const char *name, int x, int y, int *w_out, int *h_out)
{
    char path[576];
    SDL_Texture *texture;
    SDL_Rect dest;
    int w = 0;
    int h = 0;
    if (w_out)
        *w_out = 0;
    if (h_out)
        *h_out = 0;
    if (!theme_asset(&app->theme, name, path, sizeof(path)))
        return 0;
    texture = cached_texture(app, path);
    if (!texture)
        return 0;
    SDL_QueryTexture(texture, NULL, NULL, &w, &h);
    dest.x = x;
    dest.y = y;
    dest.w = w;
    dest.h = h;
    SDL_RenderCopy(app->renderer, texture, NULL, &dest);
    if (w_out)
        *w_out = w;
    if (h_out)
        *h_out = h;
    return 1;
}

static int theme_has_onion_home(const App *app)
{
    char path[576];
    return theme_asset(&app->theme, "ic-game-n.png", path, sizeof(path));
}

static const char *onion_icon_base(const Item *item)
{
    if (!item)
        return NULL;
    if (strcmp(item->icon_stem, "recent") == 0)
        return "ic-recent";
    if (strcmp(item->icon_stem, "favorite") == 0)
        return "ic-favorite";
    if (strcmp(item->icon_stem, "games") == 0)
        return "ic-game";
    if (strcmp(item->icon_stem, "settings") == 0)
        return "ic-setting";
    return NULL;
}

static const char *power_icon_name(int percent)
{
    if (percent < 0 || percent > 80)
        return "power-full-icon.png";
    if (percent > 50)
        return "power-80%-icon.png";
    if (percent > 20)
        return "power-50%-icon.png";
    if (percent > 5)
        return "power-20%-icon.png";
    return "power-0%-icon.png";
}

static int asset_size(App *app, const char *name, int *w_out, int *h_out)
{
    char path[576];
    SDL_Texture *texture;
    int w = 0;
    int h = 0;
    if (w_out)
        *w_out = 0;
    if (h_out)
        *h_out = 0;
    if (!theme_asset(&app->theme, name, path, sizeof(path)))
        return 0;
    texture = cached_texture(app, path);
    if (!texture)
        return 0;
    SDL_QueryTexture(texture, NULL, NULL, &w, &h);
    if (w_out)
        *w_out = w;
    if (h_out)
        *h_out = h;
    return 1;
}

static void draw_battery_widget(App *app)
{
    int battery = battery_percent();
    int batt_w = 0;
    int batt_h = 0;
    TTF_Font *font = app->font_battery ? app->font_battery : app->font_title;
    if (!asset_size(app, power_icon_name(battery), &batt_w, &batt_h))
        return;
    {
        SDL_Rect dest;
        char pct[16];
        int text_w = 0;
        int text_h = 0;
        int text_x;
        int text_y;
        dest.w = batt_w;
        dest.h = batt_h;
        dest.x = 596 - batt_w / 2;
        dest.y = 30 - batt_h / 2;
        blit_asset(app, power_icon_name(battery), dest.x, dest.y, NULL, NULL);
        if (!app->theme.battery_visible || battery < 0 || !font)
            return;
        snprintf(pct, sizeof(pct), "%d%%", battery);
        if (TTF_SizeUTF8(font, pct, &text_w, &text_h) != 0)
            return;
        if (app->theme.battery_align == BATTERY_ALIGN_RIGHT)
            text_x = dest.x + dest.w - text_w + app->theme.battery_offset_x;
        else if (app->theme.battery_align == BATTERY_ALIGN_CENTER)
            text_x = dest.x + (dest.w - text_w) / 2 + app->theme.battery_offset_x;
        else
            text_x = dest.x + app->theme.battery_offset_x;
        /* Center in the icon, then apply the theme offset. That parks CyberOnion's
           percent beside the CELL mark instead of across the charge bars. */
        text_y = dest.y + (dest.h - text_h) / 2 + app->theme.battery_offset_y;
        draw_text(app, font, pct, text_x, text_y, color_of(app->theme.battery_color, 255, 255, 255), 0);
    }
}

static void draw_footer_button(App *app, const char *icon, const char *label, int *x, SDL_Color hint)
{
    int icon_w = 0;
    int icon_h = 0;
    int text_w = 0;
    int text_h = 0;
    if (asset_size(app, icon, &icon_w, &icon_h)) {
        blit_asset(app, icon, *x, 450 - icon_h / 2, NULL, NULL);
        *x += icon_w + 6;
    }
    if (!app->font_small || TTF_SizeUTF8(app->font_small, label, &text_w, &text_h) != 0)
        return;
    draw_text(app, app->font_small, label, *x, 450 - text_h / 2, hint, text_w + 4);
    *x += text_w + 22;
}

static void draw_onion_footer(App *app, const char *page_text)
{
    int a_w = 0;
    int a_h = 0;
    int b_w = 0;
    int b_h = 0;
    int text_w = 0;
    int text_h = 0;
    int named = app->view == VIEW_HOME || app->view == VIEW_SYSTEMS;
    SDL_Color hint = color_of(app->theme.hint_color, 220, 224, 230);
    if (app->theme.hide_hints)
        return;
    blit_asset(app, app->theme.asset_footer, 0, 420, NULL, NULL);
    if (named) {
        int x = 16;
        draw_footer_button(app, "icon-A-54.png", "A Select", &x, hint);
        draw_footer_button(app, "icon-B-54.png", "B Back", &x, hint);
    } else {
        if (asset_size(app, "icon-A-54.png", &a_w, &a_h))
            blit_asset(app, "icon-A-54.png", 20, 450 - a_h / 2, NULL, NULL);
        if (asset_size(app, "icon-B-54.png", &b_w, &b_h))
            blit_asset(app, "icon-B-54.png", 158 + a_w, 450 - b_h / 2, NULL, NULL);
        if (app->font_small && TTF_SizeUTF8(app->font_small, "SELECT", &text_w, &text_h) == 0) {
            draw_text(app, app->font_small, "SELECT", 26 + a_w, 450 - text_h / 2, hint, 140);
            draw_text(app, app->font_small, "BACK", 164 + a_w + b_w, 450 - text_h / 2, hint, 120);
        }
    }
    if (page_text && page_text[0] && app->font_small &&
        TTF_SizeUTF8(app->font_small, page_text, &text_w, &text_h) == 0) {
        draw_text(app, app->font_small, page_text, SCREEN_W - text_w - 16, 450 - text_h / 2,
                  color_of(app->theme.page_color, 255, 255, 255), text_w + 4);
    }
}

static int theme_has_system_icons(const App *app)
{
    char path[576];
    return theme_asset(&app->theme, "icons/gb.png", path, sizeof(path)) ||
           theme_asset(&app->theme, "icons/fc.png", path, sizeof(path));
}

static int theme_has_onion_list(const App *app)
{
    char path[576];
    return theme_asset(&app->theme, app->theme.asset_list_row, path, sizeof(path));
}

static int use_onion_text_list(const App *app)
{
    if (!theme_has_onion_list(app))
        return 0;
    if (app->view == VIEW_HOME || app->view == VIEW_KEYPAD)
        return 0;
    if (layout_grid(app))
        return 0;
    return 1;
}

/* Title sits on the same line as the battery icon, in the title face. */
static void draw_onion_title(App *app)
{
    TTF_Font *font = app->font_title ? app->font_title : app->font;
    int text_w = 0;
    int text_h = 0;
    int text_x;
    int text_y;
    if (!font || !app->title[0])
        return;
    if (TTF_SizeUTF8(font, app->title, &text_w, &text_h) != 0)
        return;
    text_y = 30 - text_h / 2;
    if (text_y < 2)
        text_y = 2;
    if (text_w > 460) {
        text_x = 16;
        draw_text(app, font, app->title, text_x, text_y, color_of(app->theme.title_color, 255, 255, 255), 460);
        return;
    }
    text_x = (SCREEN_W - text_w) / 2;
    draw_text(app, font, app->title, text_x, text_y, color_of(app->theme.title_color, 255, 255, 255), 0);
}

/* Console list: four columns, two rows, icons at their real size.
   The label uses the grid font and sits in the clear band under the glyph.
   The picture is not swapped for a selected asset on Default: there is no
   icons/sel set, and gridSelected is charcoal on the charcoal page, so a
   label recolor through label_ink() draws the same ivory as the idle label.
   Corner brackets and a highlight-colored caption mark the focus instead.
   A theme that does ship icons/sel/<stem>.png or <stem>-f.png still uses it. */
static void draw_onion_systems(App *app)
{
    static const int col_w = 160;
    static const int row_y[2] = {52, 224};
    int page = 8;
    int i;
    TTF_Font *labels = app->font_grid3 ? app->font_grid3 : app->font_grid;
    char page_text[32];

    draw_background(app);
    draw_onion_title(app);

    for (i = 0; i < page; i++) {
        int index = app->scroll + i;
        int col;
        int row;
        const Item *item;
        char icon[576];
        SDL_Texture *texture;
        SDL_Rect dest;
        int selected;
        if (index >= app->item_count || index < 0)
            break;
        item = &app->items[index];
        col = i % 4;
        row = i / 4;
        if (row > 1)
            break;
        if (!item->icon_stem[0]) {
            if (labels && item->label[0])
                draw_text(app, labels, item->label, 16, row_y[0] + 24,
                          label_ink(app, 0, 0), SCREEN_W - 32);
            continue;
        }
        selected = index == app->selected;
        icon[0] = '\0';
        if (selected) {
            char sel_name[160];
            snprintf(sel_name, sizeof(sel_name), "icons/sel/%s.png", item->icon_stem);
            theme_asset(&app->theme, sel_name, icon, sizeof(icon));
        }
        if (!icon[0])
            icon_path_for_item(app, item, selected, icon, sizeof(icon));
        texture = cached_texture(app, icon);
        dest.w = 120;
        dest.h = 130;
        if (texture)
            SDL_QueryTexture(texture, NULL, NULL, &dest.w, &dest.h);
        if (dest.w > 150 && dest.w > 0) {
            dest.h = dest.h * 150 / dest.w;
            dest.w = 150;
        }
        if (dest.h > 150 && dest.h > 0) {
            dest.w = dest.w * 150 / dest.h;
            dest.h = 150;
        }
        dest.x = col * col_w + (col_w - dest.w) / 2;
        dest.y = row_y[row];
        if (texture)
            SDL_RenderCopy(app->renderer, texture, NULL, &dest);
        else if (item->icon_stem[0])
            draw_glyph(app, item->icon_stem, item->label, dest, icon_ink(app));
        if (selected)
            draw_focus_brackets(app->renderer, dest, focus_mark(app));
        if (!app->theme.hide_icon_labels && labels && item->label[0]) {
            int text_w = 0;
            int text_h = 0;
            int text_x = dest.x;
            TTF_Font *used = labels;
            SDL_Color ink = selected ? focus_mark(app) : label_ink(app, 0, 0);
            if (TTF_SizeUTF8(used, item->label, &text_w, &text_h) == 0 &&
                text_w > col_w - 8 && app->font_grid3_small) {
                used = app->font_grid3_small;
                TTF_SizeUTF8(used, item->label, &text_w, &text_h);
            }
            if (text_w > col_w - 8)
                text_x = col * col_w + 4;
            else if (text_w > 0)
                text_x = col * col_w + (col_w - text_w) / 2;
            /* The caption used to sit inside the texture. These 120x130
               illustrations fill that canvas, so the caption covered the
               hardware. Keep the full picture and put the words under it. */
            draw_text(app, used, item->label, text_x, dest.y + dest.h + 2, ink, col_w - 8);
        }
    }

    draw_battery_widget(app);
    if (app->item_count > 0) {
        int pages = (app->item_count + page - 1) / page;
        int current = (app->scroll / page) + 1;
        if (pages < 1)
            pages = 1;
        snprintf(page_text, sizeof(page_text), "%d/%d", current, pages);
    } else {
        snprintf(page_text, sizeof(page_text), "0/0");
    }
    draw_onion_footer(app, page_text);
}

/* Onion's main menu, from the theme preview that matches MainUI:
   the top decoration is centered on y=30, icons sit in four fixed slots,
   and labels are drawn at y=268. Selection is the -f icon, not a filled bar. */
static void draw_onion_home(App *app)
{
    static const int slot_x[4] = {10, 165, 320, 475};
    int shown = app->item_count < 4 ? app->item_count : 4;
    int i;
    int bar_w = 0;
    int bar_h = 0;
    TTF_Font *labels = app->font_grid ? app->font_grid : app->font_small;

    draw_background(app);
    blit_asset(app, "bg-title.png", 0, 0, NULL, NULL);
    if (asset_size(app, app->theme.asset_topbar, &bar_w, &bar_h))
        blit_asset(app, app->theme.asset_topbar, 20, 30 - bar_h / 2, NULL, NULL);
    blit_asset(app, "div-line-h.png", 0, 60, NULL, NULL);

    for (i = 0; i < shown; i++) {
        const Item *item = &app->items[i];
        const char *base = onion_icon_base(item);
        int icon_w = 156;
        int icon_h = 0;
        int selected = i == app->selected;
        char focused[64];
        char idle[64];
        const char *used;
        if (!base)
            continue;
        snprintf(focused, sizeof(focused), "%s-f.png", base);
        snprintf(idle, sizeof(idle), "%s-n.png", base);
        used = (selected && asset_size(app, focused, &icon_w, &icon_h)) ? focused : idle;
        if (!asset_size(app, used, &icon_w, &icon_h))
            continue;
        blit_asset(app, used, slot_x[i], 230 - icon_h / 2, &icon_w, &icon_h);
        if (!app->theme.hide_icon_labels && labels) {
            int text_w = 0;
            int text_h = 0;
            int text_x = slot_x[i];
            SDL_Color ink = label_ink(app, selected, 0);
            if (TTF_SizeUTF8(labels, item->label, &text_w, &text_h) == 0)
                text_x = slot_x[i] + (icon_w - text_w) / 2;
            draw_text(app, labels, item->label, text_x, 268, ink, 0);
        }
    }

    draw_battery_widget(app);
    draw_onion_footer(app, NULL);
}

static void fit_inside(int src_w, int src_h, int box_x, int box_y, int box_w, int box_h, SDL_Rect *dest)
{
    double scale;
    if (src_w < 1 || src_h < 1 || box_w < 1 || box_h < 1) {
        dest->x = box_x;
        dest->y = box_y;
        dest->w = box_w > 0 ? box_w : 1;
        dest->h = box_h > 0 ? box_h : 1;
        return;
    }
    scale = (double)box_w / (double)src_w;
    if ((double)src_h * scale > (double)box_h)
        scale = (double)box_h / (double)src_h;
    dest->w = (int)((double)src_w * scale + 0.5);
    dest->h = (int)((double)src_h * scale + 0.5);
    if (dest->w < 1)
        dest->w = 1;
    if (dest->h < 1)
        dest->h = 1;
    dest->x = box_x + (box_w - dest->w) / 2;
    dest->y = box_y + (box_h - dest->h) / 2;
}

static int adjuster_kind(ItemKind kind)
{
    return kind == KIND_BRIGHTNESS || kind == KIND_MENUSOUND || kind == KIND_SLEEP;
}

static SDL_Color badge_ink_for(const Item *item, SDL_Color surface)
{
    SDL_Color on_dark;
    SDL_Color on_light;
    if (item && adjuster_kind(item->kind)) {
        on_dark = sdl_rgb(0, 255, 215);
        on_light = sdl_rgb(0x0E, 0x4F, 0x4A);
    } else if (item && item->badge[0] && (strcmp(item->badge, "Connected") == 0 || strcmp(item->badge, "Enabled") == 0)) {
        on_dark = sdl_rgb(46, 184, 92);
        on_light = sdl_rgb(0x0A, 0x4F, 0x22);
    } else {
        on_dark = sdl_rgb(255, 107, 107);
        on_light = sdl_rgb(0x7A, 0x1C, 0x28);
    }
    return semantic_on(surface, on_dark, on_light);
}

static void draw_chevron(SDL_Renderer *renderer, int x, int mid_y, int dir, SDL_Color ink)
{
    int px[3];
    int py[3];
    int minx;
    int maxx;
    int miny;
    int maxy;
    int i;
    SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, ink.a);
    if (dir < 0) {
        px[0] = x + 10;
        py[0] = mid_y - 7;
        px[1] = x + 10;
        py[1] = mid_y + 7;
        px[2] = x;
        py[2] = mid_y;
    } else {
        px[0] = x;
        py[0] = mid_y - 7;
        px[1] = x;
        py[1] = mid_y + 7;
        px[2] = x + 10;
        py[2] = mid_y;
    }
    minx = maxx = px[0];
    miny = maxy = py[0];
    for (i = 1; i < 3; i++) {
        if (px[i] < minx)
            minx = px[i];
        if (px[i] > maxx)
            maxx = px[i];
        if (py[i] < miny)
            miny = py[i];
        if (py[i] > maxy)
            maxy = py[i];
    }
    fill_poly(renderer, px, py, 3, minx, miny, maxx, maxy);
}

/* Recents, Favorites, Settings, and console lists share MainUI's text list:
   centered title, battery widget, list-row under the selection, preview frame
   behind the cover, and the hint-font footer. */
static void draw_onion_text_list(App *app)
{
    int page = page_size(app);
    int i;
    int preview_w = 0;
    int preview_h = 0;
    int show_art = 0;
    int art_x = 0;
    int art_y = ONION_LIST_TOP;
    SDL_Color text = color_of(app->theme.list_color, 255, 255, 255);
    const Item *selected_item = (app->item_count > 0 && app->selected >= 0 && app->selected < app->item_count)
                                    ? &app->items[app->selected]
                                    : NULL;
    char page_text[32];

    if (selected_item && selected_item->image[0] && file_exists(selected_item->image) &&
        (app->view == VIEW_GAMES || app->view == VIEW_RECENTS || app->view == VIEW_FAVORITES))
        show_art = asset_size(app, app->theme.asset_preview_frame, &preview_w, &preview_h);

    draw_background(app);
    draw_onion_title(app);
    draw_battery_widget(app);

    for (i = 0; i < page; i++) {
        int index = app->scroll + i;
        const Item *item;
        char icon[576];
        SDL_Texture *texture;
        int text_x = 28;
        int text_h = 0;
        int text_w = 0;
        int row_y;
        int label_w;
        if (index >= app->item_count || index < 0)
            break;
        item = &app->items[index];
        row_y = ONION_LIST_TOP + i * ONION_LIST_ROW;
        if (index == app->selected)
            blit_asset(app, app->theme.asset_list_row, 0, row_y, NULL, NULL);
        icon_path_for_item(app, item, index == app->selected, icon, sizeof(icon));
        texture = cached_texture(app, icon);
        if (texture || item->icon_stem[0]) {
            SDL_Rect dest;
            dest.w = 40;
            dest.h = 40;
            dest.x = 16;
            dest.y = row_y + (ONION_LIST_ROW - dest.h) / 2;
            if (texture)
                SDL_RenderCopy(app->renderer, texture, NULL, &dest);
            else
                draw_glyph(app, item->icon_stem, item->label, dest, icon_ink(app));
            text_x = dest.x + dest.w + 12;
        }
        label_w = SCREEN_W - text_x - 16;
        if (show_art && preview_w > 0 && text_x + 40 < SCREEN_W - preview_w)
            label_w = SCREEN_W - preview_w - text_x - 12;
        if (item->badge[0]) {
            int badge_w = 0;
            int badge_h = 0;
            int pad = adjuster_kind(item->kind) ? 16 : 0;
            TTF_Font *badge_font = app->font ? app->font : app->font_small;
            SDL_Color badge_ink = badge_ink_for(item, row_surface(app, 0));
            if (badge_font && TTF_SizeUTF8(badge_font, item->badge, &badge_w, &badge_h) == 0) {
                int badge_x = text_x + label_w - badge_w - pad;
                int mid_y = row_y + ONION_LIST_ROW / 2;
                if (badge_x < text_x + 40)
                    badge_x = text_x + 40;
                if (pad) {
                    draw_chevron(app->renderer, badge_x - 14, mid_y, -1, badge_ink);
                    draw_chevron(app->renderer, badge_x + badge_w + 4, mid_y, 1, badge_ink);
                }
                draw_text(app, badge_font, item->badge, badge_x, row_y + (ONION_LIST_ROW - badge_h) / 2, badge_ink, badge_w + 4);
                if (badge_x - pad - text_x - 12 < label_w)
                    label_w = badge_x - pad - text_x - 12;
            }
        }
        if (label_w < 40)
            label_w = 40;
        if (app->font)
            TTF_SizeUTF8(app->font, item->label, &text_w, &text_h);
        draw_text(app, app->font, item->label, text_x, row_y + (ONION_LIST_ROW - text_h) / 2, text, label_w);
    }

    if (show_art && selected_item) {
        SDL_Texture *art;
        art_x = SCREEN_W - preview_w;
        if (art_y + preview_h > ONION_LIST_LIMIT)
            art_y = ONION_LIST_LIMIT - preview_h;
        if (art_y < ONION_LIST_TOP)
            art_y = ONION_LIST_TOP;
        blit_asset(app, app->theme.asset_preview_frame, art_x, art_y, NULL, NULL);
        art = cached_texture(app, selected_item->image);
        if (art) {
            SDL_Rect dest;
            int aw = 0;
            int ah = 0;
            SDL_QueryTexture(art, NULL, NULL, &aw, &ah);
            fit_inside(aw, ah, art_x + 12, art_y + 12, preview_w - 24, preview_h - 24, &dest);
            SDL_RenderCopy(app->renderer, art, NULL, &dest);
        }
    } else if (selected_item && selected_item->image[0] && file_exists(selected_item->image) &&
               (app->view == VIEW_GAMES || app->view == VIEW_RECENTS || app->view == VIEW_FAVORITES)) {
        SDL_Texture *art = cached_texture(app, selected_item->image);
        SDL_Rect frame;
        frame.x = SCREEN_W - 180;
        frame.y = ONION_LIST_TOP + 8;
        frame.w = 164;
        frame.h = 220;
        if (art) {
            int aw = 0;
            int ah = 0;
            SDL_QueryTexture(art, NULL, NULL, &aw, &ah);
            fit_inside(aw, ah, frame.x, frame.y, frame.w, frame.h, &frame);
            SDL_RenderCopy(app->renderer, art, NULL, &frame);
        }
    }

    if (app->item_count > 0)
        snprintf(page_text, sizeof(page_text), "%d/%d", app->selected + 1, app->item_count);
    else
        snprintf(page_text, sizeof(page_text), "0/0");
    draw_onion_footer(app, page_text);
}

static void draw_list(App *app)
{
    int page;
    if (app->view == VIEW_HOME && theme_has_onion_home(app)) {
        draw_onion_home(app);
        return;
    }
    if (app->view == VIEW_SYSTEMS && theme_has_system_icons(app)) {
        draw_onion_systems(app);
        return;
    }
    if (app->view == VIEW_KEYPAD) {
        draw_keypad(app);
        return;
    }
    if (use_onion_text_list(app)) {
        draw_onion_text_list(app);
        return;
    }
    page = page_size(app);
    int i;
    int art_reserve = 0;
    SDL_Color text = color_of(app->theme.list_color, 255, 255, 255);
    SDL_Color title = color_of(app->theme.title_color, 255, 255, 255);
    SDL_Color hint = color_of(app->theme.hint_color, 220, 224, 230);
    SDL_Color page_color = color_of(app->theme.page_color, 255, 255, 255);
    char header_right[64];
    char page_text[32];
    int battery = battery_percent();
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    const Item *selected_item = (app->item_count > 0) ? &app->items[app->selected] : NULL;

    if (!layout_grid(app) && selected_item && selected_item->image[0] && app->view == VIEW_GAMES)
        art_reserve = 190;

    draw_background(app);

    if (local)
        snprintf(header_right, sizeof(header_right), "%02d:%02d", local->tm_hour, local->tm_min);
    else
        header_right[0] = '\0';
    if (app->theme.battery_visible && battery >= 0) {
        char with_batt[64];
        snprintf(with_batt, sizeof(with_batt), "%d%%  %s", battery, header_right);
        str_copy(header_right, sizeof(header_right), with_batt);
    }
    draw_text(app, app->font, app->title, 18, 10, title, 360);
    draw_text(app, app->font_small, header_right, SCREEN_W - 140, 14, color_of(app->theme.battery_color, 255, 255, 255), 124);

    if (app->view == VIEW_HOME) {
        int cell_w = SCREEN_W / 4;
        int cell_h = SCREEN_H - TOP_H - BOTTOM_H;
        int shown = app->item_count < 4 ? app->item_count : 4;
        for (i = 0; i < shown; i++) {
            SDL_Rect cell;
            SDL_Rect dest;
            const Item *item = &app->items[i];
            char icon[576];
            SDL_Texture *texture;
            int block_h = 96 + 28;
            int top;
            cell.x = i * cell_w + 6;
            cell.y = TOP_H + 6;
            cell.w = cell_w - 12;
            cell.h = cell_h - 12;
            if (i == app->selected)
                draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC), selected_ink(app));
            top = cell.y + (cell.h - block_h) / 2;
            dest.w = 96;
            dest.h = 96;
            dest.x = cell.x + (cell.w - dest.w) / 2;
            dest.y = top;
            icon_path_for_item(app, item, i == app->selected, icon, sizeof(icon));
            texture = cached_texture(app, icon);
            if (texture)
                SDL_RenderCopy(app->renderer, texture, NULL, &dest);
            else if (item->icon_stem[0])
                draw_glyph(app, item->icon_stem, item->label, dest,
                           i == app->selected ? selected_ink(app) : icon_ink(app));
            if (!app->theme.hide_icon_labels) {
                int text_w = 0;
                int text_h = 0;
                int text_x = cell.x + 8;
                SDL_Color ink = label_ink(app, i == app->selected, i == app->selected);
                if (app->font_small && TTF_SizeUTF8(app->font_small, item->label, &text_w, &text_h) == 0) {
                    text_x = cell.x + (cell.w - text_w) / 2;
                    if (text_x < cell.x + 4)
                        text_x = cell.x + 4;
                }
                draw_text(app, app->font_small, item->label, text_x, top + 100, ink, cell.w - 8);
            }
        }
    } else if (layout_grid(app)) {
        int cell_w = SCREEN_W / GRID_COLS;
        int cell_h = (SCREEN_H - TOP_H - BOTTOM_H) / GRID_ROWS;
        for (i = 0; i < page; i++) {
            int index = app->scroll + i;
            int col = i % GRID_COLS;
            int row = i / GRID_COLS;
            SDL_Rect cell;
            const Item *item;
            char icon[576];
            SDL_Texture *texture;
            if (index >= app->item_count)
                break;
            item = &app->items[index];
            cell.x = col * cell_w + 10;
            cell.y = TOP_H + row * cell_h + 6;
            cell.w = cell_w - 20;
            cell.h = cell_h - 12;
            if (index == app->selected)
                draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC), selected_ink(app));
            icon_path_for_item(app, item, index == app->selected, icon, sizeof(icon));
            texture = cached_texture(app, icon);
            {
                SDL_Rect dest;
                dest.w = 64;
                dest.h = 64;
                dest.x = cell.x + (cell.w - dest.w) / 2;
                dest.y = cell.y + 12;
                if (texture)
                    SDL_RenderCopy(app->renderer, texture, NULL, &dest);
                else if (item->icon_stem[0])
                    draw_glyph(app, item->icon_stem, item->label, dest,
                               index == app->selected ? selected_ink(app) : icon_ink(app));
            }
            if (!app->theme.hide_icon_labels)
                draw_text(app, app->font_small, item->label, cell.x + 8, cell.y + cell.h - 28,
                          label_ink(app, index == app->selected, index == app->selected),
                          cell.w - 16);
        }
    } else {
        int row_w = SCREEN_W - 24 - art_reserve;
        for (i = 0; i < page; i++) {
            int index = app->scroll + i;
            SDL_Rect row;
            const Item *item;
            char icon[576];
            char row_bg[576];
            SDL_Texture *texture;
            int text_x;
            int solid = 0;
            if (index >= app->item_count)
                break;
            item = &app->items[index];
            row.x = 12;
            row.y = TOP_H + i * LIST_ROW;
            row.w = row_w;
            row.h = LIST_ROW - 6;
            if (theme_asset(&app->theme, index == app->selected ? "bg-game-item-f.png" : "bg-game-item-n.png", row_bg, sizeof(row_bg)) ||
                theme_asset(&app->theme, index == app->selected ? app->theme.asset_list_row_large : app->theme.asset_list_row, row_bg, sizeof(row_bg))) {
                texture = cached_texture(app, row_bg);
                if (texture)
                    SDL_RenderCopy(app->renderer, texture, NULL, &row);
            } else if (index == app->selected) {
                solid = 1;
                draw_focus_fill(app->renderer, row, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC), selected_ink(app));
            }
            icon_path_for_item(app, item, index == app->selected, icon, sizeof(icon));
            texture = cached_texture(app, icon);
            text_x = row.x + 14;
            {
                SDL_Rect dest;
                dest.w = 36;
                dest.h = 36;
                dest.x = row.x + 10;
                dest.y = row.y + (row.h - dest.h) / 2;
                if (texture) {
                    SDL_RenderCopy(app->renderer, texture, NULL, &dest);
                    text_x = dest.x + dest.w + 12;
                } else if (item->icon_stem[0]) {
                    draw_glyph(app, item->icon_stem, item->label, dest, solid ? selected_ink(app) : icon_ink(app));
                    text_x = dest.x + dest.w + 12;
                }
            }
            {
                int label_w = row.x + row.w - text_x - 8;
                /* Image rows keep the previous white-on-skin rule. A solid fill uses the contrasting ink. */
                SDL_Color ink = text;
                SDL_Color badge_surface = row_surface(app, solid);
                if (index == app->selected && solid)
                    ink = selected_ink(app);
                else if (index == app->selected && !theme_asset(&app->theme, "bg-game-item-f.png", row_bg, sizeof(row_bg)))
                    ink = sdl_rgb(255, 255, 255);
                if (item->badge[0]) {
                    int badge_w = 0;
                    int badge_h = 0;
                    int pad = adjuster_kind(item->kind) ? 16 : 0;
                    TTF_Font *badge_font = app->font_small ? app->font_small : app->font;
                    SDL_Color badge_ink = badge_ink_for(item, badge_surface);
                    if (badge_font && TTF_SizeUTF8(badge_font, item->badge, &badge_w, &badge_h) == 0) {
                        int badge_x = row.x + row.w - badge_w - 10 - pad;
                        int mid_y = row.y + row.h / 2;
                        if (pad) {
                            draw_chevron(app->renderer, badge_x - 14, mid_y, -1, badge_ink);
                            draw_chevron(app->renderer, badge_x + badge_w + 4, mid_y, 1, badge_ink);
                        }
                        draw_text(app, badge_font, item->badge, badge_x, row.y + (row.h - badge_h) / 2, badge_ink, badge_w + 4);
                        if (badge_x - pad - text_x - 12 < label_w)
                            label_w = badge_x - pad - text_x - 12;
                    }
                }
                if (label_w < 40)
                    label_w = 40;
                draw_text(app, app->font, item->label, text_x, row.y + 12, ink, label_w);
            }
        }
        if (art_reserve && selected_item) {
            SDL_Texture *art = cached_texture(app, selected_item->image);
            SDL_Rect frame;
            frame.x = SCREEN_W - 180;
            frame.y = TOP_H + 8;
            frame.w = 164;
            frame.h = 220;
            SDL_SetRenderDrawColor(app->renderer, 10, 12, 18, 180);
            SDL_RenderFillRect(app->renderer, &frame);
            if (art) {
                SDL_Rect dest = frame;
                dest.x += 6;
                dest.y += 6;
                dest.w -= 12;
                dest.h -= 12;
                SDL_RenderCopy(app->renderer, art, NULL, &dest);
            }
        }
    }

    if (!app->theme.hide_hints) {
        const char *hints = "A Open    B Back";
        if (app->view == VIEW_HOME)
            hints = "A Open";
        else if (app->view == VIEW_GAMES || app->view == VIEW_RECENTS || app->view == VIEW_FAVORITES)
            hints = "A Open    B Back    Y Favorite";
        else if (app->view == VIEW_THEMES)
            hints = "A Apply    B Back";
        else if (app->view == VIEW_SERVICES)
            hints = "A Toggle    B Back";
        else if (app->view == VIEW_LANGUAGE)
            hints = "A Apply    B Back";
        else if (app->view == VIEW_NETINFO)
            hints = "B Back";
        draw_text(app, app->font_small, hints, 16, SCREEN_H - 26, hint, 460);
    }
    if (app->item_count > 0)
        snprintf(page_text, sizeof(page_text), "%d/%d", app->selected + 1, app->item_count);
    else
        snprintf(page_text, sizeof(page_text), "0/0");
    draw_text(app, app->font_small, page_text, SCREEN_W - 72, SCREEN_H - 26, page_color, 56);
}

static const GameList *active_saved_list(const App *app)
{
    if (app->view == VIEW_RECENTS)
        return &app->recents;
    if (app->view == VIEW_FAVORITES)
        return &app->favorites;
    return NULL;
}

static int current_game(const App *app, Game *out, ListEntry *saved)
{
    const Item *item;
    if (app->item_count <= 0)
        return 0;
    item = &app->items[app->selected];
    if (item->kind != KIND_GAME || item->game_index < 0)
        return 0;
    if (app->view == VIEW_GAMES || app->view == VIEW_SETTINGS) {
        if (item->game_index >= app->catalog.game_count)
            return 0;
        if (out)
            *out = app->catalog.games[item->game_index];
        if (saved)
            list_entry_from_game(saved, &app->catalog.games[item->game_index]);
        return 1;
    }
    {
        const GameList *list = active_saved_list(app);
        const ListEntry *entry;
        if (!list || item->game_index >= list->count)
            return 0;
        entry = &list->entries[item->game_index];
        if (saved)
            *saved = *entry;
        if (out) {
            memset(out, 0, sizeof(*out));
            str_copy(out->name, sizeof(out->name), entry->label);
            str_copy(out->path, sizeof(out->path), entry->rompath);
            str_copy(out->image, sizeof(out->image), entry->imgpath);
            str_copy(out->system, sizeof(out->system), entry->system);
            str_copy(out->command, sizeof(out->command), entry->command);
        }
        return 1;
    }
}

static void launch_locale(void)
{
    /* foot refuses a non-UTF-8 locale, prints the warning on screen, and
       with a fully invalid locale replaces the program with an empty shell.
       en_US.UTF-8 is the locale this image actually has. */
    setenv("LANG", "en_US.UTF-8", 1);
    setenv("LC_ALL", "en_US.UTF-8", 1);
    unsetenv("LOCPATH");
}

static void write_kill_file(void)
{
    FILE *file = fopen("/tmp/.process-kill-data", "w");
    if (!file)
        return;
    /* Menu+Start runs `killall` on this line. The Start scripts overwrite it
       with a name that often does not match the binary (PortMaster, scummvm).
       Refreshing it while the game runs keeps the hotkey aimed at the
       programs that actually stay open. */
    fputs("retroarch retroarch32 ppsspp hatarisa scummvm PortMaster pugwash gptokeyb pico8\n", file);
    fclose(file);
}

static void launch_command(App *app, const char *command, const ListEntry *entry)
{
    pid_t pid;
    int status = 0;
    int direct;
    int note[2];
    int own_session = 0;
    char marked = 0;
    char program[768];
    if (!command || !command[0])
        return;
    direct = catalog_direct_launch(command, program, sizeof(program));
    launch_locale();
    /* Release the output before the game starts, or the track keeps the
       device and the emulator opens silent. */
    close_menu_audio(app);
    if (pipe(note) != 0) {
        open_menu_audio(app);
        return;
    }
    pid = fork();
    if (pid < 0) {
        close(note[0]);
        close(note[1]);
        open_menu_audio(app);
        return;
    }
    if (pid == 0) {
        char ok = 1;
        close(note[0]);
        /* Success returns the new session id (this pid). Failure returns -1. */
        if (setsid() != (pid_t)-1)
            (void)!write(note[1], &ok, 1);
        close(note[1]);
        if (direct) {
            execl(program, program, (char *)NULL);
            execl("/bin/bash", "bash", program, (char *)NULL);
            _exit(127);
        }
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }
    close(note[1]);
    own_session = read(note[0], &marked, 1) == 1;
    close(note[0]);
    if (app->window)
        SDL_HideWindow(app->window);
    /* The launcher keeps the gamepad open. Presses used to quit the game
       stay in the device buffer and, once this menu is back, move the
       highlight and open the next tool. That is the RetroArch, PPSSPP,
       Hatari chain. Drop them while the game is running, and again after
       the window is back, before the main loop sees them. */
    drain_input();
    write_kill_file();
    for (;;) {
        pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid || (done < 0 && errno != EINTR))
            break;
        write_kill_file();
        drain_input();
        SDL_Delay(100);
    }
    /* The script is gone. Anything it left in this session (a terminal, or
       another emulator it had already started) goes with it. */
    if (own_session) {
        kill(-pid, SIGTERM);
        SDL_Delay(200);
        kill(-pid, SIGKILL);
    }
    unlink("/tmp/.process-kill-data");
    drain_input();
    if (app->window) {
        SDL_ShowWindow(app->window);
        SDL_RaiseWindow(app->window);
    }
    SDL_Delay(60);
    drain_input();
    open_menu_audio(app);
    if (entry && entry->rompath[0]) {
        gamelist_push_front(&app->recents, entry);
        gamelist_save(&app->recents);
    }
}

static const char *keypad_row(int row)
{
    static const char *rows[] = {
        "abcdefghij",
        "klmnopqrst",
        "uvwxyz0123",
        "456789-_.@",
        "ABCDEFGHIJ",
        "KLMNOPQRST",
        "UVWXYZ!#$%"
    };
    if (row < 0 || row >= 7)
        return NULL;
    return rows[row];
}

static int keypad_cols(int row)
{
    const char *text = keypad_row(row);
    if (text)
        return (int)strlen(text);
    if (row == 7)
        return 3;
    return 0;
}

static void draw_keypad(App *app)
{
    int row;
    SDL_Color ink = color_of(app->theme.list_color, 255, 255, 255);
    SDL_Color title = color_of(app->theme.title_color, 255, 255, 255);
    SDL_Color hint = color_of(app->theme.hint_color, 220, 224, 230);
    const char *actions[] = {"Delete", "Space", "Connect"};
    draw_background(app);
    draw_text(app, app->font, app->pending_id, 16, 12, title, 400);
    draw_text(app, app->font, app->secret[0] ? app->secret : "password", 16, 48, ink, 600);
    for (row = 0; row < 7; row++) {
        const char *text = keypad_row(row);
        int col;
        int len = text ? (int)strlen(text) : 0;
        for (col = 0; col < len; col++) {
            char letter[2];
            SDL_Rect cell;
            letter[0] = text[col];
            letter[1] = '\0';
            cell.x = 16 + col * 60;
            cell.y = 96 + row * 36;
            cell.w = 52;
            cell.h = 32;
            if (row == app->keypad_y && col == app->keypad_x)
                draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC), selected_ink(app));
            draw_text(app, app->font_small ? app->font_small : app->font, letter, cell.x + 16, cell.y + 6,
                      (row == app->keypad_y && col == app->keypad_x) ? selected_ink(app) : ink, 40);
        }
    }
    for (row = 0; row < 3; row++) {
        int picked = app->keypad_y == 7 && app->keypad_x == row;
        SDL_Rect cell;
        cell.x = 16 + row * 200;
        cell.y = 96 + 7 * 36;
        cell.w = 180;
        cell.h = 32;
        if (picked)
            draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC), selected_ink(app));
        draw_text(app, app->font_small ? app->font_small : app->font, actions[row], cell.x + 12, cell.y + 6,
                  picked ? selected_ink(app) : ink, 160);
    }
    draw_text(app, app->font_small, "A Type    B Back", 16, SCREEN_H - 26, hint, 460);
}

static int run_wait(char *const argv[])
{
    pid_t pid;
    int status = 0;
    if (!argv || !argv[0])
        return -1;
    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execvp(argv[0], argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0)
        ;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int run_capture(char *const argv[], char *dst, size_t dst_len)
{
    int fds[2];
    pid_t pid;
    size_t used = 0;
    int status = 0;
    if (!dst || dst_len == 0)
        return -1;
    dst[0] = '\0';
    if (pipe(fds) != 0)
        return -1;
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fds[1]);
    while (used + 1 < dst_len) {
        ssize_t n = read(fds[0], dst + used, dst_len - 1 - used);
        if (n <= 0)
            break;
        used += (size_t)n;
    }
    dst[used] = '\0';
    close(fds[0]);
    while (waitpid(pid, &status, 0) < 0)
        ;
    return 0;
}

static void rocknix_set(const char *key, const char *value)
{
    char *argv[] = {"sh", "-c", ". /etc/profile >/dev/null 2>&1; set_setting \"$1\" \"$2\"", "set", NULL, NULL, NULL};
    argv[4] = (char *)(key ? key : "");
    argv[5] = (char *)(value ? value : "");
    run_wait(argv);
}

static int rocknix_get(const char *key, char *dst, size_t dst_len)
{
    char *argv[] = {"sh", "-c", ". /etc/profile >/dev/null 2>&1; get_setting \"$1\"", "get", NULL, NULL};
    if (!dst || dst_len == 0)
        return -1;
    dst[0] = '\0';
    argv[4] = (char *)(key ? key : "");
    if (run_capture(argv, dst, dst_len) != 0)
        return -1;
    trim_text(dst);
    return 0;
}

static void touch_file(const char *path)
{
    char dir[192];
    char *slash;
    int fd;
    if (!path || !path[0])
        return;
    str_copy(dir, sizeof(dir), path);
    slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = '\0';
        mkdir_p(dir);
    }
    fd = open(path, O_CREAT | O_WRONLY, 0644);
    if (fd >= 0)
        close(fd);
}

static void apply_service_plan(const ServicePlan *plan)
{
    int i;
    if (!plan || !plan->setting[0])
        return;
    rocknix_set(plan->setting, plan->value);
    if (plan->conf_present == 1)
        touch_file(plan->conf_path);
    else if (plan->conf_present == 0 && plan->conf_path[0])
        unlink(plan->conf_path);
    if (plan->samba_runtime) {
        char *prep[] = {"sh", "-c", "mkdir -p /run/samba && ln -sfn /etc/samba/smb.conf /run/samba/smb.conf", NULL};
        run_wait(prep);
    }
    for (i = 0; i < plan->unit_count && i < 2; i++) {
        char unit[48];
        char *argv[] = {"systemctl", NULL, unit, NULL};
        str_copy(unit, sizeof(unit), plan->units[i]);
        if (!unit[0])
            continue;
        argv[1] = plan->start ? "start" : "stop";
        run_wait(argv);
    }
}

static void add_net(App *app, const char *label, const char *action, const char *id)
{
    Item *item;
    if (app->item_count >= UI_MAX_ITEMS)
        return;
    item = &app->items[app->item_count++];
    memset(item, 0, sizeof(*item));
    item->kind = KIND_NET;
    item->system_index = -1;
    item->game_index = -1;
    item->theme_index = -1;
    str_copy(item->label, sizeof(item->label), label);
    str_copy(item->icon_stem, sizeof(item->icon_stem), action);
    if (id)
        str_copy(item->image, sizeof(item->image), id);
}

static void wifi_iface(char *dst, size_t dst_len)
{
    DIR *dir;
    struct dirent *entry;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    dir = opendir("/sys/class/net");
    if (!dir)
        return;
    while ((entry = readdir(dir)) != NULL) {
        if (strncmp(entry->d_name, "wlan", 4) == 0 || strncmp(entry->d_name, "wlp", 3) == 0) {
            str_copy(dst, dst_len, entry->d_name);
            break;
        }
    }
    closedir(dir);
}

static void trim_text(char *text)
{
    char *end;
    size_t skip = 0;
    if (!text)
        return;
    while (text[skip] == ' ' || text[skip] == '\t' || text[skip] == '\n' || text[skip] == '\r')
        skip++;
    if (skip)
        memmove(text, text + skip, strlen(text + skip) + 1);
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\n' || end[-1] == '\r' || end[-1] == '\t'))
        *--end = '\0';
}

static void flatten_lines(char *text)
{
    char *src;
    char *dst;
    int gap = 0;
    if (!text)
        return;
    src = text;
    dst = text;
    while (*src) {
        if (*src == '\n' || *src == '\r') {
            gap = 1;
            src++;
            continue;
        }
        if (gap && dst != text) {
            *dst++ = ',';
            *dst++ = ' ';
            gap = 0;
        } else {
            gap = 0;
        }
        *dst++ = *src++;
    }
    *dst = '\0';
}

static int wifi_is_connected(const char *state)
{
    if (!state || !state[0])
        return 0;
    if (strstr(state, "disconnected") || strstr(state, "unavailable") || strstr(state, "unmanaged"))
        return 0;
    return strstr(state, "connected") != NULL;
}

static void nmcli_get(const char *iface, const char *fields, char *dst, size_t dst_len)
{
    char *argv[] = {"nmcli", "-g", (char *)fields, "device", "show", (char *)iface, NULL};
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!iface || !iface[0])
        return;
    run_capture(argv, dst, dst_len);
    trim_text(dst);
    flatten_lines(dst);
}

static void wifi_snapshot(char *state, size_t state_len, char *ip, size_t ip_len, char *gateway, size_t gateway_len,
                          char *dns, size_t dns_len, char *mac, size_t mac_len)
{
    char iface[32];
    char buf[1024];
    char *argv[] = {"nmcli", "-t", "-f", "DEVICE,STATE", "device", "status", NULL};
    char *cursor;
    wifi_iface(iface, sizeof(iface));
    if (state && state_len)
        str_copy(state, state_len, "disconnected");
    if (ip && ip_len)
        ip[0] = '\0';
    if (gateway && gateway_len)
        gateway[0] = '\0';
    if (dns && dns_len)
        dns[0] = '\0';
    if (mac && mac_len)
        mac[0] = '\0';
    if (run_capture(argv, buf, sizeof(buf)) == 0) {
        for (cursor = buf; cursor && *cursor;) {
            char *nl = strchr(cursor, '\n');
            char *colon;
            if (nl)
                *nl = '\0';
            colon = strchr(cursor, ':');
            if (colon) {
                int match = iface[0] && strncmp(cursor, iface, strlen(iface)) == 0 && cursor[strlen(iface)] == ':';
                if (!match && !iface[0] && (strncmp(cursor, "wlan", 4) == 0 || strncmp(cursor, "wlp", 3) == 0)) {
                    size_t n = (size_t)(colon - cursor);
                    if (n + 1 < sizeof(iface)) {
                        memcpy(iface, cursor, n);
                        iface[n] = '\0';
                        match = 1;
                    }
                }
                if (match && state && state_len) {
                    str_copy(state, state_len, colon + 1);
                    break;
                }
            }
            if (!nl)
                break;
            cursor = nl + 1;
        }
    }
    if (iface[0]) {
        char path[128];
        FILE *file;
        if (ip && ip_len)
            nmcli_get(iface, "IP4.ADDRESS", ip, ip_len);
        if (gateway && gateway_len)
            nmcli_get(iface, "IP4.GATEWAY", gateway, gateway_len);
        if (dns && dns_len)
            nmcli_get(iface, "IP4.DNS", dns, dns_len);
        snprintf(path, sizeof(path), "/sys/class/net/%s/address", iface);
        file = fopen(path, "r");
        if (file) {
            if (mac && mac_len) {
                if (!fgets(mac, (int)mac_len, file))
                    mac[0] = '\0';
                trim_text(mac);
            }
            fclose(file);
        }
    }
    if (ip && ip_len && !ip[0])
        str_copy(ip, ip_len, "none");
    if (gateway && gateway_len && !gateway[0])
        str_copy(gateway, gateway_len, "none");
    if (dns && dns_len && !dns[0])
        str_copy(dns, dns_len, "none");
    if (mac && mac_len && !mac[0])
        str_copy(mac, mac_len, "none");
}

static void select_stem(App *app, const char *stem)
{
    int i;
    for (i = 0; i < app->item_count; i++) {
        if (strcmp(app->items[i].icon_stem, stem) == 0) {
            app->selected = i;
            ensure_visible(app);
            return;
        }
    }
}

static void open_wifi(App *app)
{
    char buf[4096];
    char state[64];
    char *argv[] = {"wifictl", "list", NULL};
    char *cursor;
    Item *status;
    app->view = VIEW_WIFI;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Wi-Fi");
    wifi_snapshot(state, sizeof(state), NULL, 0, NULL, 0, NULL, 0, NULL, 0);
    add_net(app, "Enable Wi-Fi", "wifi-on", "");
    add_net(app, "Disable Wi-Fi", "wifi-off", "");
    add_net(app, "Network Status", "wifi-status", "");
    status = &app->items[app->item_count - 1];
    str_copy(status->badge, sizeof(status->badge), wifi_is_connected(state) ? "Connected" : "Disconnected");
    add_net(app, "Scan again", "wifi-scan", "");
    if (run_capture(argv, buf, sizeof(buf)) == 0) {
        for (cursor = buf; cursor && *cursor && app->item_count < 40; ) {
            char *nl = strchr(cursor, '\n');
            if (nl)
                *nl = '\0';
            while (*cursor == ' ' || *cursor == '\t')
                cursor++;
            if (cursor[0] && strcmp(cursor, "--") != 0 && strncmp(cursor, "Error:", 6) != 0 &&
                strncmp(cursor, "Usage:", 6) != 0)
                add_net(app, cursor, "ssid", cursor);
            if (!nl)
                break;
            cursor = nl + 1;
        }
    }
    if (app->item_count == 4)
        add_item(app, KIND_INFO, "No networks yet. Enable Wi-Fi, then scan.", -1, NULL);
    reset_selection(app);
}

static void open_bluetooth(App *app)
{
    char buf[4096];
    char *argv[] = {"rocknix-bluetooth", "list", NULL};
    char *cursor;
    app->view = VIEW_BLUETOOTH;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Bluetooth");
    add_net(app, "Enable Bluetooth", "bt-on", "");
    add_net(app, "Disable Bluetooth", "bt-off", "");
    add_net(app, "Scan for devices", "bt-scan", "");
    if (run_capture(argv, buf, sizeof(buf)) == 0) {
        for (cursor = buf; cursor && *cursor; ) {
            char *nl = strchr(cursor, '\n');
            char *id;
            char *name;
            char *end;
            if (nl)
                *nl = '\0';
            id = strstr(cursor, "id=\"");
            name = strstr(cursor, "name=\"");
            if (id && name) {
                char mac[32];
                char label[160];
                id += 4;
                end = strchr(id, '"');
                if (end && (size_t)(end - id) < sizeof(mac)) {
                    memcpy(mac, id, (size_t)(end - id));
                    mac[end - id] = '\0';
                    name += 6;
                    end = strchr(name, '"');
                    if (end) {
                        *end = '\0';
                        snprintf(label, sizeof(label), "%s", name[0] ? name : mac);
                        add_net(app, label, "btdev", mac);
                    }
                }
            }
            if (!nl)
                break;
            cursor = nl + 1;
        }
    }
    if (app->item_count == 3)
        add_item(app, KIND_INFO, "No paired devices yet.", -1, NULL);
    reset_selection(app);
}

static void open_keypad(App *app, const char *ssid)
{
    app->view = VIEW_KEYPAD;
    app->secret[0] = '\0';
    app->keypad_x = 0;
    app->keypad_y = 0;
    str_copy(app->pending_id, sizeof(app->pending_id), ssid ? ssid : "");
    str_copy(app->title, sizeof(app->title), "Wi-Fi password");
}

static void keypad_type(App *app, char letter)
{
    size_t n = strlen(app->secret);
    if (n + 1 >= sizeof(app->secret))
        return;
    app->secret[n] = letter;
    app->secret[n + 1] = '\0';
}

static void show_status(App *app, const char *text)
{
    draw_background(app);
    draw_text(app, app->font, text, 24, 200, color_of(app->theme.title_color, 255, 255, 255), 580);
    SDL_RenderPresent(app->renderer);
}

static void draw_lines(App *app, const char *text, int x, int y, SDL_Color color, int max_lines)
{
    const char *cursor = text ? text : "";
    int line = 0;
    while (*cursor && line < max_lines) {
        char row[96];
        int used = 0;
        while (*cursor && *cursor != '\n' && used + 1 < (int)sizeof(row))
            row[used++] = *cursor++;
        row[used] = '\0';
        if (*cursor == '\n')
            cursor++;
        if (row[0])
            draw_text(app, app->font_small ? app->font_small : app->font, row, x, y + line * 22, color, 590);
        line++;
    }
}

static void draw_wait(App *app, const char *title, int elapsed_ms, int budget_ms, const char *body)
{
    SDL_Rect track;
    SDL_Rect fill;
    char clock[64];
    float fraction;
    int left;
    SDL_Color title_ink = color_of(app->theme.title_color, 0xF4, 0xEB, 0xDD);
    SDL_Color ink = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    SDL_Color bar = color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color stroke = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Rect border;
    draw_background(app);
    draw_text(app, app->font, title, 24, 150, title_ink, 580);
    fraction = budget_ms > 0 ? (float)elapsed_ms / (float)budget_ms : 1.f;
    if (fraction < 0.f)
        fraction = 0.f;
    if (fraction > 1.f)
        fraction = 1.f;
    left = budget_ms > elapsed_ms ? (budget_ms - elapsed_ms + 999) / 1000 : 0;
    snprintf(clock, sizeof(clock), "%ds left", left);
    draw_text(app, app->font_small ? app->font_small : app->font, clock, 24, 196, ink, 200);
    track.x = 24;
    track.y = 236;
    track.w = 592;
    track.h = 18;
    /* Outline the track in the secondary color and leave a gap before the fill.
       A single gray cannot clear 3:1 against both charcoal and the pink fill. */
    if (contrast_ratio(stroke, page) < 3.0)
        stroke = color_of(app->theme.title_color, 0xF4, 0xEB, 0xDD);
    SDL_SetRenderDrawColor(app->renderer, stroke.r, stroke.g, stroke.b, 255);
    border = track;
    SDL_RenderDrawRect(app->renderer, &border);
    border.x += 1;
    border.y += 1;
    border.w -= 2;
    border.h -= 2;
    if (border.w > 0 && border.h > 0)
        SDL_RenderDrawRect(app->renderer, &border);
    fill.x = track.x + 3;
    fill.y = track.y + 3;
    fill.h = track.h - 6;
    fill.w = (int)((float)(track.w - 6) * fraction);
    if (fill.w < 2 && elapsed_ms > 0)
        fill.w = 2;
    if (fill.h > 0 && fill.w > 0) {
        SDL_SetRenderDrawColor(app->renderer, bar.r, bar.g, bar.b, 255);
        SDL_RenderFillRect(app->renderer, &fill);
    }
    if (body && body[0])
        draw_lines(app, body, 24, 270, ink, 6);
    SDL_RenderPresent(app->renderer);
}

static void drain_input(void)
{
    SDL_Event event;
    while (SDL_PollEvent(&event))
        ;
}

static int run_progress(App *app, char *const argv[], char *dst, size_t dst_len, int budget_ms, const char *title)
{
    int fds[2];
    pid_t pid;
    size_t used = 0;
    int status = 0;
    Uint32 start;
    if (!dst || dst_len == 0)
        return -1;
    dst[0] = '\0';
    if (pipe(fds) != 0)
        return -1;
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        launch_locale();
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fds[1]);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    start = SDL_GetTicks();
    for (;;) {
        char chunk[512];
        ssize_t n;
        int done;
        Uint32 elapsed = SDL_GetTicks() - start;
        while ((n = read(fds[0], chunk, sizeof(chunk))) > 0) {
            size_t take = (size_t)n;
            if (used + take + 1 >= dst_len)
                take = dst_len - 1 - used;
            if ((ssize_t)take > 0) {
                memcpy(dst + used, chunk, take);
                used += take;
                dst[used] = '\0';
            }
        }
        draw_wait(app, title, (int)elapsed, budget_ms, NULL);
        drain_input();
        done = waitpid(pid, &status, WNOHANG);
        if (done == pid || (done < 0 && errno != EINTR))
            break;
        if ((int)elapsed > budget_ms + 3000) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            if (used + 24 < dst_len)
                strcat(dst, "\nTimed out.");
            break;
        }
        SDL_Delay(40);
    }
    for (;;) {
        char chunk[512];
        ssize_t n = read(fds[0], chunk, sizeof(chunk));
        size_t take;
        if (n <= 0)
            break;
        take = (size_t)n;
        if (used + take + 1 >= dst_len)
            take = dst_len - 1 - used;
        if ((ssize_t)take > 0) {
            memcpy(dst + used, chunk, take);
            used += take;
            dst[used] = '\0';
        }
    }
    close(fds[0]);
    trim_text(dst);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void wait_dismiss(App *app, const char *title, const char *body, int ok)
{
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color title_ink = ok ? semantic_on(page, sdl_rgb(46, 184, 92), sdl_rgb(0x0A, 0x4F, 0x22))
                             : semantic_on(page, sdl_rgb(255, 107, 107), sdl_rgb(0x7A, 0x1C, 0x28));
    SDL_Color ink = color_of(app->theme.list_color, 255, 255, 255);
    SDL_Color hint = color_of(app->theme.hint_color, 220, 224, 230);
    for (;;) {
        SDL_Event event;
        draw_background(app);
        draw_text(app, app->font, title, 24, 36, title_ink, 580);
        draw_lines(app, body, 24, 88, ink, 14);
        draw_text(app, app->font_small, "A Continue", 16, SCREEN_H - 26, hint, 460);
        SDL_RenderPresent(app->renderer);
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_KEYDOWN) {
                SDL_Keycode key = event.key.keysym.sym;
                if (key == SDLK_RETURN || key == SDLK_a || key == SDLK_BACKSPACE || key == SDLK_b || key == SDLK_ESCAPE)
                    return;
            } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                SDL_GameControllerButton button = event.cbutton.button;
                if (button == SDL_CONTROLLER_BUTTON_A || button == SDL_CONTROLLER_BUTTON_B)
                    return;
            }
        }
        SDL_Delay(16);
    }
}

static void open_netinfo(App *app)
{
    char state[64];
    char ip[160];
    char gateway[160];
    char dns[256];
    char mac[64];
    char line[320];
    wifi_snapshot(state, sizeof(state), ip, sizeof(ip), gateway, sizeof(gateway), dns, sizeof(dns), mac, sizeof(mac));
    app->view = VIEW_NETINFO;
    app->back_view = VIEW_WIFI;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Network Status");
    snprintf(line, sizeof(line), "State    %s", state[0] ? state : "unknown");
    add_item(app, KIND_INFO, line, -1, NULL);
    snprintf(line, sizeof(line), "IP Address    %s", ip);
    add_item(app, KIND_INFO, line, -1, NULL);
    snprintf(line, sizeof(line), "Gateway    %s", gateway);
    add_item(app, KIND_INFO, line, -1, NULL);
    snprintf(line, sizeof(line), "DNS    %s", dns);
    add_item(app, KIND_INFO, line, -1, NULL);
    snprintf(line, sizeof(line), "Physical Address    %s", mac);
    add_item(app, KIND_INFO, line, -1, NULL);
    reset_selection(app);
}

static void wifi_connect_now(App *app)
{
    char iface[32];
    char buf[3072];
    char headline[64];
    char *enable[] = {"wifictl", "enable", NULL};
    char *drop[] = {"nmcli", "connection", "delete", "id", app->pending_id, NULL};
    int rc;
    wifi_iface(iface, sizeof(iface));
    rocknix_set("wifi.enabled", "1");
    rocknix_set("wifi.ssid", app->pending_id);
    rocknix_set("wifi.key", app->secret);
    run_progress(app, enable, buf, sizeof(buf), 8000, "Enabling Wi-Fi");
    run_wait(drop);
    if (app->secret[0]) {
        char *connect[] = {"nmcli", "-w", "45", "device", "wifi", "connect", app->pending_id,
                           "password", app->secret, "ifname", iface, NULL};
        char *any[] = {"nmcli", "-w", "45", "device", "wifi", "connect", app->pending_id, "password", app->secret, NULL};
        rc = run_progress(app, iface[0] ? connect : any, buf, sizeof(buf), 45000, "Connecting");
    } else {
        char *connect[] = {"nmcli", "-w", "45", "device", "wifi", "connect", app->pending_id, "ifname", iface, NULL};
        char *any[] = {"nmcli", "-w", "45", "device", "wifi", "connect", app->pending_id, NULL};
        rc = run_progress(app, iface[0] ? connect : any, buf, sizeof(buf), 45000, "Connecting");
    }
    if (!buf[0])
        snprintf(buf, sizeof(buf), "nmcli exited %d and printed nothing.", rc);
    snprintf(headline, sizeof(headline), "%s  (exit %d)", rc == 0 ? "Connected" : "Failed", rc);
    wait_dismiss(app, headline, buf, rc == 0);
    open_wifi(app);
}

static void bluetooth_scan(App *app)
{
    char buf[8192];
    char *enable[] = {"rocknix-bluetooth", "enable", NULL};
    char *scan[] = {"bluetoothctl", "--timeout", "6", "scan", "on", NULL};
    char *devices[] = {"bluetoothctl", "devices", NULL};
    char *cursor;
    show_status(app, "Scanning");
    run_wait(enable);
    run_wait(scan);
    app->view = VIEW_BLUETOOTH;
    app->item_count = 0;
    str_copy(app->title, sizeof(app->title), "Bluetooth");
    add_net(app, "Enable Bluetooth", "bt-on", "");
    add_net(app, "Disable Bluetooth", "bt-off", "");
    add_net(app, "Scan for devices", "bt-scan", "");
    if (run_capture(devices, buf, sizeof(buf)) == 0) {
        for (cursor = buf; cursor && *cursor && app->item_count < 40; ) {
            char *nl = strchr(cursor, '\n');
            if (nl)
                *nl = '\0';
            if (strncmp(cursor, "Device ", 7) == 0) {
                char *mac = cursor + 7;
                char *name = strchr(mac, ' ');
                if (name) {
                    *name++ = '\0';
                    add_net(app, name[0] ? name : mac, "btdev", mac);
                }
            }
            if (!nl)
                break;
            cursor = nl + 1;
        }
    }
    if (app->item_count == 3)
        add_item(app, KIND_INFO, "No devices found.", -1, NULL);
    reset_selection(app);
}

static void activate_net(App *app, const Item *item)
{
    char stem[64];
    char id[160];
    char label[160];
    /* Copy first. Enabling or scanning replaces the item list under this pointer. */
    str_copy(stem, sizeof(stem), item->icon_stem);
    str_copy(id, sizeof(id), item->image);
    str_copy(label, sizeof(label), item->label);
    if (strcmp(stem, "wifi-on") == 0) {
        char *argv[] = {"wifictl", "enable", NULL};
        show_status(app, "Enabling Wi-Fi");
        rocknix_set("wifi.enabled", "1");
        run_wait(argv);
        open_wifi(app);
    } else if (strcmp(stem, "wifi-status") == 0) {
        open_netinfo(app);
    } else if (strcmp(stem, "wifi-off") == 0) {
        char *argv[] = {"wifictl", "disable", NULL};
        rocknix_set("wifi.enabled", "0");
        run_wait(argv);
        open_wifi(app);
    } else if (strcmp(stem, "wifi-scan") == 0) {
        char *argv[] = {"wifictl", "scan", NULL};
        show_status(app, "Scanning");
        run_wait(argv);
        open_wifi(app);
    } else if (strcmp(stem, "ssid") == 0) {
        open_keypad(app, id[0] ? id : label);
    } else if (strcmp(stem, "bt-on") == 0) {
        char *argv[] = {"rocknix-bluetooth", "enable", NULL};
        show_status(app, "Enabling Bluetooth");
        run_wait(argv);
        open_bluetooth(app);
    } else if (strcmp(stem, "bt-off") == 0) {
        char *argv[] = {"rocknix-bluetooth", "disable", NULL};
        run_wait(argv);
        open_bluetooth(app);
    } else if (strcmp(stem, "bt-scan") == 0) {
        bluetooth_scan(app);
    } else if (strcmp(stem, "btdev") == 0 && id[0]) {
        char *trust[] = {"rocknix-bluetooth", "trust", id, NULL};
        char *connect[] = {"rocknix-bluetooth", "connect", id, NULL};
        show_status(app, "Pairing");
        run_wait(trust);
        run_wait(connect);
        open_bluetooth(app);
    }
}

static void keypad_press(App *app)
{
    if (app->keypad_y < 7) {
        const char *text = keypad_row(app->keypad_y);
        if (text && app->keypad_x >= 0 && app->keypad_x < (int)strlen(text))
            keypad_type(app, text[app->keypad_x]);
        return;
    }
    if (app->keypad_x == 0) {
        size_t n = strlen(app->secret);
        if (n > 0)
            app->secret[n - 1] = '\0';
    } else if (app->keypad_x == 1) {
        keypad_type(app, ' ');
    } else if (app->keypad_x == 2) {
        wifi_connect_now(app);
    }
}

static void keypad_move(App *app, int dx, int dy)
{
    int cols;
    app->keypad_y += dy;
    if (app->keypad_y < 0)
        app->keypad_y = 0;
    if (app->keypad_y > 7)
        app->keypad_y = 7;
    cols = keypad_cols(app->keypad_y);
    if (cols < 1)
        cols = 1;
    app->keypad_x += dx;
    if (app->keypad_x < 0)
        app->keypad_x = 0;
    if (app->keypad_x >= cols)
        app->keypad_x = cols - 1;
}

static void open_services(App *app)
{
    int i;
    app->view = VIEW_SERVICES;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Services");
    for (i = 0; i < service_count(); i++) {
        const ServiceDef *def = service_at(i);
        char value[64];
        Item *item;
        if (!def)
            continue;
        value[0] = '\0';
        rocknix_get(def->setting, value, sizeof(value));
        add_item(app, KIND_SERVICE, def->label, -1, def->id);
        item = &app->items[app->item_count - 1];
        str_copy(item->badge, sizeof(item->badge), service_badge(service_setting_enabled(value)));
    }
    reset_selection(app);
}

static void activate_service(App *app, const Item *item)
{
    char id[64];
    char value[64];
    const ServiceDef *def;
    ServicePlan plan;
    int selected;
    str_copy(id, sizeof(id), item->icon_stem);
    selected = app->selected;
    def = service_by_id(id);
    if (!def)
        return;
    value[0] = '\0';
    rocknix_get(def->setting, value, sizeof(value));
    if (service_plan_toggle(def, service_setting_enabled(value), &plan) != 0)
        return;
    show_status(app, plan.start ? "Enabling" : "Disabling");
    apply_service_plan(&plan);
    open_services(app);
    if (selected >= 0 && selected < app->item_count) {
        app->selected = selected;
        ensure_visible(app);
    }
}

static void activate(App *app)
{
    const Item *item;
    if (app->view == VIEW_KEYPAD) {
        keypad_press(app);
        return;
    }
    if (app->item_count <= 0)
        return;
    item = &app->items[app->selected];
    if (item->kind == KIND_INFO)
        return;
    if (item->kind == KIND_WIFI) {
        open_wifi(app);
        return;
    }
    if (item->kind == KIND_BLUETOOTH) {
        open_bluetooth(app);
        return;
    }
    if (item->kind == KIND_SERVICES) {
        open_services(app);
        return;
    }
    if (item->kind == KIND_SERVICE) {
        activate_service(app, item);
        return;
    }
    if (item->kind == KIND_NET) {
        activate_net(app, item);
        return;
    }
    if (app->view == VIEW_HOME)
        app->home_index = app->selected;
    if (item->kind == KIND_GAMES) {
        open_systems(app);
        return;
    }
    if (item->kind == KIND_RECENTS) {
        reload_systems(app);
        open_saved_list(app, VIEW_RECENTS, &app->recents, "Recents");
        return;
    }
    if (item->kind == KIND_FAVORITES) {
        reload_systems(app);
        open_saved_list(app, VIEW_FAVORITES, &app->favorites, "Favorites");
        return;
    }
    if (item->kind == KIND_THEMES && (app->view == VIEW_HOME || app->view == VIEW_SETTINGS)) {
        open_themes(app);
        return;
    }
    if (item->kind == KIND_SETTINGS && app->view == VIEW_HOME) {
        open_settings(app);
        return;
    }
    if (item->kind == KIND_LANGUAGE && app->view == VIEW_SETTINGS) {
        open_language(app);
        return;
    }
    if (app->view == VIEW_LANGUAGE && item->image[0]) {
        str_copy(app->title, sizeof(app->title), "Applying language");
        apply_language(item->image);
        return;
    }
    if (item->kind == KIND_POWER) {
        int reboot = strcmp(item->icon_stem, "restart") == 0;
        str_copy(app->title, sizeof(app->title), reboot ? "Restarting" : "Shutting down");
        request_power(reboot ? "reboot" : "poweroff");
        return;
    }
    if (app->view == VIEW_THEMES && item->theme_index >= 0) {
        apply_theme_index(app, item->theme_index);
        open_settings(app);
        select_kind(app, KIND_THEMES);
        return;
    }
    if (item->kind == KIND_SYSTEM && item->system_index >= 0) {
        const System *system = &app->catalog.systems[item->system_index];
        char title[128];
        app->back_view = VIEW_SYSTEMS;
        app->grid = 0;
        system_menu_title(system, title, sizeof(title));
        open_directory(app, system, system->path, title[0] ? title : system->fullname);
        return;
    }
    if (item->kind == KIND_GAME) {
        Game game;
        ListEntry entry;
        if (!current_game(app, &game, &entry))
            return;
        if (game.is_dir) {
            if (app->view == VIEW_SETTINGS)
                app->back_view = VIEW_SETTINGS;
            open_directory(app, app->open_system, game.path, game.name);
            return;
        }
        if (!entry.command[0])
            list_entry_command(&entry, &app->catalog, entry.command, sizeof(entry.command));
        launch_command(app, entry.command, &entry);
    }
}

static void go_back(App *app)
{
    if (app->view == VIEW_HOME)
        return;
    if (app->view == VIEW_KEYPAD) {
        open_wifi(app);
        return;
    }
    if (app->view == VIEW_NETINFO) {
        open_wifi(app);
        select_stem(app, "wifi-status");
        return;
    }
    if (app->view == VIEW_WIFI) {
        open_settings(app);
        select_kind(app, KIND_WIFI);
        return;
    }
    if (app->view == VIEW_BLUETOOTH) {
        open_settings(app);
        select_kind(app, KIND_BLUETOOTH);
        return;
    }
    if (app->view == VIEW_SERVICES) {
        open_settings(app);
        select_kind(app, KIND_SERVICES);
        return;
    }
    if (app->view == VIEW_GAMES && app->open_system && strcmp(app->open_dir, app->open_system->path) != 0) {
        char parent[384];
        char *slash;
        str_copy(parent, sizeof(parent), app->open_dir);
        slash = strrchr(parent, '/');
        if (slash && slash != parent) {
            *slash = '\0';
            if (parent[0] && strncmp(parent, app->open_system->path, strlen(app->open_system->path)) == 0) {
                const char *base = strrchr(parent, '/');
                char short_title[128];
                const char *title;
                system_menu_title(app->open_system, short_title, sizeof(short_title));
                title = strcmp(parent, app->open_system->path) == 0
                            ? (short_title[0] ? short_title : app->open_system->fullname)
                            : (base ? base + 1 : parent);
                if (strcmp(parent, app->open_system->path) == 0 && app->back_view == VIEW_SETTINGS) {
                    open_settings(app);
                    return;
                }
                open_directory(app, app->open_system, parent, title);
                return;
            }
        }
    }
    if (app->view == VIEW_LANGUAGE || app->view == VIEW_THEMES ||
        (app->view == VIEW_GAMES && app->back_view == VIEW_SETTINGS)) {
        int language = app->view == VIEW_LANGUAGE;
        int themes = app->view == VIEW_THEMES;
        open_settings(app);
        if (language)
            select_kind(app, KIND_LANGUAGE);
        else if (themes)
            select_kind(app, KIND_THEMES);
        return;
    }
    if (app->view == VIEW_GAMES) {
        open_systems(app);
        return;
    }
    reload_systems(app);
    rebuild_home(app);
}

static void toggle_favorite(App *app)
{
    ListEntry entry;
    Game game;
    if (!current_game(app, &game, &entry) || game.is_dir)
        return;
    gamelist_toggle(&app->favorites, &entry);
    gamelist_save(&app->favorites);
    if (app->view == VIEW_FAVORITES) {
        open_saved_list(app, VIEW_FAVORITES, &app->favorites, "Favorites");
    }
}

/* Onion's Menu sound row loops the theme track. 0 is silent. */
#define BGM_RATE 44100
#define BGM_CH 2
#define BGM_MAX_SECONDS 180

static void bgm_callback(void *userdata, Uint8 *stream, int len)
{
    App *app = userdata;
    Sint16 *out = (Sint16 *)stream;
    int frames;
    int i;
    int vol;
    int bytes;
    frames = len / (int)(sizeof(Sint16) * BGM_CH);
    bytes = frames * (int)(sizeof(Sint16) * BGM_CH);
    if (bytes < len)
        memset(stream + bytes, 0, (size_t)(len - bytes));
    vol = app ? app->menu_volume : 0;
    if (vol < 0)
        vol = 0;
    if (vol > 20)
        vol = 20;
    if (!app || !app->bgm_pcm || app->bgm_frames <= 0 || vol <= 0) {
        memset(stream, 0, (size_t)len);
        return;
    }
    for (i = 0; i < frames; i++) {
        int src = app->bgm_pos;
        int left;
        int right;
        if (src < 0 || src >= app->bgm_frames)
            src = 0;
        left = app->bgm_pcm[src * BGM_CH] * vol / 20;
        right = app->bgm_pcm[src * BGM_CH + 1] * vol / 20;
        out[i * BGM_CH] = (Sint16)left;
        out[i * BGM_CH + 1] = (Sint16)right;
        src++;
        if (src >= app->bgm_frames)
            src = 0;
        app->bgm_pos = src;
    }
}

static Sint16 *mix_bgm(const mp3d_sample_t *src, int src_frames, int channels, int hz, int *frames_out)
{
    int dst_frames;
    Sint16 *dst;
    int i;
    if (!src || src_frames <= 0 || channels <= 0 || hz <= 0)
        return NULL;
    dst_frames = (int)((long long)src_frames * BGM_RATE / hz);
    if (dst_frames > BGM_RATE * BGM_MAX_SECONDS)
        dst_frames = BGM_RATE * BGM_MAX_SECONDS;
    if (dst_frames <= 0)
        return NULL;
    dst = malloc((size_t)dst_frames * BGM_CH * sizeof(Sint16));
    if (!dst)
        return NULL;
    for (i = 0; i < dst_frames; i++) {
        double pos = (double)i * (double)hz / (double)BGM_RATE;
        int i0 = (int)pos;
        int i1;
        double frac;
        int c;
        if (i0 >= src_frames)
            i0 = src_frames - 1;
        i1 = i0 + 1;
        if (i1 >= src_frames)
            i1 = src_frames - 1;
        frac = pos - (double)i0;
        for (c = 0; c < BGM_CH; c++) {
            int sch = channels == 1 ? 0 : c;
            int s0;
            int s1;
            if (sch >= channels)
                sch = 0;
            s0 = src[i0 * channels + sch];
            s1 = src[i1 * channels + sch];
            dst[i * BGM_CH + c] = (Sint16)(s0 + (int)((double)(s1 - s0) * frac));
        }
    }
    *frames_out = dst_frames;
    return dst;
}

static Sint16 *decode_bgm_file(const char *path, int *frames_out)
{
    FILE *file;
    long length;
    unsigned char *data;
    size_t got;
    mp3dec_t dec;
    mp3dec_frame_info_t info;
    int offset = 0;
    mp3d_sample_t *pcm = NULL;
    size_t pcm_samples = 0;
    size_t pcm_cap = 0;
    int hz = 0;
    int channels = 0;
    Sint16 *mixed;
    file = fopen(path, "rb");
    if (!file)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) <= 0 || length > 16L * 1024L * 1024L ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = malloc((size_t)length);
    if (!data) {
        fclose(file);
        return NULL;
    }
    got = fread(data, 1, (size_t)length, file);
    fclose(file);
    if (got == 0) {
        free(data);
        return NULL;
    }
    mp3dec_init(&dec);
    memset(&info, 0, sizeof(info));
    while (offset < (int)got) {
        mp3d_sample_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
        int samples;
        int remain = (int)got - offset;
        size_t need;
        if (remain <= 0)
            break;
        samples = mp3dec_decode_frame(&dec, data + offset, remain, frame, &info);
        if (info.frame_bytes <= 0)
            break;
        offset += info.frame_bytes;
        if (samples <= 0 || info.channels <= 0 || info.hz <= 0)
            continue;
        if (!hz) {
            hz = info.hz;
            channels = info.channels;
        }
        if (info.hz != hz || info.channels != channels)
            continue;
        need = (size_t)samples * (size_t)channels;
        if (pcm_samples + need > pcm_cap) {
            size_t cap = pcm_cap ? pcm_cap * 2 : 65536;
            mp3d_sample_t *grown;
            while (cap < pcm_samples + need)
                cap *= 2;
            grown = realloc(pcm, cap * sizeof(mp3d_sample_t));
            if (!grown)
                break;
            pcm = grown;
            pcm_cap = cap;
        }
        memcpy(pcm + pcm_samples, frame, need * sizeof(mp3d_sample_t));
        pcm_samples += need;
        if (pcm_samples / (size_t)channels / (size_t)hz >= (size_t)BGM_MAX_SECONDS)
            break;
    }
    free(data);
    if (!pcm || hz <= 0 || channels <= 0) {
        free(pcm);
        return NULL;
    }
    fprintf(stderr, "onion-launcher: menu sound decoded %d Hz %d ch\n", hz, channels);
    mixed = mix_bgm(pcm, (int)(pcm_samples / (size_t)channels), channels, hz, frames_out);
    free(pcm);
    return mixed;
}

static int find_dir_ci(const char *dir, const char *name, char *dst, size_t dst_len)
{
    DIR *folder;
    struct dirent *entry;
    if (!dir || !name || !dir_exists(dir))
        return 0;
    folder = opendir(dir);
    if (!folder)
        return 0;
    while ((entry = readdir(folder)) != NULL) {
        char path[576];
        struct stat st;
        if (entry->d_name[0] == '.')
            continue;
        if (strcasecmp(entry->d_name, name) != 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name);
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            str_copy(dst, dst_len, path);
            closedir(folder);
            return 1;
        }
    }
    closedir(folder);
    return 0;
}

static int theme_bgm_path(const App *app, char *dst, size_t dst_len)
{
    char sound[576];
    if (!app)
        return 0;
    if (find_dir_ci(app->theme.dir, "sound", sound, sizeof(sound)) &&
        find_file_ci(sound, "bgm.mp3", dst, dst_len))
        return 1;
    if (find_file_ci(app->theme.dir, "bgm.mp3", dst, dst_len))
        return 1;
    return 0;
}

static void close_menu_audio(App *app)
{
    if (!app || !app->audio_ready)
        return;
    SDL_CloseAudioDevice(app->audio_dev);
    app->audio_dev = 0;
    app->audio_ready = 0;
}

static int open_audio_once(App *app)
{
    SDL_AudioSpec want;
    SDL_AudioSpec have;
    const char *driver;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "onion-launcher: menu sound init: %s\n", SDL_GetError());
        return 0;
    }
    memset(&want, 0, sizeof(want));
    want.freq = BGM_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = BGM_CH;
    want.samples = 2048;
    want.callback = bgm_callback;
    want.userdata = app;
    app->audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    driver = SDL_GetCurrentAudioDriver();
    if (app->audio_dev == 0) {
        fprintf(stderr, "onion-launcher: menu sound %s: %s\n", driver ? driver : "audio", SDL_GetError());
        return 0;
    }
    app->audio_ready = 1;
    SDL_PauseAudioDevice(app->audio_dev, app->menu_volume <= 0);
    fprintf(stderr, "onion-launcher: menu sound %s volume %d/20\n", driver ? driver : "audio", app->menu_volume);
    return 1;
}

static void open_menu_audio(App *app)
{
    const char *saved;
    if (!app || app->dump_mode || app->audio_ready)
        return;
    if (!app->bgm_pcm || app->bgm_frames <= 0)
        return;
    if (open_audio_once(app))
        return;
    saved = getenv("SDL_AUDIODRIVER");
    if (saved && strcmp(saved, "alsa") == 0)
        return;
    fprintf(stderr, "onion-launcher: menu sound retrying with alsa\n");
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    setenv("SDL_AUDIODRIVER", "alsa", 1);
    if (!open_audio_once(app) && saved)
        setenv("SDL_AUDIODRIVER", saved, 1);
}

static void load_theme_bgm(App *app)
{
    char path[576];
    Sint16 *pcm = NULL;
    Sint16 *old;
    int frames = 0;
    int resume;
    if (!app || app->dump_mode)
        return;
    path[0] = '\0';
    resume = app->audio_ready;
    if (resume)
        close_menu_audio(app);
    if (!theme_bgm_path(app, path, sizeof(path)))
        fprintf(stderr, "onion-launcher: menu sound no bgm.mp3 in %s\n", app->theme.dir);
    else {
        pcm = decode_bgm_file(path, &frames);
        if (pcm)
            fprintf(stderr, "onion-launcher: menu sound %s frames=%d\n", path, frames);
        else
            fprintf(stderr, "onion-launcher: menu sound could not play %s\n", path);
    }
    old = app->bgm_pcm;
    app->bgm_pcm = pcm;
    app->bgm_frames = frames;
    app->bgm_pos = 0;
    free(old);
    if (resume)
        open_menu_audio(app);
}

static int row_is_adjuster(const App *app)
{
    if (!app || app->view != VIEW_SETTINGS || app->selected < 0 || app->selected >= app->item_count)
        return 0;
    return adjuster_kind(app->items[app->selected].kind);
}

static void nudge_adjust(App *app, int sign)
{
    Item *item;
    int changed = 0;
    char buf[16];
    if (!app || sign == 0 || app->selected < 0 || app->selected >= app->item_count)
        return;
    item = &app->items[app->selected];
    if (item->kind == KIND_BRIGHTNESS) {
        int percent = read_backlight_percent();
        int next;
        /* One settings nudge is one hotkey step: 5%, shown as n/20. */
        if (percent < 0)
            percent = app->brightness_step * 5;
        if (sign < 0) {
            if (percent <= 5)
                next = percent;
            else {
                next = percent - 5;
                if (next < 5)
                    next = 5;
            }
        } else if (percent >= 100) {
            next = percent;
        } else {
            next = percent + 5;
            if (next > 100)
                next = 100;
        }
        if (next != percent) {
            app->brightness_step = step_from_percent(next);
            changed = 1;
            if (!app->dump_mode) {
                apply_brightness_percent(app, next);
                snprintf(buf, sizeof(buf), "%d", app->brightness_step);
                rocknix_set("backlight.level", buf);
                snprintf(buf, sizeof(buf), "%d", next);
                rocknix_set("display.brightness", buf);
            }
        }
    } else if (item->kind == KIND_MENUSOUND) {
        int next = app->menu_volume + sign;
        if (next < 0)
            next = 0;
        if (next > 20)
            next = 20;
        if (next != app->menu_volume) {
            app->menu_volume = next;
            changed = 1;
            if (!app->dump_mode) {
                snprintf(buf, sizeof(buf), "%d", next);
                rocknix_set("audio.menu", buf);
            }
        }
    } else if (item->kind == KIND_SLEEP) {
        int index = sleep_index(app->sleep_minutes);
        int next = index + sign;
        if (next < 0)
            next = 0;
        if (next >= SLEEP_CHOICE_COUNT)
            next = SLEEP_CHOICE_COUNT - 1;
        if (SLEEP_CHOICES[next] != app->sleep_minutes) {
            app->sleep_minutes = SLEEP_CHOICES[next];
            changed = 1;
            if (!app->dump_mode) {
                snprintf(buf, sizeof(buf), "%d", app->sleep_minutes);
                rocknix_set("system.sleep.minutes", buf);
            }
        }
    } else {
        return;
    }
    if (!changed)
        return;
    format_adjust_badge(app, item);
    if (item->kind == KIND_MENUSOUND && app->audio_ready)
        SDL_PauseAudioDevice(app->audio_dev, app->menu_volume <= 0);
}

static void move_selection(App *app, int delta)
{
    if (app->item_count <= 0 || delta == 0)
        return;
    app->selected += delta;
    if (app->selected < 0)
        app->selected = 0;
    if (app->selected >= app->item_count)
        app->selected = app->item_count - 1;
    ensure_visible(app);
}

static void side_action(App *app, int sign)
{
    if (row_is_adjuster(app))
        nudge_adjust(app, sign);
    else
        move_selection(app, step_col(app, sign));
}

static void note_input(App *app)
{
    if (!app || app->dump_mode)
        return;
    app->last_input_ms = SDL_GetTicks();
    wake_display(app);
}

static void blank_if_idle(App *app)
{
    Uint32 now;
    Uint32 limit;
    if (!app || app->dump_mode || app->display_asleep || app->sleep_minutes <= 0)
        return;
    now = SDL_GetTicks();
    limit = (Uint32)app->sleep_minutes * 60u * 1000u;
    if (now - app->last_input_ms >= limit) {
        set_display_power(1);
        app->display_asleep = 1;
    }
}

static int sdl_start(App *app)
{
    Uint32 flags = SDL_WINDOW_SHOWN;
    SDL_SetHint("SDL_APP_NAME", "emulationstation");
    SDL_SetHint("SDL_VIDEO_WAYLAND_WMCLASS", "emulationstation");
    if (app->dump_mode) {
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "offscreen");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    } else if (!getenv("SDL_VIDEODRIVER")) {
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "wayland");
    }
    if (SDL_Init(SDL_INIT_VIDEO | (app->dump_mode ? 0 : SDL_INIT_GAMECONTROLLER)) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    if (TTF_Init() != 0) {
        fprintf(stderr, "TTF_Init: %s\n", TTF_GetError());
        return -1;
    }
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    if (!app->dump_mode)
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    app->window = SDL_CreateWindow("emulationstation", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   SCREEN_W, SCREEN_H, flags);
    if (!app->window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return -1;
    }
    app->renderer = SDL_CreateRenderer(app->window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app->renderer)
        app->renderer = SDL_CreateRenderer(app->window, -1, SDL_RENDERER_SOFTWARE);
    if (!app->renderer) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return -1;
    }
    SDL_RenderSetLogicalSize(app->renderer, SCREEN_W, SCREEN_H);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    return 0;
}

static int save_ppm(SDL_Renderer *renderer, const char *path)
{
    SDL_Surface *surface;
    FILE *file;
    int y;
    if (!path)
        return 0;
    surface = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 24, SDL_PIXELFORMAT_RGB24);
    if (!surface)
        return -1;
    if (SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_RGB24, surface->pixels, surface->pitch) != 0) {
        SDL_FreeSurface(surface);
        return -1;
    }
    file = fopen(path, "wb");
    if (!file) {
        SDL_FreeSurface(surface);
        return -1;
    }
    fprintf(file, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for (y = 0; y < SCREEN_H; y++)
        fwrite((unsigned char *)surface->pixels + y * surface->pitch, 1, (size_t)SCREEN_W * 3, file);
    fclose(file);
    SDL_FreeSurface(surface);
    return 0;
}

static void poll_controllers(void)
{
    int i;
    for (i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i) && !SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i)))
            SDL_GameControllerOpen(i);
    }
}

int ui_run(void)
{
    App app;
    int running = 1;
    Uint32 next_repeat = 0;
    int repeat_delta = 0;
    int repeat_keypad = 0;
    int repeat_adjust = 0;

    if (app_init(&app, 0) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        return 1;
    }
    open_fonts(&app);
    open_menu_audio(&app);
    app.last_input_ms = SDL_GetTicks();
    poll_controllers();

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT)
                running = 0;
            else if (event.type == SDL_CONTROLLERDEVICEADDED || event.type == SDL_CONTROLLERDEVICEREMOVED)
                poll_controllers();
            else if (event.type == SDL_KEYDOWN) {
                SDL_Keycode key = event.key.keysym.sym;
                note_input(&app);
                if (key == SDLK_ESCAPE)
                    running = 0;
                else if (app.view == VIEW_KEYPAD) {
                    if (key == SDLK_UP)
                        keypad_move(&app, 0, -1);
                    else if (key == SDLK_DOWN)
                        keypad_move(&app, 0, 1);
                    else if (key == SDLK_LEFT)
                        keypad_move(&app, -1, 0);
                    else if (key == SDLK_RIGHT)
                        keypad_move(&app, 1, 0);
                    else if (key == SDLK_RETURN || key == SDLK_a)
                        keypad_press(&app);
                    else if (key == SDLK_BACKSPACE || key == SDLK_b)
                        go_back(&app);
                } else if (key == SDLK_UP)
                    move_selection(&app, step_row(&app, -1));
                else if (key == SDLK_DOWN)
                    move_selection(&app, step_row(&app, 1));
                else if (key == SDLK_LEFT)
                    side_action(&app, -1);
                else if (key == SDLK_RIGHT)
                    side_action(&app, 1);
                else if (key == SDLK_PAGEUP)
                    move_selection(&app, -page_size(&app));
                else if (key == SDLK_PAGEDOWN)
                    move_selection(&app, page_size(&app));
                else if (key == SDLK_RETURN || key == SDLK_a)
                    activate(&app);
                else if (key == SDLK_BACKSPACE || key == SDLK_b)
                    go_back(&app);
                else if (key == SDLK_y)
                    toggle_favorite(&app);
            }             else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                SDL_GameControllerButton button = event.cbutton.button;
                note_input(&app);
                if (app.view == VIEW_KEYPAD) {
                    if (button == SDL_CONTROLLER_BUTTON_DPAD_UP)
                        keypad_move(&app, 0, -1);
                    else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                        keypad_move(&app, 0, 1);
                    else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                        keypad_move(&app, -1, 0);
                    else if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                        keypad_move(&app, 1, 0);
                    /* Printed A confirms a key. Printed B leaves the keypad. */
                    else if (button == SDL_CONTROLLER_BUTTON_A)
                        keypad_press(&app);
                    else if (button == SDL_CONTROLLER_BUTTON_B)
                        go_back(&app);
                } else if (button == SDL_CONTROLLER_BUTTON_DPAD_UP)
                    move_selection(&app, step_row(&app, -1));
                else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                    move_selection(&app, step_row(&app, 1));
                else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                    side_action(&app, -1);
                else if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                    side_action(&app, 1);
                /* Printed A is the east button and confirms. Printed B is south and goes back. */
                else if (button == SDL_CONTROLLER_BUTTON_A)
                    activate(&app);
                else if (button == SDL_CONTROLLER_BUTTON_B)
                    go_back(&app);
                else if (button == SDL_CONTROLLER_BUTTON_X)
                    toggle_favorite(&app);
                else if (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                    move_selection(&app, -page_size(&app));
                else if (button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                    move_selection(&app, page_size(&app));
            } else if (event.type == SDL_CONTROLLERAXISMOTION &&
                       (event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY || event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX)) {
                int vertical = event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY;
                int delta = 0;
                if (event.caxis.value > 16000)
                    delta = vertical ? step_row(&app, 1) : 1;
                else if (event.caxis.value < -16000)
                    delta = vertical ? step_row(&app, -1) : -1;
                if (delta && SDL_GetTicks() > next_repeat) {
                    note_input(&app);
                    if (app.view == VIEW_KEYPAD) {
                        keypad_move(&app, vertical ? 0 : (delta > 0 ? 1 : -1), vertical ? (delta > 0 ? 1 : -1) : 0);
                        repeat_keypad = vertical ? 1 : 2;
                        repeat_adjust = 0;
                        repeat_delta = delta > 0 ? 1 : -1;
                    } else if (!vertical && row_is_adjuster(&app)) {
                        nudge_adjust(&app, delta > 0 ? 1 : -1);
                        repeat_keypad = 0;
                        repeat_adjust = 1;
                        repeat_delta = delta > 0 ? 1 : -1;
                    } else {
                        move_selection(&app, delta);
                        repeat_keypad = 0;
                        repeat_adjust = 0;
                        repeat_delta = delta;
                    }
                    next_repeat = SDL_GetTicks() + 180;
                }
                if (!delta) {
                    repeat_delta = 0;
                    repeat_adjust = 0;
                }
            }
        }
        if (repeat_delta && SDL_GetTicks() > next_repeat) {
            note_input(&app);
            if (repeat_adjust)
                nudge_adjust(&app, repeat_delta);
            else if (app.view == VIEW_KEYPAD && repeat_keypad)
                keypad_move(&app, repeat_keypad == 2 ? repeat_delta : 0, repeat_keypad == 1 ? repeat_delta : 0);
            else if (app.view != VIEW_KEYPAD)
                move_selection(&app, repeat_delta);
            next_repeat = SDL_GetTicks() + 70;
        }
        blank_if_idle(&app);
        draw_list(&app);
        SDL_RenderPresent(app.renderer);
        SDL_Delay(16);
    }

    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return 0;
}

int ui_dump(const char *home_ppm, const char *systems_ppm, const char *roms_ppm)
{
    App app;
    int i;
    int rc = 0;
    if (app_init(&app, 1) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        SDL_Quit();
        return 1;
    }
    open_fonts(&app);
    draw_list(&app);
    SDL_RenderPresent(app.renderer);
    if (home_ppm && save_ppm(app.renderer, home_ppm) != 0)
        rc = 1;
    for (i = 0; i < app.item_count; i++) {
        if (app.items[i].kind == KIND_GAMES) {
            app.selected = i;
            activate(&app);
            break;
        }
    }
    draw_list(&app);
    SDL_RenderPresent(app.renderer);
    if (systems_ppm && save_ppm(app.renderer, systems_ppm) != 0)
        rc = 1;
    for (i = 0; i < app.item_count; i++) {
        if (app.items[i].kind == KIND_SYSTEM) {
            app.selected = i;
            activate(&app);
            break;
        }
    }
    app.grid = 0;
    ensure_visible(&app);
    for (i = 0; i < app.item_count; i++) {
        if (app.items[i].image[0]) {
            app.selected = i;
            ensure_visible(&app);
            break;
        }
    }
    draw_list(&app);
    SDL_RenderPresent(app.renderer);
    if (roms_ppm && save_ppm(app.renderer, roms_ppm) != 0)
        rc = 1;
    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return rc;
}

int ui_dump_settings(const char *settings_ppm)
{
    App app;
    int rc = 0;
    if (!settings_ppm)
        return 0;
    if (app_init(&app, 1) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        SDL_Quit();
        return 1;
    }
    open_fonts(&app);
    open_settings(&app);
    app.selected = 0;
    ensure_visible(&app);
    draw_list(&app);
    SDL_RenderPresent(app.renderer);
    if (save_ppm(app.renderer, settings_ppm) != 0)
        rc = 1;
    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return rc;
}

static SDL_Surface *grab_frame(SDL_Renderer *renderer)
{
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 24, SDL_PIXELFORMAT_RGB24);
    if (!surface)
        return NULL;
    if (SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_RGB24, surface->pixels, surface->pitch) != 0) {
        SDL_FreeSurface(surface);
        return NULL;
    }
    return surface;
}

static void frame_pixel(const SDL_Surface *frame, int x, int y, SDL_Color *out)
{
    const unsigned char *px;
    out->a = 255;
    if (!frame || x < 0 || y < 0 || x >= frame->w || y >= frame->h) {
        out->r = out->g = out->b = 0;
        return;
    }
    px = (const unsigned char *)frame->pixels + y * frame->pitch + x * 3;
    out->r = px[0];
    out->g = px[1];
    out->b = px[2];
}

static int color_near(SDL_Color got, SDL_Color want, int tol)
{
    return abs((int)got.r - (int)want.r) <= tol &&
           abs((int)got.g - (int)want.g) <= tol &&
           abs((int)got.b - (int)want.b) <= tol;
}

/* The system pictures are 120x130. The top-left bracket is the 3px stroke
   just outside that rectangle, so (art_x - 2, art_y - 2) is on the stroke. */
static void system_bracket_point(int slot, int *x, int *y)
{
    int col = slot % 4;
    int row = slot / 4;
    int art_x = col * 160 + 20;
    int art_y = row == 0 ? 52 : 224;
    *x = art_x - 2;
    *y = art_y - 2;
}

static int frame_shows_text(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color)
{
    SDL_Surface *glyph;
    SDL_Surface *rgba;
    int x;
    int y;
    int opaque = 0;
    int gy;
    int gx;
    if (!frame || !font || !text || !text[0])
        return 0;
    glyph = TTF_RenderUTF8_Blended(font, text, color);
    if (!glyph)
        return 0;
    rgba = SDL_ConvertSurfaceFormat(glyph, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(glyph);
    if (!rgba)
        return 0;
    for (gy = 0; gy < rgba->h; gy++) {
        for (gx = 0; gx < rgba->w; gx++) {
            Uint32 pix = *(Uint32 *)((unsigned char *)rgba->pixels + gy * rgba->pitch + gx * 4);
            Uint8 r, g, b, a;
            SDL_GetRGBA(pix, rgba->format, &r, &g, &b, &a);
            if (a >= 200)
                opaque++;
        }
    }
    if (opaque < 8) {
        SDL_FreeSurface(rgba);
        return 0;
    }
    for (y = 400; y + rgba->h <= frame->h; y++) {
        for (x = 0; x + rgba->w <= 460; x++) {
            int hits = 0;
            int need = 0;
            for (gy = 0; gy < rgba->h; gy++) {
                for (gx = 0; gx < rgba->w; gx++) {
                    Uint32 pix = *(Uint32 *)((unsigned char *)rgba->pixels + gy * rgba->pitch + gx * 4);
                    Uint8 r, g, b, a;
                    SDL_Color screen;
                    SDL_GetRGBA(pix, rgba->format, &r, &g, &b, &a);
                    if (a < 200)
                        continue;
                    need++;
                    frame_pixel(frame, x + gx, y + gy, &screen);
                    if (abs((int)screen.r - (int)r) + abs((int)screen.g - (int)g) + abs((int)screen.b - (int)b) <= 90)
                        hits++;
                }
            }
            if (need > 0 && hits * 100 >= need * 65) {
                SDL_FreeSurface(rgba);
                return 1;
            }
        }
    }
    SDL_FreeSurface(rgba);
    return 0;
}

static int draw_save(App *app, const char *dir, const char *name, SDL_Surface **frame)
{
    char path[512];
    draw_list(app);
    if (frame) {
        SDL_FreeSurface(*frame);
        *frame = grab_frame(app->renderer);
        if (!*frame)
            return -1;
    }
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return save_ppm(app->renderer, path);
}

static int expect_mark(const SDL_Surface *frame, int slot, int on, SDL_Color mark, SDL_Color page)
{
    int x;
    int y;
    SDL_Color px;
    SDL_Color want = on ? mark : page;
    system_bracket_point(slot, &x, &y);
    frame_pixel(frame, x, y, &px);
    if (color_near(px, want, on ? 12 : 20))
        return 0;
    fprintf(stderr, "system slot %d %s: pixel %d,%d is #%02x%02x%02x, wanted #%02x%02x%02x\n",
            slot, on ? "focused" : "idle", x, y, px.r, px.g, px.b, want.r, want.g, want.b);
    return -1;
}

static int expect_phrase(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color, int present)
{
    int found = frame_shows_text(frame, font, text, color);
    if (found == present)
        return 0;
    fprintf(stderr, "footer %s \"%s\"\n", present ? "missing" : "unexpected", text);
    return -1;
}

int ui_dump_navigation(const char *dir)
{
    App app;
    SDL_Surface *frame = NULL;
    SDL_Color mark;
    SDL_Color page;
    SDL_Color hint;
    int rc = 0;
    int games;
    int center_r = -1;
    int center_g = -1;
    int center_b = -1;
    if (!dir || !dir[0])
        return 1;
    if (app_init(&app, 1) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        SDL_Quit();
        return 1;
    }
    open_fonts(&app);
    mark = focus_mark(&app);
    page = color_of(app.theme.background, 0x2B, 0x2A, 0x28);
    hint = color_of(app.theme.hint_color, 0xD8, 0xBC, 0x7E);

    app.selected = 0;
    if (draw_save(&app, dir, "home-recents.ppm", &frame) != 0)
        rc = 1;
    if (expect_phrase(frame, app.font_small, "A Select", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "Y Favorite", hint, 0) != 0)
        rc = 1;
    {
        SDL_Surface *recents = frame ? SDL_ConvertSurfaceFormat(frame, SDL_PIXELFORMAT_RGB24, 0) : NULL;
        int changed_recent = 0;
        int changed_favorite = 0;
        int ix;
        int iy;
        app.selected = 1;
        if (draw_save(&app, dir, "home-favorites.ppm", &frame) != 0)
            rc = 1;
        if (recents && frame) {
            for (iy = 100; iy < 160; iy++) {
                for (ix = 20; ix < 120; ix++) {
                    SDL_Color a;
                    SDL_Color b;
                    frame_pixel(recents, ix, iy, &a);
                    frame_pixel(frame, ix, iy, &b);
                    if (!color_near(a, b, 8))
                        changed_recent++;
                }
                for (ix = 175; ix < 275; ix++) {
                    SDL_Color a;
                    SDL_Color b;
                    frame_pixel(recents, ix, iy, &a);
                    frame_pixel(frame, ix, iy, &b);
                    if (!color_near(a, b, 8))
                        changed_favorite++;
                }
            }
        }
        SDL_FreeSurface(recents);
        if (changed_recent < 200 || changed_favorite < 200) {
            fprintf(stderr, "home selection did not move (%d recent pixels, %d favorite pixels)\n",
                    changed_recent, changed_favorite);
            rc = 1;
        }
    }

    for (games = 0; games < app.item_count; games++) {
        if (app.items[games].kind == KIND_GAMES) {
            app.selected = games;
            activate(&app);
            break;
        }
    }
    if (app.view != VIEW_SYSTEMS || app.item_count < 1 || !app.items[0].icon_stem[0]) {
        fprintf(stderr, "system grid did not open\n");
        rc = 1;
        goto done;
    }

    app.selected = 0;
    ensure_visible(&app);
    if (draw_save(&app, dir, "grid-page1-first.ppm", &frame) != 0)
        rc = 1;
    if (expect_mark(frame, 0, 1, mark, page) != 0 || expect_mark(frame, 1, 0, mark, page) != 0)
        rc = 1;
    if (expect_phrase(frame, app.font_small, "A Select", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "Y Favorite", hint, 0) != 0)
        rc = 1;
    {
        SDL_Color mid;
        frame_pixel(frame, 80, 117, &mid);
        center_r = mid.r;
        center_g = mid.g;
        center_b = mid.b;
    }

    if (app.item_count > 1) {
        int dest = app.item_count > 3 ? 3 : app.item_count - 1;
        move_selection(&app, dest - app.selected);
        if (draw_save(&app, dir, "grid-page1-fourth.ppm", &frame) != 0)
            rc = 1;
        if (expect_mark(frame, dest, 1, mark, page) != 0 || expect_mark(frame, 0, 0, mark, page) != 0)
            rc = 1;
    }
    {
        SDL_Color mid;
        frame_pixel(frame, 80, 117, &mid);
        if (mid.r != center_r || mid.g != center_g || mid.b != center_b) {
            fprintf(stderr, "moving the selection repainted the idle system picture\n");
            rc = 1;
        }
    }

    if (app.item_count > 8) {
        int last = app.item_count - 1;
        int last_slot;
        move_selection(&app, 8 - app.selected);
        if (app.scroll != 8) {
            fprintf(stderr, "page 2 did not start at item 8 (scroll %d)\n", app.scroll);
            rc = 1;
        }
        if (draw_save(&app, dir, "grid-page2-first.ppm", &frame) != 0)
            rc = 1;
        if (expect_mark(frame, 0, 1, mark, page) != 0 || expect_mark(frame, 1, 0, mark, page) != 0)
            rc = 1;
        move_selection(&app, last - app.selected);
        last_slot = last - app.scroll;
        if (draw_save(&app, dir, "grid-page2-last.ppm", &frame) != 0)
            rc = 1;
        if (expect_mark(frame, last_slot, 1, mark, page) != 0 || expect_mark(frame, 0, 0, mark, page) != 0)
            rc = 1;
        if (last_slot < 7 && expect_mark(frame, 7, 0, mark, page) != 0)
            rc = 1;
    }

    app.selected = 0;
    ensure_visible(&app);
    activate(&app);
    if (app.view != VIEW_GAMES) {
        fprintf(stderr, "opening a system did not reach the game list\n");
        rc = 1;
    } else if (draw_save(&app, dir, "gamelist.ppm", &frame) != 0) {
        rc = 1;
    } else if (expect_phrase(frame, app.font_small, "A Open", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "Y Favorite", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "A Select", hint, 0) != 0) {
        rc = 1;
    }
    go_back(&app);
    if (app.view != VIEW_SYSTEMS) {
        fprintf(stderr, "back from the game list did not return to the grid\n");
        rc = 1;
    } else if (draw_save(&app, dir, "grid-return.ppm", &frame) != 0) {
        rc = 1;
    } else if (expect_mark(frame, 0, 1, mark, page) != 0 ||
               expect_phrase(frame, app.font_small, "A Select", hint, 1) != 0) {
        rc = 1;
    }

done:
    SDL_FreeSurface(frame);
    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return rc;
}
