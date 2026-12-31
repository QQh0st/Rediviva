#include "ui.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *home_ppm = NULL;
    const char *systems_ppm = NULL;
    const char *roms_ppm = NULL;
    const char *settings_ppm = NULL;
    const char *nav_dir = NULL;
    const char *lists_dir = NULL;
    const char *creator_dir = NULL;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--dump-home") == 0 && i + 1 < argc)
            home_ppm = argv[++i];
        else if (strcmp(argv[i], "--dump-systems") == 0 && i + 1 < argc)
            systems_ppm = argv[++i];
        else if (strcmp(argv[i], "--dump-roms") == 0 && i + 1 < argc)
            roms_ppm = argv[++i];
        else if (strcmp(argv[i], "--dump-settings") == 0 && i + 1 < argc)
            settings_ppm = argv[++i];
        else if (strcmp(argv[i], "--dump-nav") == 0 && i + 1 < argc)
            nav_dir = argv[++i];
        else if (strcmp(argv[i], "--dump-lists") == 0 && i + 1 < argc)
            lists_dir = argv[++i];
        else if (strcmp(argv[i], "--dump-theme-creator") == 0 && i + 1 < argc)
            creator_dir = argv[++i];
        else if (strcmp(argv[i], "--help") == 0) {
            printf("onion-launcher [--dump-home FILE.ppm] [--dump-systems FILE.ppm] [--dump-roms FILE.ppm] [--dump-settings FILE.ppm] [--dump-nav DIR] [--dump-lists DIR] [--dump-theme-creator DIR]\n");
            return 0;
        } else {
            fprintf(stderr, "unknown argument: %s\n", argv[i]);
            return 2;
        }
    }

    if (nav_dir)
        return ui_dump_navigation(nav_dir);
    if (lists_dir)
        return ui_dump_lists(lists_dir);
    if (creator_dir)
        return ui_dump_theme_creator(creator_dir);
    if (settings_ppm && ui_dump_settings(settings_ppm) != 0)
        return 1;
    if (home_ppm || systems_ppm || roms_ppm)
        return ui_dump(home_ppm, systems_ppm, roms_ppm);
    if (settings_ppm)
        return 0;
    return ui_run();
}
