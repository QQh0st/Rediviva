#include "ui.h"

#include "catalog.h"
#include "lists.h"
#include "theme.h"
#include "util.h"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_W 640
#define SCREEN_H 480
#define TOP_H 46
#define BOTTOM_H 34
#define LIST_ROW 52
#define GRID_COLS 4
#define GRID_ROWS 3
#define UI_MAX_ITEMS 512

typedef enum View {
    VIEW_HOME = 0,
    VIEW_GAMES,
    VIEW_RECENTS,
    VIEW_FAVORITES,
    VIEW_THEMES,
    VIEW_SETTINGS,
    VIEW_LANGUAGE,
    VIEW_SYSTEMS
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
    KIND_INFO
} ItemKind;

typedef struct Item {
    ItemKind kind;
    int system_index;
    int game_index;
    int theme_index;
    char label[192];
    char icon_stem[64];
    char image[384];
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
    TexCache cache[96];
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

static int clamp_size(int size, int fallback, int cap)
{
    if (size < 10)
        size = fallback;
    if (size > cap)
        size = cap;
    return size;
}

static TTF_Font *open_font_file(const char *path, int size)
{
    if (!path || !path[0] || !file_exists(path))
        return NULL;
    return TTF_OpenFont(path, size);
}

static void open_fonts(App *app)
{
    char bundled[576];
    int list_size = clamp_size(app->theme.list_size, 24, 28);
    int small_size = clamp_size(app->theme.hint_size, 16, 18);
    const char *candidates[6];
    int i;

    if (app->font) {
        TTF_CloseFont(app->font);
        app->font = NULL;
    }
    if (app->font_small) {
        TTF_CloseFont(app->font_small);
        app->font_small = NULL;
    }

    snprintf(bundled, sizeof(bundled), "%s/fonts/Exo2-Bold.ttf", app->share_dir);
    candidates[0] = app->theme.list_font;
    candidates[1] = app->theme.title_font;
    candidates[2] = bundled;
    candidates[3] = "/usr/share/onion-launcher/fonts/Exo2-Bold.ttf";
    candidates[4] = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
    candidates[5] = "/usr/share/fonts/truetype/noto-cjk/NotoSansCJKsc-Regular.otf";

    for (i = 0; i < 6 && !app->font; i++)
        app->font = open_font_file(candidates[i], list_size);
    for (i = 0; i < 6 && !app->font_small; i++)
        app->font_small = open_font_file(candidates[i], small_size);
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
    if (app->view == VIEW_SYSTEMS)
        return 1;
    if (app->view == VIEW_HOME || app->view == VIEW_SETTINGS || app->view == VIEW_THEMES ||
        app->view == VIEW_LANGUAGE)
        return 0;
    return app->grid;
}

static int page_size(const App *app)
{
    if (app->view == VIEW_HOME)
        return 4;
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
        if (is_tools_system(system))
            continue;
        if (populated && !system_has_content(system))
            continue;
        catalog_onion_icon(system->theme[0] ? system->theme : system->name, stem, sizeof(stem));
        add_item(app, KIND_SYSTEM, system->fullname[0] ? system->fullname : system->name, i, stem);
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
        str_copy(item->label, sizeof(item->label), game->name);
        str_copy(item->image, sizeof(item->image), game->image);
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
        str_copy(item->label, sizeof(item->label), list->entries[i].label);
        str_copy(item->image, sizeof(item->image), list->entries[i].imgpath);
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

static void open_settings(App *app)
{
    const System *tools;
    app->view = VIEW_SETTINGS;
    app->back_view = VIEW_HOME;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Settings");
    add_item(app, KIND_POWER, "Shutdown", -1, "shutdown");
    add_item(app, KIND_POWER, "Restart", -1, "restart");
    add_item(app, KIND_LANGUAGE, "Language", -1, "settings");
    add_item(app, KIND_THEMES, "Themes", -1, "themes");
    tools = find_tools(app);
    if (tools) {
        catalog_scan(&app->catalog, tools, tools->path);
        app->open_system = tools;
        str_copy(app->open_dir, sizeof(app->open_dir), tools->path);
        append_scanned_games(app, 1);
    }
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

static void load_saved_theme(App *app)
{
    char pointer[576];
    char *text;
    char builtin[576];
    snprintf(pointer, sizeof(pointer), "%s/current-theme", app->state_dir);
    text = read_file(pointer, NULL);
    if (text) {
        char *nl = strchr(text, '\n');
        if (nl)
            *nl = '\0';
        if (load_theme_dir(app, text) == 0) {
            free(text);
            return;
        }
        free(text);
    }
    snprintf(builtin, sizeof(builtin), "%s/themes/builtin", app->share_dir);
    if (load_theme_dir(app, builtin) != 0) {
        theme_defaults(&app->theme);
        open_fonts(app);
    }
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

static void ensure_miyoo_font_link(const App *app)
{
    char target[576];
    struct stat st;
    snprintf(target, sizeof(target), "%s/fonts", app->share_dir);
    if (!dir_exists(target))
        str_copy(target, sizeof(target), "/usr/share/onion-launcher/fonts");
    if (lstat("/mnt/SDCARD/miyoo/app", &st) == 0)
        return;
    mkdir_p("/mnt/SDCARD/miyoo");
    symlink(target, "/mnt/SDCARD/miyoo/app");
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
    ensure_miyoo_font_link(app);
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
    catalog_free(&app->catalog);
    if (app->renderer)
        SDL_DestroyRenderer(app->renderer);
    if (app->window)
        SDL_DestroyWindow(app->window);
}

static void draw_text(App *app, TTF_Font *font, const char *text, int x, int y, SDL_Color color, int max_w)
{
    SDL_Surface *surface;
    SDL_Texture *texture;
    SDL_Rect dest;
    char clipped[192];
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
    surface = TTF_RenderUTF8_Blended(font, clipped, color);
    if (!surface)
        return;
    texture = SDL_CreateTextureFromSurface(app->renderer, surface);
    dest.x = x;
    dest.y = y;
    dest.w = surface->w;
    dest.h = surface->h;
    SDL_FreeSurface(surface);
    if (!texture)
        return;
    SDL_RenderCopy(app->renderer, texture, NULL, &dest);
    SDL_DestroyTexture(texture);
}

static int battery_percent(void)
{
    static const char *paths[] = {
        "/sys/class/power_supply/battery/capacity",
        "/sys/class/power_supply/BAT0/capacity",
        "/sys/class/power_supply/BAT1/capacity",
        NULL
    };
    int i;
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
    snprintf(dir, sizeof(dir), "%s/skin", app->theme.dir);
    if (find_file_ci(dir, filename, dst, dst_len))
        return 1;
    return find_file_ci(app->theme.dir, filename, dst, dst_len);
}

static void icon_path_for_item(App *app, const Item *item, int selected, char *dst, size_t dst_len)
{
    char name[96];
    dst[0] = '\0';
    if (!item->icon_stem[0])
        return;
    /* Settings rows use the icon-<slug>-n/-f set. If the theme doesn't ship
       them, fall through to the old stem lookup and the drawn glyphs. */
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
        if (!theme_asset(&app->theme, selected ? "ic-recent-f.png" : "ic-recent-n.png", dst, dst_len))
            theme_asset(&app->theme, "ic-recent-n.png", dst, dst_len);
    } else if (strcmp(item->icon_stem, "favorite") == 0) {
        if (!theme_asset(&app->theme, selected ? "ic-favorite-f.png" : "ic-favorite-n.png", dst, dst_len))
            theme_asset(&app->theme, "ic-favorite-n.png", dst, dst_len);
    } else if (strcmp(item->icon_stem, "folder") == 0)
        theme_asset(&app->theme, "icon-folder.png", dst, dst_len);
    else {
        snprintf(name, sizeof(name), "icons/%s.png", item->icon_stem);
        if (!theme_asset(&app->theme, name, dst, dst_len)) {
            snprintf(name, sizeof(name), "%s.png", item->icon_stem);
            if (!icon_file_ci(app, name, dst, dst_len)) {
                snprintf(name, sizeof(name), "icons/%s.png", item->label);
                theme_asset(&app->theme, name, dst, dst_len);
            }
        }
    }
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

static void draw_glyph(App *app, const char *stem, const char *label, SDL_Rect box)
{
    int cx = box.x + box.w / 2;
    int cy = box.y + box.h / 2;
    int side = box.w < box.h ? box.w : box.h;
    int radius = side / 2 - 2;
    int thick = side >= 48 ? 3 : 2;
    if (radius < 6)
        radius = 6;
    SDL_SetRenderDrawColor(app->renderer, 236, 232, 255, 255);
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
            SDL_Color ink = {236, 232, 255, 255};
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

static void draw_list(App *app)
{
    int page = page_size(app);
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
            if (i == app->selected) {
                SDL_Color bar = color_of(app->theme.highlight, 122, 78, 214);
                SDL_SetRenderDrawColor(app->renderer, bar.r, bar.g, bar.b, 255);
                SDL_RenderFillRect(app->renderer, &cell);
            }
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
                draw_glyph(app, item->icon_stem, item->label, dest);
            if (!app->theme.hide_icon_labels) {
                int text_w = 0;
                int text_h = 0;
                int text_x = cell.x + 8;
                SDL_Color ink = i == app->selected ? (SDL_Color){255, 255, 255, 255} : color_of(app->theme.grid_color, 255, 255, 255);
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
            if (index == app->selected) {
                SDL_Color bar = color_of(app->theme.highlight, 122, 78, 214);
                SDL_SetRenderDrawColor(app->renderer, bar.r, bar.g, bar.b, 255);
                SDL_RenderFillRect(app->renderer, &cell);
            }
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
                    draw_glyph(app, item->icon_stem, item->label, dest);
            }
            if (!app->theme.hide_icon_labels)
                draw_text(app, app->font_small, item->label, cell.x + 8, cell.y + cell.h - 28,
                          index == app->selected ? (SDL_Color){255, 255, 255, 255} : color_of(app->theme.grid_color, 255, 255, 255),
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
            if (index >= app->item_count)
                break;
            item = &app->items[index];
            row.x = 12;
            row.y = TOP_H + i * LIST_ROW;
            row.w = row_w;
            row.h = LIST_ROW - 6;
            if (theme_asset(&app->theme, index == app->selected ? "bg-game-item-f.png" : "bg-game-item-n.png", row_bg, sizeof(row_bg)) ||
                theme_asset(&app->theme, index == app->selected ? "bg-list-l.png" : "bg-list-s.png", row_bg, sizeof(row_bg))) {
                texture = cached_texture(app, row_bg);
                if (texture)
                    SDL_RenderCopy(app->renderer, texture, NULL, &row);
            } else if (index == app->selected) {
                SDL_Color bar = color_of(app->theme.highlight, 122, 78, 214);
                SDL_SetRenderDrawColor(app->renderer, bar.r, bar.g, bar.b, 255);
                SDL_RenderFillRect(app->renderer, &row);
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
                    draw_glyph(app, item->icon_stem, item->label, dest);
                    text_x = dest.x + dest.w + 12;
                }
            }
            draw_text(app, app->font, item->label, text_x, row.y + 12,
                      index == app->selected && !theme_asset(&app->theme, "bg-game-item-f.png", row_bg, sizeof(row_bg))
                          ? (SDL_Color){255, 255, 255, 255}
                          : text,
                      row.x + row.w - text_x - 8);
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
            hints = "A Open    B Back    Y Favorite    Select Grid";
        else if (app->view == VIEW_THEMES)
            hints = "A Apply    B Back";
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

static void launch_command(App *app, const char *command, const ListEntry *entry)
{
    pid_t pid;
    int status;
    if (!command || !command[0])
        return;
    pid = fork();
    if (pid < 0)
        return;
    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }
    if (app->window)
        SDL_HideWindow(app->window);
    while (waitpid(pid, &status, 0) < 0)
        ;
    if (app->window) {
        SDL_ShowWindow(app->window);
        SDL_RaiseWindow(app->window);
    }
    if (entry && entry->rompath[0]) {
        gamelist_push_front(&app->recents, entry);
        gamelist_save(&app->recents);
    }
}

static void activate(App *app)
{
    const Item *item;
    if (app->item_count <= 0)
        return;
    item = &app->items[app->selected];
    if (item->kind == KIND_INFO)
        return;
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
        app->back_view = VIEW_SYSTEMS;
        app->grid = 0;
        open_directory(app, system, system->path, system->fullname);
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
    if (app->view == VIEW_GAMES && app->open_system && strcmp(app->open_dir, app->open_system->path) != 0) {
        char parent[384];
        char *slash;
        str_copy(parent, sizeof(parent), app->open_dir);
        slash = strrchr(parent, '/');
        if (slash && slash != parent) {
            *slash = '\0';
            if (parent[0] && strncmp(parent, app->open_system->path, strlen(app->open_system->path)) == 0) {
                const char *base = strrchr(parent, '/');
                const char *title = strcmp(parent, app->open_system->path) == 0
                                        ? app->open_system->fullname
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

static void toggle_grid(App *app)
{
    if (app->view != VIEW_GAMES && app->view != VIEW_RECENTS && app->view != VIEW_FAVORITES)
        return;
    app->grid = !app->grid;
    ensure_visible(app);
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

    if (app_init(&app, 0) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        return 1;
    }
    open_fonts(&app);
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
                if (key == SDLK_ESCAPE)
                    running = 0;
                else if (key == SDLK_UP)
                    move_selection(&app, step_row(&app, -1));
                else if (key == SDLK_DOWN)
                    move_selection(&app, step_row(&app, 1));
                else if (key == SDLK_LEFT)
                    move_selection(&app, step_col(&app, -1));
                else if (key == SDLK_RIGHT)
                    move_selection(&app, step_col(&app, 1));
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
                else if (key == SDLK_g || key == SDLK_TAB)
                    toggle_grid(&app);
            } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                SDL_GameControllerButton button = event.cbutton.button;
                if (button == SDL_CONTROLLER_BUTTON_DPAD_UP)
                    move_selection(&app, step_row(&app, -1));
                else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                    move_selection(&app, step_row(&app, 1));
                else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                    move_selection(&app, step_col(&app, -1));
                else if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                    move_selection(&app, step_col(&app, 1));
                /* Printed A is the east button and confirms. Printed B is south and goes back. */
                else if (button == SDL_CONTROLLER_BUTTON_A)
                    activate(&app);
                else if (button == SDL_CONTROLLER_BUTTON_B)
                    go_back(&app);
                else if (button == SDL_CONTROLLER_BUTTON_X)
                    toggle_favorite(&app);
                else if (button == SDL_CONTROLLER_BUTTON_BACK || button == SDL_CONTROLLER_BUTTON_Y)
                    toggle_grid(&app);
                else if (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                    move_selection(&app, -page_size(&app));
                else if (button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                    move_selection(&app, page_size(&app));
            } else if (event.type == SDL_CONTROLLERAXISMOTION &&
                       (event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY || event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX)) {
                int delta = 0;
                if (event.caxis.value > 16000)
                    delta = event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY ? step_row(&app, 1) : 1;
                else if (event.caxis.value < -16000)
                    delta = event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY ? step_row(&app, -1) : -1;
                if (delta && SDL_GetTicks() > next_repeat) {
                    move_selection(&app, delta);
                    next_repeat = SDL_GetTicks() + 180;
                    repeat_delta = delta;
                }
                if (!delta)
                    repeat_delta = 0;
            }
        }
        if (repeat_delta && SDL_GetTicks() > next_repeat) {
            move_selection(&app, repeat_delta);
            next_repeat = SDL_GetTicks() + 70;
        }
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
