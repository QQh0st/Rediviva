#include "lists.h"

#include "eslist.h"
#include "json.h"
#include "util.h"

#include <strings.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gamelist_init(GameList *list, const char *path)
{
    memset(list, 0, sizeof(*list));
    str_copy(list->path, sizeof(list->path), path ? path : "");
}

static void entry_from_json(ListEntry *entry, const Json *object)
{
    const char *label = json_as_string(json_object_get(object, "label"));
    const char *launch = json_as_string(json_object_get(object, "launch"));
    const char *rompath = json_as_string(json_object_get(object, "rompath"));
    const char *imgpath = json_as_string(json_object_get(object, "imgpath"));
    const char *command = json_as_string(json_object_get(object, "command"));
    const char *system = json_as_string(json_object_get(object, "system"));
    const Json *rating = json_object_get(object, "rating");
    memset(entry, 0, sizeof(*entry));
    entry->type = json_as_int(json_object_get(object, "type"), 5);
    if (label)
        str_copy(entry->label, sizeof(entry->label), label);
    if (launch)
        str_copy(entry->launch, sizeof(entry->launch), launch);
    if (rompath)
        str_copy(entry->rompath, sizeof(entry->rompath), rompath);
    if (imgpath)
        str_copy(entry->imgpath, sizeof(entry->imgpath), imgpath);
    if (command)
        str_copy(entry->command, sizeof(entry->command), command);
    if (system)
        str_copy(entry->system, sizeof(entry->system), system);
    /* Absent means an older line. null, or any other non-rating, is the
       stored no-rating value and is not looked up again. */
    if (rating) {
        entry->rating_known = 1;
        if (rating->type == JSON_NUMBER && rating->num >= 0.0 && rating->num <= 1.0 &&
            rating->num == rating->num) {
            entry->has_rating = 1;
            entry->rating = (float)rating->num;
        }
    }

    /* Onion stores "launch.sh:/full/rom" in rompath when the launch path is joined. */
    if (!entry->launch[0]) {
        char *colon = strchr(entry->rompath, ':');
        if (colon && colon != entry->rompath) {
            size_t launch_len = (size_t)(colon - entry->rompath);
            if (launch_len < sizeof(entry->launch)) {
                memcpy(entry->launch, entry->rompath, launch_len);
                entry->launch[launch_len] = '\0';
                memmove(entry->rompath, colon + 1, strlen(colon + 1) + 1);
            }
        }
    }
    if (!entry->label[0]) {
        const char *slash = strrchr(entry->rompath, '/');
        str_copy(entry->label, sizeof(entry->label), slash ? slash + 1 : entry->rompath);
    }
}

int gamelist_load(GameList *list)
{
    char *text;
    char *cursor;
    list->count = 0;
    if (!list->path[0] || !file_exists(list->path))
        return 0;
    text = read_file(list->path, NULL);
    if (!text)
        return -1;
    cursor = text;
    while (*cursor && list->count < LIST_MAX_ENTRIES) {
        char *newline = strchr(cursor, '\n');
        Json *object;
        if (newline)
            *newline = '\0';
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r')
            cursor++;
        if (*cursor && *cursor != '#') {
            object = json_parse(cursor);
            if (object && object->type == JSON_OBJECT) {
                ListEntry *entry = &list->entries[list->count];
                entry_from_json(entry, object);
                if (entry->rompath[0] && file_exists(entry->rompath))
                    list->count++;
            }
            json_free(object);
        }
        if (!newline)
            break;
        cursor = newline + 1;
    }
    free(text);
    return list->count;
}

int gamelist_save(const GameList *list)
{
    FILE *file;
    int i;
    if (!list->path[0])
        return -1;
    file = fopen(list->path, "w");
    if (!file)
        return -1;
    for (i = 0; i < list->count; i++) {
        const ListEntry *entry = &list->entries[i];
        char label[384], launch[512], rompath[768], imgpath[768], command[1600], system[128];
        char rating_suffix[48];
        if (json_escape(label, sizeof(label), entry->label) != 0 ||
            json_escape(launch, sizeof(launch), entry->launch) != 0 ||
            json_escape(rompath, sizeof(rompath), entry->rompath) != 0 ||
            json_escape(imgpath, sizeof(imgpath), entry->imgpath) != 0 ||
            json_escape(command, sizeof(command), entry->command) != 0 ||
            json_escape(system, sizeof(system), entry->system) != 0) {
            fclose(file);
            return -1;
        }
        /* Recents have no rating field. Favorites append one: a 0..1
           number, or null when the gamelist had no usable rating. */
        rating_suffix[0] = '\0';
        if (entry->rating_known) {
            if (entry->has_rating)
                snprintf(rating_suffix, sizeof(rating_suffix), ",\"rating\":%.4f", entry->rating);
            else
                snprintf(rating_suffix, sizeof(rating_suffix), ",\"rating\":null");
        }
        fprintf(file,
                "{\"label\":\"%s\",\"launch\":\"%s\",\"type\":%d,\"imgpath\":\"%s\",\"rompath\":\"%s\",\"system\":\"%s\",\"command\":\"%s\"%s}\n",
                label, launch, entry->type ? entry->type : 5, imgpath, rompath, system, command, rating_suffix);
    }
    fclose(file);
    return 0;
}

int gamelist_contains(const GameList *list, const char *rompath)
{
    int i;
    if (!rompath)
        return 0;
    for (i = 0; i < list->count; i++) {
        if (strcmp(list->entries[i].rompath, rompath) == 0)
            return 1;
    }
    return 0;
}

int gamelist_remove_rom(GameList *list, const char *rompath)
{
    int i;
    for (i = 0; i < list->count; i++) {
        if (strcmp(list->entries[i].rompath, rompath) == 0) {
            memmove(&list->entries[i], &list->entries[i + 1],
                    (size_t)(list->count - i - 1) * sizeof(ListEntry));
            list->count--;
            return 1;
        }
    }
    return 0;
}

int gamelist_push_front(GameList *list, const ListEntry *entry)
{
    int i;
    if (!entry || !entry->rompath[0])
        return -1;
    gamelist_remove_rom(list, entry->rompath);
    if (list->count >= LIST_MAX_ENTRIES)
        list->count = LIST_MAX_ENTRIES - 1;
    for (i = list->count; i > 0; i--)
        list->entries[i] = list->entries[i - 1];
    list->entries[0] = *entry;
    if (!list->entries[0].type)
        list->entries[0].type = 5;
    list->count++;
    return 0;
}

int gamelist_toggle(GameList *list, const ListEntry *entry)
{
    if (!entry)
        return -1;
    if (gamelist_contains(list, entry->rompath))
        gamelist_remove_rom(list, entry->rompath);
    else
        gamelist_push_front(list, entry);
    return gamelist_contains(list, entry->rompath);
}

void list_entry_from_game(ListEntry *entry, const Game *game)
{
    memset(entry, 0, sizeof(*entry));
    if (!game)
        return;
    str_copy(entry->label, sizeof(entry->label), game->name);
    str_copy(entry->rompath, sizeof(entry->rompath), game->path);
    str_copy(entry->imgpath, sizeof(entry->imgpath), game->image);
    str_copy(entry->command, sizeof(entry->command), game->command);
    str_copy(entry->system, sizeof(entry->system), game->system);
    str_copy(entry->launch, sizeof(entry->launch), "/usr/bin/runemu.sh");
    entry->type = 5;
}

void list_entry_set_rating(ListEntry *entry, int has_rating, float rating)
{
    if (!entry)
        return;
    entry->rating_known = 1;
    if (has_rating && rating >= 0.0f && rating <= 1.0f && rating == rating) {
        entry->has_rating = 1;
        entry->rating = rating;
        return;
    }
    entry->has_rating = 0;
    entry->rating = 0;
}

int gamelist_fill_ratings(GameList *list)
{
    int i;
    int filled = 0;
    if (!list)
        return 0;
    for (i = 0; i < list->count; i++) {
        ListEntry *entry = &list->entries[i];
        float rating = 0;
        int has;
        if (entry->rating_known)
            continue;
        has = eslist_lookup_rating(entry->rompath, &rating);
        list_entry_set_rating(entry, has, rating);
        filled++;
    }
    if (filled == 0)
        return 0;
    if (gamelist_save(list) != 0)
        return -1;
    return filled;
}

static int title_order(const ListEntry *a, const ListEntry *b)
{
    char left[192];
    char right[192];
    catalog_display_name(a->label, left, sizeof(left));
    catalog_display_name(b->label, right, sizeof(right));
    return strcasecmp(left, right);
}

void gamelist_sort_by_title(GameList *list)
{
    int i;
    if (!list)
        return;
    /* Insertion sort. n is at most LIST_MAX_ENTRIES, and a title that
       compares equal stays where it was. */
    for (i = 1; i < list->count; i++) {
        ListEntry key = list->entries[i];
        int j = i;
        while (j > 0 && title_order(&list->entries[j - 1], &key) > 0) {
            list->entries[j] = list->entries[j - 1];
            j--;
        }
        list->entries[j] = key;
    }
}

int gamelist_find_rom(const GameList *list, const char *rompath)
{
    int i;
    if (!list || !rompath)
        return -1;
    for (i = 0; i < list->count; i++) {
        if (strcmp(list->entries[i].rompath, rompath) == 0)
            return i;
    }
    return -1;
}

int list_entry_command(const ListEntry *entry, const Catalog *catalog, char *dst, size_t dst_len)
{
    const System *system;
    if (!entry || !dst)
        return -1;
    if (entry->command[0]) {
        str_copy(dst, dst_len, entry->command);
        return 0;
    }
    system = NULL;
    if (catalog && entry->system[0])
        system = catalog_find_system(catalog, entry->system);
    if (!system && catalog)
        system = catalog_system_for_path(catalog, entry->rompath);
    if (!system)
        return -1;
    return catalog_build_command(system, entry->rompath, dst, dst_len);
}
