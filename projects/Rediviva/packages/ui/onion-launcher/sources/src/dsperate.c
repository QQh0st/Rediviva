#include "dsperate.h"

#include "util.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *version_path(void)
{
    const char *override = getenv("ONION_DSPERATE_VERSION");
    if (override && override[0])
        return override;
    return "/storage/.config/dsperate/version";
}

static const char *states_dir(void)
{
    const char *override = getenv("ONION_DSPERATE_STATES");
    if (override && override[0])
        return override;
    return "/storage/roms/savestates/nds";
}

static int mkdir_parents(const char *path)
{
    char buf[512];
    size_t i;
    size_t len;

    if (!path || !path[0])
        return -1;
    len = strlen(path);
    if (len >= sizeof(buf))
        return -1;
    memcpy(buf, path, len + 1);
    for (i = 1; i < len; i++) {
        if (buf[i] != '/')
            continue;
        buf[i] = '\0';
        if (mkdir(buf, 0755) != 0 && errno != EEXIST)
            return -1;
        buf[i] = '/';
    }
    return 0;
}

static int write_version(const char *value)
{
    const char *path = version_path();
    FILE *file;

    if (mkdir_parents(path) != 0)
        return -1;
    file = fopen(path, "w");
    if (!file)
        return -1;
    fprintf(file, "%s\n", value);
    fclose(file);
    return 0;
}

/* DSperate 2.x writes <GAMECODE>.<slot>.dss and <GAMECODE>.auto.dss. */
static int has_legacy_states(void)
{
    DIR *dir;
    struct dirent *entry;
    const char *states = states_dir();

    dir = opendir(states);
    if (!dir)
        return 0;
    while ((entry = readdir(dir)) != NULL) {
        if (str_ends_with_ci(entry->d_name, ".dss")) {
            closedir(dir);
            return 1;
        }
    }
    closedir(dir);
    return 0;
}

static int command_has_platform(const char *command, const char *platform)
{
    char needle[32];
    if (!command || !platform)
        return 0;
    snprintf(needle, sizeof(needle), "-P%s", platform);
    return strstr(command, needle) != NULL;
}

int dsperate_is_nds_launch(const char *system, const char *command)
{
    if (system && system[0]) {
        if (strcmp(system, "nds") == 0 || strcmp(system, "ndsiware") == 0)
            return 1;
    }
    if (command_has_platform(command, "nds") || command_has_platform(command, "ndsiware"))
        return 1;
    if (command && strstr(command, "start_dsperate"))
        return 1;
    return 0;
}

int dsperate_prepare_launch(void)
{
    if (file_exists(version_path()))
        return DSPERATE_PREPARE_LAUNCH;
    if (has_legacy_states())
        return DSPERATE_PREPARE_PROMPT;
    write_version("latest");
    return DSPERATE_PREPARE_LAUNCH;
}

int dsperate_prompt_choice(int button)
{
    if (button == DSPERATE_BUTTON_X)
        return DSPERATE_CHOICE_LEGACY;
    if (button == DSPERATE_BUTTON_Y)
        return DSPERATE_CHOICE_LATEST;
    if (button == DSPERATE_BUTTON_B)
        return DSPERATE_CHOICE_CANCEL;
    return DSPERATE_CHOICE_IGNORE;
}

int dsperate_apply_choice(int choice)
{
    if (choice == DSPERATE_CHOICE_LEGACY)
        return write_version("legacy");
    if (choice == DSPERATE_CHOICE_LATEST)
        return write_version("latest");
    return 0;
}
