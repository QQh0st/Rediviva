#include "upgrade.h"

#include "json.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char IMAGE_PREFIX[] = "Rediviva-H700.aarch64-";

static int leap_year(int year)
{
    if (year % 400 == 0)
        return 1;
    if (year % 100 == 0)
        return 0;
    return year % 4 == 0;
}

static int days_in_month(int year, int month)
{
    static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 0;
    if (month == 2 && leap_year(year))
        return 29;
    return days[month];
}

/* Exactly eight digits, and a real calendar day. Year 0000 is allowed
   by the arithmetic; OS_VERSION on a device is a build date. */
static int parse_ymd(const char *ymd, int *year, int *month, int *day)
{
    int i;
    int value;
    int y;
    int m;
    int d;
    if (!ymd)
        return 0;
    for (i = 0; i < 8; i++) {
        if (ymd[i] < '0' || ymd[i] > '9')
            return 0;
    }
    if (ymd[8] != '\0')
        return 0;
    value = 0;
    for (i = 0; i < 8; i++)
        value = value * 10 + (ymd[i] - '0');
    y = value / 10000;
    m = (value / 100) % 100;
    d = value % 100;
    if (d < 1 || d > days_in_month(y, m))
        return 0;
    if (year)
        *year = y;
    if (month)
        *month = m;
    if (day)
        *day = d;
    return 1;
}

static void set_unknown(char *dst, size_t dst_len)
{
    if (!dst || dst_len == 0)
        return;
    snprintf(dst, dst_len, "Unknown");
}

int upgrade_format_version(const char *ymd, char *dst, size_t dst_len)
{
    int year = 0;
    int month = 0;
    int day = 0;
    if (!dst || dst_len == 0)
        return -1;
    if (!parse_ymd(ymd, &year, &month, &day)) {
        set_unknown(dst, dst_len);
        return -1;
    }
    if (snprintf(dst, dst_len, "%02d-%02d-%04d", month, day, year) >= (int)dst_len) {
        set_unknown(dst, dst_len);
        return -1;
    }
    return 0;
}

static const char *skip_hspace(const char *p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

static int copy_token(const char *start, const char *end, char *dst, size_t dst_len)
{
    size_t n;
    if (!dst || dst_len == 0 || start > end)
        return -1;
    n = (size_t)(end - start);
    if (n + 1 > dst_len)
        return -1;
    memcpy(dst, start, n);
    dst[n] = '\0';
    return 0;
}

int upgrade_installed_version(const char *os_release, char *ymd, size_t ymd_len,
                              char *display, size_t display_len)
{
    const char *cursor;
    char token[32];
    set_unknown(display, display_len);
    if (ymd && ymd_len > 0)
        ymd[0] = '\0';
    if (!os_release)
        return -1;
    cursor = os_release;
    while (*cursor) {
        const char *line = cursor;
        const char *end;
        const char *value;
        const char *value_end;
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
        if ((size_t)(end - line) < 10 || strncmp(line, "OS_VERSION", 10) != 0)
            continue;
        value = skip_hspace(line + 10);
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
        if (copy_token(value, value_end, token, sizeof(token)) != 0)
            return -1;
        if (upgrade_format_version(token, display, display_len) != 0)
            return -1;
        if (ymd && ymd_len > 0)
            str_copy(ymd, ymd_len, token);
        return 0;
    }
    return -1;
}

int upgrade_is_image_tar(const char *name, char *ymd, size_t ymd_len)
{
    size_t prefix = sizeof(IMAGE_PREFIX) - 1;
    char digits[9];
    if (!name)
        return 0;
    if (strlen(name) != prefix + 8 + 4)
        return 0;
    if (strncmp(name, IMAGE_PREFIX, prefix) != 0)
        return 0;
    if (strcmp(name + prefix + 8, ".tar") != 0)
        return 0;
    memcpy(digits, name + prefix, 8);
    digits[8] = '\0';
    if (!parse_ymd(digits, NULL, NULL, NULL))
        return 0;
    if (ymd && ymd_len > 0)
        str_copy(ymd, ymd_len, digits);
    return 1;
}

static int https_url(const char *url)
{
    size_t n;
    size_t i;
    if (!url)
        return 0;
    n = strlen(url);
    if (n < 12 || n >= UPGRADE_URL_LEN)
        return 0;
    if (strncmp(url, "https://", 8) != 0)
        return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 32 || c == 127)
            return 0;
    }
    return 1;
}

static long long json_byte_count(const Json *value)
{
    double number;
    if (!value)
        return 0;
    if (value->type == JSON_NUMBER)
        number = value->num;
    else if (value->type == JSON_STRING && value->str)
        number = atof(value->str);
    else
        return 0;
    if (number <= 0 || number >= 9000000000000.0)
        return 0;
    return (long long)number;
}

int upgrade_parse_latest(const char *text, UpgradeRelease *out)
{
    Json *root;
    const Json *assets;
    const Json *item;
    char best_ymd[9];
    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (!text)
        return -1;
    root = json_parse(text);
    if (!root)
        return -1;
    assets = json_object_get(root, "assets");
    if (!assets || assets->type != JSON_ARRAY) {
        json_free(root);
        return -1;
    }
    best_ymd[0] = '\0';
    for (item = assets->child; item; item = item->next) {
        const char *name;
        const char *url;
        char ymd[9];
        if (item->type != JSON_OBJECT)
            continue;
        name = json_as_string(json_object_get(item, "name"));
        url = json_as_string(json_object_get(item, "browser_download_url"));
        ymd[0] = '\0';
        if (!upgrade_is_image_tar(name, ymd, sizeof(ymd)))
            continue;
        if (!https_url(url))
            continue;
        /* A later asset with an earlier date stays on disk only as a name
           in the JSON. Keep the newest YYYYMMDD. */
        if (best_ymd[0] && strcmp(ymd, best_ymd) <= 0)
            continue;
        memcpy(best_ymd, ymd, sizeof(best_ymd));
        str_copy(out->name, sizeof(out->name), name);
        str_copy(out->url, sizeof(out->url), url);
        str_copy(out->ymd, sizeof(out->ymd), ymd);
        out->size = json_byte_count(json_object_get(item, "size"));
        out->sha_url[0] = '\0';
        out->has_sha = 0;
    }
    if (!out->name[0]) {
        json_free(root);
        memset(out, 0, sizeof(*out));
        return -2;
    }
    for (item = assets->child; item; item = item->next) {
        const char *name;
        const char *url;
        char expect[UPGRADE_NAME_LEN + 8];
        if (item->type != JSON_OBJECT)
            continue;
        name = json_as_string(json_object_get(item, "name"));
        url = json_as_string(json_object_get(item, "browser_download_url"));
        if (snprintf(expect, sizeof(expect), "%s.sha256", out->name) >= (int)sizeof(expect))
            continue;
        if (!name || strcmp(name, expect) != 0)
            continue;
        if (!https_url(url))
            continue;
        str_copy(out->sha_url, sizeof(out->sha_url), url);
        out->has_sha = 1;
        break;
    }
    if (upgrade_format_version(out->ymd, out->display, sizeof(out->display)) != 0) {
        json_free(root);
        memset(out, 0, sizeof(*out));
        return -2;
    }
    json_free(root);
    return 0;
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

int upgrade_parse_digest(const char *text, char *dst, size_t dst_len)
{
    const char *p;
    int i;
    if (!dst || dst_len < UPGRADE_DIGEST_LEN)
        return -1;
    dst[0] = '\0';
    if (!text)
        return -1;
    p = text;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    for (i = 0; i < 64; i++) {
        int nibble = hex_nibble(p[i]);
        if (nibble < 0)
            return -1;
        dst[i] = (char)(nibble < 10 ? '0' + nibble : 'a' + (nibble - 10));
    }
    p += 64;
    if (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != '*')
        return -1;
    dst[64] = '\0';
    return 0;
}

int upgrade_digests_match(const char *expected, const char *actual)
{
    char left[UPGRADE_DIGEST_LEN];
    char right[UPGRADE_DIGEST_LEN];
    if (upgrade_parse_digest(expected, left, sizeof(left)) != 0)
        return 0;
    if (upgrade_parse_digest(actual, right, sizeof(right)) != 0)
        return 0;
    return strcmp(left, right) == 0;
}

int upgrade_is_newer(const char *installed_ymd, const char *remote_ymd)
{
    if (!parse_ymd(remote_ymd, NULL, NULL, NULL))
        return 0;
    if (!parse_ymd(installed_ymd, NULL, NULL, NULL))
        return 1;
    return strcmp(remote_ymd, installed_ymd) > 0;
}

long long upgrade_bytes_required(long long asset_size)
{
    const long long headroom = 256LL * 1024LL * 1024LL;
    /* 1.2 GiB. Integer math so the cutoff does not depend on float rounding. */
    const long long fallback = (12LL * 1024LL * 1024LL * 1024LL) / 10LL;
    if (asset_size <= 0)
        return fallback;
    return asset_size + headroom;
}
