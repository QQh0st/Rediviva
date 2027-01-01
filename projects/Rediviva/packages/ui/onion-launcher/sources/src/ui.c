#include "ui.h"

#include "about.h"
#include "bgm.h"
#include "catalog.h"
#include "clock.h"
#include "contrast.h"
#include "dsperate.h"
#include "eslist.h"
#include "hide.h"
#include "keyboard.h"
#include "lists.h"
#include "ratings.h"
#include "theme_create.h"

/* rating_tex[] is indexed by PlayRating and has five slots. */
_Static_assert(RATING_EXPERIMENTAL == 4, "rating badge texture table");
#include "services.h"
#include "theme.h"
#include "proc.h"
#include "upgrade.h"
#include "util.h"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <math.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_W 640
#define SCREEN_H 480
#define TOP_H 46
#define BOTTOM_H 34
#define LIST_ROW 52
/* MainUI's text lists: title band, then 56px rows, then the 60px tips bar. */
#define ONION_LIST_TOP 60
#define ONION_LIST_ROW 56
#define ONION_LIST_LIMIT 420
/* One box for every console: 0.4 of the 640-wide screen, and the list band. */
_Static_assert(SCREEN_W == 640, "list art is sized for the 640-wide screen");
_Static_assert((SCREEN_W * 2) / 5 == 256, "list art max width is 0.4 of the screen");
_Static_assert(ONION_LIST_LIMIT - ONION_LIST_TOP == 360, "list art max height is the list band");
#define GRID_COLS 4
#define GRID_ROWS 3
/* Game lists can hold thousands of ROMs. The time zone picker is smaller. */
#define UI_MAX_ITEMS CATALOG_MAX_GAMES
#define TEXT_CACHE_SLOTS 96
#define ART_DEBOUNCE_MS 70
/* Consecutive moves closer than this count as rapid scrolling. */
#define ART_RAPID_MS 120
#define JOB_NONE 0
#define JOB_WIFI_LIST 1
#define JOB_WIFI_SCAN 2
#define JOB_BT_LIST 3

/* Bluetooth helper worst-case waits, plus headroom. run_progress adds
   3000 ms of grace before SIGTERM. enable covers stack_up: bounded
   systemctl start, 5 s for bluetoothd, 10 s for the agent, 4 s power
   on. scan 12 covers power on, the 12 s discovery, and one metadata
   session. pair/connect cover stack_up, the 6 s pre-scan, pair, trust,
   connect, and the 10 s audio-sink wait. */
#define BT_MS_ENABLE 40000
#define BT_MS_DISABLE 15000
#define BT_MS_SCAN 40000
#define BT_MS_PAIR 90000
#define BT_MS_DISCONNECT 30000
#define BT_MS_FORGET 25000
#define BT_MS_AUDIO_SET 30000
#define BT_MS_STATUS 12000
#define BT_MS_LIST 15000
#define BT_MS_AUDIO_LIST 20000

/* Onion's sleep row steps through these. 0 is Off. Left and right clamp. */
static const int SLEEP_CHOICES[] = {0, 1, 2, 5, 10, 15, 30};
static const int SLEEP_CHOICE_COUNT = 7;

/* analogsticks.brightness. The apply helper maps these to UART bytes
   0, 64, 160, and 255. Medium is the fresh-flash default. */
static const char *const STICK_LED_VALUES[] = {"off", "low", "medium", "high"};
static const char *const STICK_LED_LABELS[] = {"Off", "Low", "Medium", "High"};
#define STICK_LED_COUNT 4
#define STICK_LED_MEDIUM 2

static int stick_led_index(const char *value)
{
    int i;
    if (!value || !value[0])
        return STICK_LED_MEDIUM;
    for (i = 0; i < STICK_LED_COUNT; i++) {
        if (strcmp(value, STICK_LED_VALUES[i]) == 0)
            return i;
    }
    return STICK_LED_MEDIUM;
}

static int stick_leds_enabled(void)
{
    const char *flag = getenv("DEVICE_ANALOG_STICKS_LED_CONTROL");
    return flag && strcmp(flag, "true") == 0;
}

typedef enum View {
    VIEW_HOME = 0,
    VIEW_GAMES,
    VIEW_RECENTS,
    VIEW_FAVORITES,
    VIEW_THEMES,
    VIEW_SETTINGS,
    VIEW_DEVICE,
    VIEW_SYSTEM,
    VIEW_ABOUT,
    VIEW_HIDDEN,
    VIEW_SYSTEMS,
    VIEW_WIFI,
    VIEW_BLUETOOTH,
    VIEW_BTINFO,
    VIEW_BTAUDIO,
    VIEW_SERVICES,
    VIEW_KEYPAD,
    VIEW_NETINFO,
    VIEW_CLOCK,
    VIEW_TZ,
    VIEW_INFO,
    VIEW_UPGRADE,
    VIEW_THEME_CREATE,
    VIEW_HEX,
    VIEW_THEME_APPLY
} View;

typedef enum ItemKind {
    KIND_RECENTS = 0,
    KIND_FAVORITES,
    KIND_GAMES,
    KIND_SYSTEM,
    KIND_THEMES,
    KIND_THEME_CREATE,
    KIND_SETTINGS,
    KIND_POWER,
    KIND_GAME,
    KIND_INFO,
    KIND_WIFI,
    KIND_BLUETOOTH,
    KIND_SERVICES,
    KIND_SERVICE,
    KIND_USB_TRANSFER,
    KIND_NET,
    KIND_BRIGHTNESS,
    KIND_MENUSOUND,
    KIND_SLEEP,
    KIND_RUMBLE,
    KIND_STICKLED,
    KIND_CLOCK,
    KIND_CLOCK_TOGGLE,
    KIND_CLOCK_VALUE,
    KIND_TZ,
    KIND_UPGRADE,
    KIND_UPGRADE_CHECK,
    KIND_UPGRADE_STAGE,
    KIND_DEVICE,
    KIND_SYSTEM_MENU,
    KIND_ABOUT,
    KIND_HIDDEN_SYSTEMS,
    KIND_UNHIDE,
    KIND_SCAN_SCUMMVM,
    KIND_SCAN_IDTECH,
    KIND_HIDE_PORTS,
    KIND_HIDE_SCUMMVM,
    KIND_HIDE_PICO8,
    KIND_HIDE_SYSTEM,
    KIND_AUDIO,
    KIND_TOOL
} ItemKind;

typedef struct Item {
    ItemKind kind;
    int system_index;
    int game_index;
    int theme_index;
    char label[192];
    char icon_stem[64];
    char image[384];
    char badge[80];
    int disabled;
    /* 0 means draw no rating label. A game list copies the scan.
       Favorites copy the rating stored on the favorite line. */
    int has_rating;
    float rating;
} Item;

typedef struct TexCache {
    char key[512];
    FileStamp stamp;
    SDL_Texture *tex;
} TexCache;

/* One rendered string. Font pointer, color, and the clipped text identify it. */
typedef struct TextCache {
    TTF_Font *font;
    char text[192];
    Uint8 r;
    Uint8 g;
    Uint8 b;
    Uint8 a;
    SDL_Texture *tex;
    int w;
    int h;
    unsigned used;
} TextCache;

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
    Item *items;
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
    Keyboard keyboard;
    /* White rounded-rect outlines, tinted with the hint color when drawn. */
    SDL_Texture *key_outline_letter;
    int key_outline_letter_w;
    int key_outline_letter_h;
    /* Badge outlines, one cached texture per badge size. */
    SDL_Texture *badge_outline[8];
    int badge_outline_w[8];
    int badge_outline_h[8];
    /* Action-key outlines when the bottom row uses more than one width. */
    SDL_Texture *action_outline[8];
    int action_outline_w[8];
    int action_outline_h[8];
    SDL_Texture *wifi_glyph;
    ThemeDraft draft;
    HexEdit hex;
    int creator_row;
    int preview_screen; /* 0 Home, 1 Systems, 2 List */
    int preview_half;   /* 0 left slice, 1 right slice */
    int preview_recolor;
    char saved_theme_dir[512];
    int apply_choice; /* 0 apply, 1 keep current */
    int font_caption_mode; /* 1 when Large is held at medium on Home and Systems */
    char logged_list_font[512];
    int logged_list_size;
    /* Preview fonts stay open until the creator closes or the size changes. */
    struct PreviewFontSlot {
        int used;
        int font_index;
        int text_size;
        int medium_hold;
        TTF_Font *font;
        TTF_Font *font_small;
        TTF_Font *font_grid;
        TTF_Font *font_grid3;
        TTF_Font *font_grid3_small;
        TTF_Font *font_title;
        TTF_Font *font_battery;
    } preview_fonts[18];
    TexCache cache[96];
    TextCache text_cache[TEXT_CACHE_SLOTS];
    unsigned text_clock;
    /* Box art decode waits until the selection has been still this long. */
    Uint32 art_ready_ms;
    Uint32 art_last_move_ms;
    int art_hold;
    ProcJob job;
    int job_kind;
    Uint32 job_started_ms;
    int job_budget_ms;
    char job_buf[8192];
    char wifi_list_cache[8192];
    int wifi_list_rc;
    int wifi_list_valid;
    char bt_list_cache[8192];
    int bt_list_rc;
    int bt_list_valid;
    SDL_AudioDeviceID audio_dev;
    int audio_ready;
    /* Set when a playback device disappears. The main loop closes the
       stale stream and opens the current default sink. */
    int audio_reopen;
    Uint32 audio_retry_ms;
    Sint16 *bgm_pcm;
    int bgm_frames;
    int bgm_pos;
    int brightness_step;
    int stick_led;
    int menu_volume;
    int sleep_minutes;
    int rumble_on;
    int dump_mode;
    /* Set by the USB transfer page when the window closes while it is up. */
    int quit_after;
    RatingTable ratings;
    /* Indexed by PlayRating. Slot 0 is unused. */
    SDL_Texture *rating_tex[5];
    int rating_loaded;
    int wifi_link_up;
    Uint32 wifi_link_ms;
    int auto_time;
    int clock_24;
    int clock_edit;
    int clock_field;
    struct tm clock_draft;
    char timezone[80];
    char sync_text[48];
    Uint32 sync_ms;
    /* X on a game list. The description lives only in info_game.desc. */
    View info_from;
    char info_saved_title[160];
    char info_system[128];
    ListEntry info_entry;
    EsEntry info_game;
    char *info_lines;
    int info_line_count;
    int info_scroll;
    int info_visible;
    int info_can_scroll;
    int info_wrapped_w;
    /* Set only after Check for upgrade succeeds. Latest stays Unknown until then. */
    int upgrade_checked;
    UpgradeRelease upgrade_release;
    char upgrade_installed_ymd[16];
    char upgrade_installed_text[16];
} App;

#define INFO_LINE_CHARS 192
/* A scraped description is capped at 16 KiB. At the list font that is a few
   hundred wrapped lines, all of which stay on this one screen. */
#define INFO_MAX_LINES 400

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

static double contrast_ratio(SDL_Color a, SDL_Color b)
{
    Rgb left = {a.r, a.g, a.b};
    Rgb right = {b.r, b.g, b.b};
    return contrast_ratio_rgb(left, right);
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

/* Home and the console grid share this. The focused caption is the theme
   highlight. focus_mark() falls back when that highlight would vanish into
   the page. An idle caption stays the grid color. */
static SDL_Color caption_ink(const App *app, int selected)
{
    if (selected)
        return focus_mark(app);
    return label_ink(app, 0, 0);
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

static void close_preview_fonts(App *app)
{
    int i;
    if (!app)
        return;
    for (i = 0; i < 18; i++) {
        close_font(&app->preview_fonts[i].font);
        close_font(&app->preview_fonts[i].font_small);
        close_font(&app->preview_fonts[i].font_grid);
        close_font(&app->preview_fonts[i].font_grid3);
        close_font(&app->preview_fonts[i].font_grid3_small);
        close_font(&app->preview_fonts[i].font_title);
        close_font(&app->preview_fonts[i].font_battery);
        memset(&app->preview_fonts[i], 0, sizeof(app->preview_fonts[i]));
    }
}

/* Large text stays on list views and Game Info. Home, Recents, and the
   Systems grid keep the medium caption sizes. */
static int view_keeps_medium_captions(const App *app)
{
    if (!app)
        return 0;
    return app->view == VIEW_HOME || app->view == VIEW_SYSTEMS || app->view == VIEW_RECENTS;
}

static void open_fonts(App *app)
{
    int list_size = clamp_size(app->theme.list.size, 18, 36);
    int small_size = clamp_size(app->theme.hint.size, 12, 28);
    int title_size = clamp_size(app->theme.title.size, 14, 40);
    int medium_hold = app->theme.text_size == 2 && view_keeps_medium_captions(app);

    if (medium_hold) {
        list_size = 24;
        small_size = 16;
        title_size = 28;
    }
    app->font_caption_mode = medium_hold;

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
        const char *file = app->theme.list.file[0] ? app->theme.list.file : "?";
        /* Journal the list font only when the launcher's real face changes. */
        if (strcmp(app->logged_list_font, file) != 0 || app->logged_list_size != list_size) {
            fprintf(stderr, "onion-launcher: list font %s (%s) bold=%d outline=%d\n",
                    family ? family : "unknown", file,
                    app->theme.list.bold, app->theme.list.outline);
            str_copy(app->logged_list_font, sizeof(app->logged_list_font), file);
            app->logged_list_size = list_size;
        }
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

    app->font_title = open_role_font(&app->theme.title, title_size);
    if (!app->font_title)
        app->font_title = open_role_font(&app->theme.list, title_size);

    app->font_battery = open_role_font(&app->theme.battery, clamp_size(app->theme.battery.size, 12, 28));
    if (!app->font_battery)
        app->font_battery = open_role_font(&app->theme.title, clamp_size(app->theme.battery.size, 12, 28));
}

static void clear_text_cache(App *app)
{
    int i;
    if (!app)
        return;
    for (i = 0; i < TEXT_CACHE_SLOTS; i++) {
        if (app->text_cache[i].tex)
            SDL_DestroyTexture(app->text_cache[i].tex);
        memset(&app->text_cache[i], 0, sizeof(app->text_cache[i]));
    }
    app->text_clock = 0;
}

static void clear_cache(App *app)
{
    int i;
    for (i = 0; i < 96; i++) {
        if (app->cache[i].tex)
            SDL_DestroyTexture(app->cache[i].tex);
        app->cache[i].tex = NULL;
        app->cache[i].key[0] = '\0';
        memset(&app->cache[i].stamp, 0, sizeof(app->cache[i].stamp));
    }
    clear_text_cache(app);
    for (i = 0; i < 5; i++) {
        if (app->rating_tex[i])
            SDL_DestroyTexture(app->rating_tex[i]);
        app->rating_tex[i] = NULL;
    }
    app->rating_loaded = 0;
    if (app->key_outline_letter)
        SDL_DestroyTexture(app->key_outline_letter);
    app->key_outline_letter = NULL;
    app->key_outline_letter_w = 0;
    app->key_outline_letter_h = 0;
    for (i = 0; i < 8; i++) {
        if (app->badge_outline[i])
            SDL_DestroyTexture(app->badge_outline[i]);
        app->badge_outline[i] = NULL;
        app->badge_outline_w[i] = 0;
        app->badge_outline_h[i] = 0;
        if (app->action_outline[i])
            SDL_DestroyTexture(app->action_outline[i]);
        app->action_outline[i] = NULL;
        app->action_outline_w[i] = 0;
        app->action_outline_h[i] = 0;
    }
    if (app->wifi_glyph)
        SDL_DestroyTexture(app->wifi_glyph);
    app->wifi_glyph = NULL;
}

static SDL_Texture *recolor_texture(App *app, const char *path);

static SDL_Texture *load_cached(App *app, int slot, const char *path, const FileStamp *stamp)
{
    SDL_Texture *tex;
    if (app->cache[slot].tex)
        SDL_DestroyTexture(app->cache[slot].tex);
    app->cache[slot].tex = NULL;
    app->cache[slot].key[0] = '\0';
    if (app->preview_recolor && strstr(path, "/icons/"))
        tex = recolor_texture(app, path);
    else
        tex = IMG_LoadTexture(app->renderer, path);
    if (!tex)
        return NULL;
    app->cache[slot].tex = tex;
    app->cache[slot].stamp = *stamp;
    str_copy(app->cache[slot].key, sizeof(app->cache[slot].key), path);
    return tex;
}

/* Return a texture already in the table. Do not decode a miss. */
static SDL_Texture *cached_texture_hit(App *app, const char *path)
{
    int i;
    FileStamp now;
    if (!app || !path || !path[0])
        return NULL;
    for (i = 0; i < 96; i++) {
        if (!app->cache[i].key[0] || strcmp(app->cache[i].key, path) != 0)
            continue;
        if (!app->cache[i].tex)
            return NULL;
        if (!path_stamp(path, &now) || !path_stamp_equal(&app->cache[i].stamp, &now))
            return NULL;
        return app->cache[i].tex;
    }
    return NULL;
}

static SDL_Texture *cached_texture(App *app, const char *path)
{
    int i;
    int slot = -1;
    int found = -1;
    FileStamp now;
    int live;
    if (!path || !path[0])
        return NULL;
    for (i = 0; i < 96; i++) {
        if (app->cache[i].key[0] && strcmp(app->cache[i].key, path) == 0) {
            found = i;
            break;
        }
        if (slot < 0 && !app->cache[i].key[0])
            slot = i;
    }
    /* One stat of this path. An auto save state overwrites the same png,
       so the path can stay while the picture changes. The other slots
       stay loaded. A theme change still clears the table. */
    live = path_stamp(path, &now);
    if (found >= 0) {
        if (live && path_stamp_equal(&app->cache[found].stamp, &now))
            return app->cache[found].tex;
        if (app->cache[found].tex)
            SDL_DestroyTexture(app->cache[found].tex);
        app->cache[found].tex = NULL;
        app->cache[found].key[0] = '\0';
        if (!live)
            return NULL;
        return load_cached(app, found, path, &now);
    }
    if (!live)
        return NULL;
    if (slot < 0)
        slot = 0;
    return load_cached(app, slot, path, &now);
}

static int is_tools_system(const System *system);

/* 1 when Games should list this system. Hidden systems, hack folders,
   and systems whose emulator is missing never count as content. */
static int system_listed(const App *app, const System *system)
{
    if (!system || is_tools_system(system))
        return 0;
    if (hide_system_hidden(system->name))
        return 0;
    if (catalog_is_hack_system(system))
        return 0;
    if (!catalog_emulator_present(system))
        return 0;
    return catalog_system_has_content(system, app ? app->rom_prefix : NULL);
}

/* Info rows and disabled rows (Date and Time while automatic time is on)
   are not selectable. Search forward, then back. */
static int row_unselectable(const Item *item)
{
    return !item || item->kind == KIND_INFO || item->disabled;
}

static int skip_info(const App *app, int from, int step)
{
    int i;
    if (step == 0)
        step = 1;
    for (i = from; i >= 0 && i < app->item_count; i += step)
        if (!row_unselectable(&app->items[i]))
            return i;
    for (i = from - step; i >= 0 && i < app->item_count; i -= step)
        if (!row_unselectable(&app->items[i]))
            return i;
    return from;
}

/* A row only draws as focused when it is selected and can be chosen. */
static int row_focused(const App *app, int index)
{
    return index == app->selected && index >= 0 && index < app->item_count &&
           !row_unselectable(&app->items[index]);
}

static void arm_art_hold(App *app)
{
    if (!app || app->dump_mode) {
        if (app)
            app->art_hold = 0;
        return;
    }
    app->art_hold = 1;
    app->art_ready_ms = SDL_GetTicks() + ART_DEBOUNCE_MS;
}

/* Opening a list draws the selected cover on the first frame. */
static void reset_selection(App *app)
{
    app->selected = skip_info(app, 0, 1);
    app->scroll = 0;
    app->art_hold = 0;
    app->art_last_move_ms = 0;
}

/* Single taps draw art immediately. Rapid or held scrolling holds an
   uncached decode for ART_DEBOUNCE_MS so a large list stays responsive. */
static void note_selection_move(App *app)
{
    Uint32 now;
    if (!app || app->dump_mode) {
        if (app)
            app->art_hold = 0;
        return;
    }
    now = SDL_GetTicks();
    if (app->art_last_move_ms != 0 && !SDL_TICKS_PASSED(now, app->art_last_move_ms + ART_RAPID_MS))
        arm_art_hold(app);
    else
        app->art_hold = 0;
    app->art_last_move_ms = now;
}

static int layout_grid(const App *app)
{
    /* The console list is a grid. Every other list is text. */
    return app->view == VIEW_SYSTEMS;
}

static int theme_has_system_icons(const App *app);
static int theme_has_onion_list(const App *app);
static int use_onion_text_list(const App *app);
static void draw_keypad(App *app);
static void draw_theme_create(App *app);
static void open_theme_create(App *app);
static void creator_activate(App *app);
static void creator_side(App *app, int sign);
static int save_created_theme(App *app);
static SDL_Texture *recolor_texture(App *app, const char *path);
static void rebuild_home(App *app);
static void open_systems(App *app);
static void reload_systems(App *app);
static void activate(App *app);
static int load_theme_dir(App *app, const char *dir);
static void select_kind(App *app, ItemKind kind);
static void drain_input(void);
static void poll_controllers(void);
static void note_controller_hotplug(const SDL_Event *event);
static void trim_text(char *text);
static void rediviva_set(const char *key, const char *value);
static int rediviva_get(const char *key, char *dst, size_t dst_len);
static void refresh_adjust_badges(App *app);
static void apply_rumble(App *app);
static int run_wait(char *const argv[]);
static int run_capture_rc_to(char *const argv[], char *dst, size_t dst_len, int budget_ms);
static void refresh_sync_text(App *app);
static void refresh_clock_rows(App *app);
static int wifi_row_forgettable(const App *app);
static const char *list_hints(const App *app);
static void draw_page_counter(App *app, const char *page_text, int y, SDL_Color color);
static void ellipsize_text(TTF_Font *font, const char *text, int max_w, char *dst, size_t dst_len);
static void open_clock(App *app);
static void open_device(App *app);
static void open_system_menu(App *app);
static void open_about(App *app);
static void open_hidden_systems(App *app);
static void add_info(App *app, const char *label, const char *value);
static int battery_percent(void);
static int battery_charging(void);
static void open_timezones(App *app);
static void list_page(App *app, int direction);
static void page_action(App *app, int direction);
static void move_selection(App *app, int delta);
static int item_skippable_cb(int index, void *user);
static void select_label(App *app, const char *label);
static int find_file_ci(const char *dir, const char *name, char *dst, size_t dst_len);
static void close_menu_audio(App *app);
static void open_menu_audio(App *app);
static void recover_menu_audio(App *app);
static void poll_menu_audio(App *app);
static void load_theme_bgm(App *app);
static void apply_brightness(App *app);
static void open_services(App *app);
static void usb_transfer_page(App *app);
static void wait_dismiss(App *app, const char *title, const char *body, int ok);
static void bt_finish(App *app, int rc, const char *ok_title, const char *ok_body, const char *fail_title,
                      const char *fail_body);

static int page_size(const App *app)
{
    if (app->view == VIEW_HOME)
        return 4;
    /* Two tiles, one row. Up and down move a page and stay in the column. */
    if (app->view == VIEW_RECENTS)
        return 2;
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
    if (app->view == VIEW_RECENTS)
        return sign * page_size(app);
    if (layout_grid(app))
        return sign * GRID_COLS;
    return sign;
}

static int step_col(const App *app, int sign)
{
    if (app->view == VIEW_HOME || app->view == VIEW_RECENTS || layout_grid(app))
        return sign;
    return sign * page_size(app);
}

static void ensure_visible(App *app)
{
    int page = page_size(app);
    if (page < 1)
        page = 1;
    /* Recents turns a whole page of two, the same way the console list turns eight. */
    if (app->view == VIEW_RECENTS) {
        if (app->selected < 0)
            app->selected = 0;
        if (app->item_count > 0 && app->selected >= app->item_count)
            app->selected = app->item_count - 1;
        recents_page(app->item_count, app->selected, &app->scroll, NULL, NULL);
        return;
    }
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
    else
        list_reveal_trailing(app->selected, &app->scroll, app->item_count, page,
                             item_skippable_cb, app);
}

static void add_item(App *app, ItemKind kind, const char *label, int system_index, const char *icon)
{
    Item *item;
    if (!app->items || app->item_count >= UI_MAX_ITEMS)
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
   and the label has to stay TG-CD on one and PC Engine CD on the other.
   The caption itself comes from the real system name first. */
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
    catalog_system_label(system, label, label_len);
}

static void system_menu_title(const System *system, char *dst, size_t dst_len)
{
    char stem[64];
    if (!dst || dst_len == 0)
        return;
    system_names(system, stem, sizeof(stem), dst, dst_len);
}

static void reload_catalog(App *app)
{
    if (!app)
        return;
    catalog_scan_cache_clear();
    catalog_free(&app->catalog);
    catalog_init(&app->catalog);
    catalog_load(&app->catalog, app->systems_path, app->rom_prefix[0] ? app->rom_prefix : NULL);
}

static void open_systems(App *app)
{
    int i;
    int shown = 0;
    /* Games rescans each time it opens, so a copied ROM shows up without
       restarting the launcher. */
    reload_catalog(app);
    app->view = VIEW_SYSTEMS;
    app->back_view = VIEW_HOME;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Games");
    for (i = 0; i < app->catalog.system_count; i++) {
        const System *system = &app->catalog.systems[i];
        char stem[64];
        char label[64];
        /* Always skip a system with no games. Hidden systems, hack
           folders, and a missing emulator never count as content. */
        if (!system_listed(app, system))
            continue;
        system_names(system, stem, sizeof(stem), label, sizeof(label));
        add_item(app, KIND_SYSTEM, label, i, stem);
        shown++;
    }
    if (!shown) {
        if (app->catalog.system_count == 0) {
            add_item(app, KIND_INFO, "No es_systems.cfg Systems Found.", -1, NULL);
        } else {
            /* No tiles. The guide tells the user how to copy games. */
            add_item(app, KIND_INFO, "No games yet.", -1, NULL);
            add_item(app, KIND_INFO, "Copy games into the system folders under roms,", -1, NULL);
            add_item(app, KIND_INFO, "for example roms/gb or roms/snes.", -1, NULL);
            add_item(app, KIND_INFO, "Use USB (MTP) from Settings > Device > Services,", -1, NULL);
            add_item(app, KIND_INFO, "or turn on Samba or SSH there,", -1, NULL);
            add_item(app, KIND_INFO, "or copy files with a microSD card reader.", -1, NULL);
            if (hide_any_hidden())
                add_item(app, KIND_INFO, "Hidden systems: Settings > System > Hidden Systems.", -1, NULL);
        }
    }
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
        /* Art is resolved for the selected row only. A full-list probe
           stats every cover before the menu can draw. */
        if (!game->is_dir) {
            item->has_rating = game->has_rating;
            item->rating = game->rating;
        }
        if (game->is_dir)
            str_copy(item->icon_stem, sizeof(item->icon_stem), "folder");
        else if (mark_files)
            str_copy(item->icon_stem, sizeof(item->icon_stem), "tool");
    }
}

static int at_system_root(const App *app)
{
    return app && app->open_system && app->open_dir[0] &&
           strcmp(app->open_dir, app->open_system->path) == 0;
}

static int open_system_is(const App *app, const char *name)
{
    return app && app->open_system && name && strcasecmp(app->open_system->name, name) == 0;
}

/* The scan script lives in /usr/bin. Host tests can point at a stub. */
static void idtech_scan_script(char *dst, size_t dst_len)
{
    const char *override;

    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    override = getenv("ONION_IDTECH_SCAN");
    if (override && override[0])
        str_copy(dst, dst_len, override);
    else
        str_copy(dst, dst_len, "/usr/bin/generate-idtech.sh");
}

/* Scan lives in the modules folder copied onto storage. Fall back to the
   image copy when that file is not there yet. */
static void scummvm_scan_script(char *dst, size_t dst_len)
{
    const char *override;

    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    override = getenv("ONION_SCUMMVM_SCAN");
    if (override && override[0]) {
        str_copy(dst, dst_len, override);
        return;
    }
    if (file_exists("/storage/.config/modules/Scan ScummVM Games.sh"))
        str_copy(dst, dst_len, "/storage/.config/modules/Scan ScummVM Games.sh");
    else
        str_copy(dst, dst_len, "/usr/config/modules/Scan ScummVM Games.sh");
}

/* Ports, ScummVM, and PICO-8 roots get extra rows that are not files in
   the folder. Scan stays at the top. Hide stays at the bottom. */
static void decorate_system_root(App *app)
{
    if (!at_system_root(app))
        return;
    if (open_system_is(app, "scummvm")) {
        Item scan;
        if (app->item_count >= UI_MAX_ITEMS)
            return;
        memset(&scan, 0, sizeof(scan));
        scan.kind = KIND_SCAN_SCUMMVM;
        scan.system_index = -1;
        scan.game_index = -1;
        scan.theme_index = -1;
        str_copy(scan.label, sizeof(scan.label), "Scan ScummVM Games");
        str_copy(scan.icon_stem, sizeof(scan.icon_stem), "tool");
        scummvm_scan_script(scan.image, sizeof(scan.image));
        memmove(&app->items[1], &app->items[0], (size_t)app->item_count * sizeof(Item));
        app->items[0] = scan;
        app->item_count++;
    }
    if (open_system_is(app, "idtech")) {
        Item scan;
        if (app->item_count >= UI_MAX_ITEMS)
            return;
        memset(&scan, 0, sizeof(scan));
        scan.kind = KIND_SCAN_IDTECH;
        scan.system_index = -1;
        scan.game_index = -1;
        scan.theme_index = -1;
        str_copy(scan.label, sizeof(scan.label), "Scan id Tech Games");
        str_copy(scan.icon_stem, sizeof(scan.icon_stem), "scan");
        idtech_scan_script(scan.image, sizeof(scan.image));
        memmove(&app->items[1], &app->items[0], (size_t)app->item_count * sizeof(Item));
        app->items[0] = scan;
        app->item_count++;
    }
    if (open_system_is(app, "ports")) {
        int i;
        /* Game lists already draw a row icon when icon_stem is set.
           icon-portmaster looks up icon-portmaster-n.png, and
           icon-portmaster-f.png when the row is focused. That wheel
           is the PortMaster launcher, not a folder. */
        for (i = 0; i < app->item_count; i++) {
            const Item *item = &app->items[i];
            if (item->kind == KIND_GAME && item->game_index >= 0 &&
                item->game_index < app->catalog.game_count &&
                !app->catalog.games[item->game_index].is_dir &&
                strcasecmp(app->catalog.games[item->game_index].name, "PortMaster.sh") == 0) {
                str_copy(app->items[i].icon_stem, sizeof(app->items[i].icon_stem),
                         "icon-portmaster");
                break;
            }
        }
        add_item(app, KIND_HIDE_PORTS, "Hide Ports", -1, "ports");
    }
    if (open_system_is(app, "scummvm"))
        add_item(app, KIND_HIDE_SCUMMVM, "Hide ScummVM", -1, "scummvm");
    if (app->open_system && hide_is_pico8(app->open_system->name))
        add_item(app, KIND_HIDE_PICO8, "Hide PICO-8", -1, "pico");
    if (app->open_system && hide_can_toggle(app->open_system->name) &&
        !open_system_is(app, "ports") && !open_system_is(app, "scummvm") &&
        !hide_is_pico8(app->open_system->name)) {
        char hide_label[80];
        char name[64];
        hide_system_label(app->open_system->name, name, sizeof(name));
        snprintf(hide_label, sizeof(hide_label), "Hide %s", name);
        add_item(app, KIND_HIDE_SYSTEM, hide_label, -1, app->open_system->name);
        str_copy(app->items[app->item_count - 1].image, sizeof(app->items[0].image),
                 app->open_system->name);
    }
}

static void fill_from_games(App *app)
{
    app->item_count = 0;
    append_scanned_games(app, app->back_view == VIEW_SETTINGS);
    decorate_system_root(app);
    if (app->item_count == 0)
        add_item(app, KIND_INFO, "No Content Found.", -1, NULL);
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

/* /storage/roms/savestates/<system>, or the same path under ONION_ROM_PREFIX. */
static void recent_state_dir(const App *app, const char *system, char *dst, size_t dst_len)
{
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!app || !system || !system[0])
        return;
    if (app->rom_prefix[0])
        snprintf(dst, dst_len, "%s/savestates/%s", app->rom_prefix, system);
    else
        snprintf(dst, dst_len, "/storage/roms/savestates/%s", system);
}

static void open_saved_list(App *app, View view, GameList *list, const char *title)
{
    int i;
    app->view = view;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    app->item_count = 0;
    str_copy(app->title, sizeof(app->title), title);
    if (view == VIEW_FAVORITES) {
        /* Older lines have no rating field. Look those up once, including
           no rating, and write them back. A line that already has the
           field is not read from gamelist.xml again. */
        if (gamelist_fill_ratings(list) < 0)
            fprintf(stderr, "onion-launcher: could not store favorite ratings\n");
    }
    for (i = 0; i < list->count; i++) {
        Item *item;
        if (!app->items || app->item_count >= UI_MAX_ITEMS)
            break;
        /* Hidden systems stay in the json files. The lists skip them.
           Hack folders stay on disk and stay off Recents and Favorites. */
        if (hide_entry_hidden(list->entries[i].system, list->entries[i].rompath))
            continue;
        if (catalog_path_is_hack(list->entries[i].rompath))
            continue;
        {
            const System *listed = catalog_find_system(&app->catalog, list->entries[i].system);
            if (listed && catalog_is_hack_system(listed))
                continue;
            if (!listed && list->entries[i].system[0]) {
                System fake;
                memset(&fake, 0, sizeof(fake));
                str_copy(fake.name, sizeof(fake.name), list->entries[i].system);
                if (catalog_is_hack_system(&fake))
                    continue;
            }
        }
        item = &app->items[app->item_count++];
        memset(item, 0, sizeof(*item));
        item->kind = KIND_GAME;
        item->game_index = i;
        item->system_index = -1;
        item->theme_index = -1;
        catalog_display_name(list->entries[i].label, item->label, sizeof(item->label));
        if (view == VIEW_RECENTS) {
            char state_dir[512];
            recent_state_dir(app, list->entries[i].system, state_dir, sizeof(state_dir));
            catalog_recent_picture(state_dir, list->entries[i].rompath, list->entries[i].imgpath,
                                   item->image, sizeof(item->image));
        } else {
            /* This entry's imgpath. A missing file is resolved from this rom's
               own directory, not from the console list that was open last. */
            str_copy(item->image, sizeof(item->image), list->entries[i].imgpath);
            if (!item->image[0] || !file_exists(item->image))
                catalog_find_image(list->entries[i].rompath, item->image, sizeof(item->image));
            if (list->entries[i].rating_known && list->entries[i].has_rating) {
                item->has_rating = 1;
                item->rating = list->entries[i].rating;
            }
        }
    }
    /* Recents draws its own empty line. A KIND_INFO row would become a tile. */
    if (app->item_count == 0 && view == VIEW_FAVORITES)
        add_item(app, KIND_INFO, "No Favorites Yet.", -1, NULL);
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
    View from = app->view;
    app->view = VIEW_THEMES;
    /* Settings is the normal path. Home can open this menu too. */
    app->back_view = from == VIEW_HOME ? VIEW_HOME : VIEW_SETTINGS;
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

static void open_settings(App *app)
{
    app->view = VIEW_SETTINGS;
    app->back_view = VIEW_HOME;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Settings");
    add_item(app, KIND_POWER, "Shutdown", -1, "shutdown");
    add_item(app, KIND_BRIGHTNESS, "Brightness", -1, "brightness");
    add_item(app, KIND_MENUSOUND, "Menu Sound", -1, "menusound");
    add_item(app, KIND_WIFI, "Wi-Fi", -1, "wifi");
    add_item(app, KIND_BLUETOOTH, "Bluetooth", -1, "bluetooth");
    add_item(app, KIND_THEMES, "Themes", -1, "themes");
    add_item(app, KIND_THEME_CREATE, "Create Theme", -1, "themes");
    add_item(app, KIND_DEVICE, "Device", -1, "device");
    add_item(app, KIND_SYSTEM_MENU, "System", -1, "system");
    refresh_adjust_badges(app);
    reset_selection(app);
}

/* Device holds the handheld controls and the two remaining tool scripts.
   Stick LEDs stay hidden unless the board quirk exports the flag. */
static void open_device(App *app)
{
    app->view = VIEW_DEVICE;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Device");
    add_item(app, KIND_SLEEP, "Sleep Timer", -1, "sleep");
    add_item(app, KIND_RUMBLE, "Rumble", -1, "rumble");
    if (stick_leds_enabled())
        add_item(app, KIND_STICKLED, "Stick LEDs", -1, "stickleds");
    add_item(app, KIND_AUDIO, "Audio Output", -1, "audiooutput");
    add_item(app, KIND_CLOCK, "Clock", -1, "clock");
    add_item(app, KIND_SERVICES, "Services", -1, "services");
    add_item(app, KIND_POWER, "Restart", -1, "restart");
    add_item(app, KIND_TOOL, "File Manager", -1, "filemanager");
    add_item(app, KIND_TOOL, "Remove ._ Files", -1, "removedotfiles");
    /* Script path lives in image so launch can find it. Recents stay empty. */
    str_copy(app->items[app->item_count - 2].image, sizeof(app->items[0].image),
             "/storage/.config/modules/commander.sh");
    str_copy(app->items[app->item_count - 1].image, sizeof(app->items[0].image),
             "/storage/.config/modules/Remove ._ Files.sh");
    refresh_adjust_badges(app);
    reset_selection(app);
}

static void open_system_menu(App *app)
{
    app->view = VIEW_SYSTEM;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "System");
    add_item(app, KIND_UPGRADE, "System Upgrade", -1, "upgrade");
    add_item(app, KIND_ABOUT, "About", -1, "about");
    /* Hidden Systems is listed while any hideable system is hidden,
       including the systems that start hidden. */
    if (hide_any_hidden())
        add_item(app, KIND_HIDDEN_SYSTEMS, "Hidden Systems", -1, "system");
    reset_selection(app);
}

static void open_hidden_systems(App *app)
{
    char ids[HIDE_MAX_SYSTEMS][16];
    int count;
    int i;

    app->view = VIEW_HIDDEN;
    app->back_view = VIEW_SYSTEM;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Hidden Systems");
    count = hide_list_hidden(ids, HIDE_MAX_SYSTEMS);
    for (i = 0; i < count; i++) {
        char label[64];
        hide_system_label(ids[i], label, sizeof(label));
        add_item(app, KIND_UNHIDE, label, -1, ids[i]);
        /* The system id is stored so activate can unhide the right one. */
        str_copy(app->items[app->item_count - 1].image, sizeof(app->items[0].image), ids[i]);
    }
    if (app->item_count == 0)
        add_item(app, KIND_INFO, "No Hidden Systems.", -1, NULL);
    reset_selection(app);
}

static void about_unknown(char *dst, size_t dst_len)
{
    str_copy(dst, dst_len, "Unknown");
}

/* Read a small sysfs or proc file and drop the trailing newline. */
static void about_read_line(const char *path, char *dst, size_t dst_len)
{
    FILE *file;
    size_t n;

    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    file = fopen(path, "r");
    if (!file)
        return;
    if (!fgets(dst, (int)dst_len, file))
        dst[0] = '\0';
    fclose(file);
    n = strlen(dst);
    while (n > 0 && (dst[n - 1] == '\n' || dst[n - 1] == '\r' || dst[n - 1] == '\0')) {
        dst[n - 1] = '\0';
        n--;
    }
}

static void about_device_model(char *dst, size_t dst_len)
{
    const char *quirk = getenv("QUIRK_DEVICE");
    FILE *file;
    size_t n;
    size_t i;

    if (quirk && quirk[0]) {
        str_copy(dst, dst_len, quirk);
        return;
    }
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    file = fopen("/sys/firmware/devicetree/base/model", "r");
    if (!file) {
        about_unknown(dst, dst_len);
        return;
    }
    n = fread(dst, 1, dst_len - 1, file);
    fclose(file);
    dst[n] = '\0';
    /* Device tree strings are NUL terminated inside the file. */
    for (i = 0; i < n; i++) {
        if (dst[i] == '\0')
            break;
    }
    dst[i] = '\0';
    if (!dst[0])
        about_unknown(dst, dst_len);
}

static void about_ddr(char *dst, size_t dst_len)
{
    DIR *dir;
    struct dirent *entry;
    long microvolts = -1;

    dir = opendir("/sys/class/regulator");
    if (dir) {
        while ((entry = readdir(dir)) != NULL) {
            char name_path[320];
            char uv_path[320];
            char name[64];
            if (strncmp(entry->d_name, "regulator.", 10) != 0)
                continue;
            snprintf(name_path, sizeof(name_path), "/sys/class/regulator/%s/name", entry->d_name);
            about_read_line(name_path, name, sizeof(name));
            if (strcmp(name, "vdd-dram") != 0)
                continue;
            snprintf(uv_path, sizeof(uv_path), "/sys/class/regulator/%s/microvolts", entry->d_name);
            about_read_line(uv_path, name, sizeof(name));
            if (name[0])
                microvolts = strtol(name, NULL, 10);
            break;
        }
        closedir(dir);
    }
    about_ddr_type(microvolts, dst, dst_len);
}

static void about_memory(char *dst, size_t dst_len)
{
    struct sysinfo info;
    unsigned long long bytes = 0;
    FILE *file;
    char line[128];

    if (sysinfo(&info) == 0 && info.totalram > 0) {
        bytes = (unsigned long long)info.totalram * (unsigned long long)info.mem_unit;
    } else {
        file = fopen("/proc/meminfo", "r");
        if (file) {
            while (fgets(line, sizeof(line), file)) {
                unsigned long kb = 0;
                if (sscanf(line, "MemTotal: %lu kB", &kb) == 1) {
                    bytes = (unsigned long long)kb * 1024ull;
                    break;
                }
            }
            fclose(file);
        }
    }
    about_marketed_memory(bytes, dst, dst_len);
}

static int about_mounted(const char *mount_point)
{
    FILE *file;
    char line[512];

    file = fopen("/proc/mounts", "r");
    if (!file)
        return 0;
    while (fgets(line, sizeof(line), file)) {
        char *cursor = line;
        char *point;
        /* /proc/mounts: device, mount point, type, options. */
        while (*cursor && *cursor != ' ')
            cursor++;
        if (*cursor != ' ')
            continue;
        cursor++;
        point = cursor;
        while (*cursor && *cursor != ' ')
            cursor++;
        *cursor = '\0';
        if (strcmp(point, mount_point) == 0) {
            fclose(file);
            return 1;
        }
    }
    fclose(file);
    return 0;
}

static void about_space(const char *path, char *dst, size_t dst_len)
{
    struct statvfs vfs;
    unsigned long long unit;
    unsigned long long total;
    unsigned long long avail;

    if (statvfs(path, &vfs) != 0) {
        about_unknown(dst, dst_len);
        return;
    }
    unit = vfs.f_frsize ? (unsigned long long)vfs.f_frsize : (unsigned long long)vfs.f_bsize;
    total = (unsigned long long)vfs.f_blocks * unit;
    avail = (unsigned long long)vfs.f_bavail * unit;
    snprintf(dst, dst_len, "%.1f GB free / %.1f GB",
             (double)avail / (1024.0 * 1024.0 * 1024.0),
             (double)total / (1024.0 * 1024.0 * 1024.0));
}

static void about_wlan_ipv4(char *dst, size_t dst_len)
{
    struct ifaddrs *list = NULL;
    struct ifaddrs *ifa;

    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (getifaddrs(&list) != 0) {
        about_unknown(dst, dst_len);
        return;
    }
    for (ifa = list; ifa; ifa = ifa->ifa_next) {
        struct sockaddr_in *addr;
        if (!ifa->ifa_addr || !ifa->ifa_name || strcmp(ifa->ifa_name, "wlan0") != 0)
            continue;
        if (ifa->ifa_addr->sa_family != AF_INET)
            continue;
        addr = (struct sockaddr_in *)ifa->ifa_addr;
        if (!inet_ntop(AF_INET, &addr->sin_addr, dst, (socklen_t)dst_len))
            dst[0] = '\0';
        break;
    }
    freeifaddrs(list);
    if (!dst[0])
        str_copy(dst, dst_len, "None");
}

static void about_uptime(char *dst, size_t dst_len)
{
    FILE *file;
    double seconds = 0;
    unsigned long total;
    unsigned long days;
    unsigned long hours;
    unsigned long minutes;

    file = fopen("/proc/uptime", "r");
    if (!file || fscanf(file, "%lf", &seconds) != 1) {
        if (file)
            fclose(file);
        about_unknown(dst, dst_len);
        return;
    }
    fclose(file);
    if (seconds < 0)
        seconds = 0;
    total = (unsigned long)seconds;
    days = total / 86400ul;
    hours = (total % 86400ul) / 3600ul;
    minutes = (total % 3600ul) / 60ul;
    if (days > 0)
        snprintf(dst, dst_len, "%lu d %lu h %lu min", days, hours, minutes);
    else if (hours > 0)
        snprintf(dst, dst_len, "%lu h %lu min", hours, minutes);
    else
        snprintf(dst, dst_len, "%lu min", minutes);
}

static void open_about(App *app)
{
    char *os_release;
    char version[32];
    char ymd[16];
    char display[16];
    char build_date[32];
    char build_id[80];
    char short_id[16];
    char branch[80];
    char model[128];
    char ddr[16];
    char memory[32];
    char space[64];
    char ipv4[64];
    char battery[32];
    char charging[32];
    char kernel[128];
    char uptime[48];
    struct utsname uts;
    int percent;

    app->view = VIEW_ABOUT;
    app->back_view = VIEW_SYSTEM;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "About");

    os_release = read_file("/etc/os-release", NULL);
    version[0] = '\0';
    ymd[0] = '\0';
    display[0] = '\0';
    about_os_field(os_release, "OS_VERSION", version, sizeof(version));
    upgrade_installed_version(os_release, ymd, sizeof(ymd), display, sizeof(display));
    if (!version[0] && ymd[0])
        str_copy(version, sizeof(version), ymd);
    if (!version[0])
        about_unknown(version, sizeof(version));
    about_os_field(os_release, "BUILD_DATE", build_date, sizeof(build_date));
    about_os_field(os_release, "BUILD_ID", build_id, sizeof(build_id));
    about_short_build_id(build_id, short_id, sizeof(short_id));
    about_os_field(os_release, "BUILD_BRANCH", branch, sizeof(branch));
    free(os_release);

    about_device_model(model, sizeof(model));
    about_ddr(ddr, sizeof(ddr));
    about_memory(memory, sizeof(memory));
    about_wlan_ipv4(ipv4, sizeof(ipv4));
    percent = battery_percent();
    if (percent >= 0)
        snprintf(battery, sizeof(battery), "%d%%", percent);
    else
        about_unknown(battery, sizeof(battery));
    str_copy(charging, sizeof(charging), battery_charging() ? "Charging" : "Not charging");
    if (uname(&uts) == 0 && uts.release[0])
        str_copy(kernel, sizeof(kernel), uts.release);
    else
        about_unknown(kernel, sizeof(kernel));
    about_uptime(uptime, sizeof(uptime));

    add_info(app, "OS Version", version);
    add_info(app, "Build Date", build_date[0] ? build_date : "Unknown");
    add_info(app, "Build ID", short_id[0] ? short_id : "Unknown");
    add_info(app, "Build Branch", branch[0] ? branch : "Unknown");
    add_info(app, "Device", model);
    add_info(app, "DDR", ddr);
    add_info(app, "Memory", memory);
    about_space("/storage/games-internal", space, sizeof(space));
    add_info(app, "SD Card 1", space);
    if (about_mounted("/storage/games-external")) {
        about_space("/storage/games-external", space, sizeof(space));
        add_info(app, "SD Card 2", space);
    }
    add_info(app, "Wi-Fi Address", ipv4);
    add_info(app, "Battery", battery);
    add_info(app, "Charging", charging);
    add_info(app, "Kernel", kernel);
    add_info(app, "Uptime", uptime);
    reset_selection(app);
}

/* Save rumble.enabled and write the pad rumble_enable node 020-rumble
   uses at boot. The H700 joypad driver source ignores force-feedback and
   stops the PWM when that node is 0. Hardware has not confirmed that. */
static void apply_rumble(App *app)
{
    char *argv[] = {
        "sh", "-c",
        ". /etc/profile >/dev/null 2>&1; "
        "set_setting rumble.enabled \"$1\"; "
        "path=$(find /sys/devices/platform -type f -name rumble_enable 2>/dev/null | head -n 1); "
        "[ -n \"$path\" ] && printf '%s\\n' \"$1\" > \"$path\"",
        "rumble", NULL, NULL
    };
    if (!app || app->dump_mode)
        return;
    argv[4] = app->rumble_on ? "1" : "0";
    run_wait(argv);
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

/* The UART write can take a moment. Detach it so the menu does not wait.
   The helper reads the theme file and analogsticks.brightness itself. */
static void apply_stick_leds(App *app)
{
    pid_t pid;
    int status = 0;
    if (!app || app->dump_mode || !stick_leds_enabled())
        return;
    pid = fork();
    if (pid < 0)
        return;
    if (pid == 0) {
        pid_t worker = fork();
        if (worker < 0)
            _exit(127);
        if (worker > 0)
            _exit(0);
        setsid();
        /* Drop the launcher's display and audio fds before the helper runs. */
        for (int fd = 3; fd < 64; fd++)
            close(fd);
        execl("/bin/sh", "sh", "-c",
              ". /etc/profile >/dev/null 2>&1; exec /usr/bin/analog_sticks_led_apply",
              "stick-leds", (char *)NULL);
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
        apply_stick_leds(app);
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
    if (power[0])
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
    else if (item->kind == KIND_STICKLED) {
        int step = app->stick_led;
        if (step < 0 || step >= STICK_LED_COUNT)
            step = STICK_LED_MEDIUM;
        str_copy(item->badge, sizeof(item->badge), STICK_LED_LABELS[step]);
    } else if (item->kind == KIND_MENUSOUND)
        snprintf(item->badge, sizeof(item->badge), "%d/20", app->menu_volume);
    else if (item->kind == KIND_SLEEP) {
        if (app->sleep_minutes <= 0)
            str_copy(item->badge, sizeof(item->badge), "Off");
        else
            snprintf(item->badge, sizeof(item->badge), "%d min", app->sleep_minutes);
    } else if (item->kind == KIND_RUMBLE)
        str_copy(item->badge, sizeof(item->badge), app->rumble_on ? "On" : "Off");
}

static void refresh_adjust_badges(App *app)
{
    int i;
    if (!app)
        return;
    for (i = 0; i < app->item_count; i++)
        format_adjust_badge(app, &app->items[i]);
}

/* system.autotime defaults on. system.clock24 defaults off (12-hour).
   system.timezone keeps the image default, America/New_York, until the
   user picks another. Reads stay local. NTP is reapplied in the background. */
static void load_clock_prefs(App *app)
{
    char buf[80];
    const char *env_tz;
    if (!app)
        return;
    app->auto_time = 1;
    app->clock_24 = 0;
    app->clock_edit = 0;
    str_copy(app->timezone, sizeof(app->timezone), "America/New_York");
    env_tz = getenv("TZ");
    if (env_tz && env_tz[0])
        str_copy(app->timezone, sizeof(app->timezone), env_tz);
    if (app->dump_mode)
        return;
    buf[0] = '\0';
    if (rediviva_get("system.autotime", buf, sizeof(buf)) == 0 && buf[0]) {
        if (strcmp(buf, "0") == 0 || strcmp(buf, "false") == 0 || strcmp(buf, "off") == 0)
            app->auto_time = 0;
    }
    buf[0] = '\0';
    if (rediviva_get("system.clock24", buf, sizeof(buf)) == 0 && buf[0]) {
        if (strcmp(buf, "1") == 0 || strcmp(buf, "true") == 0 || strcmp(buf, "on") == 0)
            app->clock_24 = 1;
        else
            app->clock_24 = 0;
    }
    buf[0] = '\0';
    if (rediviva_get("system.timezone", buf, sizeof(buf)) == 0 && buf[0])
        str_copy(app->timezone, sizeof(app->timezone), buf);
    setenv("TZ", app->timezone, 1);
    tzset();
    clock_apply_ntp(app->auto_time);
}

static void load_prefs(App *app)
{
    char buf[64];
    int derived;
    int restored = 0;
    app->brightness_step = 8;
    app->stick_led = STICK_LED_MEDIUM;
    app->menu_volume = 10;
    app->sleep_minutes = 5;
    app->rumble_on = 1;
    load_clock_prefs(app);
    if (!app || app->dump_mode)
        return;
    buf[0] = '\0';
    /* display.brightness is the percent (5-100). The badge is that value
     * as a step from 1 to 20. backlight.level used to be Onion's 1-10. */
    if (rediviva_get("display.brightness", buf, sizeof(buf)) == 0 && buf[0]) {
        int percent = atoi(buf);
        if (percent >= 5 && percent <= 100) {
            apply_brightness_percent(app, percent);
            restored = 1;
        }
    }
    if (!restored) {
        buf[0] = '\0';
        if (rediviva_get("backlight.level", buf, sizeof(buf)) == 0 && buf[0]) {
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
    if (rediviva_get("audio.menu", buf, sizeof(buf)) == 0 && buf[0]) {
        int volume = atoi(buf);
        if (volume < 0)
            volume = 0;
        if (volume > 20)
            volume = 20;
        app->menu_volume = volume;
    }
    buf[0] = '\0';
    if (rediviva_get("system.sleep.minutes", buf, sizeof(buf)) == 0 && buf[0])
        app->sleep_minutes = SLEEP_CHOICES[sleep_index(atoi(buf))];
    buf[0] = '\0';
    /* rumble.enabled missing means on, matching 020-rumble and the splash. */
    if (rediviva_get("rumble.enabled", buf, sizeof(buf)) == 0 && buf[0]) {
        if (strcmp(buf, "0") == 0)
            app->rumble_on = 0;
        else
            app->rumble_on = 1;
    }
    buf[0] = '\0';
    if (rediviva_get("analogsticks.brightness", buf, sizeof(buf)) == 0 && buf[0])
        app->stick_led = stick_led_index(buf);
}

/* ratings.cfg ships next to the themes. A host build keeps it under data/
   while ONION_SHARE points at the source tree. */
static void load_ratings(App *app)
{
    char installed[576];
    char source[576];
    const char *used = NULL;
    ratings_init(&app->ratings);
    snprintf(installed, sizeof(installed), "%s/ratings.cfg", app->share_dir);
    snprintf(source, sizeof(source), "%s/data/ratings.cfg", app->share_dir);
    if (file_exists(installed))
        used = installed;
    else if (file_exists(source))
        used = source;
    else {
        fprintf(stderr, "onion-launcher: ratings: no ratings.cfg beside %s\n", app->share_dir);
        return;
    }
    ratings_load(&app->ratings, used, &app->catalog);
}

static int app_init(App *app, int dump_mode)
{
    char recent_path[576];
    char favorite_path[576];
    memset(app, 0, sizeof(*app));
    app->dump_mode = dump_mode;
    app->items = calloc(UI_MAX_ITEMS, sizeof(Item));
    if (!app->items)
        return -1;
    proc_job_init(&app->job);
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
    catalog_load(&app->catalog, app->systems_path, app->rom_prefix[0] ? app->rom_prefix : NULL);
    load_ratings(app);
    load_saved_theme(app);
    load_prefs(app);
    rebuild_home(app);
    apply_stick_leds(app);
    return 0;
}

static void app_shutdown(App *app)
{
    proc_cancel(&app->job);
    catalog_scan_cache_clear();
    eslist_cache_clear();
    free(app->items);
    app->items = NULL;
    free(app->info_game.desc);
    app->info_game.desc = NULL;
    free(app->info_lines);
    app->info_lines = NULL;
    clear_cache(app);
    close_preview_fonts(app);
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
    close_menu_audio(app);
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

static SDL_Texture *cached_text(App *app, TTF_Font *font, const char *text, SDL_Color color, int *w, int *h)
{
    int i;
    int slot = 0;
    SDL_Surface *surface;
    SDL_Texture *tex;
    if (!app || !font || !text || !text[0])
        return NULL;
    for (i = 0; i < TEXT_CACHE_SLOTS; i++) {
        TextCache *hit = &app->text_cache[i];
        if (hit->tex && hit->font == font && hit->r == color.r && hit->g == color.g && hit->b == color.b &&
            hit->a == color.a && strcmp(hit->text, text) == 0) {
            hit->used = ++app->text_clock;
            if (w)
                *w = hit->w;
            if (h)
                *h = hit->h;
            return hit->tex;
        }
        if (!hit->tex)
            slot = i;
        else if (app->text_cache[slot].tex && hit->used < app->text_cache[slot].used)
            slot = i;
    }
    surface = TTF_RenderUTF8_Blended(font, text, color);
    if (!surface)
        return NULL;
    tex = SDL_CreateTextureFromSurface(app->renderer, surface);
    if (!tex) {
        SDL_FreeSurface(surface);
        return NULL;
    }
    if (app->text_cache[slot].tex)
        SDL_DestroyTexture(app->text_cache[slot].tex);
    app->text_cache[slot].font = font;
    str_copy(app->text_cache[slot].text, sizeof(app->text_cache[slot].text), text);
    app->text_cache[slot].r = color.r;
    app->text_cache[slot].g = color.g;
    app->text_cache[slot].b = color.b;
    app->text_cache[slot].a = color.a;
    app->text_cache[slot].tex = tex;
    app->text_cache[slot].w = surface->w;
    app->text_cache[slot].h = surface->h;
    app->text_cache[slot].used = ++app->text_clock;
    if (w)
        *w = surface->w;
    if (h)
        *h = surface->h;
    SDL_FreeSurface(surface);
    return tex;
}

static void blit_text(App *app, SDL_Texture *texture, int x, int y, int w, int h)
{
    SDL_Rect dest;
    if (!texture)
        return;
    dest.x = x;
    dest.y = y;
    dest.w = w;
    dest.h = h;
    SDL_RenderCopy(app->renderer, texture, NULL, &dest);
}

static void draw_text(App *app, TTF_Font *font, const char *text, int x, int y, SDL_Color color, int max_w)
{
    char clipped[192];
    const ThemeShadow *shadow;
    SDL_Texture *texture;
    int tw = 0;
    int th = 0;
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
        texture = cached_text(app, font, clipped, sc, &tw, &th);
        blit_text(app, texture, x + shadow->dx, y + shadow->dy, tw, th);
    }
    texture = cached_text(app, font, clipped, color, &tw, &th);
    blit_text(app, texture, x, y, tw, th);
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

static int battery_charging(void)
{
    char status[32] = "";
    FILE *file = fopen("/sys/class/power_supply/battery/status", "r");
    if (!file)
        return 0;
    if (!fgets(status, sizeof(status), file))
        status[0] = '\0';
    fclose(file);
    return strncmp(status, "Charging", 8) == 0;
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
    if (app->view == VIEW_SETTINGS || app->view == VIEW_DEVICE || app->view == VIEW_SYSTEM ||
        app->view == VIEW_HIDDEN) {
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

static void fill_box(SDL_Renderer *renderer, int x, int y, int w, int h, SDL_Color c)
{
    SDL_Rect r = {x, y, w, h};
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, 255);
    SDL_RenderFillRect(renderer, &r);
}

/* Header clock, minute resolution. The idle loop compares this string
   and sleeps until the next minute instead of redrawing at 60 Hz. */
static void format_clock_text(const App *app, char *clock, size_t clock_len)
{
    time_t now;
    struct tm local;

    if (!clock || clock_len == 0)
        return;
    clock[0] = '\0';
    if (!app)
        return;
    now = time(NULL);
    if (!localtime_r(&now, &local))
        return;
    if (app->clock_24)
        strftime(clock, clock_len, "%H:%M", &local);
    else if (strftime(clock, clock_len, "%I:%M %p", &local) > 0 && clock[0] == '0')
        memmove(clock, clock + 1, strlen(clock));
}

/* Clock and percent. The battery widget and the title clip share this string. */
static void format_status_text(const App *app, char *text, size_t text_len)
{
    char clock[16];
    int battery;

    if (!text || text_len == 0)
        return;
    text[0] = '\0';
    clock[0] = '\0';
    if (!app)
        return;
    if (app->theme.clock_visible)
        format_clock_text(app, clock, sizeof(clock));
    battery = battery_percent();
    if (battery >= 0 && app->theme.battery_visible) {
        if (clock[0])
            snprintf(text, text_len, "%s  %d%%", clock, battery);
        else
            snprintf(text, text_len, "%d%%", battery);
    } else if (clock[0]) {
        snprintf(text, text_len, "%s", clock);
    }
}

static SDL_Color status_ink(const App *app)
{
    if (app->theme.icon.set)
        return color_of(app->theme.icon, 0xD8, 0xBC, 0x7E);
    return color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
}

static SDL_Color contrast_fill(SDL_Color fill, SDL_Color background)
{
    Rgb adjusted = contrast_adjust_ui((Rgb){fill.r, fill.g, fill.b},
                                      (Rgb){background.r, background.g, background.b});
    fill.r = adjusted.r;
    fill.g = adjusted.g;
    fill.b = adjusted.b;
    return fill;
}

#define WIFI_ICON 18

static float clampf(float value, float lo, float hi)
{
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

/* Distance to a 90-degree arc with round caps. Angles are 45 to 135 degrees. */
static float dist_wifi_arc(float px, float py, float cx, float cy, float radius)
{
    float dx = px - cx;
    float dy = cy - py;
    float ang = atan2f(dy, dx);
    float r = sqrtf(dx * dx + dy * dy);
    float a0 = 45.0f * (float)M_PI / 180.0f;
    float a1 = 135.0f * (float)M_PI / 180.0f;
    float ex;
    float ey;
    float d0;
    float d1;

    if (ang >= a0 && ang <= a1)
        return fabsf(r - radius);
    ex = cx + radius * cosf(a0);
    ey = cy - radius * sinf(a0);
    d0 = sqrtf((px - ex) * (px - ex) + (py - ey) * (py - ey));
    ex = cx + radius * cosf(a1);
    ey = cy - radius * sinf(a1);
    d1 = sqrtf((px - ex) * (px - ex) + (py - ey) * (py - ey));
    return d0 < d1 ? d0 : d1;
}

/* White Wi-Fi fan with per-pixel coverage. Tint happens at draw time. */
static SDL_Texture *make_wifi_glyph(SDL_Renderer *renderer)
{
    SDL_Surface *surface;
    SDL_Texture *tex;
    int x;
    int y;
    const float size = (float)WIFI_ICON;
    const float cx = size * 0.5f;
    const float cy = size * 0.84f;
    const float stroke = size * 0.11f;
    const float dot_r = size * 0.09f;
    const float radii[3] = {size * 0.30f, size * 0.53f, size * 0.76f};

    if (!renderer)
        return NULL;
    surface = SDL_CreateRGBSurfaceWithFormat(0, WIFI_ICON, WIFI_ICON, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surface)
        return NULL;
    SDL_LockSurface(surface);
    for (y = 0; y < WIFI_ICON; y++) {
        unsigned char *row = (unsigned char *)surface->pixels + y * surface->pitch;
        for (x = 0; x < WIFI_ICON; x++) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            float dist = sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy)) - dot_r;
            float coverage;
            int i;
            unsigned char *pixel = row + x * 4;
            for (i = 0; i < 3; i++) {
                float arc = dist_wifi_arc(px, py, cx, cy, radii[i]) - stroke * 0.5f;
                if (arc < dist)
                    dist = arc;
            }
            coverage = clampf(0.5f - dist, 0.0f, 1.0f);
            pixel[0] = 255;
            pixel[1] = 255;
            pixel[2] = 255;
            pixel[3] = (unsigned char)(coverage * 255.0f + 0.5f);
        }
    }
    SDL_UnlockSurface(surface);
    tex = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (tex)
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return tex;
}

/* Wi-Fi fan, 18 px, tinted with the status ink. Cached until the renderer resets. */
static void draw_wifi_glyph(App *app, int cx, int cy, SDL_Color ink)
{
    SDL_Rect dest;
    if (!app->wifi_glyph)
        app->wifi_glyph = make_wifi_glyph(app->renderer);
    if (!app->wifi_glyph)
        return;
    dest.x = cx - WIFI_ICON / 2;
    dest.y = cy - WIFI_ICON / 2;
    dest.w = WIFI_ICON;
    dest.h = WIFI_ICON;
    SDL_SetTextureColorMod(app->wifi_glyph, ink.r, ink.g, ink.b);
    SDL_SetTextureAlphaMod(app->wifi_glyph, 255);
    SDL_RenderCopy(app->renderer, app->wifi_glyph, NULL, &dest);
}

/* Clock, percent, and a battery drawn in code, right-aligned in the top bar.
   The battery is a 28x14 body with a 3x6 tip; the fill steps in fifths.
   Show Battery, Show Clock, and Show Wi-Fi hide the whole indicator. */
static void draw_battery_widget(App *app)
{
    static const SDL_Color white = {255, 255, 255, 255};
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color green = contrast_fill(color_of(app->theme.battery_green, 139, 195, 74), page);
    SDL_Color amber = contrast_fill(color_of(app->theme.battery_amber, 242, 193, 78), page);
    SDL_Color red = contrast_fill(color_of(app->theme.battery_red, 229, 96, 77), page);
    SDL_Color ink = status_ink(app);
    TTF_Font *font = app->font_small;
    int battery = battery_percent();
    int show_battery = battery >= 0 && app->theme.battery_visible;
    int x = SCREEN_W - 16 - 31;
    int y = 30 - 7;
    int text_w = 0;
    int text_h = 0;
    int text_right;
    char text[32];

    if (show_battery)
    {
        int bars = (battery + 19) / 20;
        SDL_Color fill = bars >= 3 ? green : (bars == 2 ? amber : red);
        fill_box(app->renderer, x, y, 28, 2, ink);
        fill_box(app->renderer, x, y + 12, 28, 2, ink);
        fill_box(app->renderer, x, y, 2, 14, ink);
        fill_box(app->renderer, x + 26, y, 2, 14, ink);
        fill_box(app->renderer, x + 28, y + 4, 3, 6, ink);
        if (bars > 0)
            fill_box(app->renderer, x + 3, y + 3, 22 * bars / 5, 8, fill);
        if (battery_charging())
        {
            float cx = x + 14.0f;
            float cy = y + 7.0f;
            SDL_Vertex bolt[6] = {
                {{cx + 2, cy - 6}, white, {0, 0}},
                {{cx - 4, cy + 1}, white, {0, 0}},
                {{cx + 1, cy + 1}, white, {0, 0}},
                {{cx - 2, cy + 6}, white, {0, 0}},
                {{cx + 4, cy - 1}, white, {0, 0}},
                {{cx - 1, cy - 1}, white, {0, 0}},
            };
            SDL_RenderGeometry(app->renderer, NULL, bolt, 6, NULL, 0);
        }
    }

    format_status_text(app, text, sizeof(text));
    text_right = show_battery ? x - 6 : SCREEN_W - 16;
    if (font && text[0] && TTF_SizeUTF8(font, text, &text_w, &text_h) == 0)
        draw_text(app, font, text, text_right - text_w, 30 - text_h / 2, ink, text_w + 4);
    if (app->wifi_link_up && app->theme.wifi_visible) {
        int wifi_x = text_right - text_w - 16;
        if (wifi_x < 16)
            wifi_x = 16;
        /* 18 px fan, vertically centered with the clock at y=30. */
        draw_wifi_glyph(app, wifi_x, 30, ink);
    }
}

/* Home and the console grid keep the short select/back line. The password
   keypad has its own words. Every other screen uses list_hints(). */
static const char *footer_legend(const App *app)
{
    if (!app)
        return "A Select  |  B Back";
    if (app->view == VIEW_INFO)
        return app->info_can_scroll ? "A Launch  |  B Back  |  Up/Down Scroll" : "A Launch  |  B Back";
    if (app->view == VIEW_KEYPAD)
        return "A Type | B Back";
    if (app->view == VIEW_HEX)
        return "A Done  |  B Back";
    if (app->view == VIEW_THEME_CREATE)
        return "A Select | B Back | Y Half | L1/R1 Screen";
    if (app->view == VIEW_THEME_APPLY)
        return "A Choose  |  B Back";
    if (app->view == VIEW_HOME || app->view == VIEW_SYSTEMS)
        return "A Select  |  B Back";
    return list_hints(app);
}

/* One footer. Hint face, hint color, x=16, and the same top for the legend
   and the page counter. The legend stops short of the counter. */
static void draw_onion_footer(App *app, const char *legend, const char *page_text)
{
    SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Color page = color_of(app->theme.page_color, 0xD8, 0xBC, 0x7E);
    int y = onion_footer_top(SCREEN_H);
    int page_w = 0;
    int page_h = 0;
    int room = SCREEN_W - 32;

    blit_asset(app, app->theme.asset_footer, 0, 420, NULL, NULL);
    if (page_text && page_text[0] && app->font_small &&
        TTF_SizeUTF8(app->font_small, page_text, &page_w, &page_h) == 0 && page_w > 0) {
        room = SCREEN_W - 16 - page_w - 16 - 24;
        if (room < 160)
            room = 160;
    }
    if (!app->theme.hide_hints && legend && legend[0] && app->font_small) {
        int legend_w = 0;
        int legend_h = 0;
        int clip = 0;
        const char *shown = legend;
        /* Split screens keep the legend in the left half. */
        if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
            room = 320 - 16 - 8;
            /* Drop " Screen" if the creator legend is wider than that half. */
            if (app->view == VIEW_THEME_CREATE &&
                TTF_SizeUTF8(app->font_small, shown, &legend_w, &legend_h) == 0 && legend_w > room)
                shown = "A Select | B Back | Y Half | L1/R1";
        }
        if (TTF_SizeUTF8(app->font_small, shown, &legend_w, &legend_h) == 0 && legend_w > room)
            clip = room;
        draw_text(app, app->font_small, shown, 16, y, hint, clip);
    }
    draw_page_counter(app, page_text, y, page);
}

/* Width of the title before it meets the clock. 460 is the old overflow clip.
   A wider clock, or the wifi glyph, shrinks it. */
static int title_clip_width(const App *app)
{
    char status[32];
    int text_w = 0;
    int text_h = 0;
    int battery_x = SCREEN_W - 16 - 31;
    int left = battery_x;
    int max_w;
    int title_x = onion_title_rect(0, 0, 0).x;

    if (!app)
        return 460;
    format_status_text(app, status, sizeof(status));
    if (app->font_small && status[0] &&
        TTF_SizeUTF8(app->font_small, status, &text_w, &text_h) == 0)
        left = battery_x - 6 - text_w;
    if (app->wifi_link_up && app->theme.wifi_visible)
        left -= 28;
    if (!app->theme.battery_visible)
        left += 31;
    left -= 12;
    max_w = left - title_x;
    if (max_w > 460)
        max_w = 460;
    if (max_w < 80)
        max_w = 80;
    return max_w;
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
    if (app->view == VIEW_HOME || app->view == VIEW_KEYPAD || app->view == VIEW_RECENTS ||
        app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY)
        return 0;
    if (layout_grid(app))
        return 0;
    return 1;
}

/* Wi-Fi, Bluetooth, and Services rows are actions and names, not icon
   stems with matching PNGs. A missing texture must not fall back to the
   2-letter glyph box, and the label must not keep that box's padding. */
static int list_allows_glyph(const App *app)
{
    if (!app)
        return 0;
    return app->view != VIEW_WIFI && app->view != VIEW_BLUETOOTH &&
           app->view != VIEW_SERVICES;
}

/* Every titled screen uses this. Title face and title color, placed by
   onion_title_rect(). A long name is ellipsized so it stays clear of the clock. */
static void draw_onion_title(App *app)
{
    TTF_Font *font = app->font_title ? app->font_title : app->font;
    OnionRect place;
    SDL_Color ink = color_of(app->theme.title_color, 0xF4, 0xEB, 0xDD);
    char shown[192];
    int text_w = 0;
    int text_h = 0;
    int max_w;
    if (!font || !app->title[0])
        return;
    if (TTF_SizeUTF8(font, app->title, &text_w, &text_h) != 0)
        return;
    max_w = title_clip_width(app);
    place = onion_title_rect(text_w, text_h, max_w);
    ellipsize_text(font, app->title, max_w, shown, sizeof(shown));
    draw_text(app, font, shown, place.x, place.y, ink, max_w);
}

/* Load the four badge pictures once for this theme. A missing file stays
   empty: the tile gets no badge and no box. The active theme wins. The
   Default theme under the share directory is the fallback, same as a font
   that the active theme does not ship. */
static void ensure_rating_badges(App *app)
{
    PlayRating level;
    if (!app || app->rating_loaded)
        return;
    if (!app->renderer)
        return;
    app->rating_loaded = 1;
    for (level = RATING_GREAT; level <= RATING_EXPERIMENTAL; level++) {
        char path[576];
        const char *name = ratings_icon_name(level);
        SDL_Texture *tex;
        path[0] = '\0';
        if (!name || !theme_asset_or_default(&app->theme, app->share_dir, name, path, sizeof(path)))
            continue;
        tex = IMG_LoadTexture(app->renderer, path);
        if (!tex) {
            fprintf(stderr, "onion-launcher: rating badge did not load: %s\n", path);
            continue;
        }
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        app->rating_tex[level] = tex;
    }
}

/* The approved sticker is a 25x15 capsule with a 1 px ring outside it, so
   the Default file is 27x17. Its top-right corner sits 1 px in from the
   art's right edge and 2 px below the art's top. That puts the capsule
   2 px in and 3 px down, just under the focus bracket. Any theme picture
   uses that same corner, and the copy is clipped to the art box. */
static void draw_rating_badge(App *app, const Item *item, SDL_Rect art)
{
    const System *system;
    PlayRating level;
    SDL_Texture *tex;
    SDL_Rect dest;
    int tex_w = 0;
    int tex_h = 0;
    if (!app || !item || item->kind != KIND_SYSTEM)
        return;
    if (item->system_index < 0 || item->system_index >= app->catalog.system_count)
        return;
    if (art.w < 1 || art.h < 1)
        return;
    system = &app->catalog.systems[item->system_index];
    level = ratings_lookup(&app->ratings, system->name);
    if (level == RATING_NONE)
        return;
    tex = app->rating_tex[level];
    if (!tex)
        return;
    SDL_QueryTexture(tex, NULL, NULL, &tex_w, &tex_h);
    if (tex_w < 1 || tex_h < 1)
        return;
    dest.w = tex_w;
    dest.h = tex_h;
    dest.x = art.x + art.w - 1 - tex_w;
    dest.y = art.y + 2;
    SDL_RenderSetClipRect(app->renderer, &art);
    SDL_RenderCopy(app->renderer, tex, NULL, &dest);
    SDL_RenderSetClipRect(app->renderer, NULL);
}

/* Console list: four columns, two rows, icons at their real size.
   The label uses the grid font and sits in the clear band under the glyph.
   The picture is not swapped for a selected asset on Default: there is no
   icons/sel set, and gridSelected is charcoal on the charcoal page, so a
   label recolor through label_ink() draws the same ivory as the idle label.
   Corner brackets and a highlight-colored caption mark the focus instead.
   The caption calls caption_ink(), which the home screen calls too.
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
    ensure_rating_badges(app);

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
            /* Empty-library guide lines have no icon. Stack them instead
               of drawing every line on the same row. */
            if (labels && item->label[0])
                draw_text(app, labels, item->label, 16, row_y[0] + 24 + i * 28,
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
        draw_rating_badge(app, item, dest);
        if (!app->theme.hide_icon_labels && labels && item->label[0]) {
            int text_w = 0;
            int text_h = 0;
            int text_x = dest.x;
            TTF_Font *used = labels;
            SDL_Color ink = caption_ink(app, selected);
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
    draw_onion_footer(app, footer_legend(app), page_text);
}

/* Onion's main menu, from the theme preview that matches MainUI:
   the top decoration is centered on y=30, icons sit in four fixed slots,
   and labels are drawn at y=268. Selection is the -f icon, not a filled bar.
   The selected caption uses caption_ink(), the same helper as the grid. */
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
            SDL_Color ink = caption_ink(app, selected);
            if (TTF_SizeUTF8(labels, item->label, &text_w, &text_h) == 0)
                text_x = slot_x[i] + (icon_w - text_w) / 2;
            draw_text(app, labels, item->label, text_x, 268, ink, 0);
        }
    }

    draw_onion_title(app);
    draw_battery_widget(app);
    draw_onion_footer(app, footer_legend(app), NULL);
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

/* IMG_LoadTexture failures used to disappear. Log the path once per launch
   so a bad PNG on Favorites is visible in the boot journal. */
static void log_art_load_failure(const char *path)
{
    static char last[512];
    const char *err;
    if (!path || !path[0] || strcmp(last, path) == 0)
        return;
    str_copy(last, sizeof(last), path);
    err = IMG_GetError();
    fprintf(stderr, "onion-launcher: art did not load: %s (%s)\n", path, err ? err : "");
}

static int list_shows_art(const App *app)
{
    return app->view == VIEW_GAMES || app->view == VIEW_FAVORITES;
}

static SDL_Color rating_ink(const App *app, float rating)
{
    if (rating >= 0.70f)
        return color_of(app->theme.battery_green, 139, 195, 74);
    if (rating >= 0.40f)
        return color_of(app->theme.battery_amber, 242, 193, 78);
    return color_of(app->theme.battery_red, 229, 96, 77);
}

/* Room kept under every cover for the rating line. The hint face, then
   4px above the words and 2px before the footer bar. The gap is reserved
   even when this row has no rating, so a cover does not drop when the
   label is absent. */
static int list_rating_reserve(const App *app)
{
    int line = 16;
    if (app && app->font_small) {
        line = TTF_FontHeight(app->font_small);
        if (line < 1)
            line = 16;
    }
    return line + 6;
}

/* The art column, bottom-right. slot is the largest box a cover may use.
   label_y is the top of the rating line, the same on every row. */
static void list_art_anchor(const App *app, SDL_Rect *slot, int *label_y)
{
    int reserve = list_rating_reserve(app);
    int box_w = (SCREEN_W * 2) / 5;
    slot->x = SCREEN_W - box_w;
    slot->y = ONION_LIST_TOP;
    slot->w = box_w;
    slot->h = (ONION_LIST_LIMIT - ONION_LIST_TOP) - reserve;
    if (slot->h < 1)
        slot->h = 1;
    if (label_y)
        *label_y = slot->y + slot->h + 4;
}

static void draw_rating_caption(App *app, int center_x, int center_w, int y, float rating)
{
    const char *label = eslist_rating_label(1, rating);
    int tw = 0;
    int th = 0;
    int x;
    if (!label || !app->font_small)
        return;
    if (TTF_SizeUTF8(app->font_small, label, &tw, &th) != 0)
        return;
    x = center_x + (center_w - tw) / 2;
    if (x < 4)
        x = 4;
    if (x + tw > SCREEN_W - 4)
        x = SCREEN_W - 4 - tw;
    draw_text(app, app->font_small, label, x, y, rating_ink(app, rating), 0);
}

/* Fit the selected row's art into the shared box and pin it to the
   bottom-right, just above the footer. The picture keeps its own aspect.
   A short cover leaves empty space above it, and the rating line stays
   put whether or not this row has a rating, so the words are not drawn
   on the highlighted row and covers do not jump. Labels are not moved
   aside: the art may cover them. No art and no rating draws nothing.
   No art with a rating draws a frame in the slot and the label in the
   same place. */
static void draw_list_art(App *app, const Item *item)
{
    SDL_Texture *art = NULL;
    SDL_Rect dest;
    SDL_Rect slot;
    int aw = 0;
    int ah = 0;
    int label_y = 0;
    if (!list_shows_art(app) || !item)
        return;
    list_art_anchor(app, &slot, &label_y);
    /* A cover already in the texture cache draws even during a hold.
       An uncached decode waits until rapid scrolling pauses. */
    if (item->image[0]) {
        art = cached_texture_hit(app, item->image);
        if (!art && app->art_hold && !app->dump_mode && !SDL_TICKS_PASSED(SDL_GetTicks(), app->art_ready_ms))
            return;
        if (!art && file_exists(item->image)) {
            art = cached_texture(app, item->image);
            if (!art)
                log_art_load_failure(item->image);
        }
    } else if (app->art_hold && !app->dump_mode && !SDL_TICKS_PASSED(SDL_GetTicks(), app->art_ready_ms)) {
        return;
    }
    if (art) {
        SDL_QueryTexture(art, NULL, NULL, &aw, &ah);
        fit_inside(aw, ah, slot.x, slot.y, slot.w, slot.h, &dest);
        dest.x = slot.x + slot.w - dest.w;
        dest.y = slot.y + slot.h - dest.h;
        SDL_RenderCopy(app->renderer, art, NULL, &dest);
        if (item->has_rating)
            draw_rating_caption(app, dest.x, dest.w, label_y, item->rating);
        return;
    }
    if (!item->has_rating)
        return;
    dest.x = slot.x + 10;
    dest.y = slot.y + 10;
    dest.w = slot.w - 20;
    dest.h = slot.h - 10;
    if (dest.w > 4 && dest.h > 4) {
        SDL_Color edge = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
        SDL_SetRenderDrawColor(app->renderer, edge.r, edge.g, edge.b, 255);
        SDL_RenderDrawRect(app->renderer, &dest);
    }
    draw_rating_caption(app, dest.x, dest.w, label_y, item->rating);
}

static int adjuster_kind(ItemKind kind)
{
    return kind == KIND_BRIGHTNESS || kind == KIND_MENUSOUND || kind == KIND_SLEEP ||
           kind == KIND_RUMBLE || kind == KIND_STICKLED || kind == KIND_CLOCK_TOGGLE;
}

static SDL_Color badge_ink_for(const App *app, const Item *item, SDL_Color surface)
{
    SDL_Color on_dark;
    SDL_Color on_light;
    if (item && item->badge[0] &&
        (strcmp(item->badge, "Connected") == 0 || strcmp(item->badge, "Saved") == 0 ||
         strcmp(item->badge, "Enabled") == 0 || strcmp(item->badge, "Active") == 0)) {
        on_dark = sdl_rgb(139, 195, 74);
        on_light = sdl_rgb(0x0A, 0x4F, 0x22);
    } else {
        on_dark = color_of(app->theme.hint_color, 220, 224, 230);
        on_light = sdl_rgb(0x2B, 0x2A, 0x28);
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

/* Box one field of a value such as "2:35 PM" or "Nov 17, 2026".
   field is 1-based. The box is the glyph ink plus 3 px, and it stops 1 px
   short of a neighboring ':' or ',' so those stay visible on the row. */
static void draw_edit_fields(App *app, TTF_Font *font, const char *value, int field, int x, int text_y, SDL_Rect row, SDL_Color ink)
{
    char prefix[96];
    int len;
    int i = 0;
    int n = 0;
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color ivory = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    if (!font || !value)
        return;
    len = (int)strlen(value);
    while (i < len) {
        int start = i;
        int alnum = isalnum((unsigned char)value[i]) != 0;
        while (i < len && (isalnum((unsigned char)value[i]) != 0) == alnum)
            i++;
        if (!alnum)
            continue;
        n++;
        if (n == field) {
            int x0 = 0;
            int x1 = 0;
            int h = 0;
            int minx = 0;
            int maxx = 0;
            int miny = 0;
            int maxy = 0;
            int adv = 0;
            int ink_l;
            int ink_r;
            int lim_l = -10000;
            int lim_r = 10000;
            char piece[32];
            SDL_Rect box;
            memcpy(prefix, value, (size_t)start);
            prefix[start] = '\0';
            if (start > 0)
                TTF_SizeUTF8(font, prefix, &x0, &h);
            memcpy(prefix, value, (size_t)i);
            prefix[i] = '\0';
            TTF_SizeUTF8(font, prefix, &x1, &h);
            ink_l = x0;
            ink_r = x1;
            if (TTF_GlyphMetrics(font, (Uint16)(unsigned char)value[start], &minx, &maxx, &miny, &maxy, &adv) == 0)
                ink_l = x0 + minx;
            if (TTF_GlyphMetrics(font, (Uint16)(unsigned char)value[i - 1], &minx, &maxx, &miny, &maxy, &adv) == 0)
                ink_r = x1 - adv + maxx;
            if (start > 0 && value[start - 1] != ' ' &&
                TTF_GlyphMetrics(font, (Uint16)(unsigned char)value[start - 1], &minx, &maxx, &miny, &maxy, &adv) == 0)
                lim_l = x0 - adv + maxx + 1;
            if (i < len && value[i] != ' ' &&
                TTF_GlyphMetrics(font, (Uint16)(unsigned char)value[i], &minx, &maxx, &miny, &maxy, &adv) == 0)
                lim_r = x1 + minx - 1;
            box.x = ink_l - 3 < lim_l ? lim_l : ink_l - 3;
            box.w = (ink_r + 3 > lim_r ? lim_r : ink_r + 3) - box.x;
            box.x += x;
            box.y = row.y + 6;
            box.h = row.h - 12;
            if (box.h < 8)
                box.h = 8;
            SDL_SetRenderDrawColor(app->renderer, page.r, page.g, page.b, 255);
            SDL_RenderFillRect(app->renderer, &box);
            draw_text(app, font, value, x, text_y, ink, 400);
            memcpy(piece, value + start, (size_t)(i - start));
            piece[i - start] = '\0';
            draw_text(app, font, piece, x + x0, text_y, ivory, 200);
        }
    }
}

/* Favorites, Settings, and game lists share the text list: the shared title,
   the battery widget, a list row under the selection, and the shared footer.
   Box art is the same rectangle on every console.
   Recents is a two-tile page and does not use this drawer. */
static void draw_onion_text_list(App *app)
{
    int page = page_size(app);
    int i;
    SDL_Color text = color_of(app->theme.list_color, 255, 255, 255);
    const Item *selected_item = (app->item_count > 0 && app->selected >= 0 && app->selected < app->item_count)
                                    ? &app->items[app->selected]
                                    : NULL;
    char page_text[32];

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
        SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
        SDL_Color ink = index == app->selected ? selected_ink(app) : text;
        int row_y;
        int label_w;
        int edit_field = (app->clock_edit && index == app->selected) ? app->clock_field + 1 : 0;
        if (index >= app->item_count || index < 0)
            break;
        item = &app->items[index];
        row_y = ONION_LIST_TOP + i * ONION_LIST_ROW;
        if (item->disabled)
            ink = hint;
        if (index == app->selected && !item->disabled)
            blit_asset(app, app->theme.asset_list_row, 0, row_y, NULL, NULL);
        icon_path_for_item(app, item, index == app->selected, icon, sizeof(icon));
        texture = cached_texture(app, icon);
        if (texture || (item->icon_stem[0] && list_allows_glyph(app))) {
            SDL_Rect dest;
            dest.w = 40;
            dest.h = 40;
            if (app->theme.text_size == 0) {
                dest.w = 32;
                dest.h = 32;
            } else if (app->theme.text_size == 2 && !view_keeps_medium_captions(app)) {
                dest.w = 48;
                dest.h = 48;
            }
            dest.x = 16;
            dest.y = row_y + (ONION_LIST_ROW - dest.h) / 2;
            if (texture)
                SDL_RenderCopy(app->renderer, texture, NULL, &dest);
            else
                draw_glyph(app, item->icon_stem, item->label, dest, icon_ink(app));
            text_x = dest.x + dest.w + 12;
        }
        if ((app->view == VIEW_WIFI && strcmp(item->icon_stem, "ssid") == 0) ||
            (app->view == VIEW_BLUETOOTH && strcmp(item->icon_stem, "btdev") == 0))
            text_x += 24;
        /* Full width. Art may cover the tail. 28 + 596 + 16 = 640. */
        label_w = SCREEN_W - text_x - 16;
        if (item->badge[0]) {
            int badge_w = 0;
            int badge_h = 0;
            int pad = (adjuster_kind(item->kind) && !item->disabled) ? 16 : 0;
            TTF_Font *badge_font = app->font ? app->font : app->font_small;
            SDL_Color badge_ink = index == app->selected ? ink : badge_ink_for(app, item, row_surface(app, 0));
            if (item->disabled)
                badge_ink = hint;
            if (badge_font && TTF_SizeUTF8(badge_font, item->badge, &badge_w, &badge_h) == 0) {
                int badge_x = text_x + label_w - badge_w - pad;
                int mid_y = row_y + ONION_LIST_ROW / 2;
                int text_y = row_y + (ONION_LIST_ROW - badge_h) / 2;
                SDL_Rect row_box;
                if (badge_x < text_x + 40)
                    badge_x = text_x + 40;
                if (pad) {
                    draw_chevron(app->renderer, badge_x - 14, mid_y, -1, badge_ink);
                    draw_chevron(app->renderer, badge_x + badge_w + 4, mid_y, 1, badge_ink);
                }
                row_box.x = 0;
                row_box.y = row_y;
                row_box.w = SCREEN_W;
                row_box.h = ONION_LIST_ROW;
                if (edit_field > 0)
                    draw_edit_fields(app, badge_font, item->badge, edit_field, badge_x, text_y, row_box, badge_ink);
                else
                    draw_text(app, badge_font, item->badge, badge_x, text_y, badge_ink, badge_w + 4);
                if (badge_x - pad - text_x - 12 < label_w)
                    label_w = badge_x - pad - text_x - 12;
            }
        }
        if (label_w < 40)
            label_w = 40;
        if (app->font)
            TTF_SizeUTF8(app->font, item->label, &text_w, &text_h);
        draw_text(app, app->font, item->label, text_x, row_y + (ONION_LIST_ROW - text_h) / 2, ink, label_w);
    }

    draw_list_art(app, selected_item);

    if (app->item_count > 0)
        snprintf(page_text, sizeof(page_text), "%d/%d", app->selected + 1, app->item_count);
    else
        snprintf(page_text, sizeof(page_text), "0/0");
    draw_onion_footer(app, footer_legend(app), page_text);
}

/* Text-only submenus get thin dividers; the main Settings list keeps its icons. */
static int list_dividers(const App *app)
{
    return app->view == VIEW_WIFI || app->view == VIEW_THEMES ||
           app->view == VIEW_BLUETOOTH || app->view == VIEW_BTINFO || app->view == VIEW_BTAUDIO ||
           app->view == VIEW_SERVICES || app->view == VIEW_NETINFO ||
           app->view == VIEW_CLOCK || app->view == VIEW_TZ || app->view == VIEW_UPGRADE ||
           app->view == VIEW_ABOUT;
}

static const char *list_hints(const App *app)
{
    if (app->view == VIEW_CLOCK && app->clock_edit == CLOCK_EDIT_TIME)
        return "A Select  |  B Back  |  Left/Right HH:MM  |  Up/Down Change";
    if (app->view == VIEW_CLOCK && app->clock_edit == CLOCK_EDIT_DATE)
        return "A Select  |  B Back  |  Left/Right MM-DD-YYYY  |  Up/Down Change";
    if (app->view == VIEW_TZ)
        return "A Select  |  B Back  |  Left/Right Page Up/Down  |  Up/Down +1/-1";
    if (app->view == VIEW_HOME)
        return "A Select";
    if (app->view == VIEW_RECENTS)
        return "A Select  |  B Back  |  Y Favorite  |  Left/Right Page";
    /* Settings can open a folder through this same view. X stays on game lists.
       SEL is the physical Select button. The A button is already "Select". */
    if (app->view == VIEW_FAVORITES)
        return "A Select  |  B Back  |  Y Favorite  |  X Info  |  SEL Sort";
    /* Left/Right already turn a page through list_page(). The footer names
       that, because a long game list is easier to move a page at a time.
       Single spaces around the bars keep this line inside 640 px on Dot
       Matrix, whose hint face is monospaced. */
    if (app->view == VIEW_GAMES && app->back_view != VIEW_SETTINGS)
        return "A Select | B Back | Y Favorite | X Info | Left/Right Page Up/Down";
    if (app->view == VIEW_GAMES)
        return "A Select  |  B Back  |  Y Favorite";
    /* About rows are read-only, so Up/Down have nowhere useful to land.
       Left/Right use the same list_page() path as the time zone list. */
    if (app->view == VIEW_ABOUT)
        return "B Back | Left/Right Page Up/Down";
    if (app->view == VIEW_NETINFO || app->view == VIEW_BTINFO)
        return "B Back";
    if (app->view == VIEW_BTAUDIO) {
        if (app->selected >= 0 && app->selected < app->item_count &&
            strcmp(app->items[app->selected].icon_stem, "bt-sink") == 0)
            return "A Switch  |  B Back";
        return "B Back";
    }
    if (app->view == VIEW_BLUETOOTH && app->selected >= 0 && app->selected < app->item_count &&
        strcmp(app->items[app->selected].icon_stem, "btdev") == 0) {
        if (strcmp(app->items[app->selected].badge, "Connected") == 0)
            return "A Details  |  B Back  |  X Disconnect  |  Y Forget";
        if (strcmp(app->items[app->selected].badge, "Saved") == 0)
            return "A Connect  |  B Back  |  Y Forget";
        return "A Pair  |  B Back";
    }
    if (app->view == VIEW_WIFI && wifi_row_forgettable(app))
        return "A Select  |  B Back  |  Y Forget";
    /* Settings, the clock screen, and the other submenus share this.
       Value rows (brightness, stick LEDs, volume, sleep, automatic time, 24-hour)
       still change with Left/Right; the footer stays the select/back line. */
    return "A Select  |  B Back";
}

static void draw_page_counter(App *app, const char *page_text, int y, SDL_Color color)
{
    int text_w = 0;
    int text_h = 0;
    if (!page_text || !page_text[0] || !app->font_small)
        return;
    if (TTF_SizeUTF8(app->font_small, page_text, &text_w, &text_h) != 0)
        return;
    /* A fixed 56 px slot clips "131/408". Measure and pin the right edge. */
    draw_text(app, app->font_small, page_text, SCREEN_W - text_w - 16, y, color, text_w + 4);
}

/* Chop a caption to max_w and add an ellipsis. Names that already fit are copied. */
static void ellipsize_text(TTF_Font *font, const char *text, int max_w, char *dst, size_t dst_len)
{
    int width = 0;
    int height = 0;
    size_t len;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!text)
        return;
    str_copy(dst, dst_len, text);
    if (!font || max_w <= 0)
        return;
    if (TTF_SizeUTF8(font, dst, &width, &height) != 0 || width <= max_w)
        return;
    len = strlen(dst);
    while (len > 0) {
        len--;
        while (len > 0 && ((unsigned char)dst[len] & 0xC0) == 0x80)
            len--;
        if (len + 4 >= dst_len)
            continue;
        memcpy(dst + len, "...", 4);
        if (TTF_SizeUTF8(font, dst, &width, &height) != 0)
            return;
        if (width <= max_w)
            return;
    }
    str_copy(dst, dst_len, "...");
}

static int path_is_state_shot(const char *path)
{
    return path && (str_ends_with_ci(path, ".state.auto.png") || str_ends_with_ci(path, ".state.png"));
}

/* One Recents tile. The well is the placeholder when the picture is missing
   or did not load. The picture is letterboxed into the square. Brackets sit
   on the square, not on the caption. */
static void draw_recent_tile(App *app, const Item *item, SDL_Rect box, int selected)
{
    SDL_Color well = sdl_rgb(0x1C, 0x1B, 0x1A);
    SDL_Color edge = sdl_rgb(0x3A, 0x36, 0x32);
    TTF_Font *font = app->font_grid ? app->font_grid : app->font;
    char caption[192];
    int text_w = 0;
    int text_h = 0;
    int text_x;
    SDL_Texture *art = NULL;
    const int caption_w = 270;

    fill_box(app->renderer, box.x, box.y, box.w, box.h, well);
    SDL_SetRenderDrawColor(app->renderer, edge.r, edge.g, edge.b, 255);
    SDL_RenderDrawRect(app->renderer, &box);

    if (item->image[0] && file_exists(item->image)) {
        art = cached_texture(app, item->image);
        if (!art)
            log_art_load_failure(item->image);
    }
    if (art) {
        SDL_Rect dest;
        int aw = 0;
        int ah = 0;
        if (path_is_state_shot(item->image))
            SDL_SetTextureScaleMode(art, SDL_ScaleModeNearest);
        SDL_QueryTexture(art, NULL, NULL, &aw, &ah);
        fit_inside(aw, ah, box.x, box.y, box.w, box.h, &dest);
        SDL_RenderCopy(app->renderer, art, NULL, &dest);
    }
    if (selected)
        draw_focus_brackets(app->renderer, box, focus_mark(app));
    if (!font || !item->label[0])
        return;
    ellipsize_text(font, item->label, caption_w, caption, sizeof(caption));
    if (TTF_SizeUTF8(font, caption, &text_w, &text_h) != 0)
        return;
    if (text_w > caption_w)
        text_x = box.x + 4;
    else
        text_x = box.x + (box.w - text_w) / 2;
    draw_text(app, font, caption, text_x, 356, caption_ink(app, selected), 0);
}

/* Two pictures per page. Boxes are 278x278 at (28, 70) and (334, 70).
   An empty slot draws nothing. No games draws one centered line and no page number. */
static void draw_onion_recents(App *app)
{
    static const int box_x[2] = {28, 334};
    int scroll = 0;
    int page = 0;
    int pages = 0;
    int slot;
    char page_text[32];

    draw_background(app);
    draw_onion_title(app);
    draw_battery_widget(app);

    recents_page(app->item_count, app->selected, &scroll, &page, &pages);
    if (pages <= 0) {
        TTF_Font *font = app->font ? app->font : app->font_small;
        const char *message = "No recent games";
        int text_w = 0;
        int text_h = 0;
        SDL_Color ivory = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
        if (font && TTF_SizeUTF8(font, message, &text_w, &text_h) == 0) {
            int y = (ONION_LIST_TOP + ONION_LIST_LIMIT) / 2 - text_h / 2;
            draw_text(app, font, message, (SCREEN_W - text_w) / 2, y, ivory, 0);
        }
    } else {
        for (slot = 0; slot < 2; slot++) {
            int index = scroll + slot;
            SDL_Rect box;
            if (index < 0 || index >= app->item_count)
                continue;
            if (app->items[index].kind != KIND_GAME)
                continue;
            box.x = box_x[slot];
            box.y = 70;
            box.w = 278;
            box.h = 278;
            draw_recent_tile(app, &app->items[index], box, index == app->selected);
        }
    }

    page_text[0] = '\0';
    if (pages > 0)
        snprintf(page_text, sizeof(page_text), "%d/%d", page, pages);
    draw_onion_footer(app, footer_legend(app), page_text[0] ? page_text : NULL);
}

/* True when the highlighted Wi-Fi row is a saved or connected network. */
static int wifi_row_forgettable(const App *app)
{
    const Item *item;
    if (app->view != VIEW_WIFI || app->selected < 0 || app->selected >= app->item_count)
        return 0;
    item = &app->items[app->selected];
    return strcmp(item->icon_stem, "ssid") == 0 &&
           (strcmp(item->badge, "Connected") == 0 || strcmp(item->badge, "Saved") == 0);
}

static char *info_line_at(App *app, int index)
{
    return app->info_lines + (size_t)index * INFO_LINE_CHARS;
}

static void info_clear_lines(App *app)
{
    free(app->info_lines);
    app->info_lines = NULL;
    app->info_line_count = 0;
    app->info_wrapped_w = 0;
}

static const char *utf8_step(const char *p, const char *end)
{
    const char *next = p + 1;
    if (next > end)
        return end;
    while (next < end && ((unsigned char)*next & 0xC0) == 0x80)
        next++;
    return next;
}

static int span_fits(TTF_Font *font, const char *start, const char *end, int max_w)
{
    char buf[INFO_LINE_CHARS];
    int tw = 0;
    int th = 0;
    size_t n = (size_t)(end - start);
    if (n == 0)
        return 1;
    if (n >= sizeof(buf))
        return 0;
    memcpy(buf, start, n);
    buf[n] = '\0';
    if (TTF_SizeUTF8(font, buf, &tw, &th) != 0)
        return 0;
    return tw <= max_w;
}

/* Word wrap into a fixed table. A newline in the gamelist starts a line.
   Lines are measured with the list font so the scrollbar matches the draw. */
static void info_wrap(App *app, TTF_Font *font, const char *text, int max_w)
{
    const char *p;
    info_clear_lines(app);
    app->info_lines = calloc((size_t)INFO_MAX_LINES, INFO_LINE_CHARS);
    if (!app->info_lines)
        return;
    app->info_wrapped_w = max_w;
    if (!text || !text[0] || !font || max_w < 16)
        return;
    p = text;
    while (*p && app->info_line_count < INFO_MAX_LINES) {
        const char *nl = strchr(p, '\n');
        const char *stop = nl ? nl : p + strlen(p);
        const char *cursor = p;
        if (cursor == stop)
            str_copy(info_line_at(app, app->info_line_count++), INFO_LINE_CHARS, "");
        while (cursor < stop && app->info_line_count < INFO_MAX_LINES) {
            const char *scan = cursor;
            const char *last_space = NULL;
            char *slot;
            size_t n;
            while (scan < stop) {
                const char *next = utf8_step(scan, stop);
                if (!span_fits(font, cursor, next, max_w))
                    break;
                if (*scan == ' ')
                    last_space = scan;
                scan = next;
            }
            if (scan == cursor)
                scan = utf8_step(cursor, stop);
            else if (scan < stop && last_space && last_space > cursor)
                scan = last_space;
            n = (size_t)(scan - cursor);
            slot = info_line_at(app, app->info_line_count);
            if (n >= INFO_LINE_CHARS)
                n = INFO_LINE_CHARS - 1;
            memcpy(slot, cursor, n);
            slot[n] = '\0';
            while (n > 0 && slot[n - 1] == ' ') {
                n--;
                slot[n] = '\0';
            }
            app->info_line_count++;
            cursor = scan;
            while (cursor < stop && *cursor == ' ')
                cursor++;
        }
        p = nl ? nl + 1 : stop;
    }
}

static int draw_info_row(App *app, TTF_Font *font, const char *label, const char *value, int x, int y, int w,
                         SDL_Color ink, int line_h)
{
    char buf[192];
    char shown[192];
    if (!value || !value[0] || !font || w < 16)
        return y;
    if (label && label[0])
        snprintf(buf, sizeof(buf), "%s  %s", label, value);
    else
        str_copy(buf, sizeof(buf), value);
    ellipsize_text(font, buf, w, shown, sizeof(shown));
    draw_text(app, font, shown, x, y, ink, 0);
    return y + line_h;
}

static void draw_info_scrollbar(App *app, SDL_Rect track, int scroll, int visible, int total)
{
    SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Rect thumb;
    int max_scroll;
    int thumb_h;
    if (total <= visible || track.h < 8)
        return;
    SDL_SetRenderDrawColor(app->renderer, hint.r, hint.g, hint.b, 50);
    SDL_RenderFillRect(app->renderer, &track);
    thumb_h = track.h * visible / total;
    if (thumb_h < 12)
        thumb_h = 12;
    if (thumb_h > track.h)
        thumb_h = track.h;
    max_scroll = total - visible;
    thumb.x = track.x;
    thumb.w = track.w;
    thumb.h = thumb_h;
    thumb.y = track.y;
    if (max_scroll > 0)
        thumb.y = track.y + (track.h - thumb_h) * scroll / max_scroll;
    SDL_SetRenderDrawColor(app->renderer, hint.r, hint.g, hint.b, 230);
    SDL_RenderFillRect(app->renderer, &thumb);
}

/* Art at the top left, fields beside it, description underneath. Missing
   fields are skipped, so a bare ROM is the name in the title and the system. */
static void draw_info(App *app)
{
    TTF_Font *font = app->font ? app->font : app->font_small;
    SDL_Color text = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    SDL_Rect art_box = {16, ONION_LIST_TOP, 0, 0};
    int field_x = 16;
    int field_w = SCREEN_W - 32;
    int y = ONION_LIST_TOP;
    int art_bottom = ONION_LIST_TOP;
    int line_h = 28;
    int tw = 0;
    int th = 0;
    int desc_top;
    int desc_bottom;
    int text_w;
    int i;
    const EsEntry *meta = &app->info_game;
    const char *rating;

    draw_background(app);
    draw_onion_title(app);
    draw_battery_widget(app);

    if (meta->image[0] && file_exists(meta->image)) {
        SDL_Texture *tex = cached_texture(app, meta->image);
        if (!tex)
            log_art_load_failure(meta->image);
        if (tex) {
            int aw = 0;
            int ah = 0;
            SDL_QueryTexture(tex, NULL, NULL, &aw, &ah);
            fit_inside(aw, ah, 16, ONION_LIST_TOP, 210, 220, &art_box);
            art_box.x = 16;
            art_box.y = ONION_LIST_TOP;
            SDL_RenderCopy(app->renderer, tex, NULL, &art_box);
            art_bottom = art_box.y + art_box.h;
            field_x = art_box.x + art_box.w + 12;
            field_w = SCREEN_W - field_x - 16;
        }
    }
    if (field_w < 140) {
        field_x = 16;
        field_w = SCREEN_W - 32;
        y = art_bottom + 8;
    }
    if (font && TTF_SizeUTF8(font, "Ag", &tw, &th) == 0 && th > 0)
        line_h = th + 6;

    if (app->info_system[0])
        y = draw_info_row(app, font, NULL, app->info_system, field_x, y, field_w, text, line_h);
    rating = eslist_rating_label(meta->has_rating, meta->rating);
    if (rating)
        y = draw_info_row(app, font, NULL, rating, field_x, y, field_w, rating_ink(app, meta->rating), line_h);
    y = draw_info_row(app, font, "Released", meta->releasedate, field_x, y, field_w, text, line_h);
    y = draw_info_row(app, font, "Developer", meta->developer, field_x, y, field_w, text, line_h);
    y = draw_info_row(app, font, "Publisher", meta->publisher, field_x, y, field_w, text, line_h);
    y = draw_info_row(app, font, "Genre", meta->genre, field_x, y, field_w, text, line_h);
    y = draw_info_row(app, font, "Players", meta->players, field_x, y, field_w, text, line_h);

    desc_top = y + 8;
    if (art_bottom + 8 > desc_top)
        desc_top = art_bottom + 8;
    /* Footer chrome is blitted at y=420. onion_footer_top() is the legend
       baseline (454), which sits below that rule. Clip the description
       above the divider with 8 px of air so the line cannot cut a glyph. */
    desc_bottom = ONION_LIST_LIMIT - 8;
    app->info_can_scroll = 0;
    app->info_visible = 0;
    if (meta->desc && meta->desc[0] && font && desc_bottom - desc_top >= line_h) {
        SDL_Rect clip;
        SDL_Rect track;
        int visible;
        text_w = SCREEN_W - 16 - 18;
        if (text_w < 80)
            text_w = 80;
        if (!app->info_lines || app->info_wrapped_w != text_w)
            info_wrap(app, font, meta->desc, text_w);
        visible = (desc_bottom - desc_top) / line_h;
        if (visible < 1)
            visible = 1;
        if (app->info_scroll < 0)
            app->info_scroll = 0;
        if (app->info_line_count > visible && app->info_scroll > app->info_line_count - visible)
            app->info_scroll = app->info_line_count - visible;
        if (app->info_line_count <= visible)
            app->info_scroll = 0;
        app->info_visible = visible;
        app->info_can_scroll = app->info_line_count > visible;
        clip.x = 0;
        clip.y = desc_top;
        clip.w = SCREEN_W;
        clip.h = desc_bottom - desc_top;
        SDL_RenderSetClipRect(app->renderer, &clip);
        for (i = 0; i < visible; i++) {
            int index = app->info_scroll + i;
            if (index < 0 || index >= app->info_line_count)
                break;
            draw_text(app, font, info_line_at(app, index), 16, desc_top + i * line_h, text, 0);
        }
        SDL_RenderSetClipRect(app->renderer, NULL);
        if (app->info_can_scroll) {
            track.x = SCREEN_W - 12;
            track.y = desc_top;
            track.w = 4;
            track.h = desc_bottom - desc_top;
            draw_info_scrollbar(app, track, app->info_scroll, visible, app->info_line_count);
        }
    }
    draw_onion_footer(app, footer_legend(app), NULL);
}

static void ensure_selected_art(App *app)
{
    Item *item;
    if (!app || !list_shows_art(app) || app->selected < 0 || app->selected >= app->item_count)
        return;
    /* Path probes for folder art wait with an uncached decode. */
    if (app->art_hold && !app->dump_mode && !SDL_TICKS_PASSED(SDL_GetTicks(), app->art_ready_ms))
        return;
    item = &app->items[app->selected];
    if (item->kind != KIND_GAME || item->image[0])
        return;
    if (app->view == VIEW_GAMES && item->game_index >= 0 && item->game_index < app->catalog.game_count) {
        Game *game = &app->catalog.games[item->game_index];
        if (!game->is_dir) {
            if (!game->image[0])
                catalog_find_image(game->path, game->image, sizeof(game->image));
            str_copy(item->image, sizeof(item->image), game->image);
        }
        return;
    }
    if (app->view == VIEW_FAVORITES && item->game_index >= 0 && item->game_index < app->favorites.count)
        catalog_find_image(app->favorites.entries[item->game_index].rompath, item->image, sizeof(item->image));
}

static void draw_list(App *app)
{
    int page;
    int medium_hold = app->theme.text_size == 2 && view_keeps_medium_captions(app);
    if (medium_hold != app->font_caption_mode)
        open_fonts(app);
    if (app->art_hold && (app->dump_mode || SDL_TICKS_PASSED(SDL_GetTicks(), app->art_ready_ms)))
        app->art_hold = 0;
    ensure_selected_art(app);
    if (app->view == VIEW_INFO) {
        draw_info(app);
        return;
    }
    if (app->view == VIEW_CLOCK)
        refresh_clock_rows(app);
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
    if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        draw_theme_create(app);
        return;
    }
    if (app->view == VIEW_RECENTS) {
        draw_onion_recents(app);
        return;
    }
    if (use_onion_text_list(app)) {
        draw_onion_text_list(app);
        return;
    }
    page = page_size(app);
    int i;
    SDL_Color text = color_of(app->theme.list_color, 255, 255, 255);
    SDL_Color hint = color_of(app->theme.hint_color, 220, 224, 230);
    char page_text[32];
    const Item *selected_item = (app->item_count > 0 && app->selected >= 0 && app->selected < app->item_count)
                                    ? &app->items[app->selected]
                                    : NULL;

    draw_background(app);

    draw_onion_title(app);
    draw_battery_widget(app);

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
        int row_w = SCREEN_W - 24;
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
            if (theme_asset(&app->theme, row_focused(app, index) ? "bg-game-item-f.png" : "bg-game-item-n.png", row_bg, sizeof(row_bg)) || theme_asset(&app->theme, row_focused(app, index) ? app->theme.asset_list_row_large : app->theme.asset_list_row, row_bg, sizeof(row_bg)))
            {
                texture = cached_texture(app, row_bg);
                if (texture)
                    SDL_RenderCopy(app->renderer, texture, NULL, &row);
            }
            else if (row_focused(app, index))
            {
                solid = 1;
                draw_focus_fill(app->renderer, row, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC), selected_ink(app));
            }
            if (list_dividers(app) && !row_focused(app, index) && !row_focused(app, index + 1) &&
                index + 1 < app->item_count && i + 1 < page)
            {
                SDL_Color line = color_of(app->theme.hint_color, 220, 224, 230);
                SDL_SetRenderDrawColor(app->renderer, line.r, line.g, line.b, 70);
                SDL_RenderDrawLine(app->renderer, row.x + 14, row.y + LIST_ROW - 3, row.x + row.w - 14, row.y + LIST_ROW - 3);
            }
            icon_path_for_item(app, item, row_focused(app, index), icon, sizeof(icon));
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
                }
                if ((app->view == VIEW_WIFI && strcmp(item->icon_stem, "ssid") == 0) ||
                    (app->view == VIEW_BLUETOOTH && strcmp(item->icon_stem, "btdev") == 0))
                    text_x += 24;
            }
            {
                int label_w = row.x + row.w - text_x - 8;
                int edit_field = (app->clock_edit && index == app->selected) ? app->clock_field + 1 : 0;
                /* Image rows keep the previous white-on-skin rule. A solid fill uses the contrasting ink.
                   Disabled Date and Time rows stay champagne gold and draw no arrows. */
                SDL_Color ink = text;
                SDL_Color badge_surface = row_surface(app, solid);
                if (item->disabled)
                    ink = hint;
                else if (row_focused(app, index) && solid)
                    ink = selected_ink(app);
                else if (row_focused(app, index) && !theme_asset(&app->theme, "bg-game-item-f.png", row_bg, sizeof(row_bg)))
                    ink = sdl_rgb(255, 255, 255);
                if (item->badge[0]) {
                    int badge_w = 0;
                    int badge_h = 0;
                    int pad = (adjuster_kind(item->kind) && !item->disabled) ? 16 : 0;
                    TTF_Font *badge_font = app->font ? app->font : app->font_small;
                    SDL_Color badge_ink = badge_ink_for(app, item, badge_surface);
                    if (item->disabled)
                        badge_ink = hint;
                    else if (row_focused(app, index))
                        badge_ink = ink;
                    if (badge_font && TTF_SizeUTF8(badge_font, item->badge, &badge_w, &badge_h) == 0) {
                        int badge_x = row.x + row.w - badge_w - 10 - pad;
                        int mid_y = row.y + row.h / 2;
                        if (pad) {
                            draw_chevron(app->renderer, badge_x - 14, mid_y, -1, badge_ink);
                            draw_chevron(app->renderer, badge_x + badge_w + 4, mid_y, 1, badge_ink);
                        }
                        if (edit_field > 0)
                            draw_edit_fields(app, badge_font, item->badge, edit_field, badge_x, row.y + 12, row, badge_ink);
                        else
                            draw_text(app, badge_font, item->badge, badge_x, row.y + 12, badge_ink, badge_w + 4);
                        if (badge_x - pad - text_x - 12 < label_w)
                            label_w = badge_x - pad - text_x - 12;
                    }
                }
                if (label_w < 40)
                    label_w = 40;
                draw_text(app, app->font, item->label, text_x, row.y + 12, ink, label_w);
            }
        }
        draw_list_art(app, selected_item);
    }

    if (app->item_count > 0)
        snprintf(page_text, sizeof(page_text), "%d/%d", app->selected + 1, app->item_count);
    else
        snprintf(page_text, sizeof(page_text), "0/0");
    draw_onion_footer(app, footer_legend(app), page_text);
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
       C.UTF-8 is compiled into /storage/.config/locale by userconfig-setup. */
    setenv("LANG", "C.UTF-8", 1);
    setenv("LC_ALL", "C.UTF-8", 1);
    setenv("LOCPATH", "/storage/.config/locale", 1);
}

static void write_kill_file(void)
{
    FILE *file = fopen("/tmp/.process-kill-data", "w");
    if (!file)
        return;
    /* Menu+Select+Start runs killall on this line. Lid close freezes the same
       names. The Start scripts overwrite the file with a name that often
       does not match the binary (PortMaster, scummvm). Refreshing it while
       the game runs keeps both aimed at the programs that stay open.
       arq_n64 is the standalone N64 binary. flycast is standalone
       Flycast for Dreamcast, Naomi, and Atomiswave. ppsspp is
       standalone PPSSPP. Menu+Start is those apps' own quit, not
       this kill. */
    fputs("retroarch ppsspp scummvm PortMaster pugwash gptokeyb pico8 arq_n64 flycast\n", file);
    fclose(file);
}

static int event_is_a(const SDL_Event *event);
static int event_is_b(const SDL_Event *event);
static int event_is_x(const SDL_Event *event);
static int event_is_y(const SDL_Event *event);
static void draw_upgrade_notice(App *app, const char *title, const char *body, const char *footer);

/* One-time DSperate version popup. Returns 1 when the game should start. */
static int dsperate_confirm_launch(App *app, const char *command, const ListEntry *entry)
{
    const char *system = entry ? entry->system : "";
    int choice = DSPERATE_CHOICE_IGNORE;

    if (!dsperate_is_nds_launch(system, command))
        return 1;
    if (dsperate_prepare_launch() != DSPERATE_PREPARE_PROMPT)
        return 1;

    drain_input();
    for (;;) {
        SDL_Event event;
        int button = -1;
        draw_upgrade_notice(app, "DSperate",
                            "We found old save states from a prior\n"
                            "version of DSperate. These will not\n"
                            "work on the newer version. Do you want\n"
                            "to continue using the older version so\n"
                            "these still work?",
                            "X Older  |  Y Newer  |  B Cancel");
        if (!SDL_WaitEvent(&event))
            continue;
        note_controller_hotplug(&event);
        if (event_is_a(&event))
            button = DSPERATE_BUTTON_A;
        else if (event_is_b(&event))
            button = DSPERATE_BUTTON_B;
        else if (event_is_x(&event))
            button = DSPERATE_BUTTON_X;
        else if (event_is_y(&event))
            button = DSPERATE_BUTTON_Y;
        if (button < 0)
            continue;
        choice = dsperate_prompt_choice(button);
        if (choice == DSPERATE_CHOICE_IGNORE)
            continue;
        if (choice == DSPERATE_CHOICE_CANCEL)
            return 0;
        dsperate_apply_choice(choice);
        return 1;
    }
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
    if (!dsperate_confirm_launch(app, command, entry))
        return;
    direct = catalog_direct_launch(command, program, sizeof(program));
    launch_locale();
    /* Release the output before the game starts, or the track keeps the
       device and the emulator opens silent. A Bluetooth sink that already
       disappeared still leaves audio_ready set, so close that stale device
       here even when GetAudioDeviceStatus is STOPPED. */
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
    /* Headphones may have dropped while the game ran. Open the current
       default sink, and recover if that first open lands on a stream
       WirePlumber has not finished moving. */
    open_menu_audio(app);
    poll_menu_audio(app);
    /* A game or a ROM scan tool can add files while the launcher is hidden. */
    catalog_scan_cache_clear();
    if (entry && entry->rompath[0]) {
        gamelist_push_front(&app->recents, entry);
        gamelist_save(&app->recents);
    }
    /* The screenshot just written should be the one on the tile. */
    if (app->view == VIEW_RECENTS)
        open_saved_list(app, VIEW_RECENTS, &app->recents, "Recents");
}

/* Signed distance to a rounded box centered on the origin. Negative inside. */
static float sd_round_box(float px, float py, float half_w, float half_h, float radius)
{
    float qx = fabsf(px) - half_w + radius;
    float qy = fabsf(py) - half_h + radius;
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float outside = sqrtf(ox * ox + oy * oy);
    float inside = qx > qy ? qx : qy;
    if (inside > 0.0f)
        inside = 0.0f;
    return outside + inside - radius;
}

/* White outline with per-pixel coverage. Tint happens at draw time. */
static SDL_Texture *make_key_outline(SDL_Renderer *renderer, int w, int h)
{
    SDL_Surface *surface;
    SDL_Texture *tex;
    int x;
    int y;
    const float radius = 6.0f;
    const float stroke = 1.5f;
    const float half_w = (float)w * 0.5f - 1.25f;
    const float half_h = (float)h * 0.5f - 1.25f;

    if (!renderer || w < 6 || h < 6)
        return NULL;
    surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surface)
        return NULL;
    SDL_LockSurface(surface);
    for (y = 0; y < h; y++) {
        unsigned char *row = (unsigned char *)surface->pixels + y * surface->pitch;
        for (x = 0; x < w; x++) {
            float px = (float)x + 0.5f - (float)w * 0.5f;
            float py = (float)y + 0.5f - (float)h * 0.5f;
            float dist = fabsf(sd_round_box(px, py, half_w, half_h, radius)) - stroke * 0.5f;
            float coverage = 0.5f - dist;
            unsigned char alpha;
            unsigned char *pixel = row + x * 4;
            if (coverage < 0.0f)
                coverage = 0.0f;
            if (coverage > 1.0f)
                coverage = 1.0f;
            alpha = (unsigned char)(coverage * 255.0f + 0.5f);
            pixel[0] = 255;
            pixel[1] = 255;
            pixel[2] = 255;
            pixel[3] = alpha;
        }
    }
    SDL_UnlockSurface(surface);
    tex = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (tex)
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return tex;
}

/* One cached outline per action-key size. The bottom row can use several widths. */
static SDL_Texture *action_outline_for(App *app, int w, int h)
{
    int i;
    int free_slot = -1;
    for (i = 0; i < 8; i++) {
        if (app->action_outline[i] && app->action_outline_w[i] == w && app->action_outline_h[i] == h)
            return app->action_outline[i];
        if (!app->action_outline[i] && free_slot < 0)
            free_slot = i;
    }
    if (free_slot < 0)
        free_slot = 0;
    if (app->action_outline[free_slot])
        SDL_DestroyTexture(app->action_outline[free_slot]);
    app->action_outline[free_slot] = make_key_outline(app->renderer, w, h);
    app->action_outline_w[free_slot] = app->action_outline[free_slot] ? w : 0;
    app->action_outline_h[free_slot] = app->action_outline[free_slot] ? h : 0;
    return app->action_outline[free_slot];
}

/* Rebuild a cached outline only when that key size changes. */
static SDL_Texture *key_outline_for(App *app, int w, int h)
{
    SDL_Texture **slot;
    int *cached_w;
    int *cached_h;

    if (w >= 100)
        return action_outline_for(app, w, h);
    slot = &app->key_outline_letter;
    cached_w = &app->key_outline_letter_w;
    cached_h = &app->key_outline_letter_h;

    if (*slot && *cached_w == w && *cached_h == h)
        return *slot;
    if (*slot)
        SDL_DestroyTexture(*slot);
    *slot = make_key_outline(app->renderer, w, h);
    *cached_w = *slot ? w : 0;
    *cached_h = *slot ? h : 0;
    return *slot;
}

static void draw_key_outline(App *app, SDL_Rect cell, SDL_Color hint)
{
    SDL_Texture *tex = key_outline_for(app, cell.w, cell.h);
    if (!tex)
        return;
    SDL_SetTextureColorMod(tex, hint.r, hint.g, hint.b);
    SDL_SetTextureAlphaMod(tex, 255);
    SDL_RenderCopy(app->renderer, tex, NULL, &cell);
}

/* One outline texture per badge size. */
static SDL_Texture *badge_outline_for(App *app, int w, int h)
{
    int i;
    int free_slot = -1;
    for (i = 0; i < 8; i++) {
        if (app->badge_outline[i] && app->badge_outline_w[i] == w && app->badge_outline_h[i] == h)
            return app->badge_outline[i];
        if (!app->badge_outline[i] && free_slot < 0)
            free_slot = i;
    }
    if (free_slot < 0)
        free_slot = 0;
    if (app->badge_outline[free_slot])
        SDL_DestroyTexture(app->badge_outline[free_slot]);
    app->badge_outline[free_slot] = make_key_outline(app->renderer, w, h);
    app->badge_outline_w[free_slot] = app->badge_outline[free_slot] ? w : 0;
    app->badge_outline_h[free_slot] = app->badge_outline[free_slot] ? h : 0;
    return app->badge_outline[free_slot];
}

static const char *key_hotkey_label(const Keyboard *kb, int col)
{
    if (!kb || col < 0 || col > 4)
        return NULL;
    if (col == 0)
        return "L1";
    if (col == 1)
        return "R1";
    if (col == 2)
        return "Y";
    if (col == 3)
        return "X";
    return "Start";
}

/* Badge size from the measured label: 6 px side pad, 2 px top and bottom. */
static int measure_key_badge(TTF_Font *font, const char *text, int *badge_w, int *badge_h,
                             int *text_w, int *text_h)
{
    int tw = 0;
    int th = 0;
    if (!font || !text || TTF_SizeUTF8(font, text, &tw, &th) != 0)
        return -1;
    if (badge_w)
        *badge_w = tw + 12;
    if (badge_h)
        *badge_h = th + 4;
    if (text_w)
        *text_w = tw;
    if (text_h)
        *text_h = th;
    return 0;
}

static void draw_key_badge(App *app, SDL_Rect cell, const char *text, SDL_Color hint, TTF_Font *font)
{
    int tw = 0;
    int th = 0;
    SDL_Rect badge;
    SDL_Texture *tex;
    if (measure_key_badge(font, text, &badge.w, &badge.h, &tw, &th) != 0)
        return;
    badge.x = cell.x + cell.w - badge.w - 6;
    badge.y = cell.y + (cell.h - badge.h) / 2;
    tex = badge_outline_for(app, badge.w, badge.h);
    if (tex) {
        SDL_SetTextureColorMod(tex, hint.r, hint.g, hint.b);
        SDL_SetTextureAlphaMod(tex, 255);
        SDL_RenderCopy(app->renderer, tex, NULL, &badge);
    }
    draw_text(app, font, text, badge.x + (badge.w - tw) / 2, badge.y + (badge.h - th) / 2, hint, 0);
}

/* Width that keeps 6 px from the word to the badge and from the badge to the edge. */
static int action_key_need(const Keyboard *kb, int col, TTF_Font *font)
{
    char label[16];
    const char *hotkey = key_hotkey_label(kb, col);
    int word_w = 0;
    int word_h = 0;
    int badge_w = 0;
    keyboard_label(kb, 4, col, label, sizeof(label));
    if (font)
        TTF_SizeUTF8(font, label, &word_w, &word_h);
    if (measure_key_badge(font, hotkey, &badge_w, NULL, NULL, NULL) != 0)
        badge_w = 0;
    return 6 + word_w + 6 + badge_w + 6;
}

/* Fit the five action keys inside the screen margins. Space can give up width. */
static void layout_action_row(const Keyboard *kb, TTF_Font *font, int *widths, int *origin, int *gap)
{
    int need[5];
    int i;
    int total_need = 0;
    int margin = 16;
    int avail;
    int extra;
    *gap = 6;
    for (i = 0; i < 5; i++) {
        need[i] = action_key_need(kb, i, font);
        total_need += need[i];
    }
    avail = SCREEN_W - 2 * margin - 4 * (*gap);
    if (total_need > avail) {
        margin = 8;
        avail = SCREEN_W - 2 * margin - 4 * (*gap);
    }
    extra = avail - total_need;
    if (extra < 0)
        extra = 0;
    for (i = 0; i < 5; i++)
        widths[i] = need[i] + extra / 5 + (i < extra % 5 ? 1 : 0);
    *origin = margin;
    {
        int total = 4 * (*gap);
        for (i = 0; i < 5; i++)
            total += widths[i];
        if (total < SCREEN_W - 2 * margin)
            *origin = (SCREEN_W - total) / 2;
    }
}

static void draw_keypad(App *app)
{
    int row;
    SDL_Color ink = color_of(app->theme.list_color, 255, 255, 255);
    SDL_Color title = color_of(app->theme.title_color, 255, 255, 255);
    SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    const char *shown = app->keyboard.text[0] ? app->keyboard.text :
                        (app->keyboard.use == KEYBOARD_NAME ? "name" : "password");
    TTF_Font *font = app->font_small ? app->font_small : app->font;
    int action_w[5];
    int action_origin = 16;
    int action_gap = 6;

    layout_action_row(&app->keyboard, font, action_w, &action_origin, &action_gap);
    draw_background(app);
    draw_text(app, app->font, app->pending_id, 16, 12, title, 600);
    draw_text(app, app->font, shown, 16, 48, ink, 600);
    for (row = 0; row < keyboard_row_count(&app->keyboard); row++) {
        int col;
        int cols = keyboard_col_count(&app->keyboard, row);
        int cell_w = 58;
        int gap = row == 4 ? action_gap : 4;
        int total = cols * cell_w + (cols - 1) * gap;
        int origin = (SCREEN_W - total) / 2;
        int x = origin;
        if (row == 4) {
            origin = action_origin;
            x = origin;
        }
        for (col = 0; col < cols; col++) {
            char label[16];
            SDL_Rect cell;
            int picked = row == app->keyboard.row && col == app->keyboard.col;
            int label_w = 0;
            int label_h = 0;
            keyboard_label(&app->keyboard, row, col, label, sizeof(label));
            if (row == 4)
                cell_w = action_w[col];
            cell.x = x;
            cell.y = 96 + row * 52;
            cell.w = cell_w;
            cell.h = 44;
            x += cell_w + gap;
            if (picked)
                draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC),
                                selected_ink(app));
            draw_key_outline(app, cell, hint);
            if (font)
                TTF_SizeUTF8(font, label, &label_w, &label_h);
            if (row == 4) {
                const char *hotkey = key_hotkey_label(&app->keyboard, col);
                draw_text(app, font, label, cell.x + 6, cell.y + (cell.h - label_h) / 2,
                          picked ? selected_ink(app) : ink, 0);
                draw_key_badge(app, cell, hotkey, hint, font);
            } else {
                draw_text(app, font, label, cell.x + 8, cell.y + 12, picked ? selected_ink(app) : ink,
                          cell.w - 12);
            }
        }
    }
    draw_onion_footer(app, footer_legend(app), NULL);
}

static void resolve_draft_fonts(App *app, Theme *theme)
{
    ThemeFontRole *roles[5];
    int i;
    roles[0] = &theme->title;
    roles[1] = &theme->list;
    roles[2] = &theme->hint;
    roles[3] = &theme->grid;
    roles[4] = &theme->battery;
    for (i = 0; i < 5; i++) {
        if (roles[i]->name[0])
            theme_resolve_font(theme->dir, app->share_dir, roles[i]->name, roles[i]->file,
                               sizeof(roles[i]->file));
    }
    str_copy(theme->title_font, sizeof(theme->title_font), theme->title.file);
    str_copy(theme->list_font, sizeof(theme->list_font), theme->list.file);
    str_copy(theme->hint_font, sizeof(theme->hint_font), theme->hint.file);
    str_copy(theme->grid_font, sizeof(theme->grid_font), theme->grid.file);
    theme->title_size = theme->title.size;
    theme->list_size = theme->list.size;
    theme->hint_size = theme->hint.size;
    theme->title_color = theme->title.color;
    theme->hint_color = theme->hint.color;
    theme->list_color = theme->list.color;
    theme->battery_color = theme->battery.color;
}

static SDL_Texture *recolor_texture(App *app, const char *path)
{
    SDL_Surface *surface;
    SDL_Surface *rgba;
    SDL_Texture *tex;
    int x, y;
    Rgb bg, hi, hint, list;

    surface = IMG_Load(path);
    if (!surface)
        return NULL;
    rgba = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(surface);
    if (!rgba)
        return NULL;
    bg = theme_rgb_from(app->theme.background, 0x2B, 0x2A, 0x28);
    hi = theme_rgb_from(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    hint = theme_rgb_from(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    list = theme_rgb_from(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    SDL_LockSurface(rgba);
    for (y = 0; y < rgba->h; y++) {
        unsigned char *row = (unsigned char *)rgba->pixels + y * rgba->pitch;
        for (x = 0; x < rgba->w; x++)
            theme_map_palette_pixel(row + x * 4, bg, hi, hint, list);
    }
    SDL_UnlockSurface(rgba);
    tex = SDL_CreateTextureFromSurface(app->renderer, rgba);
    SDL_FreeSurface(rgba);
    if (tex)
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return tex;
}

static void draw_progress_bar(App *app, const char *title, int done, int total)
{
    SDL_Color ink = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    SDL_Color fill = color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    SDL_Color track = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Rect bar = {80, 240, 480, 18};
    int width;
    draw_background(app);
    draw_text(app, app->font, title, 80, 190, ink, 480);
    fill_box(app->renderer, bar.x, bar.y, bar.w, bar.h, track);
    width = total > 0 ? bar.w * done / total : bar.w;
    if (width > 0)
        fill_box(app->renderer, bar.x, bar.y, width, bar.h, fill);
    SDL_RenderPresent(app->renderer);
}

static int copy_license_file(const char *src_dir, const char *dst_dir, const char *name)
{
    char src[576];
    char dst[576];
    char *text;
    FILE *file;
    snprintf(src, sizeof(src), "%s/%s", src_dir, name);
    snprintf(dst, sizeof(dst), "%s/%s", dst_dir, name);
    text = read_file(src, NULL);
    if (!text)
        return 0;
    file = fopen(dst, "w");
    if (!file) {
        free(text);
        return -1;
    }
    fputs(text, file);
    fclose(file);
    free(text);
    return 0;
}

static int save_created_theme(App *app)
{
    char dir[576];
    char icons[608];
    char json_path[608];
    char default_dir[576];
    char default_icons[608];
    DIR *folder;
    struct dirent *entry;
    int total = 0;
    int done = 0;

    if (theme_draft_unique_dir(&app->draft, app->state_dir, app->share_dir, dir, sizeof(dir)) != 0)
        return -1;
    mkdir_p(dir);
    snprintf(icons, sizeof(icons), "%s/icons", dir);
    mkdir_p(icons);
    snprintf(json_path, sizeof(json_path), "%s/theme.json", dir);
    if (theme_draft_write_json(&app->draft, json_path) != 0)
        return -1;
    snprintf(default_dir, sizeof(default_dir), "%s/themes/default", app->share_dir);
    snprintf(default_icons, sizeof(default_icons), "%s/icons", default_dir);
    folder = opendir(default_icons);
    if (folder) {
        while ((entry = readdir(folder)) != NULL) {
            if (str_ends_with_ci(entry->d_name, ".png"))
                total++;
        }
        closedir(folder);
    }
    folder = opendir(default_icons);
    if (folder) {
        while ((entry = readdir(folder)) != NULL) {
            char src[768];
            char dst[768];
            SDL_Surface *surface;
            if (!str_ends_with_ci(entry->d_name, ".png"))
                continue;
            snprintf(src, sizeof(src), "%s/%s", default_icons, entry->d_name);
            snprintf(dst, sizeof(dst), "%s/%s", icons, entry->d_name);
            {
                SDL_Surface *loaded = IMG_Load(src);
                surface = loaded ? SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
                if (loaded)
                    SDL_FreeSurface(loaded);
                if (surface) {
                    int x, y;
                    Rgb bg = app->draft.bg_index >= 0 ? theme_backgrounds()[app->draft.bg_index].color
                                                      : (Rgb){0x2B, 0x2A, 0x28};
                    SDL_LockSurface(surface);
                    for (y = 0; y < surface->h; y++) {
                        unsigned char *row = (unsigned char *)surface->pixels + y * surface->pitch;
                        for (x = 0; x < surface->w; x++)
                            theme_map_palette_pixel(row + x * 4, bg, app->draft.highlight,
                                                    app->draft.hint, app->draft.list);
                    }
                    SDL_UnlockSurface(surface);
                    IMG_SavePNG(surface, dst);
                    SDL_FreeSurface(surface);
                }
            }
            done++;
            if (!app->dump_mode)
                draw_progress_bar(app, "Saving theme", done, total > 0 ? total : 1);
        }
        closedir(folder);
    }
    copy_license_file(default_dir, dir, "CC-BY-4.0.txt");
    copy_license_file(default_dir, dir, "CC0-1.0.txt");
    copy_license_file(default_dir, dir, "LICENSE-SYSTEM-ART.txt");
    copy_license_file(default_dir, dir, "LICENSE-ICONS.txt");
    str_copy(app->saved_theme_dir, sizeof(app->saved_theme_dir), dir);
    return 0;
}

static void open_theme_create(App *app)
{
    theme_draft_defaults(&app->draft, app->state_dir);
    app->view = VIEW_THEME_CREATE;
    app->back_view = VIEW_SETTINGS;
    app->creator_row = 0;
    app->preview_screen = 0;
    app->preview_half = 0;
    app->item_count = 0;
    str_copy(app->title, sizeof(app->title), "Create Theme");
}

static void apply_draft_preview(App *app)
{
    char defdir[576];
    Theme preview;
    snprintf(defdir, sizeof(defdir), "%s/themes/default", app->share_dir);
    theme_draft_apply_theme(&app->draft, &preview);
    str_copy(preview.dir, sizeof(preview.dir), defdir);
    resolve_draft_fonts(app, &preview);
    app->theme = preview;
    clear_cache(app);
}

/* Load one preview face the first time the creator needs it. No journal line. */
static int bind_preview_fonts(App *app)
{
    int medium_hold = app->theme.text_size == 2 && view_keeps_medium_captions(app);
    int slot = -1;
    int i;
    int list_size = clamp_size(app->theme.list.size, 18, 36);
    int small_size = clamp_size(app->theme.hint.size, 12, 28);
    int title_size = clamp_size(app->theme.title.size, 14, 40);

    for (i = 0; i < 18; i++) {
        if (app->preview_fonts[i].used && app->preview_fonts[i].font_index == app->draft.font_index &&
            app->preview_fonts[i].text_size == (int)app->draft.text_size &&
            app->preview_fonts[i].medium_hold == medium_hold) {
            slot = i;
            break;
        }
        if (!app->preview_fonts[i].used && slot < 0)
            slot = i;
    }
    if (slot < 0)
        return -1;
    if (!app->preview_fonts[slot].used) {
        if (medium_hold) {
            list_size = 24;
            small_size = 16;
            title_size = 28;
        }
        app->preview_fonts[slot].font = open_role_font(&app->theme.list, list_size);
        if (!app->preview_fonts[slot].font)
            app->preview_fonts[slot].font = open_role_font(&app->theme.title, list_size);
        app->preview_fonts[slot].font_small = open_role_font(&app->theme.hint, small_size);
        if (!app->preview_fonts[slot].font_small)
            app->preview_fonts[slot].font_small = open_role_font(&app->theme.list, small_size);
        app->preview_fonts[slot].font_grid =
            open_role_font(&app->theme.grid, clamp_size(app->theme.grid1x4, 14, 32));
        if (!app->preview_fonts[slot].font_grid)
            app->preview_fonts[slot].font_grid =
                open_role_font(&app->theme.list, clamp_size(app->theme.grid1x4, 14, 32));
        {
            int grid_size = clamp_size(app->theme.grid3x4, 12, 32);
            app->preview_fonts[slot].font_grid3 = open_role_font(&app->theme.grid, grid_size);
            if (!app->preview_fonts[slot].font_grid3)
                app->preview_fonts[slot].font_grid3 = open_role_font(&app->theme.title, grid_size);
            if (app->preview_fonts[slot].font_grid3 && grid_size > 18)
                app->preview_fonts[slot].font_grid3_small = open_font_simple(
                    app->theme.grid.file[0] ? app->theme.grid.file : app->theme.title.file, 18,
                    app->theme.grid.bold, app->theme.grid.outline);
        }
        app->preview_fonts[slot].font_title = open_role_font(&app->theme.title, title_size);
        if (!app->preview_fonts[slot].font_title)
            app->preview_fonts[slot].font_title = open_role_font(&app->theme.list, title_size);
        app->preview_fonts[slot].font_battery =
            open_role_font(&app->theme.battery, clamp_size(app->theme.battery.size, 12, 28));
        if (!app->preview_fonts[slot].font_battery)
            app->preview_fonts[slot].font_battery =
                open_role_font(&app->theme.title, clamp_size(app->theme.battery.size, 12, 28));
        app->preview_fonts[slot].used = 1;
        app->preview_fonts[slot].font_index = app->draft.font_index;
        app->preview_fonts[slot].text_size = (int)app->draft.text_size;
        app->preview_fonts[slot].medium_hold = medium_hold;
    }
    app->font = app->preview_fonts[slot].font;
    app->font_small = app->preview_fonts[slot].font_small;
    app->font_grid = app->preview_fonts[slot].font_grid;
    app->font_grid3 = app->preview_fonts[slot].font_grid3;
    app->font_grid3_small = app->preview_fonts[slot].font_grid3_small;
    app->font_title = app->preview_fonts[slot].font_title;
    app->font_battery = app->preview_fonts[slot].font_battery;
    app->font_caption_mode = medium_hold;
    return 0;
}

static void render_preview_slice(App *app)
{
    SDL_Texture *target;
    SDL_Rect src, dst;
    Theme saved_theme = app->theme;
    View saved_view = app->view;
    View saved_back = app->back_view;
    int saved_selected = app->selected;
    int saved_scroll = app->scroll;
    int saved_count = app->item_count;
    char saved_title[160];
    Item *saved_items = NULL;
    TTF_Font *saved_font = app->font;
    TTF_Font *saved_small = app->font_small;
    TTF_Font *saved_grid = app->font_grid;
    TTF_Font *saved_grid3 = app->font_grid3;
    TTF_Font *saved_grid3_small = app->font_grid3_small;
    TTF_Font *saved_title_font = app->font_title;
    TTF_Font *saved_battery = app->font_battery;
    int saved_caption = app->font_caption_mode;

    saved_items = malloc((size_t)(saved_count > 0 ? saved_count : 1) * sizeof(Item));
    if (!saved_items)
        return;
    if (saved_count > 0)
        memcpy(saved_items, app->items, (size_t)saved_count * sizeof(Item));
    str_copy(saved_title, sizeof(saved_title), app->title);

    apply_draft_preview(app);
    app->preview_recolor = 1;
    if (app->preview_screen == 0) {
        rebuild_home(app);
    } else if (app->preview_screen == 1) {
        reload_systems(app);
        open_systems(app);
    } else {
        reload_systems(app);
        open_systems(app);
        if (app->item_count > 0) {
            app->selected = 0;
            activate(app);
        }
    }
    /* View is now Home, Systems, or the list, so Large can hold medium captions. */
    bind_preview_fonts(app);

    target = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                               SCREEN_W, SCREEN_H);
    if (target) {
        SDL_SetRenderTarget(app->renderer, target);
        draw_list(app);
        SDL_SetRenderTarget(app->renderer, NULL);
        src.x = app->preview_half ? 320 : 0;
        src.y = 0;
        src.w = 320;
        src.h = 480;
        dst.x = 320;
        dst.y = 0;
        dst.w = 320;
        dst.h = 480;
        SDL_RenderCopy(app->renderer, target, &src, &dst);
        SDL_DestroyTexture(target);
    }

    app->preview_recolor = 0;
    app->theme = saved_theme;
    app->view = saved_view;
    app->back_view = saved_back;
    if (saved_count > 0)
        memcpy(app->items, saved_items, (size_t)saved_count * sizeof(Item));
    app->item_count = saved_count;
    app->selected = saved_selected;
    app->scroll = saved_scroll;
    str_copy(app->title, sizeof(app->title), saved_title);
    free(saved_items);
    clear_cache(app);
    app->font = saved_font;
    app->font_small = saved_small;
    app->font_grid = saved_grid;
    app->font_grid3 = saved_grid3;
    app->font_grid3_small = saved_grid3_small;
    app->font_title = saved_title_font;
    app->font_battery = saved_battery;
    app->font_caption_mode = saved_caption;
}

static void creator_badge(const App *app, int row, char *dst, size_t dst_len)
{
    const ThemeSwatch *bgs = theme_backgrounds();
    dst[0] = '\0';
    if (row == TC_NAME)
        str_copy(dst, dst_len, app->draft.name);
    else if (row == TC_BACKGROUND)
        str_copy(dst, dst_len, bgs[app->draft.bg_index].name);
    else if (row == TC_HIGHLIGHT || row == TC_LIST || row == TC_HINT) {
        Rgb color = row == TC_HIGHLIGHT ? app->draft.highlight :
                    (row == TC_LIST ? app->draft.list : app->draft.hint);
        const char *name = theme_accent_name(color);
        if (name)
            str_copy(dst, dst_len, name);
        else
            contrast_hex(color, dst, dst_len);
    }
    else if (row == TC_FONT)
        str_copy(dst, dst_len, theme_font_label(app->draft.font_index));
    else if (row == TC_SIZE)
        str_copy(dst, dst_len, theme_size_label(app->draft.text_size));
    else if (row == TC_BATTERY)
        str_copy(dst, dst_len, app->draft.battery_visible ? "On" : "Off");
    else if (row == TC_CLOCK)
        str_copy(dst, dst_len, app->draft.clock_visible ? "On" : "Off");
    else if (row == TC_WIFI)
        str_copy(dst, dst_len, app->draft.wifi_visible ? "On" : "Off");
}

static void draw_theme_create(App *app)
{
    SDL_Color ink = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    int i;
    int rows = app->view == VIEW_THEME_APPLY ? 2 : 11;
    TTF_Font *font;

    draw_background(app);
    render_preview_slice(app);
    /* Preview closes and reopens the theme fonts. Read the pointers after. */
    font = app->font_small ? app->font_small : app->font;
    fill_box(app->renderer, 0, 0, 320, SCREEN_H, page);
    draw_text(app, app->font_title ? app->font_title : app->font,
              app->view == VIEW_THEME_APPLY ? "Apply theme?" : "Create Theme", 12, 12, ink, 300);

    if (app->view == VIEW_HEX) {
        char ratio[32];
        Rgb bg = theme_backgrounds()[app->draft.bg_index].color;
        Rgb color = hex_edit_color(&app->hex);
        double value = contrast_ratio_rgb(color, bg);
        snprintf(ratio, sizeof(ratio), "%.2f:1", value);
        draw_text(app, font, "Hex", 12, 56, hint, 80);
        for (i = 0; i < 6; i++) {
            char digit[2] = {app->hex.digits[i], '\0'};
            SDL_Rect cell = {16 + i * 36, 90, 30, 36};
            if (i == app->hex.slot)
                draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC),
                                selected_ink(app));
            draw_text(app, app->font, digit, cell.x + 8, cell.y + 6,
                      i == app->hex.slot ? selected_ink(app) : ink, 24);
        }
        draw_text(app, font, ratio, 16, 140, ink, 200);
        if (hex_edit_warns(&app->hex, bg))
            draw_text(app, font, "Below 4.5:1", 16, 168, hint, 280);
        {
            SDL_Rect clip = {0, 0, 320, SCREEN_H};
            SDL_RenderSetClipRect(app->renderer, &clip);
            draw_onion_footer(app, footer_legend(app), NULL);
            SDL_RenderSetClipRect(app->renderer, NULL);
        }
        return;
    }

    for (i = 0; i < rows; i++) {
        int row_y = 48 + i * 28;
        int selected = (app->view == VIEW_THEME_APPLY ? app->apply_choice : app->creator_row) == i;
        SDL_Rect cell = {8, row_y, 304, 26};
        char badge[64];
        const char *label;
        if (app->view == VIEW_THEME_APPLY)
            label = i == 0 ? "Apply now" : "Keep current";
        else
            label = theme_create_row_label((ThemeCreateRow)i);
        if (selected)
            draw_focus_fill(app->renderer, cell, color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC),
                            selected_ink(app));
        draw_text(app, font, label, 16, row_y + 4, selected ? selected_ink(app) : ink, 130);
        if (app->view != VIEW_THEME_APPLY) {
            SDL_Color value_ink = selected ? selected_ink(app) : hint;
            int cycles = i >= TC_BACKGROUND && i <= TC_WIFI;
            creator_badge(app, i, badge, sizeof(badge));
            /* Cycling rows share one value column. Name and Save have no arrows. */
            if (cycles) {
                draw_text(app, font, "<", 146, row_y + 4, value_ink, 12);
                draw_text(app, font, ">", 292, row_y + 4, value_ink, 12);
            }
            if (badge[0])
                draw_text(app, font, badge, 160, row_y + 4, value_ink, 128);
        }
    }
    {
        SDL_Rect clip = {0, 0, 320, SCREEN_H};
        SDL_RenderSetClipRect(app->renderer, &clip);
        draw_onion_footer(app, footer_legend(app), NULL);
        SDL_RenderSetClipRect(app->renderer, NULL);
    }
}

static void creator_side(App *app, int sign)
{
    int row = app->creator_row;
    if (app->view == VIEW_HEX) {
        hex_edit_move(&app->hex, sign);
        return;
    }
    if (row == TC_BACKGROUND)
        theme_draft_cycle_bg(&app->draft, sign);
    else if (row == TC_HIGHLIGHT || row == TC_LIST || row == TC_HINT)
        theme_draft_cycle_accent(&app->draft, row, sign);
    else if (row == TC_FONT)
        theme_draft_cycle_font(&app->draft, sign);
    else if (row == TC_SIZE) {
        theme_draft_cycle_size(&app->draft, sign);
        close_preview_fonts(app);
    }
    else if (row == TC_BATTERY)
        app->draft.battery_visible = !app->draft.battery_visible;
    else if (row == TC_CLOCK)
        app->draft.clock_visible = !app->draft.clock_visible;
    else if (row == TC_WIFI)
        app->draft.wifi_visible = !app->draft.wifi_visible;
}

static void creator_activate(App *app)
{
    if (app->view == VIEW_HEX) {
        Rgb color = hex_edit_color(&app->hex);
        if (app->hex.role == TC_HIGHLIGHT)
            app->draft.highlight = color;
        else if (app->hex.role == TC_LIST)
            app->draft.list = color;
        else if (app->hex.role == TC_HINT)
            app->draft.hint = color;
        app->view = VIEW_THEME_CREATE;
        return;
    }
    if (app->view == VIEW_THEME_APPLY) {
        if (app->apply_choice == 0 && app->saved_theme_dir[0]) {
            load_theme_dir(app, app->saved_theme_dir);
            {
                char pointer[576];
                FILE *file;
                snprintf(pointer, sizeof(pointer), "%s/current-theme", app->state_dir);
                file = fopen(pointer, "w");
                if (file) {
                    fprintf(file, "%s\n", app->saved_theme_dir);
                    fclose(file);
                }
            }
        }
        close_preview_fonts(app);
        open_settings(app);
        select_kind(app, KIND_THEME_CREATE);
        return;
    }
    if (app->creator_row == TC_NAME) {
        keyboard_open(&app->keyboard, KEYBOARD_NAME, app->draft.name);
        app->view = VIEW_KEYPAD;
        str_copy(app->pending_id, sizeof(app->pending_id), "Theme Name");
        str_copy(app->title, sizeof(app->title), "Theme Name");
        return;
    }
    if (app->creator_row == TC_HIGHLIGHT || app->creator_row == TC_LIST || app->creator_row == TC_HINT) {
        Rgb color = app->creator_row == TC_HIGHLIGHT ? app->draft.highlight :
                    (app->creator_row == TC_LIST ? app->draft.list : app->draft.hint);
        hex_edit_open(&app->hex, app->creator_row, color);
        app->view = VIEW_HEX;
        return;
    }
    if (app->creator_row == TC_SAVE) {
        if (save_created_theme(app) == 0) {
            app->view = VIEW_THEME_APPLY;
            app->apply_choice = 0;
        }
    }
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

static int run_capture_rc(char *const argv[], char *dst, size_t dst_len)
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
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* Same capture as run_capture_rc, but a wedged helper cannot freeze
   the launcher. status, list, and audio-output list/get used to wait
   forever on bluetoothctl or pactl. */
static int run_capture_rc_to(char *const argv[], char *dst, size_t dst_len, int budget_ms)
{
    int fds[2];
    pid_t pid;
    size_t used = 0;
    int status = 0;
    Uint32 start;
    int timed_out = 0;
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
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    start = SDL_GetTicks();
    for (;;) {
        ssize_t n;
        int done;
        if (used + 1 < dst_len) {
            n = read(fds[0], dst + used, dst_len - 1 - used);
            if (n > 0) {
                used += (size_t)n;
                dst[used] = '\0';
            }
        } else {
            char discard[256];
            while (read(fds[0], discard, sizeof(discard)) > 0)
                ;
        }
        done = waitpid(pid, &status, WNOHANG);
        if (done == pid || (done < 0 && errno != EINTR))
            break;
        if (budget_ms > 0 && (int)(SDL_GetTicks() - start) > budget_ms) {
            int waited;
            timed_out = 1;
            kill(pid, SIGTERM);
            for (waited = 0; waited < 50; waited++) {
                if (waitpid(pid, &status, WNOHANG) == pid)
                    break;
                SDL_Delay(40);
            }
            if (waited >= 50) {
                kill(pid, SIGKILL);
                while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
                    ;
            }
            break;
        }
        SDL_Delay(40);
    }
    while (used + 1 < dst_len) {
        ssize_t n = read(fds[0], dst + used, dst_len - 1 - used);
        if (n <= 0)
            break;
        used += (size_t)n;
    }
    dst[used] = '\0';
    close(fds[0]);
    if (timed_out)
        return 3;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void rediviva_set(const char *key, const char *value)
{
    char *argv[] = {"sh", "-c", ". /etc/profile >/dev/null 2>&1; set_setting \"$1\" \"$2\"", "set", NULL, NULL, NULL};
    argv[4] = (char *)(key ? key : "");
    argv[5] = (char *)(value ? value : "");
    run_wait(argv);
}

static int rediviva_get(const char *key, char *dst, size_t dst_len)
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
    rediviva_set(plan->setting, plan->value);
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

static int wlan_number(const char *name)
{
    int n = 0;
    const char *p;
    if (!name || strncmp(name, "wlan", 4) != 0 || !name[4])
        return -1;
    for (p = name + 4; *p; p++) {
        if (*p < '0' || *p > '9')
            return -1;
        n = n * 10 + (*p - '0');
    }
    return n;
}

static int iface_is_sdio(const char *name)
{
    char path[160];
    char link[256];
    ssize_t n;
    snprintf(path, sizeof(path), "/sys/class/net/%s/device/subsystem", name);
    n = readlink(path, link, sizeof(link) - 1);
    if (n < 0)
        return 0;
    link[n] = '\0';
    return strstr(link, "sdio") != NULL;
}

/* Same rule as wifictl: prefer the SDIO wlan*, otherwise the lowest-numbered wlan*. */
static void wifi_iface(char *dst, size_t dst_len)
{
    DIR *dir;
    struct dirent *entry;
    char sdio[32];
    char any[32];
    int sdio_n = 100000;
    int any_n = 100000;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    sdio[0] = '\0';
    any[0] = '\0';
    dir = opendir("/sys/class/net");
    if (!dir)
        return;
    while ((entry = readdir(dir)) != NULL) {
        int n = wlan_number(entry->d_name);
        if (n < 0)
            continue;
        if (iface_is_sdio(entry->d_name) && n < sdio_n) {
            sdio_n = n;
            str_copy(sdio, sizeof(sdio), entry->d_name);
        }
        if (n < any_n) {
            any_n = n;
            str_copy(any, sizeof(any), entry->d_name);
        }
    }
    closedir(dir);
    if (sdio[0])
        str_copy(dst, dst_len, sdio);
    else if (any[0])
        str_copy(dst, dst_len, any);
}

static void refresh_wifi_link(App *app)
{
    char iface[32];
    char path[160];
    char state[32];
    FILE *file;
    app->wifi_link_up = 0;
    app->wifi_link_ms = SDL_GetTicks();
    wifi_iface(iface, sizeof(iface));
    if (!iface[0])
        return;
    snprintf(path, sizeof(path), "/sys/class/net/%s/operstate", iface);
    file = fopen(path, "r");
    if (!file)
        return;
    if (fgets(state, (int)sizeof(state), file) && strncmp(state, "up", 2) == 0)
        app->wifi_link_up = 1;
    fclose(file);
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

static void status_field(const char *buf, const char *key, char *dst, size_t dst_len)
{
    const char *cursor;
    size_t klen;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!buf || !key)
        return;
    klen = strlen(key);
    cursor = buf;
    while (*cursor) {
        const char *nl = strchr(cursor, '\n');
        size_t len = nl ? (size_t)(nl - cursor) : strlen(cursor);
        if (len > klen + 1 && strncmp(cursor, key, klen) == 0 && cursor[klen] == ' ') {
            size_t vlen = len - klen - 1;
            if (vlen >= dst_len)
                vlen = dst_len - 1;
            memcpy(dst, cursor + klen + 1, vlen);
            dst[vlen] = '\0';
            trim_text(dst);
            if (strcmp(dst, "-") == 0)
                dst[0] = '\0';
            return;
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
}

static void dash_none(char *dst, size_t dst_len)
{
    if (dst && dst_len && !dst[0])
        str_copy(dst, dst_len, "none");
}

static void wifi_snapshot(char *state, size_t state_len, char *ip, size_t ip_len, char *gateway, size_t gateway_len,
                          char *dns, size_t dns_len, char *mac, size_t mac_len)
{
    char iface[32];
    char buf[1024];
    char *argv[] = {"wifictl", "status", NULL};
    wifi_iface(iface, sizeof(iface));
    if (state && state_len)
        state[0] = '\0';
    if (ip && ip_len)
        ip[0] = '\0';
    if (gateway && gateway_len)
        gateway[0] = '\0';
    if (dns && dns_len)
        dns[0] = '\0';
    if (mac && mac_len)
        mac[0] = '\0';
    run_capture_rc(argv, buf, sizeof(buf));
    if (state && state_len)
        status_field(buf, "state", state, state_len);
    if (ip && ip_len)
        status_field(buf, "ipv4", ip, ip_len);
    if (gateway && gateway_len)
        status_field(buf, "gateway", gateway, gateway_len);
    if (dns && dns_len)
        status_field(buf, "dns", dns, dns_len);
    if (iface[0] && mac && mac_len) {
        char path[160];
        FILE *file;
        snprintf(path, sizeof(path), "/sys/class/net/%s/address", iface);
        file = fopen(path, "r");
        if (file) {
            if (!fgets(mac, (int)mac_len, file))
                mac[0] = '\0';
            trim_text(mac);
            fclose(file);
        }
    }
    if (state && state_len) {
        if (strcmp(state, "no-adapter") == 0)
            str_copy(state, state_len, "No Wi-Fi Adapter");
        else if (strcmp(state, "ap-host") == 0)
            str_copy(state, state_len, "Netplay Host");
        else if (strcmp(state, "ap-client") == 0)
            str_copy(state, state_len, "Netplay Client");
        else if (!state[0])
            str_copy(state, state_len, "Disconnected");
        else
            state[0] = (char)toupper((unsigned char)state[0]);
    }
    dash_none(ip, ip_len);
    dash_none(gateway, gateway_len);
    dash_none(dns, dns_len);
    dash_none(mac, mac_len);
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

/* image is "MAC type". Match the address and ignore the type word. */
static void select_btdev(App *app, const char *mac)
{
    int i;
    size_t n;
    if (!mac || !mac[0])
        return;
    n = strlen(mac);
    for (i = 0; i < app->item_count; i++) {
        const char *id = app->items[i].image;
        if (strcmp(app->items[i].icon_stem, "btdev") != 0)
            continue;
        if (strncmp(id, mac, n) == 0 && (id[n] == '\0' || id[n] == ' ')) {
            app->selected = i;
            ensure_visible(app);
            return;
        }
    }
}

/* True if an "ssid" row with this name is already in the list. */
static int has_ssid(const App *app, const char *ssid)
{
    int i;
    for (i = 0; i < app->item_count; i++)
        if (strcmp(app->items[i].icon_stem, "ssid") == 0 && strcmp(app->items[i].label, ssid) == 0)
            return 1;
    return 0;
}

static int split_wifi_row(char *line, char **state, char **ssid)
{
    char *p = line;
    while (*p == ' ' || *p == '\t')
        p++;
    *state = p;
    while (*p && *p != ' ' && *p != '\t')
        p++;
    if (!*p)
        return -1;
    *p++ = '\0';
    while (*p == ' ' || *p == '\t')
        p++;
    while (*p && *p != ' ' && *p != '\t')
        p++;
    if (!*p)
        return -1;
    *p++ = '\0';
    while (*p == ' ' || *p == '\t')
        p++;
    if (!*p)
        return -1;
    *ssid = p;
    return 0;
}

static void add_netplay_rows(App *app)
{
    add_net(app, "Start Netplay Host", "netplay-host", "");
    add_net(app, "Join Netplay", "netplay-join", "");
    add_net(app, "Stop Netplay Link", "netplay-stop", "");
}

static void wifi_fill_networks(App *app, char *buf, int rc)
{
    char *cursor;
    int networks = 0;
    if (rc == 2) {
        add_item(app, KIND_INFO, "No Wi-Fi Adapter", -1, NULL);
        return;
    }
    for (cursor = buf; cursor && *cursor && app->item_count < UI_MAX_ITEMS - 3;) {
        char *nl = strchr(cursor, '\n');
        char *state = NULL;
        char *ssid = NULL;
        if (nl)
            *nl = '\0';
        if (split_wifi_row(cursor, &state, &ssid) == 0 && ssid[0] && !has_ssid(app, ssid)) {
            add_net(app, ssid, "ssid", ssid);
            networks++;
            if (strcmp(state, "connected") == 0)
                str_copy(app->items[app->item_count - 1].badge, sizeof(app->items[0].badge), "Connected");
            else if (strcmp(state, "known") == 0)
                str_copy(app->items[app->item_count - 1].badge, sizeof(app->items[0].badge), "Saved");
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
    if (networks == 0)
        add_item(app, KIND_INFO, "No Networks Yet. Use Search for Wi-Fi Networks.", -1, NULL);
}

static void wifi_paint(App *app, char *buf, int rc, int scanning, int keep_sel)
{
    int keep = app->selected;
    app->view = VIEW_WIFI;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Wi-Fi");
    add_net(app, "Enable Wi-Fi", "wifi-on", "");
    add_net(app, "Disable Wi-Fi", "wifi-off", "");
    add_net(app, "Network Details", "wifi-status", "");
    add_net(app, "Search for Wi-Fi Networks", "wifi-scan", "");
    /* Keep the last network list on screen while a scan is in flight. */
    if (!scanning || (buf && buf[0]) || rc == 2)
        wifi_fill_networks(app, buf, rc);
    if (scanning)
        add_item(app, KIND_INFO, "Scanning...", -1, NULL);
    add_netplay_rows(app);
    refresh_wifi_link(app);
    if (keep_sel && keep >= 0 && keep < app->item_count) {
        app->selected = keep;
        ensure_visible(app);
    } else {
        reset_selection(app);
    }
}

static void start_menu_job(App *app, int kind, char *const argv[], int budget_ms)
{
    proc_cancel(&app->job);
    app->job_kind = kind;
    app->job_buf[0] = '\0';
    app->job_started_ms = SDL_GetTicks();
    app->job_budget_ms = budget_ms;
    if (proc_start(&app->job, argv, app->job_buf, sizeof(app->job_buf)) != 0) {
        app->job_kind = JOB_NONE;
        app->job_buf[0] = '\0';
        app->job_budget_ms = 0;
    }
}

static void open_wifi(App *app)
{
    char *argv[] = {"wifictl", "list", NULL};
    /* Offscreen dumps must not list the host's networks. */
    if (app->dump_mode) {
        char empty[1];
        empty[0] = '\0';
        wifi_paint(app, empty, 0, 0, 0);
        return;
    }
    if (app->wifi_list_valid) {
        char copy[8192];
        str_copy(copy, sizeof(copy), app->wifi_list_cache);
        wifi_paint(app, copy, app->wifi_list_rc, 0, 0);
        return;
    }
    wifi_paint(app, app->wifi_list_cache, app->wifi_list_rc, 1, 0);
    start_menu_job(app, JOB_WIFI_LIST, argv, 15000);
}

/* Last scan, kept until Bluetooth is opened from Settings. list only
   returns paired devices, so a scan result has to live here. */
static char bt_seen[8192];
/* Empty when Bluetooth Details was opened from the menu row.
   A device address when Device Details was opened from a row. */
static char bt_keep_mac[32];

static void add_info(App *app, const char *label, const char *value);

/* Four words. The last one keeps its spaces. The line is overwritten. */
static int split_bt_fields(char *line, char **a, char **b, char **c, char **d)
{
    char *p = line;
    char **out[4];
    int i;
    out[0] = a;
    out[1] = b;
    out[2] = c;
    out[3] = d;
    for (i = 0; i < 4; i++) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (!*p)
            return -1;
        *out[i] = p;
        if (i == 3)
            return 0;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (!*p)
            return -1;
        *p++ = '\0';
    }
    return -1;
}

static const char *bt_type_word(const char *type)
{
    if (type && strcmp(type, "gamepad") == 0)
        return "Controller";
    if (type && strcmp(type, "audio") == 0)
        return "Audio";
    return "Device";
}

static void bt_split_id(const char *id, char *mac, size_t mac_n, char *type, size_t type_n)
{
    const char *sp;
    size_t n;
    if (mac && mac_n)
        mac[0] = '\0';
    if (type && type_n)
        str_copy(type, type_n, "other");
    if (!id || !mac || !type)
        return;
    sp = strchr(id, ' ');
    if (!sp) {
        str_copy(mac, mac_n, id);
        return;
    }
    n = (size_t)(sp - id);
    if (n >= mac_n)
        n = mac_n - 1;
    memcpy(mac, id, n);
    mac[n] = '\0';
    str_copy(type, type_n, sp + 1);
}

static int bt_has_mac(const App *app, const char *mac)
{
    int i;
    char have[32];
    char type[16];
    for (i = 0; i < app->item_count; i++) {
        if (strcmp(app->items[i].icon_stem, "btdev") != 0)
            continue;
        bt_split_id(app->items[i].image, have, sizeof(have), type, sizeof(type));
        if (strcmp(have, mac) == 0)
            return 1;
    }
    return 0;
}

static int bt_device_rows(const App *app)
{
    int i;
    int n = 0;
    for (i = 0; i < app->item_count; i++)
        if (strcmp(app->items[i].icon_stem, "btdev") == 0)
            n++;
    return n;
}

static void bt_add_device(App *app, const char *state, const char *type, const char *mac, const char *name)
{
    char label[192];
    char id[80];
    if (!mac || !mac[0] || !strchr(mac, ':'))
        return;
    if (bt_has_mac(app, mac))
        return;
    if (app->item_count >= UI_MAX_ITEMS)
        return;
    snprintf(label, sizeof(label), "%s  %s", (name && name[0]) ? name : mac, bt_type_word(type));
    snprintf(id, sizeof(id), "%s %s", mac, (type && type[0]) ? type : "other");
    add_net(app, label, "btdev", id);
    if (app->item_count <= 0)
        return;
    if (state && strcmp(state, "connected") == 0)
        str_copy(app->items[app->item_count - 1].badge, sizeof(app->items[0].badge), "Connected");
    else if (state && strcmp(state, "saved") == 0)
        str_copy(app->items[app->item_count - 1].badge, sizeof(app->items[0].badge), "Saved");
}

static void bt_apply_text(App *app, const char *text)
{
    char buf[8192];
    char *cursor;
    if (!text || !text[0])
        return;
    str_copy(buf, sizeof(buf), text);
    for (cursor = buf; cursor && *cursor && app->item_count < UI_MAX_ITEMS;) {
        char *nl = strchr(cursor, '\n');
        char *state;
        char *type;
        char *mac;
        char *name;
        if (nl)
            *nl = '\0';
        if (split_bt_fields(cursor, &state, &type, &mac, &name) == 0)
            bt_add_device(app, state, type, mac, name);
        if (!nl)
            break;
        cursor = nl + 1;
    }
}

static void bt_apply_sinks(App *app, const char *text)
{
    char buf[8192];
    char *cursor;
    if (!text || !text[0])
        return;
    str_copy(buf, sizeof(buf), text);
    for (cursor = buf; cursor && *cursor && app->item_count < UI_MAX_ITEMS;) {
        char *nl = strchr(cursor, '\n');
        char *state;
        char *kind;
        char *name;
        char *friendly;
        if (nl)
            *nl = '\0';
        if (split_bt_fields(cursor, &state, &kind, &name, &friendly) == 0 && name && name[0]) {
            add_net(app, (friendly && friendly[0]) ? friendly : name, "bt-sink", name);
            if (app->item_count > 0 && state && strcmp(state, "active") == 0)
                str_copy(app->items[app->item_count - 1].badge, sizeof(app->items[0].badge), "Active");
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
}

static int bt_sink_rows(const App *app)
{
    int i;
    int n = 0;
    for (i = 0; i < app->item_count; i++)
        if (strcmp(app->items[i].icon_stem, "bt-sink") == 0)
            n++;
    return n;
}

static void bt_title_state(char *state, size_t n)
{
    if (!state || !n)
        return;
    if (strcmp(state, "no-adapter") == 0)
        str_copy(state, n, "No Bluetooth Adapter");
    else if (strcmp(state, "enabled") == 0)
        str_copy(state, n, "Enabled");
    else if (strcmp(state, "disabled") == 0)
        str_copy(state, n, "Disabled");
    else if (!state[0])
        str_copy(state, n, "Unknown");
    else
        state[0] = (char)toupper((unsigned char)state[0]);
}

static void bt_title_word(char *word, size_t n)
{
    if (!word || !n)
        return;
    if (!word[0])
        str_copy(word, n, "None");
    else
        word[0] = (char)toupper((unsigned char)word[0]);
}

/* Drop one address from the remembered scan so a device that just
   paired does not also show up as a new row. */
static void bt_seen_drop(const char *mac)
{
    char copy[8192];
    char out[8192];
    char *cursor;
    size_t used = 0;
    if (!mac || !mac[0] || !bt_seen[0])
        return;
    str_copy(copy, sizeof(copy), bt_seen);
    out[0] = '\0';
    for (cursor = copy; cursor && *cursor;) {
        char *nl = strchr(cursor, '\n');
        char line[256];
        char *state;
        char *type;
        char *rowmac;
        char *name;
        int keep = 1;
        size_t len;
        if (nl)
            *nl = '\0';
        str_copy(line, sizeof(line), cursor);
        if (split_bt_fields(line, &state, &type, &rowmac, &name) == 0 && rowmac && strcmp(rowmac, mac) == 0)
            keep = 0;
        if (keep && cursor[0]) {
            len = strlen(cursor);
            if (used + len + 2 < sizeof(out)) {
                memcpy(out + used, cursor, len);
                used += len;
                out[used++] = '\n';
                out[used] = '\0';
            }
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
    str_copy(bt_seen, sizeof(bt_seen), out);
}

static int bt_nonempty_lines(const char *text);
static void select_seen_device(App *app);

static void bluetooth_paint(App *app, char *buf, int rc, int scanning, int keep_sel)
{
    int keep = app->selected;
    app->view = VIEW_BLUETOOTH;
    app->back_view = VIEW_SETTINGS;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Bluetooth");
    add_net(app, "Enable Bluetooth", "bt-on", "");
    add_net(app, "Disable Bluetooth", "bt-off", "");
    add_net(app, "Bluetooth Details", "bt-info", "");
    add_net(app, "Scan for Devices", "bt-scan", "");
    /* Keep paired and previously seen devices visible during a scan. */
    if (rc != 2)
        bt_apply_text(app, buf);
    if (rc != 2 && !app->dump_mode)
        bt_apply_text(app, bt_seen);
    if (scanning)
        add_item(app, KIND_INFO, "Scanning...", -1, NULL);
    else if (rc == 2)
        add_item(app, KIND_INFO, "No Bluetooth Adapter.", -1, NULL);
    else if (bt_device_rows(app) == 0)
        add_item(app, KIND_INFO, "No devices yet. Use Scan for Devices.", -1, NULL);
    if (keep_sel && keep >= 0 && keep < app->item_count) {
        app->selected = keep;
        ensure_visible(app);
    } else {
        reset_selection(app);
    }
}

static void open_bluetooth(App *app)
{
    char *argv[] = {"rediviva-bluetooth", "list", NULL};
    if (app->dump_mode) {
        char empty[1];
        empty[0] = '\0';
        bluetooth_paint(app, empty, 0, 0, 0);
        return;
    }
    if (app->bt_list_valid) {
        char copy[8192];
        str_copy(copy, sizeof(copy), app->bt_list_cache);
        bluetooth_paint(app, copy, app->bt_list_rc, 0, 0);
        return;
    }
    bluetooth_paint(app, app->bt_list_cache, app->bt_list_rc, 1, 0);
    start_menu_job(app, JOB_BT_LIST, argv, BT_MS_LIST);
}

static void finish_menu_job(App *app)
{
    int kind = app->job_kind;
    int rc = app->job.status;
    app->job_kind = JOB_NONE;
    if (kind == JOB_WIFI_LIST) {
        str_copy(app->wifi_list_cache, sizeof(app->wifi_list_cache), app->job_buf);
        app->wifi_list_rc = rc;
        app->wifi_list_valid = 1;
        if (app->view == VIEW_WIFI) {
            char copy[8192];
            str_copy(copy, sizeof(copy), app->wifi_list_cache);
            wifi_paint(app, copy, rc, 0, 1);
        }
        return;
    }
    if (kind == JOB_WIFI_SCAN) {
        app->wifi_list_valid = 0;
        if (app->view == VIEW_WIFI) {
            open_wifi(app);
            select_stem(app, "wifi-scan");
            select_stem(app, "ssid");
        }
        return;
    }
    if (kind == JOB_BT_LIST) {
        str_copy(app->bt_list_cache, sizeof(app->bt_list_cache), app->job_buf);
        app->bt_list_rc = rc;
        app->bt_list_valid = 1;
        if (app->view == VIEW_BLUETOOTH) {
            char copy[8192];
            str_copy(copy, sizeof(copy), app->bt_list_cache);
            bluetooth_paint(app, copy, rc, 0, 1);
        }
    }
}

static void open_btinfo(App *app)
{
    char buf[1024];
    char state[64];
    char adapter[64];
    char address[64];
    char agent[32];
    char service[32];
    char powered[32];
    char *argv[] = {"rediviva-bluetooth", "status", NULL};
    bt_keep_mac[0] = '\0';
    state[0] = adapter[0] = address[0] = agent[0] = service[0] = powered[0] = '\0';
    run_capture_rc_to(argv, buf, sizeof(buf), BT_MS_STATUS);
    status_field(buf, "state", state, sizeof(state));
    status_field(buf, "adapter", adapter, sizeof(adapter));
    status_field(buf, "address", address, sizeof(address));
    status_field(buf, "agent", agent, sizeof(agent));
    status_field(buf, "service", service, sizeof(service));
    status_field(buf, "powered", powered, sizeof(powered));
    bt_title_state(state, sizeof(state));
    bt_title_word(agent, sizeof(agent));
    bt_title_word(service, sizeof(service));
    bt_title_word(powered, sizeof(powered));
    app->view = VIEW_BTINFO;
    app->back_view = VIEW_BLUETOOTH;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Bluetooth Details");
    add_info(app, "State", state);
    add_info(app, "Adapter", adapter);
    add_info(app, "Address", address);
    add_info(app, "Agent", agent);
    add_info(app, "Service", service);
    add_info(app, "Powered", powered);
    reset_selection(app);
}

static void bt_name_from_label(const char *label, const char *type, char *dst, size_t n)
{
    char suffix[32];
    size_t llen;
    size_t slen;
    str_copy(dst, n, label ? label : "");
    snprintf(suffix, sizeof(suffix), "  %s", bt_type_word(type));
    llen = strlen(dst);
    slen = strlen(suffix);
    if (llen > slen && strcmp(dst + llen - slen, suffix) == 0)
        dst[llen - slen] = '\0';
}

static void open_btdevice(App *app, const char *mac, const char *type, const char *label, const char *badge)
{
    char name[192];
    char state[32];
    bt_name_from_label(label, type, name, sizeof(name));
    str_copy(bt_keep_mac, sizeof(bt_keep_mac), mac ? mac : "");
    if (badge && strcmp(badge, "Connected") == 0)
        str_copy(state, sizeof(state), "Connected");
    else if (badge && strcmp(badge, "Saved") == 0)
        str_copy(state, sizeof(state), "Saved");
    else
        str_copy(state, sizeof(state), "Available");
    app->view = VIEW_BTINFO;
    app->back_view = VIEW_BLUETOOTH;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Device Details");
    add_info(app, "Name", name);
    add_info(app, "Type", bt_type_word(type));
    add_info(app, "Address", mac);
    add_info(app, "State", state);
    reset_selection(app);
}

static void open_btaudio(App *app)
{
    char buf[8192];
    char *argv[] = {"rediviva-bluetooth", "audio-output", "list", NULL};
    app->view = VIEW_BTAUDIO;
    app->back_view = VIEW_DEVICE;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Audio Output");
    if (run_capture_rc_to(argv, buf, sizeof(buf), BT_MS_AUDIO_LIST) == 0)
        bt_apply_sinks(app, buf);
    if (bt_sink_rows(app) == 0)
        add_item(app, KIND_INFO, "No audio outputs.", -1, NULL);
    reset_selection(app);
}

static void select_bt_sink(App *app, const char *sink)
{
    int i;
    if (!sink || !sink[0])
        return;
    for (i = 0; i < app->item_count; i++) {
        if (strcmp(app->items[i].icon_stem, "bt-sink") == 0 && strcmp(app->items[i].image, sink) == 0) {
            app->selected = i;
            ensure_visible(app);
            return;
        }
    }
}

static void select_seen_device(App *app)
{
    int i;
    int fallback = -1;
    for (i = 0; i < app->item_count; i++) {
        if (strcmp(app->items[i].icon_stem, "btdev") != 0)
            continue;
        if (fallback < 0)
            fallback = i;
        if (!app->items[i].badge[0]) {
            app->selected = i;
            ensure_visible(app);
            return;
        }
    }
    if (fallback >= 0) {
        app->selected = fallback;
        ensure_visible(app);
    }
}

static void open_keypad(App *app, const char *ssid)
{
    app->view = VIEW_KEYPAD;
    app->secret[0] = '\0';
    keyboard_open(&app->keyboard, KEYBOARD_WIFI, "");
    app->keypad_x = 0;
    app->keypad_y = 0;
    str_copy(app->pending_id, sizeof(app->pending_id), ssid ? ssid : "");
    str_copy(app->title, sizeof(app->title), "Wi-Fi Password");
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
    snprintf(clock, sizeof(clock), "%ds Left", left);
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

/* Progress screens and notices take events off the queue themselves.
   A controller that connects during one of them never reaches the main
   loop, so open it here before that event is dropped. */
static void note_controller_hotplug(const SDL_Event *event)
{
    if (event->type == SDL_CONTROLLERDEVICEADDED || event->type == SDL_CONTROLLERDEVICEREMOVED)
        poll_controllers();
}

/* drain_input drops the rest of the queue while a game is running.
   Remember a playback removal so the menu can reopen on the speakers
   after the game, even if that event never reaches handle_event. */
static int audio_output_removed;

static void note_audio_hotplug(const SDL_Event *event)
{
    if (event->type == SDL_AUDIODEVICEREMOVED && event->adevice.iscapture == 0)
        audio_output_removed = 1;
}

static void drain_input(void)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        note_controller_hotplug(&event);
        note_audio_hotplug(&event);
    }
}

/* Expose, size, and focus are the window events that can leave the
   last presented frame stale. The idle loop sleeps in WaitEvent, so
   these have to set the redraw flag themselves. */
static int window_needs_redraw(Uint8 window_event)
{
    switch (window_event) {
    case SDL_WINDOWEVENT_EXPOSED:
    case SDL_WINDOWEVENT_SHOWN:
    case SDL_WINDOWEVENT_RESIZED:
    case SDL_WINDOWEVENT_SIZE_CHANGED:
    case SDL_WINDOWEVENT_FOCUS_GAINED:
    case SDL_WINDOWEVENT_FOCUS_LOST:
        return 1;
    default:
        return 0;
    }
}

static int run_progress(App *app, char *const argv[], const char *stdin_text, char *dst, size_t dst_len, int budget_ms,
                          const char *title)
{
    int fds[2];
    int in_fds[2] = {-1, -1};
    pid_t pid;
    size_t used = 0;
    int status = 0;
    Uint32 start;
    if (!dst || dst_len == 0)
        return -1;
    dst[0] = '\0';
    if (pipe(fds) != 0)
        return -1;
    if (stdin_text && pipe(in_fds) != 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        if (stdin_text) {
            close(in_fds[0]);
            close(in_fds[1]);
        }
        return -1;
    }
    if (pid == 0) {
        launch_locale();
        if (stdin_text) {
            dup2(in_fds[0], STDIN_FILENO);
            close(in_fds[0]);
            close(in_fds[1]);
        }
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fds[1]);
    if (stdin_text) {
        size_t left = strlen(stdin_text);
        const char *cursor = stdin_text;
        close(in_fds[0]);
        while (left > 0) {
            ssize_t n = write(in_fds[1], cursor, left);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }
            cursor += n;
            left -= (size_t)n;
        }
        close(in_fds[1]);
    }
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
            int waited;
            kill(pid, SIGTERM);
            for (waited = 0; waited < 50; waited++) {
                if (waitpid(pid, &status, WNOHANG) == pid)
                    break;
                SDL_Delay(40);
            }
            if (waited >= 50) {
                kill(pid, SIGKILL);
                while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
                    ;
            }
            if (used + 24 < dst_len)
                strcat(dst, "\nTimed Out.");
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
    /* The controller-added event can land after the last drain, once the
       child has already exited. Take that event, then open any controller
       SDL already lists before the result notice. */
    drain_input();
    poll_controllers();
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int dismiss_pressed(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN) {
        SDL_Keycode key = event->key.keysym.sym;
        return key == SDLK_RETURN || key == SDLK_a || key == SDLK_BACKSPACE || key == SDLK_b || key == SDLK_ESCAPE;
    }
    if (event->type == SDL_CONTROLLERBUTTONDOWN) {
        SDL_GameControllerButton button = event->cbutton.button;
        return button == SDL_CONTROLLER_BUTTON_A || button == SDL_CONTROLLER_BUTTON_B;
    }
    return 0;
}

/* The notice does not change while it is up, so it waits for a key
   instead of presenting a new frame every 16 ms. */
static void wait_dismiss(App *app, const char *title, const char *body, int ok)
{
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color title_ink = ok ? semantic_on(page, sdl_rgb(46, 184, 92), sdl_rgb(0x0A, 0x4F, 0x22))
                             : semantic_on(page, sdl_rgb(255, 107, 107), sdl_rgb(0x7A, 0x1C, 0x28));
    SDL_Color ink = color_of(app->theme.list_color, 255, 255, 255);
    int dirty = 1;
    for (;;) {
        SDL_Event event;
        if (dirty) {
            draw_background(app);
            draw_text(app, app->font, title, 24, 36, title_ink, 580);
            draw_lines(app, body, 24, 88, ink, 14);
            draw_onion_footer(app, "A Continue  |  B Back", NULL);
            SDL_RenderPresent(app->renderer);
            dirty = 0;
        }
        /* Nothing on this screen is periodic. A timeout leaves it as it was. */
        if (!SDL_WaitEventTimeout(&event, 1000))
            continue;
        note_controller_hotplug(&event);
        if (dismiss_pressed(&event))
            return;
        if (event.type == SDL_WINDOWEVENT && window_needs_redraw(event.window.event))
            dirty = 1;
        while (SDL_PollEvent(&event)) {
            note_controller_hotplug(&event);
            if (dismiss_pressed(&event))
                return;
            if (event.type == SDL_WINDOWEVENT && window_needs_redraw(event.window.event))
                dirty = 1;
        }
    }
}

/* Read-only row: label on the left, value drawn as a right-aligned badge. */
static void add_info(App *app, const char *label, const char *value)
{
    add_item(app, KIND_INFO, label, -1, NULL);
    if (app->item_count > 0)
        str_copy(app->items[app->item_count - 1].badge, sizeof(app->items[0].badge),
                 value && value[0] ? value : "None");
}

static void open_netinfo(App *app)
{
    char state[64];
    char ip[160];
    char gateway[160];
    char dns[256];
    char mac[64];
    wifi_snapshot(state, sizeof(state), ip, sizeof(ip), gateway, sizeof(gateway), dns, sizeof(dns), mac, sizeof(mac));
    app->view = VIEW_NETINFO;
    app->back_view = VIEW_WIFI;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Network Details");
    if (!state[0])
        str_copy(state, sizeof(state), "unknown");
    state[0] = (char)toupper((unsigned char)state[0]);
    add_info(app, "State", state);
    add_info(app, "IP Address", ip);
    add_info(app, "Gateway", gateway);
    add_info(app, "DNS", dns);
    add_info(app, "Physical Address", mac);
    reset_selection(app);
}

static void wipe_secret(char *text, size_t n)
{
    volatile unsigned char *p = (volatile unsigned char *)text;
    if (!text)
        return;
    while (n > 0) {
        *p++ = 0;
        n--;
    }
}

static void wifi_notice(App *app, int rc, const char *ok_title, const char *ok_body, const char *fail_body)
{
    const char *title = "Failed";
    const char *body = fail_body;
    int ok = 0;
    if (rc == 0) {
        title = ok_title;
        body = ok_body;
        ok = 1;
    } else if (rc == 2) {
        title = "No Wi-Fi Adapter";
    }
    wait_dismiss(app, title, body, ok);
    app->wifi_list_valid = 0;
    open_wifi(app);
}

static void wifi_connect_now(App *app)
{
    char buf[64];
    char *enable[] = {"wifictl", "enable", NULL};
    char *connect[] = {"wifictl", "connect", app->pending_id, NULL};
    int rc;
    rediviva_set("wifi.enabled", "1");
    run_progress(app, enable, NULL, buf, sizeof(buf), 8000, "Enabling Wi-Fi");
    rc = run_progress(app, connect, app->secret, buf, sizeof(buf), 45000, "Connecting");
    wipe_secret(app->secret, sizeof(app->secret));
    buf[0] = '\0';
    wifi_notice(app, rc, "Connected", "The network is connected.", "The network did not connect.");
}

static void bt_finish(App *app, int rc, const char *ok_title, const char *ok_body, const char *fail_title,
                      const char *fail_body)
{
    const char *title = fail_title ? fail_title : "Failed";
    const char *body = fail_body ? fail_body : "";
    int ok = 0;
    if (rc == 0) {
        title = ok_title ? ok_title : "Done";
        body = ok_body ? ok_body : "";
        ok = 1;
    } else if (rc == 2) {
        title = "No Bluetooth Adapter";
        body = "This handheld has no Bluetooth adapter.";
    } else if (rc == 3 || rc < 0) {
        title = "Timed Out";
        body = "Bluetooth did not finish in time.";
    } else if (rc == 4) {
        title = "Bluetooth Could Not Start";
        body = "The Bluetooth service is not running.";
    } else if (rc == 5) {
        title = "Paired, but audio did not start";
        body = "The device is connected, but no audio output appeared.";
    }
    wait_dismiss(app, title, body, ok);
    /* Pair, connect, disconnect, forget, and scan all return through here.
       The next open_bluetooth must list again instead of painting a stale cache. */
    app->bt_list_valid = 0;
    open_bluetooth(app);
}

static void bt_ok_text(const char *type, int connecting, char *title, size_t title_n, char *body, size_t body_n)
{
    if (type && strcmp(type, "audio") == 0) {
        str_copy(title, title_n, connecting ? "Headphones Connected" : "Headphones Paired");
        str_copy(body, body_n, connecting ? "The headphones are connected." : "The headphones are paired.");
        return;
    }
    if (type && strcmp(type, "gamepad") == 0) {
        str_copy(title, title_n, connecting ? "Controller Connected" : "Controller Paired");
        str_copy(body, body_n, connecting ? "The controller is connected." : "The controller is paired.");
        return;
    }
    str_copy(title, title_n, connecting ? "Device Connected" : "Device Paired");
    str_copy(body, body_n, connecting ? "The device is connected." : "The device is paired.");
}

static void bt_fail_text(const char *type, int pairing, char *title, size_t title_n, char *body, size_t body_n)
{
    str_copy(title, title_n, pairing ? "Pairing Failed" : "Connection Failed");
    if (type && strcmp(type, "audio") == 0) {
        str_copy(body, body_n, pairing ? "Put the headphones in pairing mode and try again."
                                       : "Turn the headphones on and try again.");
        return;
    }
    if (type && strcmp(type, "gamepad") == 0) {
        str_copy(body, body_n, pairing ? "Put the controller in pairing mode and try again."
                                       : "Turn the controller on and try again.");
        return;
    }
    str_copy(body, body_n, pairing ? "Put the device in pairing mode and try again." : "Turn the device on and try again.");
}

static void bt_enable(App *app)
{
    char buf[64];
    char *argv[] = {"rediviva-bluetooth", "enable", NULL};
    int rc = run_progress(app, argv, NULL, buf, sizeof(buf), BT_MS_ENABLE, "Enabling Bluetooth");
    app->bt_list_valid = 0;
    bt_finish(app, rc, "Bluetooth On", "Bluetooth is on.", "Bluetooth Could Not Start", "Bluetooth did not turn on.");
    select_stem(app, "bt-on");
}

static void bt_disable(App *app)
{
    char buf[64];
    char *argv[] = {"rediviva-bluetooth", "disable", NULL};
    int rc = run_progress(app, argv, NULL, buf, sizeof(buf), BT_MS_DISABLE, "Disabling Bluetooth");
    app->bt_list_valid = 0;
    if (rc == 0)
        bt_seen[0] = '\0';
    bt_finish(app, rc, "Bluetooth Off", "Bluetooth is off.", "Bluetooth Could Not Stop", "Bluetooth did not turn off.");
    select_stem(app, "bt-off");
}

static int bt_nonempty_lines(const char *text)
{
    const char *cursor = text ? text : "";
    int lines = 0;
    while (*cursor) {
        const char *nl = strchr(cursor, '\n');
        if (cursor[0] && cursor[0] != '\n')
            lines++;
        if (!nl)
            break;
        cursor = nl + 1;
    }
    return lines;
}

static void bluetooth_scan(App *app)
{
    char status_buf[512];
    char buf[8192];
    char state[32];
    char *status[] = {"rediviva-bluetooth", "status", NULL};
    char *scan[] = {"rediviva-bluetooth", "scan", "12", NULL};
    int rc;
    /* Discovery takes more than ten seconds on the handheld. The modal
       Scanning screen is the visible progress. Wi-Fi scan stays inline
       because that helper returns quickly. */
    state[0] = '\0';
    rc = run_capture_rc_to(status, status_buf, sizeof(status_buf), BT_MS_STATUS);
    if (rc == 3 || rc < 0) {
        bt_finish(app, 3, "", "", "Scan Failed", "The scan did not finish.");
        select_stem(app, "bt-scan");
        return;
    }
    status_field(status_buf, "state", state, sizeof(state));
    if (strcmp(state, "disabled") == 0) {
        wait_dismiss(app, "Bluetooth Is Off", "Enable Bluetooth, then scan again.", 0);
        open_bluetooth(app);
        select_stem(app, "bt-on");
        return;
    }
    if (rc == 2 || strcmp(state, "no-adapter") == 0) {
        bt_finish(app, 2, "", "", "", "");
        select_stem(app, "bt-scan");
        return;
    }
    rc = run_progress(app, scan, NULL, buf, sizeof(buf), BT_MS_SCAN, "Scanning");
    if (rc != 0) {
        bt_finish(app, rc, "", "", "Scan Failed", "The scan did not finish.");
        select_stem(app, "bt-scan");
        return;
    }
    if (bt_nonempty_lines(buf) == 0) {
        bt_seen[0] = '\0';
        wait_dismiss(app, "No Devices Found", "Put a device in pairing mode and scan again.", 0);
        open_bluetooth(app);
        select_stem(app, "bt-scan");
        return;
    }
    str_copy(bt_seen, sizeof(bt_seen), buf);
    bt_finish(app, 0, "Devices Found", "New devices are at the bottom of the list.", "", "");
    select_seen_device(app);
}

static void bt_pair_or_connect(App *app, const Item *item)
{
    char mac[32];
    char type[16];
    char id[384];
    char title[80];
    char body[160];
    char fail_title[80];
    char fail_body[160];
    char buf[256];
    char *argv[4];
    int connecting;
    int rc;
    if (!item)
        return;
    str_copy(id, sizeof(id), item->image);
    bt_split_id(id, mac, sizeof(mac), type, sizeof(type));
    if (!mac[0])
        return;
    if (strcmp(item->badge, "Connected") == 0) {
        open_btdevice(app, mac, type, item->label, item->badge);
        return;
    }
    connecting = strcmp(item->badge, "Saved") == 0;
    argv[0] = "rediviva-bluetooth";
    argv[1] = connecting ? "connect" : "pair";
    argv[2] = mac;
    argv[3] = NULL;
    bt_ok_text(type, connecting, title, sizeof(title), body, sizeof(body));
    bt_fail_text(type, !connecting, fail_title, sizeof(fail_title), fail_body, sizeof(fail_body));
    rc = run_progress(app, argv, NULL, buf, sizeof(buf), BT_MS_PAIR, connecting ? "Connecting" : "Pairing");
    if (rc == 0 || rc == 5)
        bt_seen_drop(mac);
    bt_finish(app, rc, title, body, fail_title, fail_body);
    select_btdev(app, mac);
}

static void bt_disconnect_copy(const char *type, char *title, size_t title_n, char *body, size_t body_n)
{
    if (type && strcmp(type, "audio") == 0) {
        str_copy(title, title_n, "Headphones Disconnected");
        str_copy(body, body_n, "The headphones are disconnected.");
        return;
    }
    if (type && strcmp(type, "gamepad") == 0) {
        str_copy(title, title_n, "Controller Disconnected");
        str_copy(body, body_n, "The controller is disconnected.");
        return;
    }
    str_copy(title, title_n, "Device Disconnected");
    str_copy(body, body_n, "The device is disconnected.");
}

/* After a headset leaves, ask which output is playing now. */
static void bt_audio_fallback(char *title, size_t title_n)
{
    char buf[512];
    char line[256];
    char *argv[] = {"rediviva-bluetooth", "audio-output", "get", NULL};
    char *state;
    char *kind;
    char *name;
    char *friendly;
    char *nl;
    buf[0] = '\0';
    if (run_capture_rc_to(argv, buf, sizeof(buf), BT_MS_AUDIO_LIST) != 0)
        return;
    str_copy(line, sizeof(line), buf);
    nl = strchr(line, '\n');
    if (nl)
        *nl = '\0';
    if (split_bt_fields(line, &state, &kind, &name, &friendly) != 0 || !kind)
        return;
    if (strcmp(kind, "speaker") == 0)
        str_copy(title, title_n, "Audio returned to speaker");
    else if (strcmp(kind, "headphones") == 0)
        str_copy(title, title_n, "Audio returned to headphones");
}

static void bt_disconnect_selected(App *app)
{
    const Item *item;
    char mac[32];
    char type[16];
    char id[384];
    char title[80];
    char body[160];
    char buf[64];
    char *argv[4];
    int rc;
    if (!app || app->view != VIEW_BLUETOOTH || app->selected < 0 || app->selected >= app->item_count)
        return;
    item = &app->items[app->selected];
    if (strcmp(item->icon_stem, "btdev") != 0 || strcmp(item->badge, "Connected") != 0)
        return;
    str_copy(id, sizeof(id), item->image);
    bt_split_id(id, mac, sizeof(mac), type, sizeof(type));
    if (!mac[0])
        return;
    argv[0] = "rediviva-bluetooth";
    argv[1] = "disconnect";
    argv[2] = mac;
    argv[3] = NULL;
    rc = run_progress(app, argv, NULL, buf, sizeof(buf), BT_MS_DISCONNECT, "Disconnecting");
    bt_disconnect_copy(type, title, sizeof(title), body, sizeof(body));
    if (rc == 0 && strcmp(type, "audio") == 0)
        bt_audio_fallback(title, sizeof(title));
    bt_finish(app, rc, title, body, "Disconnect Failed", "The device is still connected.");
    select_btdev(app, mac);
}

static void bt_forget_copy(const char *type, char *title, size_t title_n, char *body, size_t body_n)
{
    if (type && strcmp(type, "audio") == 0) {
        str_copy(title, title_n, "Headphones Forgotten");
        str_copy(body, body_n, "The headphones were removed.");
        return;
    }
    if (type && strcmp(type, "gamepad") == 0) {
        str_copy(title, title_n, "Controller Forgotten");
        str_copy(body, body_n, "The controller was removed.");
        return;
    }
    str_copy(title, title_n, "Device Forgotten");
    str_copy(body, body_n, "The device was removed.");
}

static void bt_forget_selected(App *app)
{
    const Item *item;
    char mac[32];
    char type[16];
    char id[384];
    char title[80];
    char body[160];
    char buf[64];
    char *argv[4];
    int rc;
    if (!app || app->view != VIEW_BLUETOOTH || app->selected < 0 || app->selected >= app->item_count)
        return;
    item = &app->items[app->selected];
    if (strcmp(item->icon_stem, "btdev") != 0)
        return;
    if (strcmp(item->badge, "Connected") != 0 && strcmp(item->badge, "Saved") != 0)
        return;
    str_copy(id, sizeof(id), item->image);
    bt_split_id(id, mac, sizeof(mac), type, sizeof(type));
    if (!mac[0])
        return;
    argv[0] = "rediviva-bluetooth";
    argv[1] = "forget";
    argv[2] = mac;
    argv[3] = NULL;
    rc = run_progress(app, argv, NULL, buf, sizeof(buf), BT_MS_FORGET, "Forgetting");
    if (rc == 0)
        bt_seen_drop(mac);
    bt_forget_copy(type, title, sizeof(title), body, sizeof(body));
    bt_finish(app, rc, title, body, "Could Not Forget", "The device is still saved.");
    select_btdev(app, mac);
    if (app->selected < 0 || app->selected >= app->item_count ||
        strcmp(app->items[app->selected].icon_stem, "btdev") != 0)
        select_stem(app, "bt-scan");
}

static void bt_switch_output(App *app)
{
    const Item *item;
    char sink[384];
    char friendly[192];
    char sink_arg[384];
    char body[220];
    char buf[128];
    char *argv[] = {"rediviva-bluetooth", "audio-output", "set", sink_arg, NULL};
    int rc;
    if (!app || app->view != VIEW_BTAUDIO || app->selected < 0 || app->selected >= app->item_count)
        return;
    item = &app->items[app->selected];
    if (strcmp(item->icon_stem, "bt-sink") != 0 || !item->image[0])
        return;
    str_copy(sink, sizeof(sink), item->image);
    str_copy(friendly, sizeof(friendly), item->label);
    str_copy(sink_arg, sizeof(sink_arg), sink);
    snprintf(body, sizeof(body), "Playing through %s.", friendly[0] ? friendly : "the selected output");
    rc = run_progress(app, argv, NULL, buf, sizeof(buf), BT_MS_AUDIO_SET, "Switching Audio");
    if (rc == 0)
        wait_dismiss(app, "Audio Output", body, 1);
    else if (rc == 3 || rc < 0)
        wait_dismiss(app, "Timed Out", "Bluetooth did not finish in time.", 0);
    else
        wait_dismiss(app, "Audio Did Not Switch", "The output is unchanged.", 0);
    open_btaudio(app);
    select_bt_sink(app, sink);
}

static void netplay_client_id(char *dst, size_t dst_len)
{
    char raw[32];
    char *end = NULL;
    long id = 2;
    raw[0] = '\0';
    rediviva_get("wifi.adhoc.id", raw, sizeof(raw));
    if (raw[0]) {
        id = strtol(raw, &end, 10);
        if (!end || end == raw || *end || id < 2 || id > 254)
            id = 2;
    }
    snprintf(dst, dst_len, "%ld", id);
}

static void activate_net(App *app, const Item *item)
{
    char stem[64];
    char id[160];
    char label[160];
    char badge[24];
    /* Copy first. Enabling or scanning replaces the item list under this pointer. */
    str_copy(stem, sizeof(stem), item->icon_stem);
    str_copy(id, sizeof(id), item->image);
    str_copy(label, sizeof(label), item->label);
    str_copy(badge, sizeof(badge), item->badge);
    if (strcmp(stem, "wifi-on") == 0) {
        char *argv[] = {"wifictl", "enable", NULL};
        show_status(app, "Enabling Wi-Fi");
        rediviva_set("wifi.enabled", "1");
        run_wait(argv);
        app->wifi_list_valid = 0;
        open_wifi(app);
    } else if (strcmp(stem, "wifi-status") == 0) {
        open_netinfo(app);
    } else if (strcmp(stem, "wifi-off") == 0) {
        char *argv[] = {"wifictl", "disable", NULL};
        rediviva_set("wifi.enabled", "0");
        run_wait(argv);
        app->wifi_list_valid = 0;
        open_wifi(app);
    }
    else if (strcmp(stem, "wifi-scan") == 0)
    {
        char *argv[] = {"wifictl", "scan", NULL};
        app->wifi_list_valid = 0;
        wifi_paint(app, app->wifi_list_cache, app->wifi_list_rc, 1, 1);
        start_menu_job(app, JOB_WIFI_SCAN, argv, 20000);
    }
    else if (strcmp(stem, "ssid") == 0)
    {
        if (strcmp(badge, "Connected") == 0) {
            open_netinfo(app);
        } else if (strcmp(badge, "Saved") == 0) {
            app->secret[0] = '\0';
            str_copy(app->pending_id, sizeof(app->pending_id), id[0] ? id : label);
            wifi_connect_now(app);
        } else {
            open_keypad(app, id[0] ? id : label);
        }
    }
    else if (strcmp(stem, "netplay-host") == 0)
    {
        char buf[64];
        char *argv[] = {"wifictl", "ap-start", NULL};
        int rc;
        rediviva_set("wifi.adhoc.enabled", "1");
        rediviva_set("wifi.adhoc.id", "1");
        rc = run_progress(app, argv, NULL, buf, sizeof(buf), 20000, "Starting Netplay");
        wifi_notice(app, rc, "Netplay Host", "This handheld is hosting netplay.", "Netplay did not start.");
    }
    else if (strcmp(stem, "netplay-join") == 0)
    {
        char buf[64];
        char client[16];
        char *argv[] = {"wifictl", "ap-join", NULL};
        int rc;
        netplay_client_id(client, sizeof(client));
        rediviva_set("wifi.adhoc.enabled", "1");
        rediviva_set("wifi.adhoc.id", client);
        rc = run_progress(app, argv, NULL, buf, sizeof(buf), 45000, "Joining Netplay");
        wifi_notice(app, rc, "Netplay Client", "Joined the netplay link.", "Netplay did not join.");
    }
    else if (strcmp(stem, "netplay-stop") == 0)
    {
        char buf[64];
        char *argv[] = {"wifictl", "ap-stop", NULL};
        int rc;
        rediviva_set("wifi.adhoc.enabled", "0");
        rc = run_progress(app, argv, NULL, buf, sizeof(buf), 15000, "Stopping Netplay");
        wifi_notice(app, rc, "Netplay Stopped", "The netplay link is stopped.", "Netplay did not stop.");
    }
    else if (strcmp(stem, "bt-on") == 0)
        bt_enable(app);
    else if (strcmp(stem, "bt-off") == 0)
        bt_disable(app);
    else if (strcmp(stem, "bt-info") == 0)
        open_btinfo(app);
    else if (strcmp(stem, "bt-audio") == 0)
        open_btaudio(app);
    else if (strcmp(stem, "rootpass-new") == 0)
    {
        char *argv[] = {"setrootpass", NULL};
        show_status(app, "Generating Password");
        run_wait(argv);
        open_services(app);
        select_stem(app, "rootpass-new");
    }
    else if (strcmp(stem, "bt-scan") == 0)
        bluetooth_scan(app);
    else if (strcmp(stem, "btdev") == 0 && id[0])
        bt_pair_or_connect(app, item);
    else if (strcmp(stem, "bt-sink") == 0 && id[0])
        bt_switch_output(app);
}

static void keypad_confirm(App *app)
{
    if (app->keyboard.use == KEYBOARD_NAME) {
        keyboard_sanitize_name(app->draft.name, sizeof(app->draft.name), app->keyboard.text);
        if (!app->draft.name[0])
            str_copy(app->draft.name, sizeof(app->draft.name), "Custom");
        app->view = VIEW_THEME_CREATE;
        str_copy(app->title, sizeof(app->title), "Create Theme");
        return;
    }
    str_copy(app->secret, sizeof(app->secret), app->keyboard.text);
    wifi_connect_now(app);
}

static void keypad_shortcut(App *app, KeyboardAction action)
{
    if (keyboard_shortcut(&app->keyboard, action))
        keypad_confirm(app);
    else
        str_copy(app->secret, sizeof(app->secret), app->keyboard.text);
}

static void keypad_press(App *app)
{
    if (keyboard_press(&app->keyboard))
        keypad_confirm(app);
    else
        str_copy(app->secret, sizeof(app->secret), app->keyboard.text);
}

static void keypad_move(App *app, int dx, int dy)
{
    keyboard_move(&app->keyboard, dx, dy);
    app->keypad_x = app->keyboard.col;
    app->keypad_y = app->keyboard.row;
}

static void open_services(App *app)
{
    /* Local settings value for the Root Password row. */
    char shown[64];
    int i;
    app->view = VIEW_SERVICES;
    app->back_view = VIEW_DEVICE;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Services");
    for (i = 0; i < service_menu_count(); i++) {
        const char *label = service_menu_label(i);
        const char *id = service_menu_id(i);
        if (!label || !id)
            continue;
        if (service_menu_is_toggle(i)) {
            const ServiceDef *def = service_by_id(id);
            char value[64];
            Item *item;
            if (!def)
                continue;
            value[0] = '\0';
            if (!app->dump_mode)
                rediviva_get(def->setting, value, sizeof(value));
            add_item(app, KIND_SERVICE, label, -1, id);
            item = &app->items[app->item_count - 1];
            str_copy(item->badge, sizeof(item->badge), service_badge(service_setting_enabled(value)));
        } else {
            /* Not a saved toggle. The badge stays empty, so it does not say Enabled. */
            add_item(app, KIND_USB_TRANSFER, label, -1, id);
        }
    }
    shown[0] = '\0';
    if (!app->dump_mode)
        rediviva_get("root.password", shown, sizeof(shown));
    add_net(app, "Generate New Password", "rootpass-new", "");
    add_info(app, "Root Password", shown[0] ? shown : "Not Set");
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
    rediviva_get(def->setting, value, sizeof(value));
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

static void refresh_sync_text(App *app)
{
    if (!app)
        return;
    clock_sync_text(app->auto_time, app->clock_24, app->sync_text, sizeof(app->sync_text));
    app->sync_ms = SDL_GetTicks();
}

static void refresh_clock_rows(App *app)
{
    time_t now;
    struct tm wall;
    int i;
    if (!app || app->view != VIEW_CLOCK)
        return;
    now = time(NULL);
    localtime_r(&now, &wall);
    if (!app->sync_text[0])
        refresh_sync_text(app);
    for (i = 0; i < app->item_count; i++) {
        Item *item = &app->items[i];
        if (strcmp(item->label, "Automatic Time") == 0)
            str_copy(item->badge, sizeof(item->badge), app->auto_time ? "On" : "Off");
        else if (strcmp(item->label, "Time Zone") == 0)
            str_copy(item->badge, sizeof(item->badge), app->timezone);
        else if (strcmp(item->label, "Date") == 0) {
            struct tm shown = app->clock_edit == CLOCK_EDIT_DATE ? app->clock_draft : wall;
            clock_format_date(&shown, item->badge, sizeof(item->badge));
            item->disabled = app->auto_time ? 1 : 0;
        } else if (strcmp(item->label, "Time") == 0) {
            struct tm shown = app->clock_edit == CLOCK_EDIT_TIME ? app->clock_draft : wall;
            clock_format_time(&shown, app->clock_24, item->badge, sizeof(item->badge));
            item->disabled = app->auto_time ? 1 : 0;
        } else if (strcmp(item->label, "24-Hour Clock") == 0)
            str_copy(item->badge, sizeof(item->badge), app->clock_24 ? "On" : "Off");
        else if (strcmp(item->label, "Last Synced") == 0)
            str_copy(item->badge, sizeof(item->badge), app->sync_text);
    }
}

static void select_label(App *app, const char *label)
{
    int i;
    if (!app || !label)
        return;
    for (i = 0; i < app->item_count; i++) {
        if (strcmp(app->items[i].label, label) == 0) {
            app->selected = i;
            ensure_visible(app);
            return;
        }
    }
}

#define UPGRADE_DIR "/storage/.update"
#define UPGRADE_PART "/storage/.update/.upgrade.tar.part"
#define UPGRADE_SHA_PART "/storage/.update/.upgrade.tar.sha256.part"
#define UPGRADE_OS_RELEASE "/etc/os-release"
#define UPGRADE_FETCH_CAP (1024u * 1024u)

static const char *UPGRADE_DOWNLOAD_BODY =
    "This is a full OS image, about 850 MB.\n"
    "The download takes roughly 5 minutes.\n"
    "Installing on reboot takes roughly 5 minutes.\n"
    "Keep the device plugged in or charged.";

static int event_is_a(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN && !event->key.repeat) {
        SDL_Keycode key = event->key.keysym.sym;
        return key == SDLK_RETURN || key == SDLK_a;
    }
    if (event->type == SDL_CONTROLLERBUTTONDOWN)
        return event->cbutton.button == SDL_CONTROLLER_BUTTON_A;
    return 0;
}

static int event_is_b(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN && !event->key.repeat) {
        SDL_Keycode key = event->key.keysym.sym;
        return key == SDLK_BACKSPACE || key == SDLK_b || key == SDLK_ESCAPE;
    }
    if (event->type == SDL_CONTROLLERBUTTONDOWN)
        return event->cbutton.button == SDL_CONTROLLER_BUTTON_B;
    return 0;
}

/* Printed X is SDL X. Printed Y is SDL Y. */
static int event_is_x(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN && !event->key.repeat)
        return event->key.keysym.sym == SDLK_x;
    if (event->type == SDL_CONTROLLERBUTTONDOWN)
        return event->cbutton.button == SDL_CONTROLLER_BUTTON_X;
    return 0;
}

static int event_is_y(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN && !event->key.repeat)
        return event->key.keysym.sym == SDLK_y;
    if (event->type == SDL_CONTROLLERBUTTONDOWN)
        return event->cbutton.button == SDL_CONTROLLER_BUTTON_Y;
    return 0;
}

static int event_b_released(const SDL_Event *event)
{
    if (event->type == SDL_KEYUP) {
        SDL_Keycode key = event->key.keysym.sym;
        return key == SDLK_BACKSPACE || key == SDLK_b || key == SDLK_ESCAPE;
    }
    if (event->type == SDL_CONTROLLERBUTTONUP)
        return event->cbutton.button == SDL_CONTROLLER_BUTTON_B;
    return 0;
}

/* mako may be absent. The child is detached so a missing binary or a
   slow bus does not stall the menu. */
static void upgrade_notify(const char *timeout_ms, const char *text)
{
    pid_t pid;
    int status = 0;
    if (!timeout_ms || !text)
        return;
    pid = fork();
    if (pid < 0)
        return;
    if (pid == 0) {
        pid_t worker = fork();
        if (worker < 0)
            _exit(127);
        if (worker > 0)
            _exit(0);
        setsid();
        execl("/usr/bin/mako-notify", "mako-notify", "--app-name", "rediviva-upgrade", "--timeout", timeout_ms,
              text, (char *)NULL);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
}

static void upgrade_stop_child(pid_t pid)
{
    int status = 0;
    int i;
    if (pid <= 0)
        return;
    kill(pid, SIGTERM);
    for (i = 0; i < 40; i++) {
        pid_t got = waitpid(pid, &status, WNOHANG);
        if (got == pid || (got < 0 && errno != EINTR))
            return;
        SDL_Delay(25);
    }
    kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
}

static long long upgrade_file_bytes(const char *path)
{
    struct stat st;
    if (!path || stat(path, &st) != 0 || st.st_size < 0)
        return 0;
    return (long long)st.st_size;
}

static void upgrade_clear_parts(void)
{
    unlink(UPGRADE_PART);
    unlink(UPGRADE_SHA_PART);
}

static void draw_upgrade_notice(App *app, const char *title, const char *body, const char *footer)
{
    SDL_Color title_ink = color_of(app->theme.title_color, 0xF4, 0xEB, 0xDD);
    SDL_Color ink = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    draw_background(app);
    draw_text(app, app->font, title, 24, 36, title_ink, 580);
    draw_lines(app, body, 24, 88, ink, 8);
    if (footer && footer[0])
        draw_onion_footer(app, footer, NULL);
    SDL_RenderPresent(app->renderer);
}

/* Same track, gap, and fill as draw_wait. */
static void draw_upgrade_bar(App *app, float fraction)
{
    SDL_Color bar = color_of(app->theme.highlight, 0xE8, 0xA0, 0xCC);
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color stroke = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Rect track;
    SDL_Rect border;
    SDL_Rect fill;
    if (fraction < 0.f)
        fraction = 0.f;
    if (fraction > 1.f)
        fraction = 1.f;
    track.x = 24;
    track.y = 236;
    track.w = 592;
    track.h = 18;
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
    if (fill.h > 0 && fill.w > 0) {
        SDL_SetRenderDrawColor(app->renderer, bar.r, bar.g, bar.b, 255);
        SDL_RenderFillRect(app->renderer, &fill);
    }
}

static long long upgrade_mib(long long bytes)
{
    if (bytes <= 0)
        return 0;
    return bytes / (1024LL * 1024LL);
}

static void draw_upgrade_download(App *app, long long got, long long total, int confirming)
{
    SDL_Color title_ink = color_of(app->theme.title_color, 0xF4, 0xEB, 0xDD);
    SDL_Color ink = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    char meter[96];
    float fraction = 0.f;
    const char *body = UPGRADE_DOWNLOAD_BODY;
    const char *footer = "B Cancel";
    draw_background(app);
    draw_text(app, app->font, "Downloading System Upgrade", 24, 150, title_ink, 580);
    if (total > 0) {
        int percent = got >= total ? 100 : (int)((got * 100) / total);
        if (percent < 0)
            percent = 0;
        fraction = (float)got / (float)total;
        snprintf(meter, sizeof(meter), "%d%%    %lld / %lld MiB", percent, upgrade_mib(got), upgrade_mib(total));
    } else {
        snprintf(meter, sizeof(meter), "%lld MiB downloaded", upgrade_mib(got));
    }
    draw_text(app, app->font_small ? app->font_small : app->font, meter, 24, 196, ink, 580);
    draw_upgrade_bar(app, fraction);
    if (confirming) {
        body = "Cancel upgrade download?\nProgress will be lost.";
        footer = "A Keep downloading  |  B Confirm cancel";
    }
    draw_lines(app, body, 24, 270, ink, 6);
    draw_onion_footer(app, footer, NULL);
    SDL_RenderPresent(app->renderer);
}

static void upgrade_load_installed(App *app)
{
    char *text = read_file(UPGRADE_OS_RELEASE, NULL);
    char ymd[16];
    char display[16];
    ymd[0] = '\0';
    display[0] = '\0';
    upgrade_installed_version(text, ymd, sizeof(ymd), display, sizeof(display));
    free(text);
    str_copy(app->upgrade_installed_ymd, sizeof(app->upgrade_installed_ymd), ymd);
    str_copy(app->upgrade_installed_text, sizeof(app->upgrade_installed_text), display[0] ? display : "Unknown");
}

static void open_upgrade(App *app)
{
    const char *latest = "Unknown";
    app->view = VIEW_UPGRADE;
    app->back_view = VIEW_SYSTEM;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "System Upgrade");
    upgrade_load_installed(app);
    if (app->upgrade_checked && app->upgrade_release.display[0])
        latest = app->upgrade_release.display;
    add_item(app, KIND_UPGRADE_CHECK, "Check for upgrade", -1, NULL);
    add_item(app, KIND_UPGRADE_STAGE, "Download & stage upgrade", -1, NULL);
    add_info(app, "Installed version", app->upgrade_installed_text);
    add_info(app, "Latest version", latest);
    reset_selection(app);
}

static void upgrade_show(App *app, const char *label)
{
    drain_input();
    open_upgrade(app);
    if (label)
        select_label(app, label);
}

static void upgrade_notice(App *app, const char *title, const char *body, int ok, const char *label)
{
    drain_input();
    wait_dismiss(app, title, body, ok);
    upgrade_show(app, label);
}

/* Append stdout until the child exits. B cancels the check. A full buffer
   is treated as a failed read so a cut-off document is not parsed. */
static int upgrade_fetch_latest(App *app, char **out)
{
    char *argv[] = {"wget", "-qO-", "-T", "15", "-U", "Rediviva",
                    "https://api.github.com/repos/QQh0st/Rediviva/releases/latest", NULL};
    int fds[2];
    pid_t pid;
    char *buf;
    size_t used = 0;
    int status = 0;
    int cancelled = 0;
    int truncated = 0;
    int reaped = 0;
    int lost = 0;
    *out = NULL;
    buf = malloc(UPGRADE_FETCH_CAP);
    if (!buf)
        return -1;
    buf[0] = '\0';
    if (pipe(fds) != 0) {
        free(buf);
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        free(buf);
        return -1;
    }
    if (pid == 0) {
        int errfd = open("/dev/null", O_WRONLY);
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
        if (errfd >= 0) {
            dup2(errfd, STDERR_FILENO);
            if (errfd != STDERR_FILENO)
                close(errfd);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fds[1]);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    for (;;) {
        int done;
        SDL_Event event;
        for (;;) {
            char chunk[2048];
            ssize_t n = read(fds[0], chunk, sizeof(chunk));
            size_t room;
            size_t take;
            if (n == 0)
                break;
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }
            if (used >= UPGRADE_FETCH_CAP - 1) {
                truncated = 1;
                break;
            }
            room = UPGRADE_FETCH_CAP - 1 - used;
            take = (size_t)n;
            if (take > room) {
                take = room;
                truncated = 1;
            }
            memcpy(buf + used, chunk, take);
            used += take;
            buf[used] = '\0';
            if (truncated)
                break;
        }
        draw_upgrade_notice(app, "Checking for System Upgrade",
                            "Asking the update server for the latest image.", "B Cancel");
        while (SDL_PollEvent(&event)) {
            note_controller_hotplug(&event);
            if (event_is_b(&event))
                cancelled = 1;
        }
        done = waitpid(pid, &status, WNOHANG);
        if (done == pid)
            reaped = 1;
        else if (done < 0 && errno != EINTR) {
            reaped = 1;
            lost = 1;
        }
        if (cancelled || truncated || reaped)
            break;
        SDL_Delay(40);
    }
    if (!reaped)
        upgrade_stop_child(pid);
    if (!cancelled && !truncated) {
        for (;;) {
            char chunk[2048];
            ssize_t n = read(fds[0], chunk, sizeof(chunk));
            size_t room;
            size_t take;
            if (n == 0)
                break;
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }
            if (used >= UPGRADE_FETCH_CAP - 1) {
                truncated = 1;
                break;
            }
            room = UPGRADE_FETCH_CAP - 1 - used;
            take = (size_t)n;
            if (take > room) {
                take = room;
                truncated = 1;
            }
            memcpy(buf + used, chunk, take);
            used += take;
            buf[used] = '\0';
            if (truncated)
                break;
        }
    }
    close(fds[0]);
    if (cancelled || truncated || lost || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        free(buf);
        return cancelled ? 1 : -1;
    }
    *out = buf;
    return 0;
}

static void upgrade_check_now(App *app)
{
    char *body = NULL;
    UpgradeRelease release;
    int fetched;
    int parsed;
    const char *label = "Check for upgrade";
    memset(&release, 0, sizeof(release));
    upgrade_notify("10000", "Checking for system upgrade...");
    fetched = upgrade_fetch_latest(app, &body);
    if (fetched == 1) {
        free(body);
        upgrade_show(app, label);
        return;
    }
    if (fetched != 0) {
        free(body);
        upgrade_notice(app, "Upgrade Check Failed",
                       "Could not reach the update server.\nCheck the network and try again.", 0, label);
        return;
    }
    parsed = upgrade_parse_latest(body, &release);
    free(body);
    if (parsed != 0) {
        upgrade_notice(app, "Upgrade Check Failed",
                       parsed == -2 ? "The latest release has no system image for this device."
                                    : "The update list could not be read.",
                       0, label);
        return;
    }
    app->upgrade_checked = 1;
    app->upgrade_release = release;
    upgrade_show(app, label);
}

static int upgrade_prepare_dir(void)
{
    if (dir_exists(UPGRADE_DIR))
        return 0;
    if (mkdir(UPGRADE_DIR, 0755) == 0 || errno == EEXIST)
        return 0;
    return -1;
}

static int upgrade_download_tar(App *app)
{
    char url[UPGRADE_URL_LEN];
    char *argv[8];
    pid_t pid;
    int status = 0;
    int confirming = 0;
    int await_release = 0;
    int cancelled = 0;
    int reaped = 0;
    int lost = 0;
    str_copy(url, sizeof(url), app->upgrade_release.url);
    argv[0] = "wget";
    argv[1] = "-q";
    argv[2] = "-O";
    argv[3] = UPGRADE_PART;
    argv[4] = "-U";
    argv[5] = "Rediviva";
    argv[6] = url;
    argv[7] = NULL;
    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        int fd = open("/dev/null", O_WRONLY);
        if (fd >= 0) {
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            if (fd > STDERR_FILENO)
                close(fd);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    for (;;) {
        SDL_Event event;
        int done;
        draw_upgrade_download(app, upgrade_file_bytes(UPGRADE_PART), app->upgrade_release.size, confirming);
        while (SDL_PollEvent(&event)) {
            note_controller_hotplug(&event);
            if (event_b_released(&event))
                await_release = 0;
            if (event_is_a(&event) && confirming) {
                confirming = 0;
            } else if (event_is_b(&event)) {
                if (!confirming) {
                    confirming = 1;
                    await_release = 1;
                } else if (!await_release) {
                    cancelled = 1;
                }
            }
        }
        if (!reaped) {
            done = waitpid(pid, &status, WNOHANG);
            if (done == pid)
                reaped = 1;
            else if (done < 0 && errno != EINTR) {
                reaped = 1;
                lost = 1;
            }
        }
        if (cancelled)
            break;
        if (reaped && !confirming)
            break;
        SDL_Delay(40);
    }
    if (cancelled) {
        if (!reaped)
            upgrade_stop_child(pid);
        return 1;
    }
    if (!reaped)
        upgrade_stop_child(pid);
    if (lost || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return -1;
    if (upgrade_file_bytes(UPGRADE_PART) <= 0)
        return -1;
    return 0;
}

/* Drop older staged images. keep is the file just renamed into place.
   rename() already replaced a file of that same name, so it is left alone. */
static void upgrade_remove_staged_tars(const char *keep)
{
    DIR *dir = opendir(UPGRADE_DIR);
    struct dirent *ent;
    if (!dir)
        return;
    while ((ent = readdir(dir)) != NULL) {
        char path[512];
        if (keep && strcmp(ent->d_name, keep) == 0)
            continue;
        if (!upgrade_is_image_tar(ent->d_name, NULL, 0))
            continue;
        if (snprintf(path, sizeof(path), "%s/%s", UPGRADE_DIR, ent->d_name) >= (int)sizeof(path))
            continue;
        /* unlink removes that name. It does not follow a symlink, and it
           refuses a directory, so there is no stat-then-delete race. */
        unlink(path);
    }
    closedir(dir);
}

/* Download the checksum, compare it, then rename the part into place.
   Any failure removes the part files and shows a notice. */
static int upgrade_verify_and_stage(App *app)
{
    char sha_url[UPGRADE_URL_LEN];
    char dest[512];
    char *sha_text;
    char expect[UPGRADE_DIGEST_LEN];
    char actual[256];
    char *fetch[8];
    char *sum[] = {"sha256sum", UPGRADE_PART, NULL};
    int rc;
    const char *label = "Download & stage upgrade";
    draw_upgrade_notice(app, "Verifying SHA-256 checksum...",
                        "Checking the downloaded image before it is staged.", "Please wait");
    str_copy(sha_url, sizeof(sha_url), app->upgrade_release.sha_url);
    fetch[0] = "wget";
    fetch[1] = "-q";
    fetch[2] = "-O";
    fetch[3] = UPGRADE_SHA_PART;
    fetch[4] = "-U";
    fetch[5] = "Rediviva";
    fetch[6] = sha_url;
    fetch[7] = NULL;
    rc = run_wait(fetch);
    sha_text = rc == 0 ? read_file(UPGRADE_SHA_PART, NULL) : NULL;
    if (rc != 0 || !sha_text || upgrade_parse_digest(sha_text, expect, sizeof(expect)) != 0) {
        free(sha_text);
        upgrade_clear_parts();
        upgrade_notice(app, "Checksum Failed",
                       "The checksum file could not be read.\nThe download was removed and nothing was staged.", 0,
                       label);
        return -1;
    }
    free(sha_text);
    rc = run_capture_rc(sum, actual, sizeof(actual));
    if (rc != 0 || !upgrade_digests_match(expect, actual)) {
        upgrade_clear_parts();
        upgrade_notice(app, "Checksum Failed",
                       "The checksum did not match.\nThe download was removed and nothing was staged.", 0, label);
        return -1;
    }
    if (snprintf(dest, sizeof(dest), "%s/%s", UPGRADE_DIR, app->upgrade_release.name) >= (int)sizeof(dest)) {
        upgrade_clear_parts();
        upgrade_notice(app, "Could Not Stage", "The image could not be moved into place.\nNothing was staged.", 0,
                       label);
        return -1;
    }
    /* rename replaces an existing file of the same name on this filesystem.
       Older names are removed only after that move succeeds. */
    if (rename(UPGRADE_PART, dest) != 0) {
        upgrade_clear_parts();
        upgrade_notice(app, "Could Not Stage", "The image could not be moved into place.\nNothing was staged.", 0,
                       label);
        return -1;
    }
    upgrade_remove_staged_tars(app->upgrade_release.name);
    unlink(UPGRADE_SHA_PART);
    sync();
    return 0;
}

static void upgrade_stage_now(App *app)
{
    char space[192];
    struct statvfs vfs;
    unsigned long long unit;
    unsigned long long avail;
    unsigned long long need;
    int downloaded;
    const char *label = "Download & stage upgrade";
    upgrade_load_installed(app);
    if (!app->upgrade_checked || !app->upgrade_release.name[0]) {
        upgrade_notice(app, "Check for Upgrade First", "Run Check for upgrade first.", 0, label);
        return;
    }
    if (!upgrade_is_newer(app->upgrade_installed_ymd, app->upgrade_release.ymd)) {
        snprintf(space, sizeof(space), "This system is already up to date.\nInstalled %s.\nLatest %s.",
                 app->upgrade_installed_text[0] ? app->upgrade_installed_text : "Unknown",
                 app->upgrade_release.display[0] ? app->upgrade_release.display : "Unknown");
        upgrade_notice(app, "Up to Date", space, 1, label);
        return;
    }
    if (!app->upgrade_release.has_sha || !app->upgrade_release.sha_url[0]) {
        upgrade_notice(app, "Checksum Missing",
                       "This release has no checksum file.\nAn unverified image will not be staged.", 0, label);
        return;
    }
    if (statvfs("/storage", &vfs) != 0) {
        upgrade_notice(app, "Not Enough Space", "Could not read free space on storage.", 0, label);
        return;
    }
    unit = vfs.f_frsize ? (unsigned long long)vfs.f_frsize : (unsigned long long)vfs.f_bsize;
    avail = (unsigned long long)vfs.f_bavail * unit;
    need = (unsigned long long)upgrade_bytes_required(app->upgrade_release.size);
    if (avail < need) {
        snprintf(space, sizeof(space),
                 "Not enough free space on storage.\nAvailable %llu MiB.\nRequired %llu MiB.",
                 avail / (1024ull * 1024ull), need / (1024ull * 1024ull));
        upgrade_notice(app, "Not Enough Space", space, 0, label);
        return;
    }
    if (upgrade_prepare_dir() != 0) {
        upgrade_notice(app, "Download Failed", "Could not create the update folder on storage.", 0, label);
        return;
    }
    upgrade_clear_parts();
    downloaded = upgrade_download_tar(app);
    if (downloaded == 1) {
        upgrade_clear_parts();
        upgrade_show(app, label);
        return;
    }
    if (downloaded != 0) {
        upgrade_clear_parts();
        upgrade_notice(app, "Download Failed", "The download did not finish.\nNothing was staged.", 0, label);
        return;
    }
    if (upgrade_verify_and_stage(app) != 0)
        return;
    upgrade_notify("20000",
                   "System upgrade staged for next reboot (if you want to upgrade now, please hit Restart in the settings menu)");
    upgrade_show(app, label);
}

static void open_clock(App *app)
{
    app->view = VIEW_CLOCK;
    app->back_view = VIEW_DEVICE;
    app->clock_edit = 0;
    app->item_count = 0;
    app->open_system = NULL;
    app->open_dir[0] = '\0';
    str_copy(app->title, sizeof(app->title), "Clock");
    add_item(app, KIND_CLOCK_TOGGLE, "Automatic Time", -1, NULL);
    add_item(app, KIND_TZ, "Time Zone", -1, NULL);
    add_item(app, KIND_CLOCK_VALUE, "Date", -1, NULL);
    add_item(app, KIND_CLOCK_VALUE, "Time", -1, NULL);
    add_item(app, KIND_CLOCK_TOGGLE, "24-Hour Clock", -1, NULL);
    add_item(app, KIND_INFO, "Last Synced", -1, NULL);
    refresh_sync_text(app);
    refresh_clock_rows(app);
    reset_selection(app);
}

static TzEntry *tz_cache;
static int tz_cache_count;
static int tz_cache_ready;

static void tz_ensure(void)
{
    if (tz_cache_ready)
        return;
    tz_cache = calloc(640, sizeof(TzEntry));
    if (!tz_cache) {
        tz_cache_count = 0;
        tz_cache_ready = 1;
        return;
    }
    tz_cache_count = tz_load(tz_cache, 640, time(NULL));
    tz_cache_ready = 1;
}

static void open_timezones(App *app)
{
    int i;
    int current = 0;
    int page;
    app->view = VIEW_TZ;
    app->back_view = VIEW_CLOCK;
    app->clock_edit = 0;
    app->item_count = 0;
    app->open_system = NULL;
    str_copy(app->title, sizeof(app->title), "Time Zone");
    tz_ensure();
    for (i = 0; i < tz_cache_count && app->item_count < UI_MAX_ITEMS; i++) {
        int is_current = strcmp(tz_cache[i].id, app->timezone) == 0;
        Item *item;
        add_item(app, KIND_TZ, tz_cache[i].label, -1, NULL);
        item = &app->items[app->item_count - 1];
        str_copy(item->image, sizeof(item->image), tz_cache[i].id);
        if (is_current) {
            str_copy(item->badge, sizeof(item->badge), "Current");
            current = app->item_count - 1;
        } else {
            tz_format_offset(tz_cache[i].offset_min, item->badge, sizeof(item->badge));
        }
    }
    if (app->item_count == 0)
        add_item(app, KIND_INFO, "No time zones found.", -1, NULL);
    /* Open with the current zone on the fourth row when the list is long enough. */
    app->selected = current;
    page = page_size(app);
    if (page < 1)
        page = 1;
    app->scroll = current - 3;
    if (app->scroll < 0)
        app->scroll = 0;
    if (app->item_count > page && app->scroll > app->item_count - page)
        app->scroll = app->item_count - page;
    if (app->selected < app->scroll || app->selected >= app->scroll + page)
        ensure_visible(app);
}

static void apply_timezone(App *app, const char *id)
{
    if (!app || !id || !id[0])
        return;
    str_copy(app->timezone, sizeof(app->timezone), id);
    if (app->dump_mode) {
        setenv("TZ", id, 1);
        tzset();
        return;
    }
    rediviva_set("system.timezone", id);
    clock_apply_zone(id);
}

static void clock_shift_field(App *app, int direction)
{
    int count;
    if (!app || direction == 0)
        return;
    count = clock_field_count(app->clock_edit, app->clock_24);
    app->clock_field += direction > 0 ? 1 : -1;
    if (app->clock_field < 0)
        app->clock_field = 0;
    if (app->clock_field >= count)
        app->clock_field = count - 1;
}

static int item_skippable_cb(int index, void *user)
{
    const App *app = user;
    if (!app || index < 0 || index >= app->item_count)
        return 1;
    return row_unselectable(&app->items[index]);
}

/* D-pad Left/Right on a text list. Home and the system grid do not use
   this: home is four fixed slots, and the system grid moves one column.
   Shoulder paging on that grid already snaps a full page in ensure_visible,
   so it stays on move_selection.
   Brightness, menu volume, sleep, automatic time, and the 24-hour switch
   keep Left/Right as a value change and never call this. The left stick
   still steps one row, so a nudge does not jump a page. */
static void list_page(App *app, int direction)
{
    if (!app || direction == 0)
        return;
    if (app->view == VIEW_HOME || app->view == VIEW_RECENTS || layout_grid(app))
        return;
    list_page_move(&app->selected, &app->scroll, app->item_count, page_size(app),
                   direction > 0 ? 1 : -1, item_skippable_cb, app);
    /* Paging does not call move_selection. Reveal a trailing info row
       when the landing spot is the last selectable item. */
    ensure_visible(app);
    note_selection_move(app);
}

static void page_action(App *app, int direction)
{
    if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        app->preview_screen += direction > 0 ? 1 : -1;
        if (app->preview_screen < 0)
            app->preview_screen = 2;
        if (app->preview_screen > 2)
            app->preview_screen = 0;
        return;
    }
    if (!app || direction == 0 || app->clock_edit)
        return;
    if (app->view == VIEW_HOME || app->view == VIEW_RECENTS || layout_grid(app))
        move_selection(app, direction > 0 ? page_size(app) : -page_size(app));
    else
        list_page(app, direction);
}

static int game_info_list(const App *app)
{
    if (!app)
        return 0;
    if (app->view == VIEW_FAVORITES)
        return 1;
    if (app->view == VIEW_GAMES && app->back_view != VIEW_SETTINGS)
        return 1;
    return 0;
}

static void close_info(App *app)
{
    if (!app)
        return;
    if (app->view == VIEW_INFO) {
        app->view = app->info_from;
        str_copy(app->title, sizeof(app->title), app->info_saved_title);
    }
    free(app->info_game.desc);
    memset(&app->info_game, 0, sizeof(app->info_game));
    info_clear_lines(app);
    app->info_scroll = 0;
    app->info_visible = 0;
    app->info_can_scroll = 0;
    app->info_system[0] = '\0';
    app->info_saved_title[0] = '\0';
}

static void info_system_name(const App *app, const Game *game, char *dst, size_t dst_len)
{
    const System *system;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    system = app->open_system;
    if ((!system || !system->fullname[0]) && game && game->system[0])
        system = catalog_find_system(&app->catalog, game->system);
    if (system && system->fullname[0])
        str_copy(dst, dst_len, system->fullname);
    else if (system && system->name[0])
        str_copy(dst, dst_len, system->name);
    else if (game && game->system[0])
        str_copy(dst, dst_len, game->system);
}

static void open_info(App *app)
{
    Game game;
    ListEntry entry;
    const Item *item;
    if (!game_info_list(app))
        return;
    if (!current_game(app, &game, &entry) || game.is_dir)
        return;
    if (app->selected < 0 || app->selected >= app->item_count)
        return;
    item = &app->items[app->selected];
    close_info(app);
    app->info_from = app->view;
    str_copy(app->info_saved_title, sizeof(app->info_saved_title), app->title);
    str_copy(app->title, sizeof(app->title), item->label[0] ? item->label : game.name);
    info_system_name(app, &game, app->info_system, sizeof(app->info_system));
    app->info_entry = entry;
    eslist_read_game(game.path, &app->info_game);
    if (item->image[0])
        str_copy(app->info_game.image, sizeof(app->info_game.image), item->image);
    if (!app->info_game.has_rating && item->has_rating) {
        app->info_game.has_rating = 1;
        app->info_game.rating = item->rating;
    }
    app->info_scroll = 0;
    app->view = VIEW_INFO;
}

/* Up and down move the description. Returns 1 when this screen owns the key,
   including when there is nothing to scroll, so the list behind it stays. */
static int info_move(App *app, int delta)
{
    int max_scroll;
    if (!app || app->view != VIEW_INFO)
        return 0;
    if (!app->info_can_scroll || delta == 0)
        return 1;
    app->info_scroll += delta > 0 ? 1 : -1;
    if (app->info_scroll < 0)
        app->info_scroll = 0;
    max_scroll = app->info_line_count - app->info_visible;
    if (max_scroll < 0)
        max_scroll = 0;
    if (app->info_scroll > max_scroll)
        app->info_scroll = max_scroll;
    return 1;
}

static void info_page(App *app, int direction)
{
    int step;
    int i;
    if (!app || app->view != VIEW_INFO || direction == 0)
        return;
    step = app->info_visible > 1 ? app->info_visible - 1 : 4;
    for (i = 0; i < step; i++)
        info_move(app, direction);
}

static void on_x(App *app)
{
    if (!app || app->view == VIEW_INFO)
        return;
    /* X on a game list opens Info. On Bluetooth it disconnects, and
       only a connected device row. Details and Audio Output ignore it. */
    if (app->view == VIEW_BLUETOOTH || app->view == VIEW_BTAUDIO || app->view == VIEW_BTINFO) {
        if (app->view == VIEW_BLUETOOTH)
            bt_disconnect_selected(app);
        return;
    }
    open_info(app);
}

/* MTP is not stored. The helper's active flag lives in /run, and this
   page stops it on B, on window close, and if the process exits. */
static const char *USB_TRANSFER_BIN = "/usr/sbin/rediviva-usb-mtp";
static const char *USB_TRANSFER_OK =
    "Connect the handheld to the PC with a USB cable that carries data.\n"
    "Open File Explorer, then This PC.\n"
    "Open the Rediviva device, then Roms.\n"
    "Copy the games into the folders for each system.\n"
    "Wait until the copy finishes, then press B on the handheld.\n"
    "MTP appears as a portable device, not as a drive letter.\n"
    "A charge-only cable will not show the device.";
static const char *USB_TRANSFER_FAIL =
    "Could not start USB transfer.\n"
    "A PC will not see this handheld.\n"
    "Press B to leave this page.";
static const char *USB_TRANSFER_FOOTER = "B Finish Games Transfer";

static pid_t transfer_inhibit_pid = -1;
static int transfer_live = 0;
static int transfer_exit_hook = 0;
static int transfer_signals_saved = 0;
static int transfer_saver_was_on = 0;
static volatile sig_atomic_t transfer_signal = 0;
static struct sigaction transfer_old_term;
static struct sigaction transfer_old_int;
static struct sigaction transfer_old_hup;

static void transfer_on_signal(int sig)
{
    transfer_signal = sig;
}

static void transfer_backlight_on(void)
{
    char power[320];
    if (backlight_nodes(NULL, 0, NULL, 0, power, sizeof(power)) != 0)
        return;
    if (power[0])
        write_sys_int(power, 0);
}

static void transfer_inhibit_begin(void)
{
    pid_t pid;
    if (transfer_inhibit_pid > 0)
        return;
    pid = fork();
    if (pid < 0)
        return;
    if (pid == 0) {
        /* Exit with the launcher, including when the launcher is killed. */
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() == 1)
            _exit(0);
        execlp("systemd-inhibit", "systemd-inhibit",
               "--what=sleep:idle:handle-lid-switch:handle-power-key",
               "--who=usb-game-transfer",
               "--why=USB game transfer",
               "--mode=block",
               "tail", "-f", "/dev/null", (char *)NULL);
        _exit(127);
    }
    transfer_inhibit_pid = pid;
}

static void transfer_inhibit_end(void)
{
    int status = 0;
    if (transfer_inhibit_pid <= 0)
        return;
    kill(transfer_inhibit_pid, SIGTERM);
    while (waitpid(transfer_inhibit_pid, &status, 0) < 0 && errno == EINTR)
        ;
    transfer_inhibit_pid = -1;
}

static void transfer_arm_signals(void)
{
    struct sigaction action;
    if (transfer_signals_saved)
        return;
    memset(&action, 0, sizeof(action));
    action.sa_handler = transfer_on_signal;
    sigaction(SIGTERM, &action, &transfer_old_term);
    sigaction(SIGINT, &action, &transfer_old_int);
    sigaction(SIGHUP, &action, &transfer_old_hup);
    transfer_signals_saved = 1;
}

static void transfer_restore_signals(void)
{
    if (!transfer_signals_saved)
        return;
    sigaction(SIGTERM, &transfer_old_term, NULL);
    sigaction(SIGINT, &transfer_old_int, NULL);
    sigaction(SIGHUP, &transfer_old_hup, NULL);
    transfer_signals_saved = 0;
}

/* Stops MTP and drops the suspend block. Safe to call more than once.
   Does not touch SDL, so the exit hook can call it. */
static void transfer_release(void)
{
    char *argv[3];
    if (!transfer_live)
        return;
    transfer_live = 0;
    argv[0] = (char *)USB_TRANSFER_BIN;
    argv[1] = "stop";
    argv[2] = NULL;
    run_wait(argv);
    transfer_inhibit_end();
    transfer_restore_signals();
}

static void transfer_at_exit(void)
{
    transfer_release();
}

static void transfer_finish_page(App *app, int back_to_services)
{
    int restore_saver = transfer_saver_was_on;
    transfer_release();
    transfer_saver_was_on = 0;
    if (restore_saver)
        SDL_EnableScreenSaver();
    if (!app || !back_to_services)
        return;
    open_services(app);
    {
        const char *stem = service_menu_id(service_menu_count() - 1);
        if (stem)
            select_stem(app, stem);
    }
}

static void usb_transfer_page(App *app)
{
    char pidbuf[32];
    char *argv[4];
    int started;
    const char *body;
    if (!app)
        return;
    if (!transfer_exit_hook) {
        atexit(transfer_at_exit);
        transfer_exit_hook = 1;
    }
    transfer_signal = 0;
    transfer_live = 1;
    transfer_saver_was_on = SDL_IsScreenSaverEnabled();
    SDL_DisableScreenSaver();
    transfer_arm_signals();
    transfer_inhibit_begin();
    transfer_backlight_on();
    /* Same full-screen notice as the upgrade pages, without the download bar. */
    draw_upgrade_notice(app, "USB Game Transfer", "Starting USB transfer.", USB_TRANSFER_FOOTER);
    snprintf(pidbuf, sizeof(pidbuf), "%ld", (long)getpid());
    argv[0] = (char *)USB_TRANSFER_BIN;
    argv[1] = "start";
    argv[2] = pidbuf;
    argv[3] = NULL;
    started = run_wait(argv) == 0;
    if (transfer_signal) {
        int sig = (int)transfer_signal;
        transfer_finish_page(app, 0);
        signal(sig, SIG_DFL);
        raise(sig);
        return;
    }
    body = started ? USB_TRANSFER_OK : USB_TRANSFER_FAIL;
    drain_input();
    for (;;) {
        SDL_Event event;
        if (transfer_signal) {
            int sig = (int)transfer_signal;
            transfer_finish_page(app, 0);
            signal(sig, SIG_DFL);
            raise(sig);
            return;
        }
        transfer_backlight_on();
        draw_upgrade_notice(app, "USB Game Transfer", body, USB_TRANSFER_FOOTER);
        while (SDL_PollEvent(&event)) {
            note_controller_hotplug(&event);
            if (event.type == SDL_QUIT) {
                transfer_finish_page(app, 0);
                app->quit_after = 1;
                return;
            }
            if (event_is_b(&event)) {
                transfer_finish_page(app, 1);
                return;
            }
        }
        SDL_Delay(40);
    }
}

static void activate(App *app)
{
    const Item *item;
    if (app->view == VIEW_INFO) {
        if (!app->info_entry.command[0])
            list_entry_command(&app->info_entry, &app->catalog, app->info_entry.command,
                               sizeof(app->info_entry.command));
        launch_command(app, app->info_entry.command, &app->info_entry);
        return;
    }
    if (app->view == VIEW_KEYPAD) {
        keypad_press(app);
        return;
    }
    if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        creator_activate(app);
        return;
    }
    if (app->clock_edit) {
        if (!app->dump_mode)
            clock_commit_time(&app->clock_draft);
        app->clock_edit = 0;
        return;
    }
    if (app->item_count <= 0)
        return;
    item = &app->items[app->selected];
    if (item->kind == KIND_INFO || item->disabled)
        return;
    if (item->kind == KIND_CLOCK && app->view == VIEW_DEVICE) {
        open_clock(app);
        return;
    }
    if (app->view == VIEW_CLOCK && item->kind == KIND_TZ) {
        open_timezones(app);
        return;
    }
    if (app->view == VIEW_TZ && item->kind == KIND_TZ) {
        apply_timezone(app, item->image);
        open_clock(app);
        select_label(app, "Time Zone");
        return;
    }
    if (app->view == VIEW_CLOCK && item->kind == KIND_CLOCK_VALUE) {
        time_t now = time(NULL);
        localtime_r(&now, &app->clock_draft);
        app->clock_field = 0;
        app->clock_edit = strcmp(item->label, "Date") == 0 ? CLOCK_EDIT_DATE : CLOCK_EDIT_TIME;
        return;
    }
    if (item->kind == KIND_WIFI) {
        open_wifi(app);
        return;
    }
    if (item->kind == KIND_BLUETOOTH) {
        bt_seen[0] = '\0';
        open_bluetooth(app);
        return;
    }
    if (item->kind == KIND_SERVICES) {
        open_services(app);
        return;
    }
    if (item->kind == KIND_DEVICE && app->view == VIEW_SETTINGS) {
        open_device(app);
        return;
    }
    if (item->kind == KIND_SYSTEM_MENU && app->view == VIEW_SETTINGS) {
        open_system_menu(app);
        return;
    }
    if (item->kind == KIND_ABOUT && app->view == VIEW_SYSTEM) {
        open_about(app);
        return;
    }
    if (item->kind == KIND_HIDDEN_SYSTEMS && app->view == VIEW_SYSTEM) {
        open_hidden_systems(app);
        return;
    }
    if (item->kind == KIND_UNHIDE && app->view == VIEW_HIDDEN) {
        /* Unhide writes the flag back to 0. ROM files are not moved. */
        if (hide_unhide_system(item->image) != 0)
            return;
        if (hide_any_hidden()) {
            open_hidden_systems(app);
            return;
        }
        open_system_menu(app);
        select_kind(app, KIND_ABOUT);
        return;
    }
    if (item->kind == KIND_SCAN_SCUMMVM && app->view == VIEW_GAMES) {
        /* Run the existing scan script, then rebuild this list. The
           script no longer restarts the launcher. */
        if (!app->dump_mode && item->image[0])
            launch_command(app, item->image, NULL);
        catalog_scan_cache_clear();
        if (app->open_system)
            open_directory(app, app->open_system, app->open_dir, app->title);
        select_label(app, "Scan ScummVM Games");
        return;
    }
    if (item->kind == KIND_SCAN_IDTECH && app->view == VIEW_GAMES) {
        /* Run generate-idtech.sh, then rebuild this list. The launcher
           stays open. Scan is the first row of the iDtech list. */
        if (!app->dump_mode && item->image[0])
            launch_command(app, item->image, NULL);
        catalog_scan_cache_clear();
        if (app->open_system)
            open_directory(app, app->open_system, app->open_dir, app->title);
        select_label(app, "Scan id Tech Games");
        return;
    }
    if ((item->kind == KIND_HIDE_PORTS || item->kind == KIND_HIDE_SCUMMVM ||
         item->kind == KIND_HIDE_PICO8 || item->kind == KIND_HIDE_SYSTEM) &&
        app->view == VIEW_GAMES) {
        const char *id = "ports";
        if (item->kind == KIND_HIDE_SCUMMVM)
            id = "scummvm";
        else if (item->kind == KIND_HIDE_PICO8)
            id = "pico-8";
        else if (item->kind == KIND_HIDE_SYSTEM)
            id = item->image;
        /* Reversible, so there is no confirmation screen. Files stay. */
        if (hide_system(id) != 0)
            return;
        open_systems(app);
        return;
    }
    if (item->kind == KIND_AUDIO && app->view == VIEW_DEVICE) {
        open_btaudio(app);
        return;
    }
    if (item->kind == KIND_TOOL && app->view == VIEW_DEVICE) {
        /* Launch the module script. A NULL entry keeps it out of Recents. */
        if (!app->dump_mode && item->image[0])
            launch_command(app, item->image, NULL);
        return;
    }
    if (item->kind == KIND_UPGRADE && app->view == VIEW_SYSTEM) {
        open_upgrade(app);
        return;
    }
    if (app->view == VIEW_UPGRADE && item->kind == KIND_UPGRADE_CHECK) {
        upgrade_check_now(app);
        return;
    }
    if (app->view == VIEW_UPGRADE && item->kind == KIND_UPGRADE_STAGE) {
        upgrade_stage_now(app);
        return;
    }
    if (item->kind == KIND_USB_TRANSFER) {
        usb_transfer_page(app);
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
    if (item->kind == KIND_THEME_CREATE && app->view == VIEW_SETTINGS) {
        open_theme_create(app);
        return;
    }
    if (item->kind == KIND_SETTINGS && app->view == VIEW_HOME) {
        open_settings(app);
        return;
    }
    if (item->kind == KIND_POWER) {
        int reboot = strcmp(item->icon_stem, "restart") == 0;
        str_copy(app->title, sizeof(app->title), reboot ? "Restarting" : "Shutting Down");
        request_power(reboot ? "reboot" : "poweroff");
        return;
    }
    if (app->view == VIEW_THEMES && item->theme_index >= 0) {
        View back = app->back_view;
        apply_theme_index(app, item->theme_index);
        if (back == VIEW_HOME) {
            reload_systems(app);
            rebuild_home(app);
            return;
        }
        open_settings(app);
        select_kind(app, KIND_THEMES);
        return;
    }
    if (item->kind == KIND_SYSTEM && item->system_index >= 0) {
        const System *system = &app->catalog.systems[item->system_index];
        char title[128];
        app->back_view = VIEW_SYSTEMS;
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
    if (app->job.running) {
        int kind = app->job_kind;
        proc_cancel(&app->job);
        app->job_kind = JOB_NONE;
        /* B cancels an in-flight scan and stays on the menu. A list load
           that the user backs out of is dropped with the screen. */
        if (kind == JOB_WIFI_SCAN && app->view == VIEW_WIFI) {
            wifi_paint(app, app->wifi_list_cache, app->wifi_list_rc, 0, 1);
            return;
        }
    }
    if (app->view == VIEW_INFO) {
        close_info(app);
        return;
    }
    if (app->clock_edit) {
        app->clock_edit = 0;
        return;
    }
    if (app->view == VIEW_HOME)
        return;
    if (app->view == VIEW_TZ) {
        open_clock(app);
        select_label(app, "Time Zone");
        return;
    }
    if (app->view == VIEW_CLOCK) {
        open_device(app);
        select_kind(app, KIND_CLOCK);
        return;
    }
    if (app->view == VIEW_KEYPAD) {
        if (app->keyboard.use == KEYBOARD_NAME) {
            app->view = VIEW_THEME_CREATE;
            str_copy(app->title, sizeof(app->title), "Create Theme");
            return;
        }
        open_wifi(app);
        return;
    }
    if (app->view == VIEW_HEX) {
        app->view = VIEW_THEME_CREATE;
        return;
    }
    if (app->view == VIEW_THEME_APPLY) {
        app->view = VIEW_THEME_CREATE;
        return;
    }
    if (app->view == VIEW_THEME_CREATE) {
        close_preview_fonts(app);
        open_settings(app);
        select_kind(app, KIND_THEME_CREATE);
        return;
    }
    if (app->view == VIEW_NETINFO) {
        open_wifi(app);
        select_stem(app, "wifi-status");
        return;
    }
    if (app->view == VIEW_BTAUDIO) {
        open_device(app);
        select_kind(app, KIND_AUDIO);
        return;
    }
    if (app->view == VIEW_BTINFO) {
        char mac[32];
        str_copy(mac, sizeof(mac), bt_keep_mac);
        open_bluetooth(app);
        if (mac[0])
            select_btdev(app, mac);
        else
            select_stem(app, "bt-info");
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
        open_device(app);
        select_kind(app, KIND_SERVICES);
        return;
    }
    if (app->view == VIEW_UPGRADE) {
        open_system_menu(app);
        select_kind(app, KIND_UPGRADE);
        return;
    }
    if (app->view == VIEW_ABOUT) {
        open_system_menu(app);
        select_kind(app, KIND_ABOUT);
        return;
    }
    if (app->view == VIEW_HIDDEN) {
        open_system_menu(app);
        if (hide_any_hidden())
            select_kind(app, KIND_HIDDEN_SYSTEMS);
        else
            select_kind(app, KIND_ABOUT);
        return;
    }
    if (app->view == VIEW_DEVICE) {
        open_settings(app);
        select_kind(app, KIND_DEVICE);
        return;
    }
    if (app->view == VIEW_SYSTEM) {
        open_settings(app);
        select_kind(app, KIND_SYSTEM_MENU);
        return;
    }
    if (app->view == VIEW_THEMES) {
        if (app->back_view == VIEW_HOME) {
            reload_systems(app);
            rebuild_home(app);
            return;
        }
        open_settings(app);
        select_kind(app, KIND_THEMES);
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
    if (app->view == VIEW_GAMES) {
        open_systems(app);
        return;
    }
    reload_systems(app);
    rebuild_home(app);
}

static void remember_favorite_rating(App *app, const Game *game, ListEntry *entry)
{
    float rating = 0;
    int has;
    if (!app || !game || !entry)
        return;
    /* The game list already parsed this rom. Recents has no rating yet. */
    if (app->view == VIEW_GAMES) {
        has = game->has_rating;
        rating = game->rating;
    } else
        has = eslist_lookup_rating(entry->rompath, &rating);
    list_entry_set_rating(entry, has, rating);
}

static void toggle_favorite(App *app)
{
    ListEntry entry;
    Game game;
    if (!current_game(app, &game, &entry) || game.is_dir)
        return;
    if (!gamelist_contains(&app->favorites, entry.rompath))
        remember_favorite_rating(app, &game, &entry);
    gamelist_toggle(&app->favorites, &entry);
    gamelist_save(&app->favorites);
    if (app->view == VIEW_FAVORITES) {
        open_saved_list(app, VIEW_FAVORITES, &app->favorites, "Favorites");
    }
}

static void on_y(App *app)
{
    if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        app->preview_half = !app->preview_half;
        return;
    }
    if (app->view == VIEW_INFO)
        return;
    if (app->view == VIEW_BLUETOOTH || app->view == VIEW_BTAUDIO || app->view == VIEW_BTINFO) {
        if (app->view == VIEW_BLUETOOTH)
            bt_forget_selected(app);
        return;
    }
    if (app->view == VIEW_WIFI && app->selected >= 0 && app->selected < app->item_count) {
        const Item *item = &app->items[app->selected];
        if (wifi_row_forgettable(app))
        {
            char ssid[160];
            char *argv[] = {"wifictl", "forget", ssid, NULL};
            str_copy(ssid, sizeof(ssid), item->image[0] ? item->image : item->label);
            run_wait(argv);
            app->wifi_list_valid = 0;
            open_wifi(app);
            return;
        }
    }
    toggle_favorite(app);
}

/* Onion's Menu sound row loops the theme track. 0 is silent.
   The buffer is already gapless. This walks it and wraps to sample 0
   with nothing inserted between the last sample and the first. */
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
    SDL_AudioDeviceID dev;

    if (!app)
        return;
    /* Close whenever a device id is still held. A disconnected Bluetooth
       sink leaves audio_ready set and GetAudioDeviceStatus STOPPED, and
       skipping the close would keep that dead stream around. */
    if (!app->audio_ready && app->audio_dev == 0)
        return;
    dev = app->audio_dev;
    app->audio_dev = 0;
    app->audio_ready = 0;
    if (dev != 0)
        SDL_CloseAudioDevice(dev);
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
    /* 4096 stereo frames at 44.1 kHz is about 93 ms, so the callback
       runs half as often as it did with 2048. */
    want.samples = 4096;
    want.callback = bgm_callback;
    want.userdata = app;
    app->audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    driver = SDL_GetCurrentAudioDriver();
    if (app->audio_dev == 0) {
        fprintf(stderr, "onion-launcher: menu sound %s: %s\n", driver ? driver : "audio", SDL_GetError());
        return 0;
    }
    app->audio_ready = 1;
    /* This function is only called when the volume is above zero. */
    SDL_PauseAudioDevice(app->audio_dev, 0);
    fprintf(stderr, "onion-launcher: menu sound %s volume %d/20\n", driver ? driver : "audio", app->menu_volume);
    return 1;
}

static void open_menu_audio(App *app)
{
    const char *saved;
    int attempt;
    if (!app || app->dump_mode || app->audio_ready)
        return;
    /* SDL_PauseAudioDevice keeps the PulseAudio stream open, so
       SDLAudioP2 and PulseMainloop still wake while the menu is
       silent. Volume 0 closes the device instead. The decoded track
       stays in bgm_pcm and starts again when the volume comes back. */
    if (app->menu_volume <= 0)
        return;
    if (!app->bgm_pcm || app->bgm_frames <= 0)
        return;
    /* WirePlumber may still be moving the default sink after a headset
       drops. A few short waits are enough for the speakers to appear. */
    for (attempt = 0; attempt < 4; attempt++) {
        if (open_audio_once(app))
            return;
        SDL_Delay(80 * (attempt + 1));
    }
    saved = getenv("SDL_AUDIODRIVER");
    if (saved && strcmp(saved, "alsa") == 0)
        return;
    fprintf(stderr, "onion-launcher: menu sound retrying with alsa\n");
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    setenv("SDL_AUDIODRIVER", "alsa", 1);
    /* PipeWire's ALSA plugin follows the default sink. The name
       "default" would open the hardware card and skip a headset. */
    setenv("AUDIODEV", "pipewire", 1);
    if (!open_audio_once(app) && saved)
        setenv("SDL_AUDIODRIVER", saved, 1);
}

/* Tear down a stream that is still marked open after the sink went
   away, then open the current default output. */
static void recover_menu_audio(App *app)
{
    if (!app || app->dump_mode)
        return;
    close_menu_audio(app);
    app->audio_reopen = 0;
    audio_output_removed = 0;
    open_menu_audio(app);
    if (!app->audio_ready)
        app->audio_retry_ms = SDL_GetTicks() + 500;
}

/* Called from the main loop. A removed Bluetooth sink, a STOPPED
   device, or a pending reopen all take the same path back to the
   current default sink. */
static void poll_menu_audio(App *app)
{
    SDL_AudioStatus status;

    if (!app || app->dump_mode)
        return;
    if (app->menu_volume <= 0)
        return;
    if (audio_output_removed || app->audio_reopen) {
        recover_menu_audio(app);
        return;
    }
    if (!app->audio_ready || app->audio_dev == 0) {
        /* The first reopen can miss while WirePlumber is still switching.
           Try again on a short interval without blocking every frame. */
        if (app->bgm_pcm && app->bgm_frames > 0 &&
            (app->audio_retry_ms == 0 || SDL_TICKS_PASSED(SDL_GetTicks(), app->audio_retry_ms))) {
            open_audio_once(app);
            app->audio_retry_ms = SDL_GetTicks() + 500;
        }
        return;
    }
    status = SDL_GetAudioDeviceStatus(app->audio_dev);
    if (status != SDL_AUDIO_PLAYING)
        recover_menu_audio(app);
}

/* Close at 0/20. Open when the volume is raised, or when a theme
   change replaced the track while the volume is still above zero. */
static void apply_menu_volume(App *app)
{
    if (!app || app->dump_mode)
        return;
    if (app->menu_volume <= 0) {
        close_menu_audio(app);
        return;
    }
    if (!app->audio_ready)
        open_menu_audio(app);
}

static void load_theme_bgm(App *app)
{
    char path[576];
    Sint16 *pcm = NULL;
    Sint16 *old;
    int frames = 0;
    if (!app || app->dump_mode)
        return;
    path[0] = '\0';
    /* The callback reads bgm_pcm. Close the device before freeing it. */
    close_menu_audio(app);
    if (!theme_bgm_path(app, path, sizeof(path)))
        fprintf(stderr, "onion-launcher: menu sound no bgm.mp3 in %s\n", app->theme.dir);
    else {
        pcm = bgm_decode_file(path, &frames);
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
    /* Volume 0 stays closed. Above 0, reopen on the new track. */
    apply_menu_volume(app);
}

static int row_is_adjuster(const App *app)
{
    const Item *item;
    if (!app || app->clock_edit || app->selected < 0 || app->selected >= app->item_count)
        return 0;
    if (app->view != VIEW_SETTINGS && app->view != VIEW_DEVICE && app->view != VIEW_CLOCK)
        return 0;
    item = &app->items[app->selected];
    if (item->disabled || item->kind == KIND_INFO)
        return 0;
    return adjuster_kind(item->kind);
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
                rediviva_set("backlight.level", buf);
                snprintf(buf, sizeof(buf), "%d", next);
                rediviva_set("display.brightness", buf);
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
                rediviva_set("audio.menu", buf);
            }
        }
    } else if (item->kind == KIND_STICKLED) {
        int next = app->stick_led + sign;
        if (next < 0)
            next = 0;
        if (next >= STICK_LED_COUNT)
            next = STICK_LED_COUNT - 1;
        if (next != app->stick_led) {
            app->stick_led = next;
            changed = 1;
            if (!app->dump_mode) {
                rediviva_set("analogsticks.brightness", STICK_LED_VALUES[next]);
                apply_stick_leds(app);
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
                rediviva_set("system.sleep.minutes", buf);
            }
        }
    } else if (item->kind == KIND_RUMBLE) {
        /* Left sets Off, right sets On. Same ends as the clock switches. */
        int next = sign > 0 ? 1 : 0;
        if (next != app->rumble_on) {
            app->rumble_on = next;
            changed = 1;
            if (!app->dump_mode)
                apply_rumble(app);
        }
    } else if (item->kind == KIND_CLOCK_TOGGLE) {
        /* Left sets the switch off, right sets it on. Either side is a no-op
           when the switch is already there, same as the sleep row's ends. */
        int next = sign > 0 ? 1 : 0;
        if (strcmp(item->label, "Automatic Time") == 0) {
            if (next == app->auto_time)
                return;
            app->auto_time = next;
            if (!app->dump_mode) {
                rediviva_set("system.autotime", next ? "1" : "0");
                clock_apply_ntp(next);
            }
            refresh_sync_text(app);
            refresh_clock_rows(app);
            app->selected = skip_info(app, app->selected, 1);
        } else {
            if (next == app->clock_24)
                return;
            app->clock_24 = next;
            if (!app->dump_mode)
                rediviva_set("system.clock24", next ? "1" : "0");
            refresh_sync_text(app);
            refresh_clock_rows(app);
        }
        return;
    } else {
        return;
    }
    if (!changed)
        return;
    format_adjust_badge(app, item);
    if (item->kind == KIND_MENUSOUND)
        apply_menu_volume(app);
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
    app->selected = skip_info(app, app->selected, delta > 0 ? 1 : -1);
    ensure_visible(app);
    note_selection_move(app);
}

static void side_action(App *app, int sign)
{
    if (app->clock_edit) {
        clock_shift_field(app, sign);
        return;
    }
    if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX) {
        creator_side(app, sign);
        return;
    }
    if (app->view == VIEW_THEME_APPLY) {
        app->apply_choice = app->apply_choice ? 0 : 1;
        return;
    }
    if (row_is_adjuster(app))
        nudge_adjust(app, sign);
    else if (app->view == VIEW_HOME || app->view == VIEW_RECENTS || layout_grid(app))
        move_selection(app, step_col(app, sign));
    else
        list_page(app, sign);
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
    /* Playback removal is how a Bluetooth headset drop reaches the menu. */
    SDL_EventState(SDL_AUDIODEVICEREMOVED, SDL_ENABLE);
    SDL_EventState(SDL_AUDIODEVICEADDED, SDL_ENABLE);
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

typedef struct IdleShown {
    char clock[16];
    int battery;
    int charging;
    int wifi;
    char sync[48];
} IdleShown;

/* Whole seconds until the header clock (HH:MM) can change. */
static int ms_until_next_minute(void)
{
    time_t now;
    struct tm local;

    now = time(NULL);
    if (!localtime_r(&now, &local))
        return 1000;
    if (local.tm_sec <= 0)
        return 60000;
    return (60 - local.tm_sec) * 1000;
}

static void note_visible_status(App *app, IdleShown *shown)
{
    format_clock_text(app, shown->clock, sizeof(shown->clock));
    shown->battery = battery_percent();
    shown->charging = battery_charging();
    shown->wifi = app->wifi_link_up;
    str_copy(shown->sync, sizeof(shown->sync), app->sync_text);
}

/* Called on a timeout with no input. Returns 1 only when the header
   clock, the battery percent or charge bolt, the Wi-Fi glyph, or the
   clock screen's sync line would actually look different. */
static int refresh_idle_status(App *app, IdleShown *shown, Uint32 *next_battery)
{
    char clock[16];
    char prev_sync[48];
    int changed = 0;
    int prev_wifi;
    Uint32 now = SDL_GetTicks();

    format_clock_text(app, clock, sizeof(clock));
    if (strcmp(clock, shown->clock) != 0) {
        str_copy(shown->clock, sizeof(shown->clock), clock);
        /* Time and Date on the clock screen are copies of the wall clock. */
        refresh_clock_rows(app);
        changed = 1;
    }
    /* The battery sysfs is not read on the 1 s idle wake. 30 s is enough
       for a percent that moves by one and for the charging bolt. */
    if (SDL_TICKS_PASSED(now, *next_battery)) {
        int battery = battery_percent();
        int charging = battery_charging();
        *next_battery = now + 30000;
        if (battery != shown->battery || charging != shown->charging) {
            shown->battery = battery;
            shown->charging = charging;
            changed = 1;
        }
    }
    if (SDL_TICKS_PASSED(now, app->wifi_link_ms + 60000)) {
        prev_wifi = app->wifi_link_up;
        str_copy(prev_sync, sizeof(prev_sync), app->sync_text);
        refresh_wifi_link(app);
        refresh_sync_text(app);
        if (app->wifi_link_up != prev_wifi) {
            shown->wifi = app->wifi_link_up;
            changed = 1;
        }
        if (strcmp(app->sync_text, prev_sync) != 0) {
            str_copy(shown->sync, sizeof(shown->sync), app->sync_text);
            /* Last Synced is a row on the clock screen. Other views do not show it. */
            if (app->view == VIEW_CLOCK) {
                refresh_clock_rows(app);
                changed = 1;
            }
        }
    }
    return changed;
}

/* Stick repeat sleeps until the next step (70 ms once it is running,
   or the remainder of the 180 ms first hold). Otherwise sleep until the
   next clock minute, battery read, or Wi-Fi refresh, and never longer
   than one second. */
static int idle_timeout_ms(const App *app, int repeat_delta, Uint32 next_repeat, Uint32 next_battery)
{
    Uint32 now;
    int until_minute;
    int until_battery;
    int until_wifi;
    int timeout;

    if (repeat_delta) {
        Uint32 remain;
        now = SDL_GetTicks();
        if ((Sint32)(now - next_repeat) > 0)
            return 0;
        remain = next_repeat - now;
        /* Equal timestamps must not spin: the step uses a strict greater-than. */
        if (remain == 0)
            return 1;
        if (remain > 70)
            remain = 70;
        return (int)remain;
    }
    now = SDL_GetTicks();
    until_minute = ms_until_next_minute();
    if (SDL_TICKS_PASSED(now, next_battery))
        until_battery = 0;
    else
        until_battery = (int)(next_battery - now);
    if (SDL_TICKS_PASSED(now, app->wifi_link_ms + 60000))
        until_wifi = 0;
    else
        until_wifi = (int)(app->wifi_link_ms + 60000 - now);
    timeout = until_minute;
    if (until_battery < timeout)
        timeout = until_battery;
    if (until_wifi < timeout)
        timeout = until_wifi;
    if (app->job.running && timeout > 30)
        timeout = 30;
    if (app->art_hold) {
        int until_art;
        if (SDL_TICKS_PASSED(now, app->art_ready_ms))
            until_art = 0;
        else
            until_art = (int)(app->art_ready_ms - now);
        if (until_art < timeout)
            timeout = until_art;
    }
    if (timeout > 1000)
        timeout = 1000;
    if (timeout < 0)
        timeout = 0;
    return timeout;
}

static void apply_repeat(App *app, int repeat_delta, int repeat_keypad, int repeat_adjust, int repeat_clock)
{
    if (repeat_clock == 1 && app->clock_edit)
        clock_nudge_field(&app->clock_draft, app->clock_edit, app->clock_field,
                          repeat_delta > 0 ? -1 : 1, app->clock_24);
    else if (repeat_clock == 2 && app->clock_edit)
        clock_shift_field(app, repeat_delta);
    else if (repeat_adjust)
        nudge_adjust(app, repeat_delta);
    else if (app->view == VIEW_KEYPAD && repeat_keypad)
        keypad_move(app, repeat_keypad == 2 ? repeat_delta : 0, repeat_keypad == 1 ? repeat_delta : 0);
    else if (app->view == VIEW_INFO)
        info_move(app, repeat_delta);
    else if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        if (app->view == VIEW_HEX)
            hex_edit_nudge(&app->hex, repeat_delta > 0 ? -1 : 1);
        else if (app->view == VIEW_THEME_APPLY)
            app->apply_choice = repeat_delta > 0 ? 1 : 0;
        else if (repeat_delta < 0 && app->creator_row > 0)
            app->creator_row--;
        else if (repeat_delta > 0 && app->creator_row < 10)
            app->creator_row++;
    } else if (app->view != VIEW_KEYPAD && !repeat_clock)
        move_selection(app, repeat_delta);
}

/* One stick deflection. The first step waits, then apply_repeat walks
   while the axis stays outside the dead zone. Returns 1 when the
   picture changed. */
static int arm_stick(App *app, int vertical, int delta, Uint32 *next_repeat, int *repeat_delta,
                     int *repeat_keypad, int *repeat_adjust, int *repeat_clock)
{
    int acted = 1;
    if (!delta) {
        *repeat_delta = 0;
        *repeat_adjust = 0;
        *repeat_clock = 0;
        return 0;
    }
    if (SDL_GetTicks() <= *next_repeat)
        return 0;
    if (app->view == VIEW_KEYPAD) {
        keypad_move(app, vertical ? 0 : (delta > 0 ? 1 : -1), vertical ? (delta > 0 ? 1 : -1) : 0);
        *repeat_keypad = vertical ? 1 : 2;
        *repeat_adjust = 0;
        *repeat_clock = 0;
        *repeat_delta = delta > 0 ? 1 : -1;
    } else if (app->clock_edit) {
        if (vertical)
            clock_nudge_field(&app->clock_draft, app->clock_edit, app->clock_field,
                              delta > 0 ? -1 : 1, app->clock_24);
        else
            clock_shift_field(app, delta > 0 ? 1 : -1);
        *repeat_keypad = 0;
        *repeat_adjust = 0;
        *repeat_clock = vertical ? 1 : 2;
        *repeat_delta = delta > 0 ? 1 : -1;
    } else if (app->view == VIEW_INFO) {
        if (vertical)
            info_move(app, delta);
        else
            acted = 0;
        *repeat_keypad = 0;
        *repeat_adjust = 0;
        *repeat_clock = 0;
        *repeat_delta = vertical ? delta : 0;
    } else if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        if (vertical) {
            if (app->view == VIEW_HEX)
                hex_edit_nudge(&app->hex, delta > 0 ? -1 : 1);
            else if (app->view == VIEW_THEME_APPLY)
                app->apply_choice = delta > 0 ? 1 : 0;
            else if (delta < 0 && app->creator_row > 0)
                app->creator_row--;
            else if (delta > 0 && app->creator_row < 10)
                app->creator_row++;
        } else {
            side_action(app, delta > 0 ? 1 : -1);
        }
        *repeat_keypad = 0;
        *repeat_adjust = 0;
        *repeat_clock = 0;
        *repeat_delta = vertical ? (delta > 0 ? 1 : -1) : 0;
    } else if (!vertical && row_is_adjuster(app)) {
        nudge_adjust(app, delta > 0 ? 1 : -1);
        *repeat_keypad = 0;
        *repeat_adjust = 1;
        *repeat_clock = 0;
        *repeat_delta = delta > 0 ? 1 : -1;
    } else {
        /* Horizontal stick steps one row. Paging is the D-pad. */
        move_selection(app, delta);
        *repeat_keypad = 0;
        *repeat_adjust = 0;
        *repeat_clock = 0;
        *repeat_delta = delta;
    }
    *next_repeat = SDL_GetTicks() + 180;
    return acted;
}

/* A hat tap, same paths as the d-pad. No auto-repeat: the stick is the
   control that keeps walking after the first step. */
static int pulse_direction(App *app, int vertical, int sign)
{
    if (sign == 0)
        return 0;
    if (app->view == VIEW_KEYPAD) {
        keypad_move(app, vertical ? 0 : sign, vertical ? sign : 0);
        return 1;
    }
    if (app->view == VIEW_INFO) {
        if (!vertical)
            return 0;
        info_move(app, sign);
        return 1;
    }
    if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
        if (vertical) {
            if (app->view == VIEW_HEX)
                hex_edit_nudge(&app->hex, sign > 0 ? -1 : 1);
            else if (app->view == VIEW_THEME_APPLY)
                app->apply_choice = sign > 0 ? 1 : 0;
            else if (sign < 0 && app->creator_row > 0)
                app->creator_row--;
            else if (sign > 0 && app->creator_row < 10)
                app->creator_row++;
        } else {
            side_action(app, sign);
        }
        return 1;
    }
    if (app->clock_edit && vertical) {
        clock_nudge_field(&app->clock_draft, app->clock_edit, app->clock_field,
                          sign > 0 ? -1 : 1, app->clock_24);
        return 1;
    }
    if (app->clock_edit) {
        clock_shift_field(app, sign);
        return 1;
    }
    if (vertical)
        move_selection(app, step_row(app, sign));
    else
        side_action(app, sign);
    return 1;
}

/* Raw hat and stick for a joystick SDL did not open as a game controller.
   A mapped pad already delivered a controller button or axis for the
   same push; applying both would move the highlight twice. */
static int handle_raw_joystick(App *app, const SDL_Event *event, Uint32 *next_repeat, int *repeat_delta,
                               int *repeat_keypad, int *repeat_adjust, int *repeat_clock)
{
    SDL_JoystickID which;
    int vertical = 0;
    int delta = 0;
    Uint8 hat;

    if (event->type == SDL_JOYAXISMOTION)
        which = event->jaxis.which;
    else if (event->type == SDL_JOYHATMOTION)
        which = event->jhat.which;
    else
        return 0;
    if (SDL_GameControllerFromInstanceID(which))
        return 0;
    if (event->type == SDL_JOYHATMOTION) {
        hat = event->jhat.value;
        if (hat == SDL_HAT_CENTERED)
            return 0;
        if (hat & SDL_HAT_UP)
            return pulse_direction(app, 1, -1);
        if (hat & SDL_HAT_DOWN)
            return pulse_direction(app, 1, 1);
        if (hat & SDL_HAT_LEFT)
            return pulse_direction(app, 0, -1);
        if (hat & SDL_HAT_RIGHT)
            return pulse_direction(app, 0, 1);
        return 0;
    }
    /* Axes 0 and 1 are the left stick on the pads this menu sees. */
    if (event->jaxis.axis > 1)
        return 0;
    vertical = event->jaxis.axis == 1;
    if (event->jaxis.value > 16000)
        delta = vertical ? step_row(app, 1) : 1;
    else if (event->jaxis.value < -16000)
        delta = vertical ? step_row(app, -1) : -1;
    return arm_stick(app, vertical, delta, next_repeat, repeat_delta, repeat_keypad, repeat_adjust, repeat_clock);
}

/* Select on Favorites. The highlighted rom stays highlighted. */
static void sort_favorites(App *app)
{
    char keep[384];
    int index;
    if (!app || app->view != VIEW_FAVORITES || app->favorites.count < 2)
        return;
    keep[0] = '\0';
    if (app->selected >= 0 && app->selected < app->item_count &&
        app->items[app->selected].kind == KIND_GAME) {
        int at = app->items[app->selected].game_index;
        if (at >= 0 && at < app->favorites.count)
            str_copy(keep, sizeof(keep), app->favorites.entries[at].rompath);
    }
    gamelist_sort_by_title(&app->favorites);
    if (gamelist_save(&app->favorites) != 0)
        fprintf(stderr, "onion-launcher: could not save sorted favorites\n");
    open_saved_list(app, VIEW_FAVORITES, &app->favorites, "Favorites");
    index = gamelist_find_rom(&app->favorites, keep);
    if (index < 0)
        return;
    app->selected = index;
    ensure_visible(app);
}

/* 1 when this event changed the picture, including coming back from a
   game: launch_command runs inside the key or button that started it,
   and the present after this returns is the first frame of the menu. */
static int handle_event(App *app, const SDL_Event *event, int *running, Uint32 *next_repeat, int *repeat_delta,
                        int *repeat_keypad, int *repeat_adjust, int *repeat_clock)
{
    if (event->type == SDL_QUIT) {
        *running = 0;
        return 0;
    }
    if (event->type == SDL_WINDOWEVENT)
        return window_needs_redraw(event->window.event);
    if (event->type == SDL_CONTROLLERDEVICEADDED || event->type == SDL_CONTROLLERDEVICEREMOVED) {
        note_controller_hotplug(event);
        return 0;
    }
    if (event->type == SDL_AUDIODEVICEREMOVED || event->type == SDL_AUDIODEVICEADDED) {
        note_audio_hotplug(event);
        if (event->type == SDL_AUDIODEVICEADDED && event->adevice.iscapture == 0 &&
            app->menu_volume > 0 && !app->audio_ready)
            app->audio_reopen = 1;
        return 0;
    }
    if (event->type == SDL_KEYDOWN) {
        SDL_Keycode key = event->key.keysym.sym;
        if (key == SDLK_ESCAPE) {
            *running = 0;
            return 0;
        }
        if (app->view == VIEW_KEYPAD) {
            if (key == SDLK_UP)
                keypad_move(app, 0, -1);
            else if (key == SDLK_DOWN)
                keypad_move(app, 0, 1);
            else if (key == SDLK_LEFT)
                keypad_move(app, -1, 0);
            else if (key == SDLK_RIGHT)
                keypad_move(app, 1, 0);
            else if (key == SDLK_RETURN || key == SDLK_a)
                keypad_press(app);
            else if (key == SDLK_BACKSPACE || key == SDLK_b)
                go_back(app);
            else if (key == SDLK_y)
                keypad_shortcut(app, KEY_SPACE);
            else if (key == SDLK_x)
                keypad_shortcut(app, KEY_DELETE);
            else
                return 0;
            return 1;
        }
        if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
            if (key == SDLK_UP) {
                if (app->view == VIEW_HEX)
                    hex_edit_nudge(&app->hex, 1);
                else if (app->view == VIEW_THEME_APPLY)
                    app->apply_choice = 0;
                else if (app->creator_row > 0)
                    app->creator_row--;
            } else if (key == SDLK_DOWN) {
                if (app->view == VIEW_HEX)
                    hex_edit_nudge(&app->hex, -1);
                else if (app->view == VIEW_THEME_APPLY)
                    app->apply_choice = 1;
                else if (app->creator_row < 10)
                    app->creator_row++;
            } else if (key == SDLK_LEFT)
                side_action(app, -1);
            else if (key == SDLK_RIGHT)
                side_action(app, 1);
            else if (key == SDLK_PAGEUP)
                page_action(app, -1);
            else if (key == SDLK_PAGEDOWN)
                page_action(app, 1);
            else if (key == SDLK_RETURN || key == SDLK_a)
                activate(app);
            else if (key == SDLK_BACKSPACE || key == SDLK_b)
                go_back(app);
            else if (key == SDLK_y)
                on_y(app);
            else
                return 0;
            return 1;
        }
        if (app->view == VIEW_INFO) {
            if (key == SDLK_UP)
                info_move(app, -1);
            else if (key == SDLK_DOWN)
                info_move(app, 1);
            else if (key == SDLK_PAGEUP)
                info_page(app, -1);
            else if (key == SDLK_PAGEDOWN)
                info_page(app, 1);
            else if (key == SDLK_RETURN || key == SDLK_a)
                activate(app);
            else if (key == SDLK_BACKSPACE || key == SDLK_b)
                go_back(app);
            else
                return 0;
            return 1;
        }
        if (app->clock_edit && (key == SDLK_UP || key == SDLK_DOWN)) {
            clock_nudge_field(&app->clock_draft, app->clock_edit, app->clock_field,
                              key == SDLK_UP ? 1 : -1, app->clock_24);
            return 1;
        }
        if (key == SDLK_UP)
            move_selection(app, step_row(app, -1));
        else if (key == SDLK_DOWN)
            move_selection(app, step_row(app, 1));
        else if (key == SDLK_LEFT)
            side_action(app, -1);
        else if (key == SDLK_RIGHT)
            side_action(app, 1);
        else if (key == SDLK_PAGEUP)
            page_action(app, -1);
        else if (key == SDLK_PAGEDOWN)
            page_action(app, 1);
        else if (key == SDLK_RETURN || key == SDLK_a)
            activate(app);
        else if (key == SDLK_BACKSPACE || key == SDLK_b) {
            /* B on the home screen does not leave it. */
            if (app->view == VIEW_HOME && !app->clock_edit)
                return 0;
            go_back(app);
        } else if (key == SDLK_y)
            on_y(app);
        else if (key == SDLK_x)
            on_x(app);
        else
            return 0;
        return 1;
    }
    if (event->type == SDL_CONTROLLERBUTTONDOWN) {
        SDL_GameControllerButton button = event->cbutton.button;
        if (app->view == VIEW_KEYPAD) {
            if (button == SDL_CONTROLLER_BUTTON_DPAD_UP)
                keypad_move(app, 0, -1);
            else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                keypad_move(app, 0, 1);
            else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                keypad_move(app, -1, 0);
            else if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                keypad_move(app, 1, 0);
            /* Printed A confirms a key. Printed B leaves the keypad. */
            else if (button == SDL_CONTROLLER_BUTTON_A)
                keypad_press(app);
            else if (button == SDL_CONTROLLER_BUTTON_B)
                go_back(app);
            else if (button == SDL_CONTROLLER_BUTTON_Y)
                keypad_shortcut(app, KEY_SPACE);
            else if (button == SDL_CONTROLLER_BUTTON_X)
                keypad_shortcut(app, KEY_DELETE);
            else if (button == SDL_CONTROLLER_BUTTON_START)
                keypad_shortcut(app, KEY_CONFIRM);
            else if (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                keypad_shortcut(app, KEY_SHIFT);
            else if (button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                keypad_shortcut(app, KEY_SYMBOLS);
            else
                return 0;
            return 1;
        }
        if (app->view == VIEW_THEME_CREATE || app->view == VIEW_HEX || app->view == VIEW_THEME_APPLY) {
            if (button == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                if (app->view == VIEW_HEX)
                    hex_edit_nudge(&app->hex, 1);
                else if (app->view == VIEW_THEME_APPLY)
                    app->apply_choice = 0;
                else if (app->creator_row > 0)
                    app->creator_row--;
            } else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                if (app->view == VIEW_HEX)
                    hex_edit_nudge(&app->hex, -1);
                else if (app->view == VIEW_THEME_APPLY)
                    app->apply_choice = 1;
                else if (app->creator_row < 10)
                    app->creator_row++;
            } else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                side_action(app, -1);
            else if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                side_action(app, 1);
            else if (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                page_action(app, -1);
            else if (button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                page_action(app, 1);
            else if (button == SDL_CONTROLLER_BUTTON_A)
                activate(app);
            else if (button == SDL_CONTROLLER_BUTTON_B)
                go_back(app);
            else if (button == SDL_CONTROLLER_BUTTON_Y)
                on_y(app);
            else
                return 0;
            return 1;
        }
        if (app->view == VIEW_INFO) {
            if (button == SDL_CONTROLLER_BUTTON_DPAD_UP)
                info_move(app, -1);
            else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                info_move(app, 1);
            else if (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                info_page(app, -1);
            else if (button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                info_page(app, 1);
            else if (button == SDL_CONTROLLER_BUTTON_A)
                activate(app);
            else if (button == SDL_CONTROLLER_BUTTON_B)
                go_back(app);
            else
                return 0;
            return 1;
        }
        if (app->clock_edit && (button == SDL_CONTROLLER_BUTTON_DPAD_UP ||
                                button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)) {
            clock_nudge_field(&app->clock_draft, app->clock_edit, app->clock_field,
                              button == SDL_CONTROLLER_BUTTON_DPAD_UP ? 1 : -1, app->clock_24);
            return 1;
        }
        if (button == SDL_CONTROLLER_BUTTON_DPAD_UP)
            move_selection(app, step_row(app, -1));
        else if (button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
            move_selection(app, step_row(app, 1));
        else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
            side_action(app, -1);
        else if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
            side_action(app, 1);
        /* Printed A is the east button and confirms. Printed B is south and goes back.
           Printed X opens the gamelist info screen. */
        else if (button == SDL_CONTROLLER_BUTTON_A)
            activate(app);
        else if (button == SDL_CONTROLLER_BUTTON_B) {
            if (app->view == VIEW_HOME && !app->clock_edit)
                return 0;
            go_back(app);
        } else if (button == SDL_CONTROLLER_BUTTON_Y)
            on_y(app);
        else if (button == SDL_CONTROLLER_BUTTON_X)
            on_x(app);
        /* Select is BTN_SELECT on the H700 pad. SDL maps that key to the
           controller Back button. The H700 gamecontrollerdb line is back:b8. */
        else if (button == SDL_CONTROLLER_BUTTON_BACK) {
            if (app->view != VIEW_FAVORITES)
                return 0;
            sort_favorites(app);
        } else if (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
            page_action(app, -1);
        else if (button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
            page_action(app, 1);
        else
            return 0;
        return 1;
    }
    if (event->type == SDL_CONTROLLERAXISMOTION &&
        (event->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY || event->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX)) {
        int vertical = event->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY;
        int delta = 0;
        if (event->caxis.value > 16000)
            delta = vertical ? step_row(app, 1) : 1;
        else if (event->caxis.value < -16000)
            delta = vertical ? step_row(app, -1) : -1;
        return arm_stick(app, vertical, delta, next_repeat, repeat_delta, repeat_keypad, repeat_adjust, repeat_clock);
    }
    if (event->type == SDL_JOYAXISMOTION || event->type == SDL_JOYHATMOTION)
        return handle_raw_joystick(app, event, next_repeat, repeat_delta, repeat_keypad, repeat_adjust, repeat_clock);
    return 0;
}

int ui_run(void)
{
    App app;
    IdleShown shown;
    int running = 1;
    /* Starts set so the first frame is presented on the opening pass.
       A launched game returns inside handle_event, which sets this
       again before that pass presents. */
    int dirty = 1;
    Uint32 next_repeat = 0;
    Uint32 next_battery;
    int repeat_delta = 0;
    int repeat_keypad = 0;
    int repeat_adjust = 0;
    int repeat_clock = 0;

    if (app_init(&app, 0) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        return 1;
    }
    open_fonts(&app);
    open_menu_audio(&app);
    poll_controllers();
    refresh_wifi_link(&app);
    memset(&shown, 0, sizeof(shown));
    shown.battery = -1;
    next_battery = SDL_GetTicks() + 30000;

    while (running) {
        SDL_Event event;
        int timeout_ms;
        int got;

        /* timeout 0 still pumps a queued event, then presents. The idle
           path blocks until the next input or the next status deadline. */
        timeout_ms = dirty ? 0 : idle_timeout_ms(&app, repeat_delta, next_repeat, next_battery);
        got = SDL_WaitEventTimeout(&event, timeout_ms);
        if (got) {
            dirty |= handle_event(&app, &event, &running, &next_repeat, &repeat_delta,
                                  &repeat_keypad, &repeat_adjust, &repeat_clock);
            while (SDL_PollEvent(&event))
                dirty |= handle_event(&app, &event, &running, &next_repeat, &repeat_delta,
                                      &repeat_keypad, &repeat_adjust, &repeat_clock);
        }
        if (repeat_delta && SDL_GetTicks() > next_repeat) {
            apply_repeat(&app, repeat_delta, repeat_keypad, repeat_adjust, repeat_clock);
            next_repeat = SDL_GetTicks() + 70;
            dirty = 1;
        } else if (!got && !dirty) {
            if (refresh_idle_status(&app, &shown, &next_battery))
                dirty = 1;
        }
        if (app.job.running && app.job_budget_ms > 0 &&
            SDL_TICKS_PASSED(SDL_GetTicks(), app.job_started_ms + (Uint32)app.job_budget_ms)) {
            proc_cancel(&app.job);
            app.job.status = 3;
            finish_menu_job(&app);
            dirty = 1;
        } else if (app.job.running && proc_poll(&app.job) == 0) {
            finish_menu_job(&app);
            dirty = 1;
        }
        if (app.art_hold && SDL_TICKS_PASSED(SDL_GetTicks(), app.art_ready_ms))
            dirty = 1;
        poll_menu_audio(&app);
        if (app.quit_after)
            running = 0;
        if (dirty && running) {
            draw_list(&app);
            SDL_RenderPresent(app.renderer);
            /* First real home/system frame, after load and present. */
            note_ui_ready();
            note_visible_status(&app, &shown);
            dirty = 0;
        }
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

static int count_near(const SDL_Surface *frame, int x0, int y0, int x1, int y1, SDL_Color want, int tol)
{
    int x;
    int y;
    int hits = 0;
    if (!frame)
        return 0;
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > frame->w)
        x1 = frame->w;
    if (y1 > frame->h)
        y1 = frame->h;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            SDL_Color px;
            frame_pixel(frame, x, y, &px);
            if (color_near(px, want, tol))
                hits++;
        }
    }
    return hits;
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

static int frame_shows_text_span(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color, int x_max)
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
        if (x_max > frame->w)
            x_max = frame->w;
        for (x = 0; x + rgba->w <= x_max; x++) {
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

static int frame_shows_text(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color)
{
    return frame_shows_text_span(frame, font, text, color, 460);
}

/* Same glyph match as frame_shows_text_span, but the search covers the
   list band instead of only the footer. */
static int frame_shows_text_band(const SDL_Surface *frame, TTF_Font *font, const char *text,
                                 SDL_Color color, int y0, int y1)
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
    if (y0 < 0)
        y0 = 0;
    if (y1 > frame->h)
        y1 = frame->h;
    for (y = y0; y + rgba->h <= y1; y++) {
        for (x = 0; x + rgba->w <= frame->w; x++) {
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

static int expect_phrase(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color, int present)
{
    int found = frame_shows_text(frame, font, text, color);
    if (found == present)
        return 0;
    fprintf(stderr, "footer %s \"%s\"\n", present ? "missing" : "unexpected", text);
    return -1;
}

static int write_solid_png(const char *path, int w, int h, Uint8 r, Uint8 g, Uint8 b)
{
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
    int rc;
    if (!surface)
        return -1;
    SDL_FillRect(surface, NULL, SDL_MapRGBA(surface->format, r, g, b, 255));
    rc = IMG_SavePNG(surface, path);
    SDL_FreeSurface(surface);
    return rc;
}

static int art_pixel(const SDL_Surface *frame, int x, int y, SDL_Color want, int yes)
{
    SDL_Color px;
    frame_pixel(frame, x, y, &px);
    if (color_near(px, want, 12) == yes)
        return 0;
    fprintf(stderr, "list art pixel %d,%d is #%02x%02x%02x, %s #%02x%02x%02x\n",
            x, y, px.r, px.g, px.b, yes ? "wanted" : "did not want", want.r, want.g, want.b);
    return -1;
}

/* 400x100 and 200x400 placeholders. The filenames contain spaces and
   parentheses, which is the Favorites art that did not draw. */
static int check_list_art(App *app, const char *dir, SDL_Surface **frame)
{
    char wide_path[512];
    char tall_path[512];
    char bad_path[512];
    const char *ax = "Ax Battler - A Legend of Golden Axe (USA, Europe, Brazil) (En)";
    SDL_Color red = sdl_rgb(220, 30, 40);
    SDL_Color blue = sdl_rgb(30, 70, 220);
    SDL_Color ink;
    int hits;
    int rc = 0;
    int i;
    FILE *bad;
    snprintf(wide_path, sizeof(wide_path), "%s/Horizon (USA).png", dir);
    snprintf(tall_path, sizeof(tall_path), "%s/%s.png", dir, ax);
    snprintf(bad_path, sizeof(bad_path), "%s/Broken (USA).png", dir);
    if (write_solid_png(wide_path, 400, 100, red.r, red.g, red.b) != 0 ||
        write_solid_png(tall_path, 200, 400, blue.r, blue.g, blue.b) != 0) {
        fprintf(stderr, "list art placeholder did not write\n");
        return -1;
    }
    bad = fopen(bad_path, "w");
    if (!bad)
        return -1;
    fputs("not a png", bad);
    fclose(bad);

    app->view = VIEW_GAMES;
    app->clock_edit = 0;
    str_copy(app->title, sizeof(app->title), "Game Gear");
    app->item_count = 3;
    app->scroll = 0;
    for (i = 0; i < 3; i++) {
        memset(&app->items[i], 0, sizeof(app->items[i]));
        app->items[i].kind = KIND_GAME;
        app->items[i].game_index = -1;
        snprintf(app->items[i].label, sizeof(app->items[i].label), "%s", ax);
    }
    str_copy(app->items[0].image, sizeof(app->items[0].image), wide_path);
    str_copy(app->items[1].image, sizeof(app->items[1].image), tall_path);
    str_copy(app->items[2].image, sizeof(app->items[2].image), bad_path);
    app->selected = 0;
    if (draw_save(app, dir, "list-art-wide.ppm", frame) != 0)
        return -1;
    /* 400x100 fits as 256x64, right edge on the screen, bottom of the art
       column. The space above a short cover stays empty. */
    {
        SDL_Rect slot;
        SDL_Rect fitted;
        int label_y = 0;
        SDL_Color green = color_of(app->theme.battery_green, 139, 195, 74);
        int line = list_rating_reserve(app) - 6;
        list_art_anchor(app, &slot, &label_y);
        fit_inside(400, 100, slot.x, slot.y, slot.w, slot.h, &fitted);
        fitted.x = slot.x + slot.w - fitted.w;
        fitted.y = slot.y + slot.h - fitted.h;
        if (art_pixel(*frame, fitted.x + 16, fitted.y + fitted.h / 2, red, 1) != 0 ||
            art_pixel(*frame, fitted.x + fitted.w - 8, fitted.y + 4, red, 1) != 0 ||
            art_pixel(*frame, fitted.x + fitted.w / 2, fitted.y - 12, red, 0) != 0 ||
            art_pixel(*frame, 512, 240, red, 0) != 0)
            rc = -1;
        /* A rating does not move the cover. The label stays on the reserved
           line above the footer, not on the highlighted row. */
        app->items[0].has_rating = 1;
        app->items[0].rating = 0.90f;
        if (draw_save(app, dir, "list-art-rated.ppm", frame) != 0)
            return -1;
        if (art_pixel(*frame, fitted.x + 16, fitted.y + fitted.h / 2, red, 1) != 0 ||
            art_pixel(*frame, fitted.x + fitted.w / 2, fitted.y - 12, red, 0) != 0)
            rc = -1;
        hits = count_near(*frame, slot.x, label_y, SCREEN_W - 4, label_y + line, green, 48);
        if (hits < 20) {
            fprintf(stderr, "rating label is not above the footer (%d green pixels)\n", hits);
            rc = -1;
        }
        hits = count_near(*frame, slot.x, 180, SCREEN_W, 280, green, 48);
        if (hits > 0) {
            fprintf(stderr, "rating label overlaps the list rows (%d green pixels)\n", hits);
            rc = -1;
        }
    }
    ink = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    /* Row 1 is idle and sits above the short bar. The old reserve stopped
       the label near x=430. */
    hits = count_near(*frame, 480, 112, 580, 136, ink, 48);
    if (hits < 15) {
        fprintf(stderr, "game list label was clipped before the art (%d ink pixels)\n", hits);
        rc = -1;
    }

    app->view = VIEW_FAVORITES;
    str_copy(app->title, sizeof(app->title), "Favorites");
    app->selected = 1;
    if (draw_save(app, dir, "list-art-tall.ppm", frame) != 0)
        return -1;
    /* 200x400 fills the column height and stays right-aligned. The rating
       line is reserved under it, so the picture stops above the footer. */
    {
        SDL_Rect slot;
        SDL_Rect fitted;
        int label_y = 0;
        list_art_anchor(app, &slot, &label_y);
        fit_inside(200, 400, slot.x, slot.y, slot.w, slot.h, &fitted);
        fitted.x = slot.x + slot.w - fitted.w;
        fitted.y = slot.y + slot.h - fitted.h;
        if (art_pixel(*frame, fitted.x + 8, fitted.y + 16, blue, 1) != 0 ||
            art_pixel(*frame, fitted.x + fitted.w - 8, slot.y + slot.h / 2, blue, 1) != 0 ||
            art_pixel(*frame, fitted.x + 8, fitted.y + fitted.h - 4, blue, 1) != 0 ||
            art_pixel(*frame, fitted.x - 16, slot.y + slot.h / 2, blue, 0) != 0 ||
            art_pixel(*frame, 200, 20, blue, 0) != 0 ||
            art_pixel(*frame, fitted.x + 8, label_y + 2, blue, 0) != 0)
            rc = -1;
    }

    app->selected = 2;
    app->items[2].has_rating = 1;
    app->items[2].rating = 0.90f;
    if (draw_save(app, dir, "list-art-missing.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 512, 240, red, 0) != 0 ||
        art_pixel(*frame, 500, 200, blue, 0) != 0)
        rc = -1;
    /* No art still puts the label on the same line above the footer. */
    {
        SDL_Rect slot;
        int label_y = 0;
        int line = list_rating_reserve(app) - 6;
        SDL_Color green = color_of(app->theme.battery_green, 139, 195, 74);
        list_art_anchor(app, &slot, &label_y);
        hits = count_near(*frame, slot.x, label_y, SCREEN_W - 4, label_y + line, green, 48);
        if (hits < 20) {
            fprintf(stderr, "rating label without art left its anchor (%d green pixels)\n", hits);
            rc = -1;
        }
    }
    return rc;
}

/* Tighter than art_pixel. The well and some theme backgrounds are only
   about 12 levels apart, which that helper treats as the same color. */
static int tight_pixel(const SDL_Surface *frame, int x, int y, SDL_Color want)
{
    SDL_Color px;
    frame_pixel(frame, x, y, &px);
    if (color_near(px, want, 4))
        return 0;
    fprintf(stderr, "recents pixel %d,%d is #%02x%02x%02x, wanted #%02x%02x%02x\n",
            x, y, px.r, px.g, px.b, want.r, want.g, want.b);
    return -1;
}

/* Page numbers sit on the right. The footer search used elsewhere stops at x=460. */
static int expect_page_mark(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color, int present)
{
    int found = frame_shows_text_span(frame, font, text, color, frame ? frame->w : SCREEN_W);
    if (found == present)
        return 0;
    fprintf(stderr, "page mark %s \"%s\"\n", present ? "missing" : "unexpected", text);
    return -1;
}

static int set_mtime(const char *path, time_t when)
{
    struct timespec times[2];
    times[0].tv_sec = when;
    times[0].tv_nsec = 0;
    times[1].tv_sec = when;
    times[1].tv_nsec = 0;
    return utimensat(AT_FDCWD, path, times, 0);
}

static int push_recent(App *app, const char *label, const char *rom, const char *system, const char *image)
{
    ListEntry entry;
    memset(&entry, 0, sizeof(entry));
    str_copy(entry.label, sizeof(entry.label), label);
    str_copy(entry.rompath, sizeof(entry.rompath), rom);
    str_copy(entry.system, sizeof(entry.system), system);
    if (image)
        str_copy(entry.imgpath, sizeof(entry.imgpath), image);
    return gamelist_push_front(&app->recents, &entry);
}

static void show_recent_count(App *app, int count, int selected)
{
    app->item_count = count;
    app->selected = selected;
    ensure_visible(app);
}

/* Empty, one tile, one full page, the short second page, and a five-game 1/3 page.
   The left picture is a 160x144 save state. The right picture is tall box art. */
static int check_recents(App *app, const char *dir, SDL_Surface **frame)
{
    char state_gb[512];
    char state_gg[512];
    char river_rom[512];
    char lumen_rom[512];
    char pocket_rom[512];
    char north_rom[512];
    char glass_rom[512];
    char ignored[512];
    char older[512];
    char auto_png[512];
    char newest[512];
    char lumen_ignored[512];
    char box[512];
    char broken[512];
    const char *river = "River Trail (USA)";
    SDL_Color page = color_of(app->theme.background, 0x2B, 0x2A, 0x28);
    SDL_Color ivory = color_of(app->theme.list_color, 0xF4, 0xEB, 0xDD);
    SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Color mark = focus_mark(app);
    SDL_Color well = sdl_rgb(0x1C, 0x1B, 0x1A);
    SDL_Color red = sdl_rgb(220, 30, 40);
    SDL_Color blue = sdl_rgb(30, 70, 220);
    SDL_Color green = sdl_rgb(34, 204, 68);
    int rc = 0;
    FILE *bad;
    if (!app->rom_prefix[0]) {
        fprintf(stderr, "recents test needs ONION_ROM_PREFIX\n");
        return -1;
    }
    snprintf(state_gb, sizeof(state_gb), "%s/savestates/gb", app->rom_prefix);
    snprintf(state_gg, sizeof(state_gg), "%s/savestates/gg", app->rom_prefix);
    mkdir_p(state_gb);
    mkdir_p(state_gg);
    snprintf(river_rom, sizeof(river_rom), "%s/gb/%s.gb", app->rom_prefix, river);
    snprintf(lumen_rom, sizeof(lumen_rom), "%s/gg/Lumen Vale (USA).gg", app->rom_prefix);
    snprintf(pocket_rom, sizeof(pocket_rom), "%s/gb/Pocket Quest.gb", app->rom_prefix);
    snprintf(north_rom, sizeof(north_rom), "%s/gg/North Wind.gg", app->rom_prefix);
    snprintf(glass_rom, sizeof(glass_rom), "%s/gb/Glass Harbor.gb", app->rom_prefix);
    snprintf(ignored, sizeof(ignored), "%s/%s.0.png", state_gb, river);
    snprintf(older, sizeof(older), "%s/%s.0.state.png", state_gb, river);
    snprintf(auto_png, sizeof(auto_png), "%s/%s.state.auto.png", state_gb, river);
    snprintf(newest, sizeof(newest), "%s/%s.1.state.png", state_gb, river);
    snprintf(lumen_ignored, sizeof(lumen_ignored), "%s/Lumen Vale (USA).0.png", state_gg);
    snprintf(box, sizeof(box), "%s/lumen-box.png", dir);
    snprintf(broken, sizeof(broken), "%s/Pocket Quest.state.png", state_gb);
    if (write_solid_png(ignored, 32, 32, green.r, green.g, green.b) != 0 ||
        write_solid_png(older, 160, 144, blue.r, blue.g, blue.b) != 0 ||
        write_solid_png(auto_png, 160, 144, blue.r, blue.g, blue.b) != 0 ||
        write_solid_png(newest, 160, 144, red.r, red.g, red.b) != 0 ||
        write_solid_png(lumen_ignored, 32, 32, green.r, green.g, green.b) != 0 ||
        write_solid_png(box, 250, 343, blue.r, blue.g, blue.b) != 0) {
        fprintf(stderr, "recents placeholder did not write\n");
        return -1;
    }
    bad = fopen(broken, "w");
    if (!bad)
        return -1;
    fputs("not a png", bad);
    fclose(bad);
    if (set_mtime(older, 1000) != 0 || set_mtime(auto_png, 2000) != 0 ||
        set_mtime(newest, 3000) != 0 || set_mtime(ignored, 5000) != 0 ||
        set_mtime(lumen_ignored, 9000) != 0) {
        fprintf(stderr, "recents mtime was not set\n");
        return -1;
    }
    if (push_recent(app, "Glass Harbor", glass_rom, "gb", NULL) != 0 ||
        push_recent(app, "North Wind", north_rom, "gg", NULL) != 0 ||
        push_recent(app, "Pocket Quest", pocket_rom, "gb", NULL) != 0 ||
        push_recent(app, "Lumen Vale: The Lantern Festival", lumen_rom, "gg", box) != 0 ||
        push_recent(app, "River Trail", river_rom, "gb", NULL) != 0) {
        fprintf(stderr, "recents list did not take the fixtures\n");
        return -1;
    }
    open_saved_list(app, VIEW_RECENTS, &app->recents, "Recents");
    if (app->item_count != 5 ||
        !strstr(app->items[0].image, "River Trail (USA).1.state.png") ||
        strcmp(app->items[1].image, box) != 0 ||
        !strstr(app->items[2].image, "Pocket Quest.state.png")) {
        fprintf(stderr, "recents pictures: [%s] [%s] [%s]\n",
                app->items[0].image, app->items[1].image, app->items[2].image);
        return -1;
    }

    show_recent_count(app, 0, 0);
    if (draw_save(app, dir, "recents-empty.ppm", frame) != 0)
        return -1;
    if (tight_pixel(*frame, 26, 68, page) != 0 ||
        tight_pixel(*frame, 100, 160, page) != 0 ||
        tight_pixel(*frame, 420, 160, page) != 0)
        rc = -1;
    if (count_near(*frame, 160, 210, 480, 270, ivory, 24) < 20) {
        fprintf(stderr, "empty recents message is missing\n");
        rc = -1;
    }
    if (count_near(*frame, 16, 12, 130, 48, ivory, 18) < 8 ||
        count_near(*frame, 220, 12, 420, 48, ivory, 18) != 0) {
        fprintf(stderr, "Recents title is not at the left (left %d, center %d)\n",
                count_near(*frame, 16, 12, 130, 48, ivory, 18),
                count_near(*frame, 220, 12, 420, 48, ivory, 18));
        rc = -1;
    }
    if (expect_phrase(*frame, app->font_small, "Left/Right Page", hint, 1) != 0 ||
        expect_phrase(*frame, app->font_small, "Y Favorite", hint, 1) != 0)
        rc = -1;
    /* The page number's corner. A short string such as "1/1" false-matches
       other footer glyphs, so an empty list is checked by the pixels instead. */
    if (count_near(*frame, 588, 436, 628, 464, page, 4) < 40 * 28) {
        fprintf(stderr, "empty recents drew a page number\n");
        rc = -1;
    }

    show_recent_count(app, 1, 0);
    if (draw_save(app, dir, "recents-one.ppm", frame) != 0)
        return -1;
    /* 160x144 letterboxes to 278x250 at y=84, so y=78 is the well and y=160 is the shot. */
    if (art_pixel(*frame, 26, 68, mark, 1) != 0 ||
        tight_pixel(*frame, 332, 68, page) != 0 ||
        tight_pixel(*frame, 40, 78, well) != 0 ||
        art_pixel(*frame, 100, 160, red, 1) != 0 ||
        tight_pixel(*frame, 40, 340, well) != 0 ||
        art_pixel(*frame, 100, 160, green, 0) != 0 ||
        tight_pixel(*frame, 420, 160, page) != 0)
        rc = -1;
    if (count_near(*frame, 40, 356, 300, 388, mark, 28) < 8) {
        fprintf(stderr, "selected recents caption is not orchid\n");
        rc = -1;
    }
    if (expect_page_mark(*frame, app->font_small, "1/1", hint, 1) != 0)
        rc = -1;
    /* The auto slot keeps this path and overwrites the png. The first draw
       cached the red texture. The tile has to show the new picture. */
    if (write_solid_png(newest, 160, 144, green.r, green.g, green.b) != 0 ||
        set_mtime(newest, 4000) != 0) {
        fprintf(stderr, "recents refresh shot was not written\n");
        return -1;
    }
    if (draw_save(app, dir, "recents-refreshed.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 100, 160, green, 1) != 0 ||
        art_pixel(*frame, 100, 160, red, 0) != 0) {
        fprintf(stderr, "recents tile kept the stale screenshot\n");
        rc = -1;
    }
    if (write_solid_png(newest, 160, 144, red.r, red.g, red.b) != 0 ||
        set_mtime(newest, 3000) != 0) {
        fprintf(stderr, "recents shot was not restored\n");
        return -1;
    }
    move_selection(app, 1);
    if (app->selected != 0 || app->scroll != 0) {
        fprintf(stderr, "right from the only tile landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    move_selection(app, -1);
    if (app->selected != 0 || app->scroll != 0) {
        fprintf(stderr, "left from the first tile landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }

    show_recent_count(app, 2, 0);
    if (draw_save(app, dir, "recents-two-left.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 26, 68, mark, 1) != 0 ||
        tight_pixel(*frame, 332, 68, page) != 0 ||
        art_pixel(*frame, 100, 160, red, 1) != 0 ||
        tight_pixel(*frame, 350, 160, well) != 0 ||
        art_pixel(*frame, 420, 160, blue, 1) != 0 ||
        tight_pixel(*frame, 600, 160, well) != 0 ||
        tight_pixel(*frame, 167, 410, page) != 0)
        rc = -1;
    if (count_near(*frame, 40, 356, 300, 388, mark, 28) < 8 ||
        count_near(*frame, 340, 356, 608, 388, ivory, 24) < 8 ||
        count_near(*frame, 616, 356, 639, 388, page, 8) < 400) {
        fprintf(stderr, "two-tile captions (selected %d, idle %d, overflow clear %d)\n",
                count_near(*frame, 40, 356, 300, 388, mark, 28),
                count_near(*frame, 340, 356, 608, 388, ivory, 24),
                count_near(*frame, 616, 356, 639, 388, page, 8));
        rc = -1;
    }
    if (expect_page_mark(*frame, app->font_small, "1/1", hint, 1) != 0)
        rc = -1;
    move_selection(app, 1);
    if (app->selected != 1 || app->scroll != 0) {
        fprintf(stderr, "right onto the second tile landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    if (draw_save(app, dir, "recents-two-right.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 26, 68, page, 1) != 0 ||
        art_pixel(*frame, 332, 68, mark, 1) != 0 ||
        art_pixel(*frame, 100, 160, red, 1) != 0 ||
        art_pixel(*frame, 420, 160, blue, 1) != 0)
        rc = -1;
    if (count_near(*frame, 40, 356, 300, 388, mark, 28) != 0 ||
        count_near(*frame, 340, 356, 608, 388, mark, 28) < 8) {
        fprintf(stderr, "right-tile caption did not take the orchid\n");
        rc = -1;
    }
    move_selection(app, 1);
    if (app->selected != 1 || app->scroll != 0) {
        fprintf(stderr, "right from the last tile of a full page landed on %d scroll %d\n",
                app->selected, app->scroll);
        rc = -1;
    }
    move_selection(app, -1);
    if (app->selected != 0 || app->scroll != 0) {
        fprintf(stderr, "left back to the first tile landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }

    show_recent_count(app, 3, 1);
    move_selection(app, 1);
    if (app->selected != 2 || app->scroll != 2) {
        fprintf(stderr, "right from the right tile landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    if (draw_save(app, dir, "recents-page2.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 26, 68, mark, 1) != 0 ||
        tight_pixel(*frame, 100, 160, well) != 0 ||
        art_pixel(*frame, 100, 160, red, 0) != 0 ||
        tight_pixel(*frame, 420, 160, page) != 0)
        rc = -1;
    if (expect_page_mark(*frame, app->font_small, "2/2", hint, 1) != 0)
        rc = -1;
    move_selection(app, 1);
    if (app->selected != 2) {
        fprintf(stderr, "right from the short page wrapped to %d\n", app->selected);
        rc = -1;
    }
    move_selection(app, -1);
    if (app->selected != 1 || app->scroll != 0) {
        fprintf(stderr, "left from the short page landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    show_recent_count(app, 3, 0);
    move_selection(app, step_row(app, 1));
    if (app->selected != 2 || app->scroll != 2) {
        fprintf(stderr, "down a page landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    move_selection(app, step_row(app, -1));
    if (app->selected != 0 || app->scroll != 0) {
        fprintf(stderr, "up a page landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    show_recent_count(app, 3, 1);
    move_selection(app, step_row(app, 1));
    if (app->selected != 2) {
        fprintf(stderr, "down from the right tile landed on %d\n", app->selected);
        rc = -1;
    }

    show_recent_count(app, 5, 0);
    if (draw_save(app, dir, "recents-five-left.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 100, 160, red, 1) != 0 ||
        art_pixel(*frame, 420, 160, blue, 1) != 0 ||
        tight_pixel(*frame, 167, 410, page) != 0)
        rc = -1;
    if (expect_page_mark(*frame, app->font_small, "1/3", hint, 1) != 0)
        rc = -1;
    move_selection(app, 1);
    if (app->selected != 1 || app->scroll != 0) {
        fprintf(stderr, "five-game right step landed on %d scroll %d\n", app->selected, app->scroll);
        rc = -1;
    }
    if (draw_save(app, dir, "recents-five-right.ppm", frame) != 0)
        return -1;
    if (art_pixel(*frame, 332, 68, mark, 1) != 0 ||
        expect_page_mark(*frame, app->font_small, "1/3", hint, 1) != 0)
        rc = -1;
    return rc;
}

static int ink_box(const SDL_Surface *frame, int x0, int y0, int x1, int y1,
                   SDL_Color want, int tol, SDL_Rect *box)
{
    int x;
    int y;
    int hits = 0;
    int min_x;
    int min_y;
    int max_x;
    int max_y;
    if (!frame || !box)
        return -1;
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > frame->w)
        x1 = frame->w;
    if (y1 > frame->h)
        y1 = frame->h;
    min_x = x1;
    min_y = y1;
    max_x = x0 - 1;
    max_y = y0 - 1;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            SDL_Color px;
            frame_pixel(frame, x, y, &px);
            if (!color_near(px, want, tol))
                continue;
            hits++;
            if (x < min_x)
                min_x = x;
            if (y < min_y)
                min_y = y;
            if (x > max_x)
                max_x = x;
            if (y > max_y)
                max_y = y;
        }
    }
    if (hits < 8)
        return -1;
    box->x = min_x;
    box->y = min_y;
    box->w = max_x - min_x + 1;
    box->h = max_y - min_y + 1;
    return hits;
}

/* First footer row with hint-colored ink. The legend and the page counter
   are the same color, so the x range picks one of them. */
static int hint_row(const SDL_Surface *frame, int x0, int x1, SDL_Color hint)
{
    int y;
    int x;
    if (!frame)
        return -1;
    if (x1 > frame->w)
        x1 = frame->w;
    for (y = 420; y < frame->h; y++) {
        int hits = 0;
        for (x = x0; x < x1; x++) {
            SDL_Color px;
            frame_pixel(frame, x, y, &px);
            if (color_near(px, hint, 20))
                hits++;
        }
        /* "1" is only a couple of pixels wide at the hint size. */
        if (hits >= 2)
            return y;
    }
    return -1;
}

static int same_title(const SDL_Surface *frame, const SDL_Rect *ref, SDL_Color ivory, const char *name)
{
    SDL_Rect box;
    if (ink_box(frame, 0, 0, 460, 46, ivory, 16, &box) < 0) {
        fprintf(stderr, "%s title ink was not found\n", name);
        return -1;
    }
    if (box.x != ref->x || box.y != ref->y || box.w != ref->w || box.h != ref->h) {
        fprintf(stderr, "%s title box %d,%d %dx%d, wanted %d,%d %dx%d\n",
                name, box.x, box.y, box.w, box.h, ref->x, ref->y, ref->w, ref->h);
        return -1;
    }
    return 0;
}

static int same_footer(const SDL_Surface *frame, int legend_y, SDL_Color hint, const char *name, int want_page)
{
    int legend = hint_row(frame, 12, 80, hint);
    int page = hint_row(frame, 560, 636, hint);
    if (legend < 0 || legend != legend_y) {
        fprintf(stderr, "%s footer legend y %d, wanted %d\n", name, legend, legend_y);
        return -1;
    }
    /* Digits and the legend's capital sit on one row. Their ink tops can
       differ by a pixel. */
    if (want_page && (page < 0 || page < legend - 2 || page > legend + 2)) {
        fprintf(stderr, "%s page y %d, legend y %d\n", name, page, legend);
        return -1;
    }
    return 0;
}

/* The same title string on every titled screen, and the footer on one row. */
static int check_shared_chrome(App *app, const char *dir, SDL_Surface **frame)
{
    SDL_Color ivory = color_of(app->theme.title_color, 0xF4, 0xEB, 0xDD);
    SDL_Color hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    SDL_Color clock = color_of(app->theme.battery_color, 0xD8, 0xBC, 0x7E);
    SDL_Rect ref;
    SDL_Rect title;
    SDL_Rect status;
    int legend_y;
    int rc = 0;
    const char *same = "Night Market";
    const char *long_title = "Night Market Lanterns Over the Old Harbor Road Tonight";

    open_systems(app);
    str_copy(app->title, sizeof(app->title), same);
    if (draw_save(app, dir, "chrome-systems.ppm", frame) != 0)
        return -1;
    if (ink_box(*frame, 0, 0, 460, 46, ivory, 16, &ref) < 0) {
        fprintf(stderr, "systems title ink was not found\n");
        return -1;
    }
    legend_y = hint_row(*frame, 12, 80, hint);
    if (same_footer(*frame, legend_y, hint, "systems", 1) != 0)
        rc = -1;

    if (app->item_count > 0 && app->items[0].kind == KIND_SYSTEM) {
        app->selected = 0;
        activate(app);
        str_copy(app->title, sizeof(app->title), same);
        if (draw_save(app, dir, "chrome-games.ppm", frame) != 0)
            return -1;
        if (same_title(*frame, &ref, ivory, "games") != 0 ||
            same_footer(*frame, legend_y, hint, "games", 1) != 0)
            rc = -1;
        if (frame_shows_text_span(*frame, app->font_small, "SEL Sort", hint, SCREEN_W)) {
            fprintf(stderr, "game list footer includes SEL Sort\n");
            rc = -1;
        }
    } else {
        fprintf(stderr, "shared chrome could not open a game list\n");
        rc = -1;
    }

    open_saved_list(app, VIEW_RECENTS, &app->recents, same);
    if (draw_save(app, dir, "chrome-recents.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "recents") != 0 ||
        same_footer(*frame, legend_y, hint, "recents", app->item_count > 0) != 0)
        rc = -1;

    open_saved_list(app, VIEW_FAVORITES, &app->favorites, same);
    if (draw_save(app, dir, "chrome-favorites.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "favorites") != 0 ||
        same_footer(*frame, legend_y, hint, "favorites", 1) != 0)
        rc = -1;
    if (!frame_shows_text_span(*frame, app->font_small, "SEL Sort", hint, SCREEN_W) ||
        !frame_shows_text_span(*frame, app->font_small, "X Info", hint, SCREEN_W)) {
        fprintf(stderr, "favorites footer is missing SEL Sort or X Info\n");
        rc = -1;
    }

    open_settings(app);
    str_copy(app->title, sizeof(app->title), same);
    if (draw_save(app, dir, "chrome-settings.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "settings") != 0 ||
        same_footer(*frame, legend_y, hint, "settings", 1) != 0)
        rc = -1;

    open_themes(app);
    str_copy(app->title, sizeof(app->title), same);
    if (draw_save(app, dir, "chrome-themes.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "themes") != 0 ||
        same_footer(*frame, legend_y, hint, "themes", 1) != 0)
        rc = -1;

    open_clock(app);
    str_copy(app->title, sizeof(app->title), same);
    if (draw_save(app, dir, "chrome-clock.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "clock") != 0 ||
        same_footer(*frame, legend_y, hint, "clock", 1) != 0)
        rc = -1;

    app->view = VIEW_WIFI;
    app->item_count = 0;
    app->selected = 0;
    app->scroll = 0;
    str_copy(app->title, sizeof(app->title), same);
    if (draw_save(app, dir, "chrome-wifi.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "wifi") != 0 ||
        same_footer(*frame, legend_y, hint, "wifi", 1) != 0)
        rc = -1;

    rebuild_home(app);
    str_copy(app->title, sizeof(app->title), same);
    if (draw_save(app, dir, "chrome-home.ppm", frame) != 0)
        return -1;
    if (same_title(*frame, &ref, ivory, "home") != 0 ||
        same_footer(*frame, legend_y, hint, "home", 0) != 0)
        rc = -1;

    open_settings(app);
    str_copy(app->title, sizeof(app->title), long_title);
    if (draw_save(app, dir, "chrome-long.ppm", frame) != 0)
        return -1;
    if (ink_box(*frame, 0, 0, SCREEN_W, 46, ivory, 16, &title) < 0 ||
        ink_box(*frame, 200, 0, SCREEN_W, 46, clock, 16, &status) < 0) {
        fprintf(stderr, "long title or clock ink was not found\n");
        return -1;
    }
    if (title.x != ref.x || title.y != ref.y) {
        fprintf(stderr, "long title origin %d,%d, short title %d,%d\n",
                title.x, title.y, ref.x, ref.y);
        rc = -1;
    }
    if (title.x + title.w + 8 > status.x) {
        fprintf(stderr, "long title ends at %d, clock starts at %d\n",
                title.x + title.w, status.x);
        rc = -1;
    }
    return rc;
}

/* B in Themes returns to the screen that opened it. Applying one does too. */
static int check_theme_back(App *app, const char *dir, SDL_Surface **frame)
{
    int i;
    int themes_at = -1;

    open_settings(app);
    for (i = 0; i < app->item_count; i++) {
        if (app->items[i].kind == KIND_THEMES)
            themes_at = i;
    }
    if (themes_at < 0) {
        fprintf(stderr, "Settings has no Themes row\n");
        return -1;
    }
    app->selected = themes_at;
    ensure_visible(app);
    activate(app);
    if (app->view != VIEW_THEMES || app->back_view != VIEW_SETTINGS) {
        fprintf(stderr, "Themes opened from Settings as view %d back %d\n",
                (int)app->view, (int)app->back_view);
        return -1;
    }
    go_back(app);
    if (app->view != VIEW_SETTINGS || app->selected < 0 || app->selected >= app->item_count ||
        app->items[app->selected].kind != KIND_THEMES) {
        fprintf(stderr, "B from Themes did not return to Settings\n");
        return -1;
    }
    if (draw_save(app, dir, "themes-back.ppm", frame) != 0)
        return -1;

    activate(app);
    if (app->view != VIEW_THEMES) {
        fprintf(stderr, "Themes did not open the second time\n");
        return -1;
    }
    if (app->theme_count < 1 || app->selected < 0 || app->selected >= app->item_count ||
        app->items[app->selected].theme_index < 0) {
        fprintf(stderr, "no theme to apply\n");
        return -1;
    }
    activate(app);
    if (app->view != VIEW_SETTINGS || app->items[app->selected].kind != KIND_THEMES) {
        fprintf(stderr, "applying a theme did not return to Settings\n");
        return -1;
    }

    app->view = VIEW_HOME;
    open_themes(app);
    if (app->view != VIEW_THEMES || app->back_view != VIEW_HOME) {
        fprintf(stderr, "Themes opened from Home did not record Home\n");
        return -1;
    }
    go_back(app);
    if (app->view != VIEW_HOME) {
        fprintf(stderr, "B from Themes opened at Home landed on view %d\n", (int)app->view);
        return -1;
    }
    open_settings(app);
    go_back(app);
    if (app->view != VIEW_HOME) {
        fprintf(stderr, "B from Settings did not return Home\n");
        return -1;
    }
    return 0;
}

/* Same room calculation as draw_onion_footer(). A legend wider than that
   is clipped before the page counter. */
static int footer_legend_fits(App *app, const char *where)
{
    const char *legend;
    char page_text[32];
    int legend_w = 0;
    int legend_h = 0;
    int page_w = 0;
    int page_h = 0;
    int room = SCREEN_W - 32;

    if (!app || !app->font_small)
        return -1;
    legend = footer_legend(app);
    if (app->item_count > 0)
        snprintf(page_text, sizeof(page_text), "%d/%d", app->selected + 1, app->item_count);
    else
        snprintf(page_text, sizeof(page_text), "0/0");
    if (TTF_SizeUTF8(app->font_small, page_text, &page_w, &page_h) == 0 && page_w > 0) {
        room = SCREEN_W - 16 - page_w - 16 - 24;
        if (room < 160)
            room = 160;
    }
    if (TTF_SizeUTF8(app->font_small, legend, &legend_w, &legend_h) != 0) {
        fprintf(stderr, "%s footer could not be measured\n", where);
        return -1;
    }
    if (legend_w > room) {
        fprintf(stderr, "%s footer is %d px wide, room is %d px\n", where, legend_w, room);
        return -1;
    }
    /* A long library draws a wider counter, such as 131/408. Recheck with
       that width so the legend still clears the counter. */
    if (TTF_SizeUTF8(app->font_small, "131/408", &page_w, &page_h) == 0 && page_w > 0) {
        room = SCREEN_W - 16 - page_w - 16 - 24;
        if (room < 160)
            room = 160;
        if (legend_w > room) {
            fprintf(stderr, "%s footer is %d px wide, room beside 131/408 is %d px\n",
                    where, legend_w, room);
            return -1;
        }
    }
    return 0;
}

/* Phrase search for the left footer stops at 460 px. The new paging words
   sit farther right, so this search covers the whole 640 px frame. */
static int footer_shows(const SDL_Surface *frame, TTF_Font *font, const char *text, SDL_Color color)
{
    if (frame_shows_text_span(frame, font, text, color, frame ? frame->w : SCREEN_W))
        return 0;
    fprintf(stderr, "footer missing \"%s\"\n", text);
    return -1;
}

static int check_about_and_game_footers(App *app, const char *dir, SDL_Surface **frame, const char *theme_name)
{
    SDL_Color hint;
    char about_name[64];
    char games_name[64];
    int page;
    int rc = 0;

    if (!app || !dir || !frame)
        return -1;
    hint = color_of(app->theme.hint_color, 0xD8, 0xBC, 0x7E);
    snprintf(about_name, sizeof(about_name), "about-%s.ppm", theme_name);
    snprintf(games_name, sizeof(games_name), "games-%s.ppm", theme_name);

    open_about(app);
    if (app->item_count <= page_size(app)) {
        fprintf(stderr, "%s About has %d rows, expected more than one page\n",
                theme_name, app->item_count);
        rc = -1;
    }
    if (draw_save(app, dir, about_name, frame) != 0)
        return -1;
    /* Minimalist hides footer hints. The width check still runs. */
    if (!app->theme.hide_hints) {
        if (footer_shows(*frame, app->font_small, "B Back", hint) != 0 ||
            footer_shows(*frame, app->font_small, "Left/Right", hint) != 0 ||
            footer_shows(*frame, app->font_small, "Page Up/Down", hint) != 0)
            rc = -1;
        if (frame_shows_text_span(*frame, app->font_small, "A Select", hint, (*frame)->w)) {
            fprintf(stderr, "%s About footer includes A Select\n", theme_name);
            rc = -1;
        }
    }
    if (footer_legend_fits(app, "About") != 0)
        rc = -1;
    page = page_size(app);
    app->selected = 0;
    app->scroll = 0;
    side_action(app, 1);
    if (app->selected != page || app->scroll != page) {
        fprintf(stderr, "%s About page down landed on %d scroll %d, wanted %d\n",
                theme_name, app->selected, app->scroll, page);
        rc = -1;
    }
    side_action(app, -1);
    if (app->selected != 0 || app->scroll != 0) {
        fprintf(stderr, "%s About page up landed on %d scroll %d\n",
                theme_name, app->selected, app->scroll);
        rc = -1;
    }
    go_back(app);
    if (app->view != VIEW_SYSTEM || app->selected < 0 ||
        app->items[app->selected].kind != KIND_ABOUT) {
        fprintf(stderr, "%s B from About did not return to System About\n", theme_name);
        rc = -1;
    }

    open_systems(app);
    if (app->item_count > 0 && app->items[0].kind == KIND_SYSTEM) {
        app->selected = 0;
        activate(app);
    }
    if (app->view != VIEW_GAMES) {
        fprintf(stderr, "%s could not open a game list for the footer check\n", theme_name);
        return -1;
    }
    if (draw_save(app, dir, games_name, frame) != 0)
        return -1;
    if (!app->theme.hide_hints) {
        if (footer_shows(*frame, app->font_small, "A Select", hint) != 0 ||
            footer_shows(*frame, app->font_small, "B Back", hint) != 0 ||
            footer_shows(*frame, app->font_small, "Y Favorite", hint) != 0 ||
            footer_shows(*frame, app->font_small, "X Info", hint) != 0 ||
            footer_shows(*frame, app->font_small, "Left/Right", hint) != 0 ||
            footer_shows(*frame, app->font_small, "Page Up/Down", hint) != 0)
            rc = -1;
    }
    if (footer_legend_fits(app, "game list") != 0)
        rc = -1;
    return rc;
}

/* Every short system label has to fit a 160 px grid column, with 8 px of
   padding, on Default, Ink, Minimalist, and Dot Matrix. The smaller grid
   font is allowed, matching draw_onion_systems(). */
static int check_system_labels_fit(App *app)
{
    static const char *themes[] = {"default", "ink", "minimalist", "dot-matrix"};
    /* Every shipped system name. catalog_system_label turns these into the
       captions Games draws, including the shortened long names. */
    static const char *system_names_for_fit[] = {
        "amiga", "amigacd32", "amstradcpc", "arcade", "arduboy",
        "atari2600", "atari5200", "atari7800", "atari800",
        "atarilynx", "atarist", "atomiswave", "c64", "channelf", "chip-8",
        "colecovision", "cps1", "cps2", "cps3", "daphne", "doom", "dreamcast",
        "easyrpg", "famicom", "fbn", "fds", "gameandwatch", "gamegear", "gb",
        "gba", "gbav", "gbc", "genesis", "idtech", "intellivision",
        "mame", "mastersystem", "megacd", "megadrive", "megadrive-japan",
        "megaduck", "msx", "msx2", "n64", "n64dd",
        "naomi", "nds", "ndsiware", "neocd", "neogeo", "nes", "ngp", "ngpc",
        "odyssey2", "pc", "pcengine",
        "pcenginecd", "pico-8", "pokemini", "ports", "psp",
        "pspminis", "psx", "satellaview", "saturn", "scummvm", "scv",
        "sega32x", "segacd", "sfc", "sg-1000", "snes", "snesmsu1", "sufami",
        "supergrafx", "supervision", "tg16", "tg16cd", "tic-80", "uzebox",
        "vectrex", "videopac", "vircon32", "virtualboy", "wasm4",
        "wonderswan", "wonderswancolor",
        "zxspectrum", NULL
    };
    char path[576];
    int t;
    int i;
    int rc = 0;
    const int col_w = 160;

    if (!app)
        return -1;
    for (t = 0; t < 4; t++) {
        snprintf(path, sizeof(path), "%s/themes/%s", app->share_dir, themes[t]);
        if (load_theme_dir(app, path) != 0) {
            fprintf(stderr, "could not load theme %s for the label fit check\n", themes[t]);
            rc = -1;
            continue;
        }
        for (i = 0; system_names_for_fit[i]; i++) {
            System named;
            char label[64];
            TTF_Font *used = app->font_grid3 ? app->font_grid3 : app->font_grid;
            int text_w = 0;
            int text_h = 0;
            memset(&named, 0, sizeof(named));
            str_copy(named.name, sizeof(named.name), system_names_for_fit[i]);
            str_copy(named.theme, sizeof(named.theme), system_names_for_fit[i]);
            catalog_system_label(&named, label, sizeof(label));
            if (!used) {
                fprintf(stderr, "%s has no grid font for labels\n", themes[t]);
                rc = -1;
                break;
            }
            if (TTF_SizeUTF8(used, label, &text_w, &text_h) != 0) {
                fprintf(stderr, "%s could not measure %s\n", themes[t], label);
                rc = -1;
                continue;
            }
            if (text_w > col_w - 8 && app->font_grid3_small) {
                used = app->font_grid3_small;
                TTF_SizeUTF8(used, label, &text_w, &text_h);
            }
            if (text_w > col_w - 8) {
                fprintf(stderr, "%s label %s is %d px, column room is %d px\n",
                        themes[t], label, text_w, col_w - 8);
                rc = -1;
            }
            if (text_w > SCREEN_W) {
                fprintf(stderr, "%s label %s is wider than 640 px\n", themes[t], label);
                rc = -1;
            }
        }
        /* Also measure whatever the current catalog would draw. */
        for (i = 0; i < app->catalog.system_count; i++) {
            char label[64];
            TTF_Font *used = app->font_grid3 ? app->font_grid3 : app->font_grid;
            int text_w = 0;
            int text_h = 0;
            catalog_system_label(&app->catalog.systems[i], label, sizeof(label));
            if (!label[0] || !used)
                continue;
            if (TTF_SizeUTF8(used, label, &text_w, &text_h) != 0)
                continue;
            if (text_w > col_w - 8 && app->font_grid3_small) {
                used = app->font_grid3_small;
                TTF_SizeUTF8(used, label, &text_w, &text_h);
            }
            if (text_w > col_w - 8) {
                fprintf(stderr, "%s catalog label %s is %d px, column room is %d px\n",
                        themes[t], label, text_w, col_w - 8);
                rc = -1;
            }
        }
    }
    snprintf(path, sizeof(path), "%s/themes/default", app->share_dir);
    load_theme_dir(app, path);
    return rc;
}

static int check_footers_all_themes(App *app, const char *dir, SDL_Surface **frame)
{
    static const char *themes[] = {"default", "ink", "minimalist", "dot-matrix"};
    char path[576];
    int i;
    int rc = 0;

    for (i = 0; i < 4; i++) {
        snprintf(path, sizeof(path), "%s/themes/%s", app->share_dir, themes[i]);
        if (load_theme_dir(app, path) != 0) {
            fprintf(stderr, "could not load theme %s for the footer check\n", themes[i]);
            rc = -1;
            continue;
        }
        if (check_about_and_game_footers(app, dir, frame, themes[i]) != 0)
            rc = -1;
    }
    return rc;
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
    /* Host library checks reuse dump-nav so they get a live App. */
    if (getenv("ONION_EXPECT_EMPTY") || getenv("ONION_EXPECT_IDTECH") ||
        getenv("ONION_EXPECT_MISSING_CORE") || getenv("ONION_EXPECT_NO_HACK")) {
        int i;
        rc = 0;
        open_systems(&app);
        if (getenv("ONION_EXPECT_EMPTY")) {
            if (app.item_count < 6 || app.items[0].kind != KIND_INFO ||
                strcmp(app.items[0].label, "No games yet.") != 0) {
                fprintf(stderr, "empty library did not show the copy-games guide\n");
                rc = 1;
            }
            for (i = 0; i < app.item_count; i++) {
                if (app.items[i].kind == KIND_SYSTEM) {
                    fprintf(stderr, "empty library still showed a system tile\n");
                    rc = 1;
                }
            }
            {
                int saw_copy = 0;
                int saw_usb = 0;
                for (i = 0; i < app.item_count; i++) {
                    if (strstr(app.items[i].label, "roms/gb"))
                        saw_copy = 1;
                    if (strstr(app.items[i].label, "USB (MTP)"))
                        saw_usb = 1;
                }
                if (!saw_copy || !saw_usb) {
                    fprintf(stderr, "empty library guide omitted the copy or USB line\n");
                    rc = 1;
                }
            }
            if (hide_any_hidden()) {
                int saw = 0;
                for (i = 0; i < app.item_count; i++) {
                    if (strstr(app.items[i].label, "Hidden Systems"))
                        saw = 1;
                }
                if (!saw) {
                    fprintf(stderr, "empty library omitted the Hidden Systems line\n");
                    rc = 1;
                }
            }
        }
        if (getenv("ONION_EXPECT_MISSING_CORE")) {
            int saw_gb = 0;
            for (i = 0; i < app.item_count; i++) {
                if (app.items[i].kind == KIND_SYSTEM &&
                    app.items[i].system_index >= 0 &&
                    strcmp(app.catalog.systems[app.items[i].system_index].name, "c64") == 0) {
                    fprintf(stderr, "c64 stayed visible with no vice_x64 core\n");
                    rc = 1;
                }
                if (app.items[i].kind == KIND_SYSTEM &&
                    app.items[i].system_index >= 0 &&
                    strcmp(app.catalog.systems[app.items[i].system_index].name, "gb") == 0)
                    saw_gb = 1;
            }
            if (!saw_gb) {
                fprintf(stderr, "gb disappeared even though gambatte was present\n");
                rc = 1;
            }
        }
        if (getenv("ONION_EXPECT_NO_HACK")) {
            int saw_gb = 0;
            for (i = 0; i < app.item_count; i++) {
                if (app.items[i].kind != KIND_SYSTEM || app.items[i].system_index < 0)
                    continue;
                if (catalog_is_hack_system(&app.catalog.systems[app.items[i].system_index])) {
                    fprintf(stderr, "a hack folder stayed on Games\n");
                    rc = 1;
                }
                if (strcmp(app.catalog.systems[app.items[i].system_index].name, "gb") == 0)
                    saw_gb = 1;
            }
            if (!saw_gb) {
                fprintf(stderr, "plain gb disappeared when a hack folder was present\n");
                rc = 1;
            }
        }
        if (getenv("ONION_EXPECT_IDTECH")) {
            int found = -1;
            int listed = 0;
            for (i = 0; i < app.item_count; i++) {
                if (app.items[i].kind == KIND_SYSTEM &&
                    app.items[i].system_index >= 0 &&
                    strcasecmp(app.catalog.systems[app.items[i].system_index].name, "idtech") == 0)
                    listed = 1;
            }
            if (!listed) {
                fprintf(stderr, "iDtech stayed off Games when roms/idtech had a game file\n");
                rc = 1;
            }
            for (i = 0; i < app.catalog.system_count; i++) {
                if (strcasecmp(app.catalog.systems[i].name, "idtech") == 0)
                    found = i;
            }
            if (found < 0) {
                fprintf(stderr, "idtech system missing from the fixture\n");
                rc = 1;
            } else {
                const System *idtech = &app.catalog.systems[found];
                char title[128];
                system_menu_title(idtech, title, sizeof(title));
                open_directory(&app, idtech, idtech->path, title[0] ? title : idtech->fullname);
                if (app.item_count < 1 || app.items[0].kind != KIND_SCAN_IDTECH ||
                    strcmp(app.items[0].label, "Scan id Tech Games") != 0) {
                    fprintf(stderr, "iDtech did not put Scan id Tech Games first\n");
                    rc = 1;
                } else {
                    app.selected = 0;
                    activate(&app);
                    if (app.view != VIEW_GAMES || app.item_count < 1 ||
                        app.items[0].kind != KIND_SCAN_IDTECH) {
                        fprintf(stderr, "iDtech scan did not refresh the list in place\n");
                        rc = 1;
                    }
                }
            }
        }
        app_shutdown(&app);
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        return rc;
    }
    mark = focus_mark(&app);
    page = color_of(app.theme.background, 0x2B, 0x2A, 0x28);
    hint = color_of(app.theme.hint_color, 0xD8, 0xBC, 0x7E);

    app.selected = 0;
    if (draw_save(&app, dir, "home-recents.ppm", &frame) != 0)
        rc = 1;
    if (expect_phrase(frame, app.font_small, "A Select", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "Y Favorite", hint, 0) != 0 ||
        expect_phrase(frame, app.font_small, "X Info", hint, 0) != 0)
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
            /* Home icons are 156x278, blitted at x {10, 165, 320, 475} and
               y = 230 - 278/2 = 91. The -f file differs from -n only in the
               baked brackets. Their box is local (9, 9)-(147, 155), which is
               screen y 100..245 and the full slot: x 10..165 and 165..320.
               The old window (y 100..159, x 20..119 and 175..274) sat on the
               glyph and missed those corners. */
            for (iy = 100; iy < 246; iy++) {
                for (ix = 10; ix < 166; ix++) {
                    SDL_Color a;
                    SDL_Color b;
                    frame_pixel(recents, ix, iy, &a);
                    frame_pixel(frame, ix, iy, &b);
                    if (!color_near(a, b, 8))
                        changed_recent++;
                }
                for (ix = 165; ix < 321; ix++) {
                    SDL_Color a;
                    SDL_Color b;
                    frame_pixel(recents, ix, iy, &a);
                    frame_pixel(frame, ix, iy, &b);
                    if (!color_near(a, b, 8))
                        changed_favorite++;
                }
            }
        }
        /* Captions are drawn at y=268, under the art (empty below local
           y 155, screen y 246). The selected word is caption_ink(). */
        if (count_near(recents, 10, 268, 166, 298, mark, 24) < 8 ||
            count_near(recents, 165, 268, 321, 298, mark, 24) != 0 ||
            count_near(frame, 165, 268, 321, 298, mark, 24) < 8 ||
            count_near(frame, 10, 268, 166, 298, mark, 24) != 0) {
            fprintf(stderr, "home selected caption is not the focus color (%d/%d recents, %d/%d favorites)\n",
                    count_near(recents, 10, 268, 166, 298, mark, 24),
                    count_near(recents, 165, 268, 321, 298, mark, 24),
                    count_near(frame, 165, 268, 321, 298, mark, 24),
                    count_near(frame, 10, 268, 166, 298, mark, 24));
            rc = 1;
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
    /* 120x130 art at y=52. The caption is art bottom + 2, so y=184. */
    if (count_near(frame, 4, 184, 156, 206, mark, 24) < 8 ||
        count_near(frame, 164, 184, 316, 206, mark, 24) != 0) {
        fprintf(stderr, "grid selected caption is not the focus color (%d first, %d second)\n",
                count_near(frame, 4, 184, 156, 206, mark, 24),
                count_near(frame, 164, 184, 316, 206, mark, 24));
        rc = 1;
    }
    if (expect_phrase(frame, app.font_small, "A Select", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
        expect_phrase(frame, app.font_small, "Y Favorite", hint, 0) != 0 ||
        expect_phrase(frame, app.font_small, "X Info", hint, 0) != 0)
        rc = 1;
    {
        SDL_Color ivory = sdl_rgb(0xF4, 0xEB, 0xDD);
        int left = count_near(frame, 16, 12, 180, 48, ivory, 18);
        int mid = count_near(frame, 240, 12, 460, 48, ivory, 18);
        /* "Games" uses the shared left title, the same placement as Recents. */
        if (left < 8 || mid != 0) {
            fprintf(stderr, "system title is not at the left (left %d, center %d)\n", left, mid);
            rc = 1;
        }
    }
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
        {
            int col = dest % 4;
            int row = dest / 4;
            int x0 = col * 160 + 4;
            int y0 = (row == 0 ? 52 : 224) + 130 + 2;
            if (count_near(frame, x0, y0, x0 + 152, y0 + 22, mark, 24) < 8 ||
                count_near(frame, 4, 184, 156, 206, mark, 24) != 0) {
                fprintf(stderr, "grid caption did not follow the selection (%d selected, %d first)\n",
                        count_near(frame, x0, y0, x0 + 152, y0 + 22, mark, 24),
                        count_near(frame, 4, 184, 156, 206, mark, 24));
                rc = 1;
            }
        }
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
    } else if (expect_phrase(frame, app.font_small, "A Select", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "Y Favorite", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "X Info", hint, 1) != 0 ||
               expect_phrase(frame, app.font_small, "A Open", hint, 0) != 0 ||
               footer_shows(frame, app.font_small, "Left/Right", hint) != 0 ||
               footer_shows(frame, app.font_small, "Page Up/Down", hint) != 0 ||
               footer_legend_fits(&app, "game list") != 0) {
        rc = 1;
    }
    /* X opens info. A game with no gamelist metadata is the name and the system.
       B returns to the same row. Nothing to scroll, so the scroll hint stays off. */
    {
        int kept = app.selected;
        const char *system_name = (app.open_system && app.open_system->fullname[0]) ? app.open_system->fullname : "";
        const char *game_name = (kept >= 0 && kept < app.item_count) ? app.items[kept].label : "";
        SDL_Color title_ink = color_of(app.theme.title_color, 0xF4, 0xEB, 0xDD);
        SDL_Color list_ink = color_of(app.theme.list_color, 0xF4, 0xEB, 0xDD);
        on_x(&app);
        if (app.view != VIEW_INFO) {
            fprintf(stderr, "X did not open the info screen\n");
            rc = 1;
        } else if (draw_save(&app, dir, "info.ppm", &frame) != 0) {
            rc = 1;
        } else if (expect_phrase(frame, app.font_small, "A Launch", hint, 1) != 0 ||
                   expect_phrase(frame, app.font_small, "B Back", hint, 1) != 0 ||
                   expect_phrase(frame, app.font_small, "Up/Down Scroll", hint, 0) != 0 ||
                   expect_phrase(frame, app.font_small, "Y Favorite", hint, 0) != 0) {
            rc = 1;
        } else {
            /* Phrase search only covers the footer band. The name and the
               system are ivory ink in the title and the first field line. */
            int title_ink_n = count_near(frame, 12, 8, 220, 48, title_ink, 28);
            int system_ink_n = count_near(frame, 12, 56, 400, 100, list_ink, 28);
            if (title_ink_n < 20 || system_ink_n < 20) {
                fprintf(stderr, "info screen name/system ink title %d system %d (\"%s\" / \"%s\")\n",
                        title_ink_n, system_ink_n, game_name, system_name);
                rc = 1;
            }
        }
        go_back(&app);
        if (app.view != VIEW_GAMES || app.selected != kept) {
            fprintf(stderr, "B from info did not keep the game list selection\n");
            rc = 1;
        }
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

    /* Text lists page with the cursor held on the same row. The system
       grid above keeps its own column steps and is not part of this. */
    {
        int i;
        int sleep_at = -1;
        int rumble_at = -1;
        int clock_at = -1;
        int stick_at = -1;
        SDL_Color counter = color_of(app.theme.page_color, 0xD8, 0xBC, 0x7E);
        app.view = VIEW_GAMES;
        app.clock_edit = 0;
        app.item_count = 30;
        for (i = 0; i < 30; i++) {
            memset(&app.items[i], 0, sizeof(app.items[i]));
            app.items[i].kind = KIND_GAME;
            app.items[i].game_index = -1;
            snprintf(app.items[i].label, sizeof(app.items[i].label), "Row %d", i + 1);
        }
        app.selected = 0;
        app.scroll = 0;
        list_page(&app, -1);
        if (app.selected != 0 || app.scroll != 0) {
            fprintf(stderr, "paging first page up landed on %d scroll %d\n", app.selected, app.scroll);
            rc = 1;
        }
        list_page(&app, 1);
        if (app.selected != 7 || app.scroll != 7 || app.selected - app.scroll != 0) {
            fprintf(stderr, "paging first page down landed on %d scroll %d\n", app.selected, app.scroll);
            rc = 1;
        }
        app.selected = 10;
        app.scroll = 7;
        list_page(&app, 1);
        if (app.selected != 17 || app.scroll != 14 || app.selected - app.scroll != 3) {
            fprintf(stderr, "paging middle did not keep the row (%d scroll %d)\n", app.selected, app.scroll);
            rc = 1;
        }
        list_page(&app, -1);
        if (app.selected != 10 || app.scroll != 7 || app.selected - app.scroll != 3) {
            fprintf(stderr, "paging back did not keep the row (%d scroll %d)\n", app.selected, app.scroll);
            rc = 1;
        }
        app.item_count = 20;
        app.selected = 17;
        app.scroll = 14;
        list_page(&app, 1);
        if (app.selected != 19) {
            fprintf(stderr, "paging last partial page landed on %d, wanted the last item\n", app.selected);
            rc = 1;
        }
        app.item_count = 3;
        app.selected = 1;
        app.scroll = 4;
        list_page(&app, 1);
        if (app.selected != 2 || app.scroll != 0) {
            fprintf(stderr, "paging short list down landed on %d scroll %d\n", app.selected, app.scroll);
            rc = 1;
        }
        list_page(&app, -1);
        if (app.selected != 0 || app.scroll != 0) {
            fprintf(stderr, "paging short list up landed on %d scroll %d\n", app.selected, app.scroll);
            rc = 1;
        }

        open_settings(&app);
        {
            static const char *want_settings[] = {
                "Shutdown", "Brightness", "Menu Sound", "Wi-Fi",
                "Bluetooth", "Themes", "Create Theme", "Device", "System"
            };
            int want_count = (int)(sizeof(want_settings) / sizeof(want_settings[0]));
            if (app.item_count != want_count) {
                fprintf(stderr, "Settings has %d rows, expected %d\n", app.item_count, want_count);
                rc = 1;
            } else {
                for (i = 0; i < want_count; i++) {
                    if (strcmp(app.items[i].label, want_settings[i]) != 0) {
                        fprintf(stderr, "Settings row %d is %s, expected %s\n",
                                i, app.items[i].label, want_settings[i]);
                        rc = 1;
                    }
                }
            }
        }
        for (i = 0; i < app.item_count; i++) {
            if (strcmp(app.items[i].label, "Sleep Timer") == 0 ||
                strcmp(app.items[i].label, "Rumble") == 0 ||
                strcmp(app.items[i].label, "Clock") == 0 ||
                strcmp(app.items[i].label, "Stick LEDs") == 0 ||
                strcmp(app.items[i].label, "File Manager") == 0 ||
                strcmp(app.items[i].label, "Restart") == 0 ||
                strcmp(app.items[i].label, "System Upgrade") == 0) {
                fprintf(stderr, "Settings still lists %s\n", app.items[i].label);
                rc = 1;
            }
        }
        open_device(&app);
        for (i = 0; i < app.item_count; i++) {
            if (strcmp(app.items[i].label, "Sleep Timer") == 0)
                sleep_at = i;
            if (strcmp(app.items[i].label, "Rumble") == 0)
                rumble_at = i;
            if (strcmp(app.items[i].label, "Clock") == 0)
                clock_at = i;
            if (strcmp(app.items[i].label, "Stick LEDs") == 0)
                stick_at = i;
        }
        if (stick_at >= 0) {
            fprintf(stderr, "Stick LEDs row is visible without the device flag\n");
            rc = 1;
        }
        if (rumble_at < 0 || rumble_at != sleep_at + 1) {
            fprintf(stderr, "Rumble row is %d, Sleep Timer is %d\n", rumble_at, sleep_at);
            rc = 1;
        } else if (strcmp(app.items[rumble_at].badge, "On") != 0) {
            fprintf(stderr, "Rumble default badge is %s\n", app.items[rumble_at].badge);
            rc = 1;
        } else {
            int held = rumble_at;
            app.selected = rumble_at;
            side_action(&app, -1);
            if (app.selected != held || strcmp(app.items[rumble_at].badge, "Off") != 0) {
                fprintf(stderr, "Rumble Left did not turn the row Off\n");
                rc = 1;
            }
            side_action(&app, 1);
            if (app.selected != held || strcmp(app.items[rumble_at].badge, "On") != 0) {
                fprintf(stderr, "Rumble Right did not turn the row On\n");
                rc = 1;
            }
        }
        if (clock_at < 0 || strcmp(app.items[clock_at - 1].label, "Audio Output") != 0) {
            fprintf(stderr, "Clock row is %d, expected Audio Output before it\n", clock_at);
            rc = 1;
        }
        go_back(&app);
        if (app.view != VIEW_SETTINGS || app.selected < 0 ||
            app.items[app.selected].kind != KIND_DEVICE) {
            fprintf(stderr, "B from Device did not return to Settings Device\n");
            rc = 1;
        }
        open_device(&app);
        select_label(&app, "Clock");
        activate(&app);
        if (app.view != VIEW_CLOCK) {
            fprintf(stderr, "Clock did not open from Device\n");
            rc = 1;
        }
        go_back(&app);
        if (app.view != VIEW_DEVICE || app.selected < 0 ||
            strcmp(app.items[app.selected].label, "Clock") != 0) {
            fprintf(stderr, "B from Clock did not return to Device Clock\n");
            rc = 1;
        }
        select_label(&app, "Services");
        activate(&app);
        if (app.view != VIEW_SERVICES) {
            fprintf(stderr, "Services did not open from Device\n");
            rc = 1;
        }
        go_back(&app);
        if (app.view != VIEW_DEVICE || app.selected < 0 ||
            app.items[app.selected].kind != KIND_SERVICES) {
            fprintf(stderr, "B from Services did not return to Device Services\n");
            rc = 1;
        }
        select_label(&app, "Audio Output");
        activate(&app);
        if (app.view != VIEW_BTAUDIO) {
            fprintf(stderr, "Audio Output did not open from Device\n");
            rc = 1;
        }
        go_back(&app);
        if (app.view != VIEW_DEVICE || app.selected < 0 ||
            app.items[app.selected].kind != KIND_AUDIO) {
            fprintf(stderr, "B from Audio Output did not return to Device Audio Output\n");
            rc = 1;
        }
        open_bluetooth(&app);
        for (i = 0; i < app.item_count; i++) {
            if (strcmp(app.items[i].label, "Audio Output") == 0) {
                fprintf(stderr, "Bluetooth still lists Audio Output\n");
                rc = 1;
            }
        }
        go_back(&app);
        open_system_menu(&app);
        /* Default-hidden systems keep Hidden Systems on this menu. */
        if (hide_any_hidden()) {
            if (app.item_count != 3 || strcmp(app.items[0].label, "System Upgrade") != 0 ||
                strcmp(app.items[1].label, "About") != 0 ||
                strcmp(app.items[2].label, "Hidden Systems") != 0) {
                fprintf(stderr, "System menu rows are wrong\n");
                rc = 1;
            }
        } else if (app.item_count != 2 || strcmp(app.items[0].label, "System Upgrade") != 0 ||
                   strcmp(app.items[1].label, "About") != 0) {
            fprintf(stderr, "System menu rows are wrong\n");
            rc = 1;
        }
        select_label(&app, "System Upgrade");
        activate(&app);
        if (app.view != VIEW_UPGRADE) {
            fprintf(stderr, "System Upgrade did not open from System\n");
            rc = 1;
        }
        go_back(&app);
        if (app.view != VIEW_SYSTEM || app.selected < 0 ||
            app.items[app.selected].kind != KIND_UPGRADE) {
            fprintf(stderr, "B from System Upgrade did not return to System\n");
            rc = 1;
        }
        select_label(&app, "About");
        activate(&app);
        if (app.view != VIEW_ABOUT) {
            fprintf(stderr, "About did not open from System\n");
            rc = 1;
        } else {
            int memory_at = -1;
            for (i = 0; i < app.item_count; i++) {
                if (strcmp(app.items[i].label, "Memory") == 0)
                    memory_at = i;
            }
            if (memory_at < 0 || !app.items[memory_at].badge[0]) {
                fprintf(stderr, "About is missing the Memory row\n");
                rc = 1;
            }
            if (draw_save(&app, dir, "about.ppm", &frame) != 0 ||
                footer_shows(frame, app.font_small, "B Back", hint) != 0 ||
                footer_shows(frame, app.font_small, "Left/Right", hint) != 0 ||
                footer_shows(frame, app.font_small, "Page Up/Down", hint) != 0 ||
                footer_legend_fits(&app, "About") != 0)
                rc = 1;
            if (app.item_count > page_size(&app)) {
                int page_n = page_size(&app);
                app.selected = 0;
                app.scroll = 0;
                side_action(&app, 1);
                if (app.selected != page_n || app.scroll != page_n) {
                    fprintf(stderr, "About page down landed on %d scroll %d, wanted %d\n",
                            app.selected, app.scroll, page_n);
                    rc = 1;
                }
                side_action(&app, -1);
                if (app.selected != 0 || app.scroll != 0) {
                    fprintf(stderr, "About page up landed on %d scroll %d\n",
                            app.selected, app.scroll);
                    rc = 1;
                }
            } else {
                fprintf(stderr, "About has %d rows, expected more than one page\n", app.item_count);
                rc = 1;
            }
        }
        go_back(&app);
        if (app.view != VIEW_SYSTEM || app.selected < 0 ||
            app.items[app.selected].kind != KIND_ABOUT) {
            fprintf(stderr, "B from About did not return to System About\n");
            rc = 1;
        }
        go_back(&app);
        if (app.view != VIEW_SETTINGS || app.selected < 0 ||
            app.items[app.selected].kind != KIND_SYSTEM_MENU) {
            fprintf(stderr, "B from System did not return to Settings System\n");
            rc = 1;
        }
        /* Ports pins PortMaster.sh, hides the PortMaster folder, and
           keeps Hide Ports last. ScummVM pins Scan first and Hide last.
           PICO-8 keeps Hide PICO-8 last. Hiding writes system.cfg and
           returns to Games. */
        {
            char cfg_path[576];
            int ports_index = -1;
            int scumm_index = -1;
            int pico_index = -1;
            int saw_folder = 0;
            if (!getenv("ONION_SYSTEM_CFG") || !getenv("ONION_SYSTEM_CFG")[0]) {
                snprintf(cfg_path, sizeof(cfg_path), "%s/system.cfg", app.state_dir);
                setenv("ONION_SYSTEM_CFG", cfg_path, 1);
            }
            hide_unhide_system("ports");
            hide_unhide_system("scummvm");
            hide_unhide_system("pico-8");
            for (i = 0; i < app.catalog.system_count; i++) {
                if (strcasecmp(app.catalog.systems[i].name, "ports") == 0)
                    ports_index = i;
                if (strcasecmp(app.catalog.systems[i].name, "scummvm") == 0)
                    scumm_index = i;
                if (hide_is_pico8(app.catalog.systems[i].name))
                    pico_index = i;
            }
            if (ports_index >= 0) {
                const System *ports = &app.catalog.systems[ports_index];
                char title[128];
                system_menu_title(ports, title, sizeof(title));
                open_directory(&app, ports, ports->path, title[0] ? title : ports->fullname);
                if (app.item_count < 2 || strcmp(app.items[0].label, "PortMaster") != 0) {
                    fprintf(stderr, "Ports did not pin PortMaster first\n");
                    rc = 1;
                }
                if (app.item_count < 1 ||
                    strcmp(app.items[0].icon_stem, "icon-portmaster") != 0) {
                    fprintf(stderr, "Ports did not put the ship wheel on PortMaster\n");
                    rc = 1;
                } else {
                    static const char *themes[] = {"default", "ink", "minimalist", "dot-matrix"};
                    char icon[576];
                    char theme_path[576];
                    int t;
                    for (t = 0; t < 4; t++) {
                        snprintf(theme_path, sizeof(theme_path), "%s/themes/%s",
                                 app.share_dir, themes[t]);
                        if (load_theme_dir(&app, theme_path) != 0) {
                            fprintf(stderr, "could not load theme %s for the PortMaster icon\n",
                                    themes[t]);
                            rc = 1;
                            continue;
                        }
                        icon_path_for_item(&app, &app.items[0], 0, icon, sizeof(icon));
                        if (!icon[0] || !strstr(icon, "icon-portmaster-n.png") ||
                            !strstr(icon, themes[t])) {
                            fprintf(stderr, "%s PortMaster idle icon is not icon-portmaster-n.png\n",
                                    themes[t]);
                            rc = 1;
                        }
                        icon_path_for_item(&app, &app.items[0], 1, icon, sizeof(icon));
                        if (!icon[0] || !strstr(icon, "icon-portmaster-f.png") ||
                            !strstr(icon, themes[t])) {
                            fprintf(stderr, "%s PortMaster focused icon is not icon-portmaster-f.png\n",
                                    themes[t]);
                            rc = 1;
                        }
                    }
                    snprintf(theme_path, sizeof(theme_path), "%s/themes/default", app.share_dir);
                    load_theme_dir(&app, theme_path);
                }
                if (app.item_count < 1 ||
                    app.items[app.item_count - 1].kind != KIND_HIDE_PORTS ||
                    strcmp(app.items[app.item_count - 1].label, "Hide Ports") != 0) {
                    fprintf(stderr, "Ports is missing Hide Ports at the bottom\n");
                    rc = 1;
                }
                for (i = 0; i < app.item_count; i++) {
                    if (strcmp(app.items[i].label, "PortMaster") == 0 &&
                        app.items[i].kind == KIND_GAME &&
                        app.items[i].game_index >= 0 &&
                        app.catalog.games[app.items[i].game_index].is_dir)
                        saw_folder = 1;
                    if (strcmp(app.items[i].label, "PortMaster") == 0 &&
                        app.items[i].kind != KIND_GAME)
                        saw_folder = 1;
                }
                if (saw_folder) {
                    fprintf(stderr, "Ports still lists the PortMaster folder\n");
                    rc = 1;
                }
                if (footer_legend_fits(&app, "Ports") != 0)
                    rc = 1;
                app.selected = app.item_count - 1;
                activate(&app);
                if (app.view != VIEW_SYSTEMS) {
                    fprintf(stderr, "Hide Ports did not return to Games\n");
                    rc = 1;
                }
                for (i = 0; i < app.item_count; i++) {
                    if (app.items[i].kind == KIND_SYSTEM &&
                        app.items[i].system_index == ports_index) {
                        fprintf(stderr, "hidden Ports is still on the Games grid\n");
                        rc = 1;
                    }
                }
                open_saved_list(&app, VIEW_RECENTS, &app.recents, "Recents");
                for (i = 0; i < app.item_count; i++) {
                    if (app.items[i].kind == KIND_GAME &&
                        hide_entry_hidden(app.recents.entries[app.items[i].game_index].system,
                                          app.recents.entries[app.items[i].game_index].rompath)) {
                        fprintf(stderr, "Recents still lists a hidden Ports game\n");
                        rc = 1;
                    }
                }
                open_saved_list(&app, VIEW_FAVORITES, &app.favorites, "Favorites");
                for (i = 0; i < app.item_count; i++) {
                    if (app.items[i].kind == KIND_GAME &&
                        hide_entry_hidden(app.favorites.entries[app.items[i].game_index].system,
                                          app.favorites.entries[app.items[i].game_index].rompath)) {
                        fprintf(stderr, "Favorites still lists a hidden Ports game\n");
                        rc = 1;
                    }
                }
            }
            if (scumm_index >= 0) {
                const System *scumm = &app.catalog.systems[scumm_index];
                char title[128];
                system_menu_title(scumm, title, sizeof(title));
                open_directory(&app, scumm, scumm->path, title[0] ? title : scumm->fullname);
                if (app.item_count < 2 ||
                    app.items[0].kind != KIND_SCAN_SCUMMVM ||
                    strcmp(app.items[0].label, "Scan ScummVM Games") != 0) {
                    fprintf(stderr, "ScummVM did not put Scan ScummVM Games first\n");
                    rc = 1;
                }
                if (app.items[app.item_count - 1].kind != KIND_HIDE_SCUMMVM ||
                    strcmp(app.items[app.item_count - 1].label, "Hide ScummVM") != 0) {
                    fprintf(stderr, "ScummVM is missing Hide ScummVM at the bottom\n");
                    rc = 1;
                }
                if (footer_legend_fits(&app, "ScummVM") != 0)
                    rc = 1;
                app.selected = app.item_count - 1;
                activate(&app);
                if (app.view != VIEW_SYSTEMS) {
                    fprintf(stderr, "Hide ScummVM did not return to Games\n");
                    rc = 1;
                }
            }
            if (pico_index >= 0) {
                const System *pico = &app.catalog.systems[pico_index];
                char title[128];
                system_menu_title(pico, title, sizeof(title));
                open_directory(&app, pico, pico->path, title[0] ? title : pico->fullname);
                if (app.item_count < 1 ||
                    app.items[app.item_count - 1].kind != KIND_HIDE_PICO8 ||
                    strcmp(app.items[app.item_count - 1].label, "Hide PICO-8") != 0) {
                    fprintf(stderr, "PICO-8 is missing Hide PICO-8 at the bottom\n");
                    rc = 1;
                }
                if (footer_legend_fits(&app, "PICO-8") != 0)
                    rc = 1;
                app.selected = app.item_count - 1;
                activate(&app);
                if (app.view != VIEW_SYSTEMS) {
                    fprintf(stderr, "Hide PICO-8 did not return to Games\n");
                    rc = 1;
                }
                for (i = 0; i < app.item_count; i++) {
                    if (app.items[i].kind == KIND_SYSTEM &&
                        app.items[i].system_index == pico_index) {
                        fprintf(stderr, "hidden PICO-8 is still on the Games grid\n");
                        rc = 1;
                    }
                }
            }
            open_system_menu(&app);
            if (!hide_any_hidden()) {
                if (ports_index >= 0 || scumm_index >= 0 || pico_index >= 0) {
                    fprintf(stderr, "hiding a system did not set a hide flag\n");
                    rc = 1;
                }
            } else {
                int hidden_at = -1;
                if (app.item_count < 3 ||
                    strcmp(app.items[0].label, "System Upgrade") != 0 ||
                    strcmp(app.items[1].label, "About") != 0 ||
                    strcmp(app.items[2].label, "Hidden Systems") != 0) {
                    fprintf(stderr, "System menu is missing Hidden Systems under About\n");
                    rc = 1;
                }
                select_label(&app, "Hidden Systems");
                hidden_at = app.selected;
                activate(&app);
                if (app.view != VIEW_HIDDEN) {
                    fprintf(stderr, "Hidden Systems did not open\n");
                    rc = 1;
                } else if (footer_legend_fits(&app, "Hidden Systems") != 0) {
                    rc = 1;
                }
                go_back(&app);
                if (app.view != VIEW_SYSTEM || app.selected != hidden_at ||
                    app.items[app.selected].kind != KIND_HIDDEN_SYSTEMS) {
                    fprintf(stderr, "B from Hidden Systems did not return to that row\n");
                    rc = 1;
                }
                activate(&app);
                while (app.view == VIEW_HIDDEN && app.item_count > 0 &&
                       app.items[0].kind == KIND_UNHIDE) {
                    app.selected = 0;
                    activate(&app);
                }
                if (hide_any_hidden()) {
                    fprintf(stderr, "unhiding left a system hidden\n");
                    rc = 1;
                }
                if (app.view != VIEW_SYSTEM || app.selected < 0 ||
                    app.items[app.selected].kind != KIND_ABOUT) {
                    fprintf(stderr, "unhiding the last system did not return to About\n");
                    rc = 1;
                }
                open_system_menu(&app);
                if (app.item_count != 2 || strcmp(app.items[0].label, "System Upgrade") != 0 ||
                    strcmp(app.items[1].label, "About") != 0) {
                    fprintf(stderr, "Hidden Systems stayed after every system was shown\n");
                    rc = 1;
                }
            }
            hide_unhide_system("ports");
            hide_unhide_system("scummvm");
            hide_unhide_system("pico-8");
        }
        open_settings(&app);
        app.selected = 0;
        app.scroll = 0;
        if (app.item_count > 7) {
            list_page(&app, 1);
            if (app.selected != 7 || app.scroll != 7) {
                fprintf(stderr, "settings page down landed on %d scroll %d\n", app.selected, app.scroll);
                rc = 1;
            }
        }
        select_label(&app, "Brightness");
        {
            int held = app.selected;
            side_action(&app, 1);
            if (app.selected != held) {
                fprintf(stderr, "brightness Left/Right paged the list to %d\n", app.selected);
                rc = 1;
            }
        }
        setenv("DEVICE_ANALOG_STICKS_LED_CONTROL", "true", 1);
        open_device(&app);
        rumble_at = -1;
        stick_at = -1;
        for (i = 0; i < app.item_count; i++) {
            if (strcmp(app.items[i].label, "Rumble") == 0)
                rumble_at = i;
            if (strcmp(app.items[i].label, "Stick LEDs") == 0)
                stick_at = i;
        }
        if (rumble_at < 0 || stick_at != rumble_at + 1) {
            fprintf(stderr, "Stick LEDs row is %d, Rumble is %d\n", stick_at, rumble_at);
            rc = 1;
        } else if (strcmp(app.items[stick_at].badge, "Medium") != 0) {
            fprintf(stderr, "Stick LEDs default badge is %s\n", app.items[stick_at].badge);
            rc = 1;
        } else {
            int held = stick_at;
            const char *want[] = {"Low", "Off", "Off", "Low", "Medium", "High", "High"};
            int signs[] = {-1, -1, -1, 1, 1, 1, 1};
            int step;
            app.selected = stick_at;
            for (step = 0; step < 7; step++) {
                side_action(&app, signs[step]);
                if (app.selected != held || strcmp(app.items[stick_at].badge, want[step]) != 0) {
                    fprintf(stderr, "Stick LEDs step %d badge %s selection %d\n",
                            step, app.items[stick_at].badge, app.selected);
                    rc = 1;
                    break;
                }
            }
        }
        unsetenv("DEVICE_ANALOG_STICKS_LED_CONTROL");

        open_clock(&app);
        app.selected = 0;
        app.scroll = 0;
        list_page(&app, 1);
        if (app.selected < 0 || app.selected >= app.item_count ||
            app.items[app.selected].kind == KIND_INFO || app.items[app.selected].disabled) {
            fprintf(stderr, "clock page down landed on an unselectable row %d\n", app.selected);
            rc = 1;
        }
        select_label(&app, "Time");
        app.auto_time = 0;
        refresh_clock_rows(&app);
        app.clock_field = 0;
        app.clock_edit = CLOCK_EDIT_TIME;
        if (draw_save(&app, dir, "clock-edit-time.ppm", &frame) != 0 ||
            expect_phrase(frame, app.font_small, "HH:MM", hint, 1) != 0 ||
            expect_phrase(frame, app.font_small, "Up/Down Change", hint, 1) != 0)
            rc = 1;
        app.clock_edit = CLOCK_EDIT_DATE;
        select_label(&app, "Date");
        if (draw_save(&app, dir, "clock-edit-date.ppm", &frame) != 0 ||
            expect_phrase(frame, app.font_small, "MM-DD-YYYY", hint, 1) != 0)
            rc = 1;
        app.clock_edit = 0;
        open_timezones(&app);
        if (draw_save(&app, dir, "clock-zones.ppm", &frame) != 0 ||
            expect_phrase(frame, app.font_small, "Page Up/Down", hint, 1) != 0)
            rc = 1;
        /* The last segment sits past the 460px search used for the left footer. */
        else if (!frame_shows_text_span(frame, app.font_small, "+1/-1", hint, frame ? frame->w : 640)) {
            fprintf(stderr, "footer missing \"+1/-1\"\n");
            rc = 1;
        }

        app.view = VIEW_GAMES;
        app.clock_edit = 0;
        app.item_count = 408;
        for (i = 0; i < 408; i++) {
            memset(&app.items[i], 0, sizeof(app.items[i]));
            app.items[i].kind = KIND_GAME;
            app.items[i].game_index = -1;
            snprintf(app.items[i].label, sizeof(app.items[i].label), "Zone %d", i + 1);
        }
        app.selected = 130;
        app.scroll = 126;
        if (draw_save(&app, dir, "page-counter.ppm", &frame) != 0)
            rc = 1;
        else if (!frame_shows_text_span(frame, app.font_small, "131/408", counter, frame ? frame->w : 640)) {
            fprintf(stderr, "page counter 131/408 was clipped or missing\n");
            rc = 1;
        }
    }

    if (check_list_art(&app, dir, &frame) != 0)
        rc = 1;
    if (check_recents(&app, dir, &frame) != 0)
        rc = 1;
    if (check_shared_chrome(&app, dir, &frame) != 0)
        rc = 1;
    if (check_theme_back(&app, dir, &frame) != 0)
        rc = 1;
    if (check_footers_all_themes(&app, dir, &frame) != 0)
        rc = 1;
    if (check_system_labels_fit(&app) != 0)
        rc = 1;

done:
    SDL_FreeSurface(frame);
    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return rc;
}

/* Unselected onion-list row 1. A leftover 2-letter glyph paints a 40 px
   box at x=16. After the fix that column is the page, not icon ink. */
static int check_no_list_glyph(App *app, const SDL_Surface *frame, const char *screen)
{
    int row_y;
    int box_y;
    int hits;
    SDL_Color ink = icon_ink(app);
    if (use_onion_text_list(app)) {
        row_y = ONION_LIST_TOP + ONION_LIST_ROW;
        box_y = row_y + (ONION_LIST_ROW - 40) / 2;
    } else {
        row_y = TOP_H + LIST_ROW;
        box_y = row_y + 4;
    }
    /* Labels start at x=28 when no icon is drawn. Stay left of that so
       anti-aliased letter edges are not counted as a glyph ring. */
    hits = count_near(frame, 16, box_y, 27, box_y + 40, ink, 28);
    if (hits > 8) {
        fprintf(stderr, "%s still draws a fallback glyph (%d icon pixels)\n", screen, hits);
        return -1;
    }
    return 0;
}

int ui_dump_lists(const char *dir)
{
    App app;
    SDL_Surface *frame = NULL;
    SDL_Color list_ink;
    SDL_Color hint_ink;
    int rc = 0;
    int i;
    int last_sel;
    static const char long_desc[] =
        "A long description has to wrap across several lines so the last "
        "visible line sits just above the footer rule. The old clip used "
        "the legend baseline, which let that rule cut through the words. "
        "This paragraph is long enough to fill the description band on a "
        "640 by 480 screen and still leave more lines below the fold. "
        "Scroll stays available, and the footer divider stays clear.";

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
    list_ink = color_of(app.theme.list_color, 0xF4, 0xEB, 0xDD);
    hint_ink = color_of(app.theme.hint_color, 0xD8, 0xBC, 0x7E);

    open_wifi(&app);
    if (draw_save(&app, dir, "wifi.ppm", &frame) != 0)
        rc = 1;
    else if (check_no_list_glyph(&app, frame, "wifi") != 0)
        rc = 1;
    else if (!frame_shows_text_band(frame, app.font, "Disable Wi-Fi", list_ink, 40, 420)) {
        fprintf(stderr, "wifi list is missing Disable Wi-Fi\n");
        rc = 1;
    }

    open_bluetooth(&app);
    if (draw_save(&app, dir, "bluetooth.ppm", &frame) != 0)
        rc = 1;
    else if (check_no_list_glyph(&app, frame, "bluetooth") != 0)
        rc = 1;

    open_services(&app);
    last_sel = skip_info(&app, app.item_count - 1, -1);
    app.selected = last_sel;
    ensure_visible(&app);
    if (app.item_count != 7) {
        fprintf(stderr, "services has %d rows, expected 7\n", app.item_count);
        rc = 1;
    }
    if (draw_save(&app, dir, "services.ppm", &frame) != 0)
        rc = 1;
    else if (check_no_list_glyph(&app, frame, "services") != 0)
        rc = 1;
    else if (!frame_shows_text_band(frame, app.font, "Root Password", hint_ink, 40, 420) &&
             !frame_shows_text_band(frame, app.font, "Root Password", list_ink, 40, 420)) {
        fprintf(stderr, "Root Password is not visible on Services\n");
        rc = 1;
    }

    rebuild_home(&app);
    for (i = 0; i < app.item_count; i++) {
        if (app.items[i].kind == KIND_GAMES) {
            app.selected = i;
            activate(&app);
            break;
        }
    }
    if (app.view == VIEW_SYSTEMS && app.item_count > 0) {
        app.selected = 0;
        activate(&app);
    }
    if (app.view != VIEW_GAMES || app.item_count < 1) {
        fprintf(stderr, "dump-lists could not open a game list\n");
        rc = 1;
    } else {
        app.selected = 0;
        open_info(&app);
        if (app.view != VIEW_INFO) {
            fprintf(stderr, "dump-lists could not open Game Info\n");
            rc = 1;
        } else {
            free(app.info_game.desc);
            app.info_game.desc = strdup(long_desc);
            app.info_scroll = 0;
            info_clear_lines(&app);
            if (draw_save(&app, dir, "info.ppm", &frame) != 0)
                rc = 1;
            else {
                int below = count_near(frame, 16, ONION_LIST_LIMIT - 8, SCREEN_W - 16,
                                       ONION_LIST_LIMIT, list_ink, 28);
                int above = count_near(frame, 16, 200, SCREEN_W - 16, ONION_LIST_LIMIT - 8,
                                       list_ink, 28);
                if (above < 40) {
                    fprintf(stderr, "info description ink is missing above the footer (%d)\n", above);
                    rc = 1;
                }
                if (below > 12) {
                    fprintf(stderr, "info description crosses the footer rule (%d pixels)\n", below);
                    rc = 1;
                }
            }
        }
    }

    SDL_FreeSurface(frame);
    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return rc;
}

int ui_dump_theme_creator(const char *dir)
{
    App app;
    int rc = 0;

    if (!dir || !dir[0])
        return 1;
    mkdir_p(dir);
    setenv("ONION_BATTERY", "80", 1);
    if (app_init(&app, 1) != 0)
        return 1;
    if (sdl_start(&app) != 0) {
        app_shutdown(&app);
        SDL_Quit();
        return 1;
    }
    open_fonts(&app);
    app.wifi_link_up = 1;

    open_theme_create(&app);
    if (draw_save(&app, dir, "creator-default.ppm", NULL) != 0)
        rc = 1;

    app.draft.bg_index = 0;
    theme_draft_refilter(&app.draft);
    if (draw_save(&app, dir, "creator-dark.ppm", NULL) != 0)
        rc = 1;

    /* Cycle Charcoal through to Paper, the same path as the Background row. */
    theme_draft_defaults(&app.draft, app.state_dir);
    while (app.draft.bg_index != 11)
        theme_draft_cycle_bg(&app.draft, 1);
    if (draw_save(&app, dir, "creator-paper.ppm", NULL) != 0)
        rc = 1;

    hex_edit_open(&app.hex, TC_HIGHLIGHT, (Rgb){0xF4, 0xEB, 0xDD});
    app.view = VIEW_HEX;
    if (draw_save(&app, dir, "creator-hex.ppm", NULL) != 0)
        rc = 1;

    app.view = VIEW_THEME_CREATE;
    app.draft.text_size = THEME_SIZE_LARGE;
    app.preview_screen = 2;
    if (draw_save(&app, dir, "creator-large-list.ppm", NULL) != 0)
        rc = 1;

    load_default_theme(&app);
    app.wifi_link_up = 1;
    app.theme.battery_visible = 1;
    app.theme.clock_visible = 1;
    app.theme.wifi_visible = 1;
    rebuild_home(&app);
    app.view = VIEW_HOME;
    if (draw_save(&app, dir, "home-wifi.ppm", NULL) != 0)
        rc = 1;

    keyboard_open(&app.keyboard, KEYBOARD_WIFI, "");
    keyboard_type(&app.keyboard, 'p');
    keyboard_type(&app.keyboard, 'a');
    keyboard_type(&app.keyboard, 's');
    keyboard_type(&app.keyboard, 's');
    str_copy(app.pending_id, sizeof(app.pending_id), "Cafe WiFi");
    app.view = VIEW_KEYPAD;
    if (draw_save(&app, dir, "keyboard-wifi.ppm", NULL) != 0)
        rc = 1;

    keyboard_open(&app.keyboard, KEYBOARD_NAME, "Custom 1");
    str_copy(app.pending_id, sizeof(app.pending_id), "Theme Name");
    app.view = VIEW_KEYPAD;
    if (draw_save(&app, dir, "keyboard-name.ppm", NULL) != 0)
        rc = 1;

    open_theme_create(&app);
    app.draft.font_index = 6; /* Fredoka */
    theme_draft_apply_theme(&app.draft, &app.theme);
    resolve_draft_fonts(&app, &app.theme);
    open_fonts(&app);
    if (draw_save(&app, dir, "creator-fredoka.ppm", NULL) != 0)
        rc = 1;

    app.draft.font_index = 7; /* Barlow Condensed */
    theme_draft_apply_theme(&app.draft, &app.theme);
    resolve_draft_fonts(&app, &app.theme);
    open_fonts(&app);
    if (draw_save(&app, dir, "creator-barlow.ppm", NULL) != 0)
        rc = 1;

    /* Keyboard badges with Fredoka, then Barlow Condensed, then IBM Plex Mono. */
    app.draft.font_index = 6;
    theme_draft_apply_theme(&app.draft, &app.theme);
    resolve_draft_fonts(&app, &app.theme);
    open_fonts(&app);
    keyboard_open(&app.keyboard, KEYBOARD_WIFI, "pass");
    str_copy(app.pending_id, sizeof(app.pending_id), "Cafe WiFi");
    app.view = VIEW_KEYPAD;
    if (draw_save(&app, dir, "keyboard-fredoka.ppm", NULL) != 0)
        rc = 1;

    app.draft.font_index = 7;
    theme_draft_apply_theme(&app.draft, &app.theme);
    resolve_draft_fonts(&app, &app.theme);
    open_fonts(&app);
    if (draw_save(&app, dir, "keyboard-barlow.ppm", NULL) != 0)
        rc = 1;

    app.draft.font_index = 3; /* IBM Plex Mono, the wide face */
    theme_draft_apply_theme(&app.draft, &app.theme);
    resolve_draft_fonts(&app, &app.theme);
    open_fonts(&app);
    if (draw_save(&app, dir, "keyboard-plex.ppm", NULL) != 0)
        rc = 1;

    load_default_theme(&app);
    app.theme.battery_visible = 0;
    app.theme.clock_visible = 0;
    app.theme.wifi_visible = 0;
    rebuild_home(&app);
    if (draw_save(&app, dir, "home-status-hidden.ppm", NULL) != 0)
        rc = 1;

    app_shutdown(&app);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return rc;
}
