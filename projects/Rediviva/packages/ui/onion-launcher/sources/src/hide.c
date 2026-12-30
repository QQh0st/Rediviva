#include "hide.h"

#include "util.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define HIDE_PORTS_KEY "launcher.hide.ports"
#define HIDE_SCUMMVM_KEY "launcher.hide.scummvm"
#define HIDE_PICO8_KEY "launcher.hide.pico8"
#define HIDE_CFG_DEFAULT "/storage/.config/system/configs/system.cfg"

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

static const char *hide_key_for(const char *system_id)
{
    if (!system_id || !system_id[0])
        return NULL;
    if (strcasecmp(system_id, "ports") == 0)
        return HIDE_PORTS_KEY;
    if (strcasecmp(system_id, "scummvm") == 0)
        return HIDE_SCUMMVM_KEY;
    if (hide_is_pico8(system_id))
        return HIDE_PICO8_KEY;
    return NULL;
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

static int hide_cfg_key_on(const char *cfg, const char *key)
{
    const char *cursor;

    if (!cfg || !key)
        return 0;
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
            return hide_value_on(value);
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
    return 0;
}

int hide_system_hidden(const char *system_id)
{
    const char *key = hide_key_for(system_id);
    char path[512];
    char *cfg;
    int hidden;

    if (!key)
        return 0;
    hide_cfg_path(path, sizeof(path));
    cfg = read_file(path, NULL);
    if (!cfg)
        return 0;
    hidden = hide_cfg_key_on(cfg, key);
    free(cfg);
    return hidden;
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
    if (hide_system_hidden(system_id))
        return 1;
    if (hide_system_hidden("ports") && hide_path_has_system(rompath, "ports"))
        return 1;
    if (hide_system_hidden("scummvm") && hide_path_has_system(rompath, "scummvm"))
        return 1;
    /* Recents may store either PICO-8 name, or only the rom path. */
    if (hide_system_hidden("pico-8") &&
        (hide_is_pico8(system_id) || hide_path_has_system(rompath, "pico-8") ||
         hide_path_has_system(rompath, "pico8")))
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
    return hide_system_hidden("ports") || hide_system_hidden("scummvm") ||
           hide_system_hidden("pico-8");
}

int hide_list_hidden(char ids[][16], int max_ids)
{
    int count = 0;

    if (!ids || max_ids <= 0)
        return 0;
    if (hide_system_hidden("ports") && count < max_ids) {
        str_copy(ids[count], 16, "ports");
        count++;
    }
    if (hide_system_hidden("scummvm") && count < max_ids) {
        str_copy(ids[count], 16, "scummvm");
        count++;
    }
    if (hide_system_hidden("pico-8") && count < max_ids) {
        /* Store the device name. hide_is_pico8() still matches pico8. */
        str_copy(ids[count], 16, "pico-8");
        count++;
    }
    return count;
}

void hide_system_label(const char *system_id, char *dst, size_t dst_len)
{
    if (!dst || dst_len == 0)
        return;
    if (system_id && strcasecmp(system_id, "ports") == 0)
        str_copy(dst, dst_len, "Ports");
    else if (system_id && strcasecmp(system_id, "scummvm") == 0)
        str_copy(dst, dst_len, "ScummVM");
    else if (hide_is_pico8(system_id))
        str_copy(dst, dst_len, "PICO-8");
    else
        str_copy(dst, dst_len, system_id ? system_id : "");
}
