#ifndef ONION_UTIL_H
#define ONION_UTIL_H

#include <stddef.h>
#include <sys/types.h>
#include <time.h>

/* mtime and size of one regular file. A picture cache keeps this so it
   can reload that file when the bytes change without dropping the rest. */
typedef struct FileStamp {
    time_t sec;
    long nsec;
    off_t size;
} FileStamp;

void str_copy(char *dst, size_t dst_len, const char *src);
void str_tolower_copy(char *dst, size_t dst_len, const char *src);
int str_ends_with_ci(const char *text, const char *suffix);
int grid_page_scroll(int selected, int scroll, int page, int cols);

/* Title and footer placement for every screen. The title is left-aligned
   and centered on the bar at y=30. A wide string is limited to max_w.
   The footer legend and the page counter share one top. */
typedef struct OnionRect {
    int x;
    int y;
    int w;
    int h;
} OnionRect;

OnionRect onion_title_rect(int text_w, int text_h, int max_w);
int onion_footer_top(int screen_h);

/* Recents shows two tiles. page is 1-based. count 0 leaves page, pages, and
   scroll at 0, and the screen draws no page number. scroll is the first
   index on the page that holds selected. The right slot is empty when
   scroll + 1 is past the last game. */
void recents_page(int count, int selected, int *scroll, int *page, int *pages);

/* Move a text list by one visible page.
   direction > 0 pages down, < 0 pages up. The selection and the scroll
   offset move together so the cursor stays on the same on-screen row.
   A list that fits on one page keeps scroll at 0: page down lands on the
   last item, page up on the first. Past the end, the selection lands on
   the last item (the window only moves if that item was hidden). Past the
   start, the selection lands on the first item and scroll is 0.
   skippable may be NULL. A non-zero return means that row cannot be
   selected; the landing spot then walks in the travel direction, then
   back. Grids do not use this. */
void list_page_move(int *selected, int *scroll, int count, int page, int direction,
                    int (*skippable)(int index, void *user), void *user);

/* After the selected row is on screen, slide further when that row is the
   last selectable one and later rows cannot be chosen. Services uses this
   so Root Password, a trailing info row, is visible on a 6-row page. */
void list_reveal_trailing(int selected, int *scroll, int count, int page,
                          int (*skippable)(int index, void *user), void *user);
char *read_file(const char *path, size_t *out_len);
int file_exists(const char *path);
int dir_exists(const char *path);

/* 1 when path is a regular file and *out is filled. */
int path_stamp(const char *path, FileStamp *out);
int path_stamp_equal(const FileStamp *a, const FileStamp *b);

/* Write /proc/uptime once, after the first interactive launcher frame.
   Path is REDIVIVA_UI_READY_PATH, or /run/rediviva-ui-ready. Failures
   are ignored so host tests stay safe when /run is not writable. */
void note_ui_ready(void);

#endif
