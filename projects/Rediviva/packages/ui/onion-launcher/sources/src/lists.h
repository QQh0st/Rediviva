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
    /* rating_known is 1 when the line has a rating field, including the
       no-rating value. Favorites write that field so the next open does
       not read gamelist.xml. Recents leave it 0 and the field is omitted. */
    int rating_known;
    int has_rating;
    float rating;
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

/* Store a rating on a favorite. A missing, empty, or out-of-range value
   is the no-rating value: the field is present and has_rating is 0. */
void list_entry_set_rating(ListEntry *entry, int has_rating, float rating);

/* Fill lines that have no rating field yet, including no rating, and
   save when any line was filled. Returns how many were filled, or -1
   when the save failed. A line that already has the field is not looked up. */
int gamelist_fill_ratings(GameList *list);

/* Alphabetical by the displayed title, across the whole list, ignoring
   case. Titles that compare equal keep their order. */
void gamelist_sort_by_title(GameList *list);

/* Index of rompath, or -1. */
int gamelist_find_rom(const GameList *list, const char *rompath);

#endif
