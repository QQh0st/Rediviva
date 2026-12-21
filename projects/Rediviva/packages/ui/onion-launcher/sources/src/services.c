#include "services.h"

#include "util.h"

#include <stdio.h>
#include <string.h>

static const ServiceDef k_services[] = {
    {"ssh", "SSH", "ssh.enabled", "sshd.conf", "sshd", NULL, 0},
    {"samba", "Samba", "samba.enabled", "smb.conf", "nmbd", "smbd", 1},
    {"syncthing", "Syncthing", "syncthing.enabled", "", "syncthing", NULL, 0},
    {"web", "Web Server", "simplehttp.enabled", "", "simple-http-server", NULL, 0},
};

int service_count(void)
{
    return (int)(sizeof(k_services) / sizeof(k_services[0]));
}

int service_menu_count(void)
{
    return service_count() + 1;
}

const char *service_menu_id(int index)
{
    if (index >= 0 && index < service_count())
        return k_services[index].id;
    if (index == service_count())
        return "usb-mtp";
    return NULL;
}

const char *service_menu_label(int index)
{
    if (index >= 0 && index < service_count())
        return k_services[index].label;
    if (index == service_count())
        return "Transfer Your Games Over USB (MTP)";
    return NULL;
}

int service_menu_is_toggle(int index)
{
    return index >= 0 && index < service_count();
}

const ServiceDef *service_at(int index)
{
    if (index < 0 || index >= service_count())
        return NULL;
    return &k_services[index];
}

const ServiceDef *service_by_id(const char *id)
{
    int i;
    if (!id || !id[0])
        return NULL;
    for (i = 0; i < service_count(); i++) {
        if (strcmp(k_services[i].id, id) == 0)
            return &k_services[i];
    }
    return NULL;
}

int service_setting_enabled(const char *value)
{
    if (!value)
        return 0;
    while (*value == ' ' || *value == '\t')
        value++;
    if (value[0] != '1')
        return 0;
    return value[1] == '\0' || value[1] == '\n' || value[1] == '\r' || value[1] == ' ' || value[1] == '\t';
}

int service_cfg_enabled(const char *cfg, const char *key)
{
    const char *cursor;
    size_t key_len;
    if (!cfg || !key || !key[0])
        return 0;
    key_len = strlen(key);
    cursor = cfg;
    while (*cursor) {
        const char *line = cursor;
        const char *nl = strchr(cursor, '\n');
        const char *end = nl ? nl : cursor + strlen(cursor);
        while (line < end && (*line == ' ' || *line == '\t' || *line == '\r'))
            line++;
        if (line < end && *line != '#' && (size_t)(end - line) > key_len &&
            strncmp(line, key, key_len) == 0 && line[key_len] == '=') {
            char buf[32];
            size_t n = (size_t)(end - (line + key_len + 1));
            if (n >= sizeof(buf))
                n = sizeof(buf) - 1;
            memcpy(buf, line + key_len + 1, n);
            buf[n] = '\0';
            return service_setting_enabled(buf);
        }
        if (!nl)
            break;
        cursor = nl + 1;
    }
    return 0;
}

int service_plan_toggle(const ServiceDef *def, int currently_enabled, ServicePlan *out)
{
    int enable;
    if (!def || !out || !def->setting || !def->unit0)
        return -1;
    memset(out, 0, sizeof(*out));
    enable = currently_enabled ? 0 : 1;
    str_copy(out->id, sizeof(out->id), def->id ? def->id : "");
    str_copy(out->setting, sizeof(out->setting), def->setting);
    str_copy(out->value, sizeof(out->value), enable ? "1" : "0");
    out->start = enable;
    out->samba_runtime = def->samba_runtime && enable;
    out->conf_present = -1;
    if (def->conf && def->conf[0]) {
        snprintf(out->conf_path, sizeof(out->conf_path), "%s/%s", SERVICE_CACHE_DIR, def->conf);
        out->conf_present = enable ? 1 : 0;
    }
    str_copy(out->units[0], sizeof(out->units[0]), def->unit0);
    out->unit_count = 1;
    if (def->unit1 && def->unit1[0]) {
        str_copy(out->units[1], sizeof(out->units[1]), def->unit1);
        out->unit_count = 2;
    }
    return 0;
}

const char *service_badge(int enabled)
{
    return enabled ? "Enabled" : "Disabled";
}
