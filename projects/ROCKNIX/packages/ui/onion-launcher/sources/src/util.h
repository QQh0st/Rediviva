#ifndef ONION_UTIL_H
#define ONION_UTIL_H

#include <stddef.h>

void str_copy(char *dst, size_t dst_len, const char *src);
void str_tolower_copy(char *dst, size_t dst_len, const char *src);
int str_ends_with_ci(const char *text, const char *suffix);
int grid_page_scroll(int selected, int scroll, int page, int cols);
char *read_file(const char *path, size_t *out_len);
int file_exists(const char *path);
int dir_exists(const char *path);

#endif
