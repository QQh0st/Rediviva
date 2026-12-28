/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ONION_ESLIST_H
#define ONION_ESLIST_H

#include <stddef.h>

/* One EmulationStation <game> entry.
   desc is heap text only when the caller asked for it. The game list keeps
   rating on Game and does not keep descriptions: a few thousand scraped
   paragraphs would sit in memory for a screen that never shows them.
   The info screen loads one desc, for the game that is open. */
typedef struct EsEntry {
    char rel[384];
    char name[192];
    char image[384];
    char developer[160];
    char publisher[160];
    char genre[128];
    char players[48];
    char releasedate[48];
    char *desc;
    float rating;
    int has_rating;
} EsEntry;

/* Steam-style words for an ES 0..1 rating. NULL when there is no rating. */
const char *eslist_rating_label(int has_rating, float rating);

/* YYYYMMDD or YYYYMMDDTHHMMSS. January 1 becomes the year alone.
   Returns 0 and clears dst when the text is not that form. */
int eslist_format_releasedate(const char *raw, char *dst, size_t dst_len);

/* Decode XML text (entities, numeric references, CDATA) into UTF-8.
   Returns the number of bytes written, not counting the NUL. */
size_t eslist_xml_decode(const char *src, char *dst, size_t dst_len);

/* Parse a gamelist document. directory resolves ./ media paths and checks
   that the file is on disk; NULL keeps the decoded image path as written.
   keep_desc allocates desc for every entry. desc_rel, when set, allocates
   desc only for the entry whose relative path matches it. */
int eslist_parse(const char *xml, const char *directory, int keep_desc, const char *desc_rel,
                 EsEntry **out_items, int *out_count);

void eslist_free(EsEntry *items, int count);

/* Relative path first (usa/Game.zip). The file name is used only when no
   relative path matched. Comparison is case-insensitive. */
const EsEntry *eslist_find(const EsEntry *items, int count, const char *rel);

/* Nearest directory at or above start that has gamelist.xml, else
   miyoogamelist.xml. Does not climb out of a directory named roms. */
int eslist_locate(const char *start_dir, char *dst, size_t dst_len);

/* Read that directory's list. Caller frees *out_items with eslist_free.
   Descriptions are not loaded. */
int eslist_load_dir(const char *directory, EsEntry **out_items, int *out_count);

/* Borrow the cached list for directory. Do not free *items. The pointer
   stays valid until the next load of a different list or eslist_cache_clear. */
int eslist_borrow_dir(const char *directory, const EsEntry **items, int *count);

/* Path of rompath relative to the directory that holds the gamelist.
   Falls back to the file name when rompath is not under list_dir. */
int eslist_rom_key(const char *list_dir, const char *rompath, char *rel, size_t rel_len);

/* Metadata for one ROM. Returns 1 when a gamelist entry matched.
   out->desc is allocated when the entry has a description. */
int eslist_read_game(const char *rompath, EsEntry *out);

/* 1 when this ROM's entry has a usable rating. */
int eslist_lookup_rating(const char *rompath, float *rating);

void eslist_cache_clear(void);

#endif
