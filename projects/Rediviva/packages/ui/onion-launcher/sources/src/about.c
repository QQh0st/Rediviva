#include "about.h"

#include "util.h"

#include <stdio.h>
#include <string.h>

static const char *skip_hspace(const char *p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

int about_os_field(const char *os_release, const char *key, char *dst, size_t dst_len)
{
    const char *cursor;
    size_t key_len;

    if (dst && dst_len > 0)
        dst[0] = '\0';
    if (!os_release || !key || !key[0] || !dst || dst_len == 0)
        return -1;
    key_len = strlen(key);
    cursor = os_release;
    while (*cursor) {
        const char *line = cursor;
        const char *end;
        const char *value;
        const char *value_end;
        size_t n;

        while (*cursor && *cursor != '\n')
            cursor++;
        end = cursor;
        if (*cursor == '\n')
            cursor++;
        if (end > line && end[-1] == '\r')
            end--;
        line = skip_hspace(line);
        if (line >= end || *line == '#')
            continue;
        if ((size_t)(end - line) < key_len || strncmp(line, key, key_len) != 0)
            continue;
        /* The key must be the whole name, not a prefix of another key. */
        if (line + key_len < end && line[key_len] != '=' && line[key_len] != ' ' &&
            line[key_len] != '\t')
            continue;
        value = skip_hspace(line + key_len);
        if (value >= end || *value != '=')
            continue;
        value = skip_hspace(value + 1);
        if (value < end && (*value == '"' || *value == '\'')) {
            char quote = *value;
            value++;
            value_end = value;
            while (value_end < end && *value_end != quote)
                value_end++;
        } else {
            value_end = value;
            while (value_end < end && *value_end != ' ' && *value_end != '\t' && *value_end != '#')
                value_end++;
        }
        n = (size_t)(value_end - value);
        if (n + 1 > dst_len)
            n = dst_len - 1;
        memcpy(dst, value, n);
        dst[n] = '\0';
        return dst[0] ? 0 : -1;
    }
    return -1;
}

void about_short_build_id(const char *build_id, char *dst, size_t dst_len)
{
    size_t n;

    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!build_id || !build_id[0])
        return;
    n = strlen(build_id);
    if (n > 7)
        n = 7;
    if (n + 1 > dst_len)
        n = dst_len - 1;
    memcpy(dst, build_id, n);
    dst[n] = '\0';
}

void about_ddr_type(long microvolts, char *dst, size_t dst_len)
{
    if (!dst || dst_len == 0)
        return;
    if (microvolts == 1200000)
        str_copy(dst, dst_len, "LPDDR3");
    else if (microvolts == 1100000)
        str_copy(dst, dst_len, "LPDDR4");
    else
        str_copy(dst, dst_len, "Unknown");
}

void about_marketed_memory(unsigned long long bytes, char *dst, size_t dst_len)
{
    unsigned long long mb;
    unsigned long long rounded;

    if (!dst || dst_len == 0)
        return;
    if (bytes == 0) {
        str_copy(dst, dst_len, "Unknown");
        return;
    }
    /* Convert to whole mebibytes, then round up to the next 512 MB. */
    mb = (bytes + (1024ull * 1024ull) - 1ull) / (1024ull * 1024ull);
    rounded = ((mb + 511ull) / 512ull) * 512ull;
    if (rounded == 0)
        rounded = 512ull;
    if (rounded % 1024ull == 0)
        snprintf(dst, dst_len, "%llu GB", rounded / 1024ull);
    else if (rounded == 512ull)
        snprintf(dst, dst_len, "512 MB");
    else
        snprintf(dst, dst_len, "%llu.%llu GB", rounded / 1024ull, (rounded % 1024ull) * 10ull / 1024ull);
}
