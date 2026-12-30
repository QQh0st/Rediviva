#ifndef ONION_CATALOG_H
#define ONION_CATALOG_H

#include <stddef.h>

#define CATALOG_MAX_SYSTEMS 160
#define CATALOG_MAX_GAMES 8192

typedef struct System {
    char name[64];
    char fullname[128];
    char path[384];
    char extensions[256];
    char command[512];
    char theme[64];
    char emulator[64];
    char core[64];
} System;

typedef struct Game {
    char name[192];
    char path[384];
    char image[384];
    char command[768];
    char system[64];
    int is_dir;
    /* ES rating is 0..1. has_rating is 0 when the tag is missing, empty,
       or not a number in that range. The description is not stored here. */
    int has_rating;
    float rating;
} Game;

typedef struct Catalog {
    System systems[CATALOG_MAX_SYSTEMS];
    int system_count;
    Game *games;
    int game_count;
    int game_cap;
} Catalog;

void catalog_init(Catalog *catalog);
void catalog_free(Catalog *catalog);

/* rom_prefix replaces a leading /storage/roms so tests can point at a fixture. */
int catalog_load(Catalog *catalog, const char *es_systems_path, const char *rom_prefix);

int catalog_scan(Catalog *catalog, const System *system, const char *directory);

/* Drop cached directory scans. The next catalog_scan reads the folder again. */
void catalog_scan_cache_clear(void);

int catalog_build_command(const System *system, const char *rom_path, char *dst, size_t dst_len);

/* Tools are wrapped as `foot` or `run`. Those open a terminal, and foot
   throws the program away when LANG is not UTF-8. A single script path
   behind that wrapper is returned for a direct exec. Other commands stay
   shell commands and this returns 0. */
int catalog_direct_launch(const char *command, char *dst, size_t dst_len);

const System *catalog_find_system(const Catalog *catalog, const char *name);
const System *catalog_system_for_path(const Catalog *catalog, const char *path);

/* Map a Rediviva theme/system id onto an Onion icons/<name>.png stem. */
void catalog_onion_icon(const char *theme_or_name, char *dst, size_t dst_len);

/* Short console name drawn under that icon. Unknown stems keep fallback. */
void catalog_onion_label(const char *stem, const char *fallback, char *dst, size_t dst_len);

/* Short name for a system. The real system name is checked first so two
   systems that share an icon, such as WonderSwan and WonderSwan Color,
   still get distinct labels. XML entities in the fallback are decoded. */
void catalog_system_label(const System *system, char *dst, size_t dst_len);

/* Decode XML entities such as &amp; into plain text. */
void catalog_xml_decode(const char *src, char *dst, size_t dst_len);

/* 1 when this is a ROM-hack folder such as gbh or snesh. The folder is
   left on disk. Games, Recents, and Favorites skip it. */
int catalog_is_hack_system(const System *system);

/* 1 when a rom path sits under a hack folder on either card. */
int catalog_path_is_hack(const char *rompath);

/* 1 when the configured emulator or core is present. A missing libretro
   .so or standalone start script hides the system. Folders stay. */
int catalog_emulator_present(const System *system);

/* 1 when the folder holds a matching game file, including files inside
   subfolders. An empty subdirectory does not count. images, Imgs, and
   media are skipped. */
int catalog_folder_has_games(const char *directory, const char *extensions);

/* 1 when Games should treat the system as having content. ScummVM stays
   listed when its folder exists. iDtech counts game files under
   roms/idtech, not only scripts under /storage/.config/idtech. */
int catalog_system_has_content(const System *system, const char *rom_prefix);

/* Settings tool scripts, lowest rank first. Unknown names sort after these. */
int catalog_tool_order(const char *label);

/* Icon stem for a tool script. Callers draw it at the settings-row size. */
void catalog_tool_icon(const char *label, char *dst, size_t dst_len);

/* Onion's lists show the name without a trailing rom extension. */
void catalog_display_name(const char *name, char *dst, size_t dst_len);

/* Box art for this rom's own directory. gamelist.xml <image>, then
   <thumbnail>, then images/ and Imgs/. A relative ./ path is rooted at
   that directory. Nothing after that: no other system, no scraper. */
void catalog_find_image(const char *rompath, char *dst, size_t dst_len);

/* Newest save-state screenshot in dir for this rom.
   The rom stem is the basename without its extension. A match is exactly
   <stem>.state.auto.png, <stem>.state.png, or <stem>.<digits>.state.png.
   <stem>.<digits>.png is not a screenshot. Returns 1 when dst is set. */
int catalog_find_savestate(const char *dir, const char *rompath, char *dst, size_t dst_len);

/* Picture for a Recents tile. Save-state screenshot, then imgpath when that
   file exists, then catalog_find_image. dst is empty when nothing is on
   disk; the caller draws a placeholder. */
void catalog_recent_picture(const char *state_dir, const char *rompath, const char *imgpath,
                            char *dst, size_t dst_len);

int catalog_extension_matches(const char *extensions, const char *filename);

#endif
