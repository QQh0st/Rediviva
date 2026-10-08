#include "ui.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *home_ppm = NULL;
    const char *systems_ppm = NULL;
    const char *roms_ppm = NULL;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--dump-home") == 0 && i + 1 < argc)
            home_ppm = argv[++i];
        else if (strcmp(argv[i], "--dump-systems") == 0 && i + 1 < argc)
            systems_ppm = argv[++i];
        else if (strcmp(argv[i], "--dump-roms") == 0 && i + 1 < argc)
            roms_ppm = argv[++i];
        else if (strcmp(argv[i], "--help") == 0) {
            printf("onion-launcher [--dump-home FILE.ppm] [--dump-systems FILE.ppm] [--dump-roms FILE.ppm]\n");
            return 0;
        } else {
            fprintf(stderr, "unknown argument: %s\n", argv[i]);
            return 2;
        }
    }

    if (home_ppm || systems_ppm || roms_ppm)
        return ui_dump(home_ppm, systems_ppm, roms_ppm);
    return ui_run();
}
