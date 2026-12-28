/* SPDX-License-Identifier: GPL-2.0-only */
#include "eslist.h"

#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* No libxml2. gamelist.xml is a flat list of <game> elements, and the image
   already links SDL. A second XML library would be weight for a format this
   reader can walk in one pass. */

static const char *bounded(const char *start, const char *end, const char *needle)
{
    size_t n;
    const char *p;
    if (!start || !end || !needle || start >= end)
        return NULL;
    n = strlen(needle);
    if (n == 0)
        return NULL;
    for (p = start; p + n <= end; p++) {
        if (memcmp(p, needle, n) == 0)
            return p;
    }
    return NULL;
}

static int utf8_put(unsigned long cp, char *dst, size_t dst_len)
{
    if (cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL))
        return -1;
    if (cp < 0x80UL) {
        if (dst_len < 1)
            return -1;
        dst[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800UL) {
        if (dst_len < 2)
            return -1;
        dst[0] = (char)(0xC0 | (cp >> 6));
        dst[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000UL) {
        if (dst_len < 3)
            return -1;
        dst[0] = (char)(0xE0 | (cp >> 12));
        dst[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        dst[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (dst_len < 4)
        return -1;
    dst[0] = (char)(0xF0 | (cp >> 18));
    dst[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    dst[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    dst[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static int entity_bytes(const char *src, char *dst, size_t dst_len, size_t *used)
{
    const char *semi;
    unsigned long cp;
    char *end;
    int n;
    if (src[0] != '&')
        return 0;
    semi = strchr(src, ';');
    if (!semi || semi - src > 12)
        return 0;
    if (strncmp(src, "&amp;", 5) == 0) {
        if (dst_len < 1)
            return -1;
        dst[0] = '&';
        *used = 5;
        return 1;
    }
    if (strncmp(src, "&lt;", 4) == 0) {
        if (dst_len < 1)
            return -1;
        dst[0] = '<';
        *used = 4;
        return 1;
    }
    if (strncmp(src, "&gt;", 4) == 0) {
        if (dst_len < 1)
            return -1;
        dst[0] = '>';
        *used = 4;
        return 1;
    }
    if (strncmp(src, "&quot;", 6) == 0) {
        if (dst_len < 1)
            return -1;
        dst[0] = '"';
        *used = 6;
        return 1;
    }
    if (strncmp(src, "&apos;", 6) == 0) {
        if (dst_len < 1)
            return -1;
        dst[0] = '\'';
        *used = 6;
        return 1;
    }
    if (src[1] != '#')
        return 0;
    if (src[2] == 'x' || src[2] == 'X') {
        if (!isxdigit((unsigned char)src[3]))
            return 0;
        cp = strtoul(src + 3, &end, 16);
    } else {
        if (!isdigit((unsigned char)src[2]))
            return 0;
        cp = strtoul(src + 2, &end, 10);
    }
    if (end != semi)
        return 0;
    *used = (size_t)(semi - src) + 1;
    /* A NUL would cut the C string off. Invalid code points are skipped. */
    if (cp == 0 || cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL))
        return 0;
    n = utf8_put(cp, dst, dst_len);
    if (n < 0)
        return -1;
    return n;
}

size_t eslist_xml_decode(const char *src, char *dst, size_t dst_len)
{
    size_t o = 0;
    if (!dst || dst_len == 0)
        return 0;
    dst[0] = '\0';
    if (!src)
        return 0;
    while (*src && o + 1 < dst_len) {
        if (strncmp(src, "<![CDATA[", 9) == 0) {
            const char *end = strstr(src + 9, "]]>");
            const char *p;
            if (!end)
                break;
            for (p = src + 9; p < end && o + 1 < dst_len; p++)
                dst[o++] = *p;
            src = end + 3;
            continue;
        }
        if (*src == '&') {
            char tmp[4];
            size_t used = 0;
            int n = entity_bytes(src, tmp, sizeof(tmp), &used);
            if (n == 0 && used > 0) {
                src += used;
                continue;
            }
            if (n > 0 && o + (size_t)n < dst_len) {
                memcpy(dst + o, tmp, (size_t)n);
                o += (size_t)n;
                src += used;
                continue;
            }
            if (n < 0)
                break;
        }
        dst[o++] = *src++;
    }
    dst[o] = '\0';
    return o;
}

static void trim_ends(char *text)
{
    char *start;
    size_t n;
    char *w;
    if (!text)
        return;
    start = text;
    while (*start && isspace((unsigned char)*start))
        start++;
    if (start != text)
        memmove(text, start, strlen(start) + 1);
    n = strlen(text);
    while (n > 0 && isspace((unsigned char)text[n - 1]))
        n--;
    text[n] = '\0';
    /* Scrapers use CRLF. The info screen wraps on '\n'. */
    w = text;
    for (start = text; *start; start++) {
        if (*start == '\r') {
            if (start[1] == '\n')
                start++;
            *w++ = '\n';
        } else {
            *w++ = *start;
        }
    }
    *w = '\0';
}

static int tag_boundary(char c)
{
    return c == '>' || c == '/' || isspace((unsigned char)c);
}

/* Inner text of <tag> or <tag attr="...">. Empty and self-closing tags
   write an empty string and return 1. A missing tag returns 0. */
static int tag_inner(const char *block, const char *end, const char *tag, const char **inner,
                     const char **inner_end)
{
    size_t tag_len = strlen(tag);
    const char *p = block;
    char close[72];
    snprintf(close, sizeof(close), "</%s>", tag);
    while (p < end) {
        const char *lt = bounded(p, end, "<");
        const char *gt;
        char next;
        if (!lt)
            return 0;
        if ((size_t)(end - (lt + 1)) >= tag_len && memcmp(lt + 1, tag, tag_len) == 0) {
            next = (lt + 1 + tag_len < end) ? lt[1 + tag_len] : '\0';
            if (tag_boundary(next)) {
                gt = memchr(lt, '>', (size_t)(end - lt));
                if (!gt)
                    return 0;
                if (gt > lt && gt[-1] == '/') {
                    *inner = gt;
                    *inner_end = gt;
                    return 1;
                }
                *inner = gt + 1;
                *inner_end = bounded(*inner, end, close);
                return *inner_end != NULL;
            }
        }
        p = lt + 1;
    }
    return 0;
}

static int tag_copy(const char *block, const char *end, const char *tag, char *dst, size_t dst_len)
{
    const char *inner;
    const char *inner_end;
    char *raw;
    size_t n;
    if (!dst || dst_len == 0)
        return 0;
    dst[0] = '\0';
    if (!tag_inner(block, end, tag, &inner, &inner_end))
        return 0;
    n = (size_t)(inner_end - inner);
    raw = malloc(n + 1);
    if (!raw)
        return 0;
    memcpy(raw, inner, n);
    raw[n] = '\0';
    eslist_xml_decode(raw, dst, dst_len);
    free(raw);
    trim_ends(dst);
    return 1;
}

static char *tag_dup(const char *block, const char *end, const char *tag)
{
    const char *inner;
    const char *inner_end;
    char *raw;
    char *decoded;
    size_t n;
    size_t cap;
    if (!tag_inner(block, end, tag, &inner, &inner_end))
        return NULL;
    n = (size_t)(inner_end - inner);
    raw = malloc(n + 1);
    if (!raw)
        return NULL;
    memcpy(raw, inner, n);
    raw[n] = '\0';
    /* Decoded text is never longer than the source except numeric
       references, which are at most 4 bytes for a short entity. A 16 KiB
       cap keeps one scraped paragraph and drops the rest. */
    cap = n + 8;
    if (cap < 64)
        cap = 64;
    if (cap > 16384)
        cap = 16384;
    decoded = malloc(cap);
    if (!decoded) {
        free(raw);
        return NULL;
    }
    eslist_xml_decode(raw, decoded, cap);
    free(raw);
    trim_ends(decoded);
    if (!decoded[0]) {
        free(decoded);
        return NULL;
    }
    return decoded;
}

static void normalize_rel(char *dst, size_t dst_len, const char *raw)
{
    char tmp[384];
    size_t i = 0;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!raw)
        return;
    while (raw[0] == '.' && raw[1] == '/')
        raw += 2;
    while (*raw == '/' || *raw == '\\')
        raw++;
    for (; *raw && i + 1 < sizeof(tmp); raw++) {
        char c = *raw == '\\' ? '/' : *raw;
        if (c == '/' && i > 0 && tmp[i - 1] == '/')
            continue;
        tmp[i++] = c;
    }
    tmp[i] = '\0';
    while (i > 0 && tmp[i - 1] == '/') {
        i--;
        tmp[i] = '\0';
    }
    str_copy(dst, dst_len, tmp);
}

static int parse_rating(const char *text, float *out)
{
    char *end;
    float value;
    if (!text)
        return 0;
    while (*text && isspace((unsigned char)*text))
        text++;
    if (!*text)
        return 0;
    value = strtof(text, &end);
    if (end == text)
        return 0;
    while (*end && isspace((unsigned char)*end))
        end++;
    if (*end)
        return 0;
    if (value != value)
        return 0;
    if (value < 0.0f || value > 1.0f)
        return 0;
    *out = value;
    return 1;
}

static int leap_year(int year)
{
    if (year % 400 == 0)
        return 1;
    if (year % 100 == 0)
        return 0;
    return year % 4 == 0;
}

int eslist_format_releasedate(const char *raw, char *dst, size_t dst_len)
{
    static const char *months[] = {
        "January", "February", "March", "April", "May", "June",
        "July", "August", "September", "October", "November", "December"
    };
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int year, month, day, dim;
    size_t n;
    int i;
    if (!dst || dst_len == 0)
        return 0;
    dst[0] = '\0';
    if (!raw)
        return 0;
    while (*raw && isspace((unsigned char)*raw))
        raw++;
    n = strlen(raw);
    while (n > 0 && isspace((unsigned char)raw[n - 1]))
        n--;
    if (n != 8 && n != 15)
        return 0;
    for (i = 0; i < 8; i++) {
        if (!isdigit((unsigned char)raw[i]))
            return 0;
    }
    if (n == 15) {
        if (raw[8] != 'T')
            return 0;
        for (i = 9; i < 15; i++) {
            if (!isdigit((unsigned char)raw[i]))
                return 0;
        }
    }
    year = (raw[0] - '0') * 1000 + (raw[1] - '0') * 100 + (raw[2] - '0') * 10 + (raw[3] - '0');
    month = (raw[4] - '0') * 10 + (raw[5] - '0');
    day = (raw[6] - '0') * 10 + (raw[7] - '0');
    if (month < 1 || month > 12 || day < 1)
        return 0;
    dim = days[month - 1];
    if (month == 2 && leap_year(year))
        dim = 29;
    if (day > dim)
        return 0;
    if (month == 1 && day == 1)
        snprintf(dst, dst_len, "%d", year);
    else
        snprintf(dst, dst_len, "%s %d, %d", months[month - 1], day, year);
    return dst[0] != '\0';
}

const char *eslist_rating_label(int has_rating, float rating)
{
    if (!has_rating)
        return NULL;
    if (rating >= 0.85f)
        return "Very Positive";
    if (rating >= 0.80f)
        return "Positive";
    if (rating >= 0.70f)
        return "Mostly Positive";
    if (rating >= 0.40f)
        return "Mixed";
    if (rating >= 0.20f)
        return "Mostly Negative";
    return "Negative";
}

static void join_path(char *dst, size_t dst_len, const char *dir, const char *name)
{
    size_t len = strlen(dir);
    if (len > 0 && dir[len - 1] == '/')
        snprintf(dst, dst_len, "%s%s", dir, name);
    else
        snprintf(dst, dst_len, "%s/%s", dir, name);
}

static void resolve_media(char *dst, size_t dst_len, const char *directory, const char *raw)
{
    const char *rel = raw;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!raw || !raw[0])
        return;
    if (!directory || !directory[0] || raw[0] == '/') {
        str_copy(dst, dst_len, raw);
        return;
    }
    while (rel[0] == '.' && rel[1] == '/')
        rel += 2;
    join_path(dst, dst_len, directory, rel);
}

static void choose_image(EsEntry *entry, const char *directory, const char *image, const char *thumb)
{
    char resolved[384];
    entry->image[0] = '\0';
    if (directory && directory[0]) {
        resolve_media(resolved, sizeof(resolved), directory, image);
        if (!resolved[0] || !file_exists(resolved))
            resolve_media(resolved, sizeof(resolved), directory, thumb);
        if (resolved[0] && file_exists(resolved))
            str_copy(entry->image, sizeof(entry->image), resolved);
        return;
    }
    if (image && image[0])
        str_copy(entry->image, sizeof(entry->image), image);
    else if (thumb && thumb[0])
        str_copy(entry->image, sizeof(entry->image), thumb);
}

static const char *skip_noise(const char *p, const char *end)
{
    while (p < end) {
        if (p + 4 <= end && memcmp(p, "<!--", 4) == 0) {
            const char *c = bounded(p + 4, end, "-->");
            if (!c)
                return end;
            p = c + 3;
            continue;
        }
        if (p + 2 <= end && memcmp(p, "<?", 2) == 0) {
            const char *c = bounded(p + 2, end, "?>");
            if (!c)
                return end;
            p = c + 2;
            continue;
        }
        break;
    }
    return p;
}

static const char *find_open_game(const char *p, const char *end)
{
    while (p < end) {
        const char *lt = bounded(p, end, "<");
        char next;
        if (!lt)
            return NULL;
        p = skip_noise(lt, end);
        if (p != lt)
            continue;
        if (p + 9 <= end && memcmp(p, "<![CDATA[", 9) == 0) {
            const char *c = bounded(p + 9, end, "]]>");
            if (!c)
                return NULL;
            p = c + 3;
            continue;
        }
        if (p + 7 <= end && memcmp(p, "</game>", 7) == 0) {
            p += 7;
            continue;
        }
        if (p + 9 <= end && memcmp(p, "<gameList", 9) == 0) {
            p += 9;
            continue;
        }
        if (p + 5 <= end && memcmp(p, "<game", 5) == 0) {
            next = (p + 5 < end) ? p[5] : '\0';
            if (tag_boundary(next))
                return p;
        }
        p = lt + 1;
    }
    return NULL;
}

static const char *find_close_game(const char *p, const char *end)
{
    while (p < end) {
        const char *lt = bounded(p, end, "<");
        if (!lt)
            return NULL;
        if (lt + 9 <= end && memcmp(lt, "<![CDATA[", 9) == 0) {
            const char *c = bounded(lt + 9, end, "]]>");
            if (!c)
                return NULL;
            p = c + 3;
            continue;
        }
        if (lt + 4 <= end && memcmp(lt, "<!--", 4) == 0) {
            const char *c = bounded(lt + 4, end, "-->");
            if (!c)
                return NULL;
            p = c + 3;
            continue;
        }
        if (lt + 7 <= end && memcmp(lt, "</game>", 7) == 0)
            return lt;
        p = lt + 1;
    }
    return NULL;
}

static int want_desc(int keep_desc, const char *desc_rel, const char *rel)
{
    if (!keep_desc)
        return 0;
    if (!desc_rel)
        return 1;
    return strcasecmp(desc_rel, rel) == 0;
}

int eslist_parse(const char *xml, const char *directory, int keep_desc, const char *desc_rel,
                 EsEntry **out_items, int *out_count)
{
    const char *cursor;
    const char *end;
    EsEntry *items = NULL;
    int count = 0;
    int cap = 0;
    if (!out_items || !out_count)
        return -1;
    *out_items = NULL;
    *out_count = 0;
    if (!xml)
        return 0;
    end = xml + strlen(xml);
    cursor = xml;
    while ((cursor = find_open_game(cursor, end)) != NULL) {
        const char *gt;
        const char *close;
        char path[384];
        char name[192];
        char image[384];
        char thumb[384];
        char rating_text[32];
        char released[32];
        EsEntry *entry;
        gt = memchr(cursor, '>', (size_t)(end - cursor));
        if (!gt)
            break;
        if (gt > cursor && gt[-1] == '/') {
            cursor = gt + 1;
            continue;
        }
        close = find_close_game(gt + 1, end);
        if (!close)
            break;
        path[0] = name[0] = image[0] = thumb[0] = rating_text[0] = released[0] = '\0';
        tag_copy(gt + 1, close, "path", path, sizeof(path));
        if (path[0]) {
            if (count == cap) {
                int next = cap ? cap * 2 : 32;
                EsEntry *grown = realloc(items, (size_t)next * sizeof(*items));
                if (!grown)
                    break;
                items = grown;
                cap = next;
            }
            entry = &items[count];
            memset(entry, 0, sizeof(*entry));
            normalize_rel(entry->rel, sizeof(entry->rel), path);
            if (!entry->rel[0]) {
                cursor = close + 7;
                continue;
            }
            tag_copy(gt + 1, close, "name", name, sizeof(name));
            str_copy(entry->name, sizeof(entry->name), name);
            tag_copy(gt + 1, close, "image", image, sizeof(image));
            tag_copy(gt + 1, close, "thumbnail", thumb, sizeof(thumb));
            choose_image(entry, directory, image, thumb);
            tag_copy(gt + 1, close, "developer", entry->developer, sizeof(entry->developer));
            tag_copy(gt + 1, close, "publisher", entry->publisher, sizeof(entry->publisher));
            tag_copy(gt + 1, close, "genre", entry->genre, sizeof(entry->genre));
            tag_copy(gt + 1, close, "players", entry->players, sizeof(entry->players));
            if (tag_copy(gt + 1, close, "releasedate", released, sizeof(released)))
                eslist_format_releasedate(released, entry->releasedate, sizeof(entry->releasedate));
            if (tag_copy(gt + 1, close, "rating", rating_text, sizeof(rating_text)))
                entry->has_rating = parse_rating(rating_text, &entry->rating);
            if (want_desc(keep_desc, desc_rel, entry->rel))
                entry->desc = tag_dup(gt + 1, close, "desc");
            count++;
        }
        cursor = close + 7;
    }
    *out_items = items;
    *out_count = count;
    return 0;
}

void eslist_free(EsEntry *items, int count)
{
    int i;
    if (!items)
        return;
    for (i = 0; i < count; i++)
        free(items[i].desc);
    free(items);
}

static const char *base_name(const char *path)
{
    const char *slash = path ? strrchr(path, '/') : NULL;
    return slash ? slash + 1 : path;
}

/* Linear scan. First relative-path match wins. The file name is used only
   when no relative path matched, and the earliest entry with that name wins. */
static const EsEntry *eslist_find_linear(const EsEntry *items, int count, const char *key)
{
    const char *base;
    int i;
    for (i = 0; i < count; i++) {
        if (strcasecmp(items[i].rel, key) == 0)
            return &items[i];
    }
    base = base_name(key);
    for (i = 0; i < count; i++) {
        const char *other = base_name(items[i].rel);
        if (other && strcasecmp(other, base) == 0)
            return &items[i];
    }
    return NULL;
}

typedef struct EsCache {
    char path[576];
    time_t sec;
    long nsec;
    off_t size;
    EsEntry *items;
    int count;
    /* Sorted indexes into items. Built once per load so a 3,000-ROM scan
       does not walk the whole list for every file. */
    int *rel_order;
    int *base_order;
} EsCache;

static EsCache cache;

static int cmp_rel_order(const void *a, const void *b)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    int cmp = strcasecmp(cache.items[ia].rel, cache.items[ib].rel);
    if (cmp)
        return cmp;
    return ia - ib;
}

static int cmp_base_order(const void *a, const void *b)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    int cmp = strcasecmp(base_name(cache.items[ia].rel), base_name(cache.items[ib].rel));
    if (cmp)
        return cmp;
    return ia - ib;
}

static void cache_index_clear(void)
{
    free(cache.rel_order);
    free(cache.base_order);
    cache.rel_order = NULL;
    cache.base_order = NULL;
}

static int cache_index_build(void)
{
    int i;
    cache_index_clear();
    if (cache.count <= 0 || !cache.items)
        return 0;
    cache.rel_order = malloc((size_t)cache.count * sizeof(int));
    cache.base_order = malloc((size_t)cache.count * sizeof(int));
    if (!cache.rel_order || !cache.base_order) {
        cache_index_clear();
        return -1;
    }
    for (i = 0; i < cache.count; i++) {
        cache.rel_order[i] = i;
        cache.base_order[i] = i;
    }
    qsort(cache.rel_order, (size_t)cache.count, sizeof(int), cmp_rel_order);
    qsort(cache.base_order, (size_t)cache.count, sizeof(int), cmp_base_order);
    return 0;
}

/* First index in order[] whose key compares equal. Ties keep the lowest
   original position because the sort is stable on the entry index. */
static int order_lower_bound(const int *order, int count, const char *key, int by_base)
{
    int lo = 0;
    int hi = count;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        const char *have = by_base ? base_name(cache.items[order[mid]].rel) : cache.items[order[mid]].rel;
        if (strcasecmp(have, key) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static const EsEntry *eslist_find_cached(const char *key)
{
    int at;
    const char *base;
    if (!cache.items || cache.count <= 0 || !cache.rel_order || !cache.base_order)
        return eslist_find_linear(cache.items, cache.count, key);
    at = order_lower_bound(cache.rel_order, cache.count, key, 0);
    if (at < cache.count && strcasecmp(cache.items[cache.rel_order[at]].rel, key) == 0)
        return &cache.items[cache.rel_order[at]];
    base = base_name(key);
    at = order_lower_bound(cache.base_order, cache.count, base, 1);
    if (at < cache.count && strcasecmp(base_name(cache.items[cache.base_order[at]].rel), base) == 0)
        return &cache.items[cache.base_order[at]];
    return NULL;
}

const EsEntry *eslist_find(const EsEntry *items, int count, const char *rel)
{
    char key[384];
    if (!items || count <= 0 || !rel || !rel[0])
        return NULL;
    normalize_rel(key, sizeof(key), rel);
    if (!key[0])
        return NULL;
    if (items == cache.items && count == cache.count)
        return eslist_find_cached(key);
    return eslist_find_linear(items, count, key);
}

static int dir_basename_is(const char *dir, const char *name)
{
    const char *slash = strrchr(dir, '/');
    const char *base = slash ? slash + 1 : dir;
    return strcmp(base, name) == 0;
}

static int parent_dir(char *dir)
{
    char *slash;
    size_t n = strlen(dir);
    if (n == 0)
        return 0;
    if (n > 1 && dir[n - 1] == '/')
        dir[n - 1] = '\0';
    slash = strrchr(dir, '/');
    if (!slash)
        return 0;
    if (slash == dir) {
        dir[1] = '\0';
        return 0;
    }
    *slash = '\0';
    return 1;
}

int eslist_locate(const char *start_dir, char *dst, size_t dst_len)
{
    char dir[512];
    int climbed = 0;
    if (!dst || dst_len == 0)
        return 0;
    dst[0] = '\0';
    if (!start_dir || !start_dir[0])
        return 0;
    str_copy(dir, sizeof(dir), start_dir);
    while (dir[0] && climbed < 8) {
        char candidate[576];
        snprintf(candidate, sizeof(candidate), "%s/gamelist.xml", dir);
        if (file_exists(candidate)) {
            str_copy(dst, dst_len, dir);
            return 1;
        }
        snprintf(candidate, sizeof(candidate), "%s/miyoogamelist.xml", dir);
        if (file_exists(candidate)) {
            str_copy(dst, dst_len, dir);
            return 1;
        }
        if (dir_basename_is(dir, "roms"))
            return 0;
        if (!parent_dir(dir))
            return 0;
        climbed++;
    }
    return 0;
}

void eslist_cache_clear(void)
{
    cache_index_clear();
    eslist_free(cache.items, cache.count);
    memset(&cache, 0, sizeof(cache));
}

static int file_stamp(const char *path, time_t *sec, long *nsec, off_t *size)
{
    struct stat st;
    if (stat(path, &st) != 0)
        return 0;
    *sec = st.st_mtime;
    *size = st.st_size;
#if defined(__APPLE__)
    *nsec = st.st_mtimespec.tv_nsec;
#else
    *nsec = st.st_mtim.tv_nsec;
#endif
    return 1;
}

static int cache_load(const char *directory)
{
    char path[576];
    char *xml;
    time_t sec = 0;
    long nsec = 0;
    off_t size = 0;
    EsEntry *items = NULL;
    int count = 0;
    snprintf(path, sizeof(path), "%s/gamelist.xml", directory);
    if (!file_exists(path))
        snprintf(path, sizeof(path), "%s/miyoogamelist.xml", directory);
    if (!file_exists(path) || !file_stamp(path, &sec, &nsec, &size)) {
        eslist_cache_clear();
        return 0;
    }
    if (cache.items && strcmp(cache.path, path) == 0 && cache.sec == sec && cache.nsec == nsec &&
        cache.size == size)
        return 1;
    xml = read_file(path, NULL);
    if (!xml) {
        eslist_cache_clear();
        return 0;
    }
    eslist_parse(xml, directory, 0, NULL, &items, &count);
    free(xml);
    eslist_cache_clear();
    str_copy(cache.path, sizeof(cache.path), path);
    cache.sec = sec;
    cache.nsec = nsec;
    cache.size = size;
    cache.items = items;
    cache.count = count;
    cache_index_build();
    return 1;
}

static int copy_entries(const EsEntry *src, int count, EsEntry **out_items, int *out_count)
{
    EsEntry *copy;
    int i;
    if (count <= 0) {
        *out_items = NULL;
        *out_count = 0;
        return 0;
    }
    copy = calloc((size_t)count, sizeof(*copy));
    if (!copy)
        return -1;
    for (i = 0; i < count; i++) {
        copy[i] = src[i];
        copy[i].desc = NULL;
    }
    *out_items = copy;
    *out_count = count;
    return 0;
}

int eslist_load_dir(const char *directory, EsEntry **out_items, int *out_count)
{
    if (!out_items || !out_count)
        return -1;
    *out_items = NULL;
    *out_count = 0;
    if (!directory || !directory[0])
        return 0;
    if (!cache_load(directory))
        return 0;
    return copy_entries(cache.items, cache.count, out_items, out_count);
}

int eslist_borrow_dir(const char *directory, const EsEntry **items, int *count)
{
    if (!items || !count)
        return -1;
    *items = NULL;
    *count = 0;
    if (!directory || !directory[0])
        return 0;
    if (!cache_load(directory))
        return 0;
    *items = cache.items;
    *count = cache.count;
    return 1;
}

int eslist_rom_key(const char *list_dir, const char *rompath, char *rel, size_t rel_len)
{
    size_t n;
    const char *rest;
    if (!rel || rel_len == 0)
        return 0;
    rel[0] = '\0';
    if (!list_dir || !rompath)
        return 0;
    n = strlen(list_dir);
    if (strncmp(rompath, list_dir, n) == 0 && (rompath[n] == '/' || rompath[n] == '\0')) {
        rest = rompath + n;
        if (*rest == '/')
            rest++;
        str_copy(rel, rel_len, rest);
        return rel[0] != '\0';
    }
    rest = strrchr(rompath, '/');
    str_copy(rel, rel_len, rest ? rest + 1 : rompath);
    return rel[0] != '\0';
}

/* The folder that contains the ROM, where lookup starts. */
static int rom_folder(const char *rompath, char *parent, size_t parent_len)
{
    const char *slash;
    if (!rompath || !parent || parent_len == 0)
        return 0;
    slash = strrchr(rompath, '/');
    if (!slash || slash == rompath || (size_t)(slash - rompath) >= parent_len)
        return 0;
    memcpy(parent, rompath, (size_t)(slash - rompath));
    parent[slash - rompath] = '\0';
    return 1;
}

int eslist_lookup_rating(const char *rompath, float *rating)
{
    char list_dir[512];
    char parent[512];
    char rel[384];
    const EsEntry *found;
    if (rating)
        *rating = 0;
    if (!rom_folder(rompath, parent, sizeof(parent)))
        return 0;
    if (!eslist_locate(parent, list_dir, sizeof(list_dir)))
        return 0;
    if (!cache_load(list_dir))
        return 0;
    if (!eslist_rom_key(list_dir, rompath, rel, sizeof(rel)))
        return 0;
    found = eslist_find(cache.items, cache.count, rel);
    if (!found || !found->has_rating)
        return 0;
    if (rating)
        *rating = found->rating;
    return 1;
}

int eslist_read_game(const char *rompath, EsEntry *out)
{
    char list_dir[512];
    char parent[512];
    char rel[384];
    char *xml;
    const EsEntry *found;
    EsEntry *full = NULL;
    int full_count = 0;
    const EsEntry *again;
    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (!rom_folder(rompath, parent, sizeof(parent)))
        return 0;
    if (!eslist_locate(parent, list_dir, sizeof(list_dir)))
        return 0;
    if (!cache_load(list_dir))
        return 0;
    if (!eslist_rom_key(list_dir, rompath, rel, sizeof(rel)))
        return 0;
    found = eslist_find(cache.items, cache.count, rel);
    if (!found)
        return 0;
    *out = *found;
    out->desc = NULL;
    /* Descriptions stay out of the cache. One game's text is decoded here. */
    xml = read_file(cache.path, NULL);
    if (!xml)
        return 1;
    eslist_parse(xml, list_dir, 1, found->rel, &full, &full_count);
    free(xml);
    again = eslist_find(full, full_count, found->rel);
    if (again && again->desc) {
        int i;
        out->desc = again->desc;
        for (i = 0; i < full_count; i++) {
            if (&full[i] == again) {
                full[i].desc = NULL;
                break;
            }
        }
    }
    eslist_free(full, full_count);
    return 1;
}
