#include "hide.h"

#include "util.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define HIDE_CFG_DEFAULT "/storage/.config/system/configs/system.cfg"

typedef struct HideSys {
    const char *id;
    const char *key;
    const char *label;
    /* 1 when a missing key means hidden. 0 when a missing key means shown. */
    int default_hidden;
} HideSys;

/* Ports, ScummVM, and PICO-8 start visible. The user can hide them.
   Naomi, Atomiswave, PSP Minis, Nintendo 64 Disk Drive, and Nintendo
   DSiWare start hidden. They share a folder layout with a parent
   system, and a fresh card often has empty copies of those folders.
   Hidden Systems can show them. A launcher.hide.<id>=0 or =1 line in
   system.cfg is the user's choice and overrides the default. */
static const HideSys HIDE_SYSTEMS[] = {
    {"ports", "launcher.hide.ports", "Ports", 0},
    {"scummvm", "launcher.hide.scummvm", "ScummVM", 0},
    {"pico-8", "launcher.hide.pico8", "PICO-8", 0},
    {"naomi", "launcher.hide.naomi", "Naomi", 1},
    {"atomiswave", "launcher.hide.atomiswave", "Atomiswave", 1},
    {"pspminis", "launcher.hide.pspminis", "PSP Minis", 1},
    {"n64dd", "launcher.hide.n64dd", "Nintendo 64 Disk Drive", 1},
    {"ndsiware", "launcher.hide.ndsiware", "Nintendo DSiWare", 1},
    {NULL, NULL, NULL, 0}
};

void hide_cfg_path(char *dst, size_t dst_len)
{
    const char *override;

    if (!dst || dst_len == 0)
        return;
    override = getenv("ONION_SYSTEM_CFG");
    if (override && override[0])
        str_copy(dst, dst_len, override);
    else
        str_copy(dst, dst_len, HIDE_CFG_DEFAULT);
}

/* The device names PICO-8 pico-8: config/emulators/pico-8.conf sets
   SYSTEM_NAME and SYSTEM_PATH to pico-8, so the catalog and the
   roms/pico-8 folder use that name. The theme stem and older launcher
   ids are pico8. Both names are one system. The hide flag stays
   launcher.hide.pico8. */
int hide_is_pico8(const char *system_id)
{
    if (!system_id || !system_id[0])
        return 0;
    return strcasecmp(system_id, "pico8") == 0 || strcasecmp(system_id, "pico-8") == 0;
}

static int hide_is_screenshots(const char *system_id)
{
    if (!system_id || !system_id[0])
        return 0;
    return strcasecmp(system_id, "imageviewer") == 0 ||
           strcasecmp(system_id, "screenshots") == 0;
}

static const HideSys *hide_find(const char *system_id)
{
    const HideSys *item;

    if (!system_id || !system_id[0])
        return NULL;
    if (hide_is_pico8(system_id))
        system_id = "pico-8";
    for (item = HIDE_SYSTEMS; item->id; item++) {
        if (strcasecmp(system_id, item->id) == 0)
            return item;
    }
    return NULL;
}

static const char *hide_key_for(const char *system_id)
{
    const HideSys *item = hide_find(system_id);
    return item ? item->key : NULL;
}

/* A setting is on only when the value is 1, with optional trailing space. */
static int hide_value_on(const char *value)
{
    if (!value)
        return 0;
    while (*value == ' ' || *value == '\t')
        value++;
    if (value[0] != '1')
        return 0;
    value++;
    while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
        value++;
    return *value == '\0';
}

/* A setting is off only when the value is 0, with optional trailing space. */
static int hide_value_off(const char *value)
{
    if (!value)
        return 0;
    while (*value == ' ' || *value == '\t')
        value++;
    if (value[0] != '0')
        return 0;
    value++;
    while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
        value++;
    return *value == '\0';
}

static int hide_line_is_key(const char *line, const char *end, const char *key)
{
    size_t key_len;

    if (!line || !end || !key)
        return 0;
    while (line < end && (*line == ' ' || *line == '\t' || *line == '\r'))
        line++;
    if (line < end && *line == '#')
        return 0;
    key_len = strlen(key);
    if ((size_t)(end - line) <= key_len)
        return 0;
    return strncmp(line, key, key_len) == 0 && line[key_len] == '=';
}

/* -1 when the key is missing, 1 when it is on, 0 when it is off. */
static int hide_cfg_key_state(const char *cfg, const char *key)
{
    const char *cursor;

    if (!cfg || !key)
        return -1;
    cursor = cfg;
    while (*cursor) {
        const char *line = cursor;
        const char *nl = strchr(cursor, '\n');
        const char *end = nl ? nl : cursor + strlen(cursor);
        if (hide_line_is_key(line, end, key)) {
            const char *eq = memchr(line, '=', (size_t)(end - line));
            char value[32];
            size_t n;
            if (!eq)
                return 0;
            /* Copy only this line. hide_value_on() must not walk into the
               next key, or launcher.hide.ports=1 followed by another line
               would look unset. */
            n = (size_t)(end - (eq + 1));
            if (n >= sizeof(value))
                n = sizeof(value) - 1;
            memcpy(value, eq + 1, n);
            value[n] = '\0';
            if (hide_value_on(value))
                return 1;
            if (hide_value_off(value))
                return 0;
            return 0;
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
    return -1;
}

int hide_system_hidden(const char *system_id)
{
    const HideSys *item;
    char path[512];
    char *cfg;
    int state;

    /* Screenshots is a viewer, not a game library. Keep it off Games,
       Recents, and Favorites. The folder stays on disk. */
    if (hide_is_screenshots(system_id))
        return 1;
    item = hide_find(system_id);
    if (!item)
        return 0;
    hide_cfg_path(path, sizeof(path));
    cfg = read_file(path, NULL);
    if (!cfg)
        return item->default_hidden;
    state = hide_cfg_key_state(cfg, item->key);
    free(cfg);
    if (state < 0)
        return item->default_hidden;
    return state;
}

static int hide_path_has_system(const char *rompath, const char *system_id)
{
    char needle[32];
    const char *found;
    size_t n;

    if (!rompath || !system_id || !system_id[0])
        return 0;
    snprintf(needle, sizeof(needle), "/%s", system_id);
    n = strlen(needle);
    found = rompath;
    while ((found = strstr(found, needle)) != NULL) {
        char after = found[n];
        /* Match /ports/Game.sh and a path that ends at /ports. */
        if (after == '/' || after == '\0')
            return 1;
        found += n;
    }
    return 0;
}

int hide_entry_hidden(const char *system_id, const char *rompath)
{
    const HideSys *item;

    if (hide_system_hidden(system_id))
        return 1;
    if (hide_path_has_system(rompath, "screenshots") ||
        hide_path_has_system(rompath, "imageviewer"))
        return 1;
    for (item = HIDE_SYSTEMS; item->id; item++) {
        if (!hide_system_hidden(item->id))
            continue;
        if (hide_path_has_system(rompath, item->id))
            return 1;
        if (strcmp(item->id, "pico-8") == 0 && hide_path_has_system(rompath, "pico8"))
            return 1;
    }
    /* Recents may store either PICO-8 name, or only the rom path. */
    if (hide_system_hidden("pico-8") && hide_is_pico8(system_id))
        return 1;
    return 0;
}

static int hide_mkdir_parents(const char *path)
{
    char tmp[512];
    size_t len;
    size_t i;

    if (!path || !path[0])
        return -1;
    str_copy(tmp, sizeof(tmp), path);
    len = strlen(tmp);
    if (len == 0)
        return -1;
    if (tmp[len - 1] == '/')
        tmp[len - 1] = '\0';
    for (i = 1; tmp[i]; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                return -1;
            tmp[i] = '/';
        }
    }
    return 0;
}

/* Rewrite system.cfg in place. The matching key is replaced, or appended
   when it is missing. No shell is started. ROM folders are not touched. */
static int hide_write_key(const char *key, const char *value)
{
    char path[512];
    char tmp_path[576];
    char *cfg;
    char *out;
    size_t cfg_len = 0;
    size_t out_len = 0;
    size_t out_cap;
    const char *cursor;
    int replaced = 0;
    FILE *file;

    if (!key || !key[0] || !value)
        return -1;
    hide_cfg_path(path, sizeof(path));
    if (hide_mkdir_parents(path) != 0)
        return -1;
    cfg = read_file(path, &cfg_len);
    if (!cfg) {
        cfg = malloc(1);
        if (!cfg)
            return -1;
        cfg[0] = '\0';
        cfg_len = 0;
    }

    out_cap = cfg_len + strlen(key) + strlen(value) + 8;
    out = malloc(out_cap);
    if (!out) {
        free(cfg);
        return -1;
    }
    out[0] = '\0';

    cursor = cfg;
    while (*cursor) {
        const char *line = cursor;
        const char *nl = strchr(cursor, '\n');
        const char *end = nl ? nl : cursor + strlen(cursor);
        size_t line_len = (size_t)((nl ? nl + 1 : end) - line);

        if (hide_line_is_key(line, end, key)) {
            int n = snprintf(out + out_len, out_cap - out_len, "%s=%s\n", key, value);
            if (n < 0 || (size_t)n >= out_cap - out_len) {
                free(cfg);
                free(out);
                return -1;
            }
            out_len += (size_t)n;
            replaced = 1;
        } else {
            if (out_len + line_len + 1 > out_cap) {
                free(cfg);
                free(out);
                return -1;
            }
            memcpy(out + out_len, line, line_len);
            out_len += line_len;
            out[out_len] = '\0';
            /* Keep a missing trailing newline on the last copied line. */
            if (!nl && line_len > 0 && line[line_len - 1] != '\n') {
                if (out_len + 2 > out_cap) {
                    free(cfg);
                    free(out);
                    return -1;
                }
                out[out_len++] = '\n';
                out[out_len] = '\0';
            }
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }

    if (!replaced) {
        int n = snprintf(out + out_len, out_cap - out_len, "%s=%s\n", key, value);
        if (n < 0 || (size_t)n >= out_cap - out_len) {
            free(cfg);
            free(out);
            return -1;
        }
        out_len += (size_t)n;
    }

    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    file = fopen(tmp_path, "w");
    if (!file) {
        free(cfg);
        free(out);
        return -1;
    }
    if (fwrite(out, 1, out_len, file) != out_len) {
        fclose(file);
        unlink(tmp_path);
        free(cfg);
        free(out);
        return -1;
    }
    if (fclose(file) != 0) {
        unlink(tmp_path);
        free(cfg);
        free(out);
        return -1;
    }
    if (rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        free(cfg);
        free(out);
        return -1;
    }
    free(cfg);
    free(out);
    return 0;
}

int hide_system(const char *system_id)
{
    const char *key = hide_key_for(system_id);
    if (!key)
        return -1;
    return hide_write_key(key, "1");
}

int hide_unhide_system(const char *system_id)
{
    const char *key = hide_key_for(system_id);
    if (!key)
        return -1;
    return hide_write_key(key, "0");
}

int hide_any_hidden(void)
{
    const HideSys *item;

    for (item = HIDE_SYSTEMS; item->id; item++) {
        if (hide_system_hidden(item->id))
            return 1;
    }
    return 0;
}

int hide_list_hidden(char ids[][16], int max_ids)
{
    const HideSys *item;
    int count = 0;

    if (!ids || max_ids <= 0)
        return 0;
    for (item = HIDE_SYSTEMS; item->id; item++) {
        if (!hide_system_hidden(item->id) || count >= max_ids)
            continue;
        str_copy(ids[count], 16, item->id);
        count++;
    }
    return count;
}

void hide_system_label(const char *system_id, char *dst, size_t dst_len)
{
    const HideSys *item;

    if (!dst || dst_len == 0)
        return;
    item = hide_find(system_id);
    if (item)
        str_copy(dst, dst_len, item->label);
    else
        str_copy(dst, dst_len, system_id ? system_id : "");
}

int hide_can_toggle(const char *system_id)
{
    return hide_find(system_id) != NULL;
}
