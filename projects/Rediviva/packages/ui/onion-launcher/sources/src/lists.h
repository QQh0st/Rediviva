#ifndef ONION_LISTS_H
#define ONION_LISTS_H

#include "catalog.h"

#include <stddef.h>

#define LIST_MAX_ENTRIES 50

typedef struct ListEntry {
    char label[192];
    char launch[256];
    char rompath[384];
    char imgpath[384];
    char command[768];
    char system[64];
    int type;
} ListEntry;

typedef struct GameList {
    ListEntry entries[LIST_MAX_ENTRIES];
    int count;
    char path[512];
} GameList;

void gamelist_init(GameList *list, const char *path);
int gamelist_load(GameList *list);
int gamelist_save(const GameList *list);

/* Most recent first. A second push of the same rompath moves it to the front. */
int gamelist_push_front(GameList *list, const ListEntry *entry);
int gamelist_remove_rom(GameList *list, const char *rompath);
int gamelist_contains(const GameList *list, const char *rompath);
int gamelist_toggle(GameList *list, const ListEntry *entry);

void list_entry_from_game(ListEntry *entry, const Game *game);
int list_entry_command(const ListEntry *entry, const Catalog *catalog, char *dst, size_t dst_len);

#endif
