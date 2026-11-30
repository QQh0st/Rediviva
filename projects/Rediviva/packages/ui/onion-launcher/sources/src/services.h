#ifndef ONION_SERVICES_H
#define ONION_SERVICES_H

/* Network services Rediviva already stores in system.cfg.
   The boot script 099-networkservices reads these keys. */

#define SERVICE_CACHE_DIR "/storage/.cache/services"

typedef struct ServiceDef {
    const char *id;
    const char *label;
    const char *setting;
    const char *conf;
    const char *unit0;
    const char *unit1;
    int samba_runtime;
} ServiceDef;

typedef struct ServicePlan {
    char id[32];
    char setting[64];
    char value[8];
    char conf_path[160];
    int conf_present;
    char units[2][48];
    int unit_count;
    int start;
    int samba_runtime;
} ServicePlan;

int service_count(void);
const ServiceDef *service_at(int index);
const ServiceDef *service_by_id(const char *id);
int service_setting_enabled(const char *value);
int service_cfg_enabled(const char *cfg, const char *key);
int service_plan_toggle(const ServiceDef *def, int currently_enabled, ServicePlan *out);
const char *service_badge(int enabled);

#endif
