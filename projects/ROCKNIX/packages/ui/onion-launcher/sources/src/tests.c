#include "catalog.h"
#include "json.h"
#include "lists.h"
#include "theme.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;

static void expect(int cond, const char *message)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", message);
        failures++;
    }
}

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    if (!file) {
        perror(path);
        exit(1);
    }
    fputs(text, file);
    fclose(file);
}

static void test_json_and_theme(const char *dir)
{
    char config[512];
    Json *root;
    Theme theme;
    ThemeColor color;
    char asset[512];

    snprintf(config, sizeof(config), "%s/config.json", dir);
    mkdir(dir, 0755);
    write_text(config,
               "{\n"
               "  \"name\": \"Blueprint\",\n"
               "  \"hideLabels\": { \"icons\": false, \"hints\": true },\n"
               "  \"batteryPercentage\": { \"visible\": true, \"size\": 11, \"color\": \"#ABC\" },\n"
               "  \"title\": { \"font\": \"missing.ttf\", \"size\": 36, \"color\": \"#FFFFFF\" },\n"
               "  \"hint\": { \"size\": 40, \"color\": \"#112233\" },\n"
               "  \"currentpage\": { \"color\": \"#010203\" },\n"
               "  \"total\": { \"color\": \"#00FF00\" },\n"
               "  \"grid\": { \"font\": \"Open.ttf\", \"grid1x4\": 25, \"grid3x4\": 18, \"color\": \"#FFFFFF\", \"selectedcolor\": \"#FFFF00\" },\n"
               "  \"list\": { \"font\": \"Open.ttf\", \"size\": 25, \"color\": \"#F0F0F0\" }\n"
               "}\n");
    root = json_parse("{\"label\":\"A\",\"type\":5}");
    expect(root && json_as_int(json_object_get(root, "type"), 0) == 5, "json type");
    expect(strcmp(json_as_string(json_object_get(root, "label")), "A") == 0, "json label");
    json_free(root);
    expect(json_parse("{\"a\":1,}") == NULL, "json rejects trailing comma");

    expect(theme_load(&theme, dir) == 0, "theme loads");
    expect(strcmp(theme.name, "Blueprint") == 0, "theme name");
    expect(theme.title_size == 36, "title size");
    expect(theme.list_size == 25, "list size");
    expect(theme.grid1x4 == 25 && theme.grid3x4 == 18, "grid sizes");
    expect(theme.hide_hints == 1 && theme.hide_icon_labels == 0, "hide labels");
    expect(theme.battery_visible == 1 && theme.battery_size == 11, "battery block");
    expect(theme.battery_color.r == 0xAA && theme.battery_color.g == 0xBB && theme.battery_color.b == 0xCC, "short color");
    expect(theme.page_color.r == 1 && theme.page_color.g == 2 && theme.page_color.b == 3, "page color");
    expect(theme.highlight.r == 122 && theme.highlight.g == 78 && theme.highlight.b == 214, "default highlight");
    expect(theme.background.r == 18 && theme.background.g == 22 && theme.background.b == 32, "default background");
    expect(theme_parse_color("#FFFFFF", &color) == 0 && color.r == 255, "full color");
    expect(theme_asset(&theme, "nope.png", asset, sizeof(asset)) == 0, "missing asset");
    {
        int selected;
        int scroll = 0;
        int page = 12;
        int cols = 4;
        for (selected = 0; selected < 40; selected++) {
            if (selected < scroll)
                scroll = selected;
            if (selected >= scroll + page)
                scroll = selected - page + 1;
            scroll = grid_page_scroll(selected, scroll, page, cols);
            expect(scroll % cols == 0, "grid scroll stays on a row");
            expect(selected >= scroll && selected < scroll + page, "grid selection stays on the page");
        }
        expect(grid_page_scroll(12, 1, 12, 4) == 4, "first cell of the next grid page");
        expect(grid_page_scroll(16, 5, 12, 4) == 8, "later first-column cell stays visible");
        expect(grid_page_scroll(8, 4, 12, 4) == 4, "visible grid cell does not jump");
    }
}

static void test_theme_discover(const char *root)
{
    char themes[512];
    char builtin[512];
    char pack[512];
    char lone[512];
    ThemeInfo found[8];
    const char *roots[1];
    int n;
    int i;
    int saw_builtin = 0;
    int saw_pack = 0;

    snprintf(themes, sizeof(themes), "%s/picker", root);
    snprintf(builtin, sizeof(builtin), "%s/builtin", themes);
    snprintf(pack, sizeof(pack), "%s/pack", themes);
    snprintf(lone, sizeof(lone), "%s/lone", root);
    mkdir(themes, 0755);
    mkdir(builtin, 0755);
    mkdir(pack, 0755);
    mkdir(lone, 0755);
    {
        char config[512];
        snprintf(config, sizeof(config), "%s/config.json", builtin);
        write_text(config, "{ \"name\": \"Builtin\", \"highlight\": \"#7A4ED6\", \"background\": \"#12141C\" }\n");
        snprintf(config, sizeof(config), "%s/config.json", pack);
        write_text(config, "{ \"name\": \"Super Pocket\" }\n");
        snprintf(config, sizeof(config), "%s/config.json", lone);
        write_text(config, "{ \"name\": \"Lone Pack\" }\n");
    }
    roots[0] = themes;
    n = theme_discover(roots, 1, found, 8);
    expect(n == 2, "two child themes");
    for (i = 0; i < n; i++) {
        if (strcmp(found[i].name, "Builtin") == 0)
            saw_builtin = 1;
        if (strcmp(found[i].name, "Super Pocket") == 0)
            saw_pack = 1;
    }
    expect(saw_builtin && saw_pack, "theme names come from config.json");
    {
        const char *both[2];
        both[0] = themes;
        both[1] = themes;
        n = theme_discover(both, 2, found, 8);
        expect(n == 2, "the same theme folder is listed once");
    }
    roots[0] = lone;
    n = theme_discover(roots, 1, found, 8);
    expect(n == 1 && strcmp(found[0].name, "Lone Pack") == 0, "root theme uses config name");
    {
        Theme loaded;
        expect(theme_load(&loaded, builtin) == 0, "highlight theme loads");
        expect(loaded.highlight.r == 0x7A && loaded.highlight.g == 0x4E && loaded.highlight.b == 0xD6, "highlight color");
        expect(loaded.background.r == 0x12 && loaded.background.g == 0x14 && loaded.background.b == 0x1C, "background color");
    }
}

static void test_catalog_and_lists(const char *root)
{
    char systems[512];
    char gb[512];
    char images[512];
    char rom[512];
    char quoted_rom[512];
    char state[512];
    char recent_path[512];
    char fav_path[512];
    Catalog catalog;
    GameList recents;
    GameList favorites;
    ListEntry entry;
    char command[768];
    char icon[32];
    const System *system;
    int i;

    snprintf(systems, sizeof(systems), "%s/es_systems.cfg", root);
    snprintf(gb, sizeof(gb), "%s/gb", root);
    snprintf(images, sizeof(images), "%s/gb/images", root);
    snprintf(rom, sizeof(rom), "%s/gb/Tetris.gb", root);
    snprintf(quoted_rom, sizeof(quoted_rom), "%s/gb/Dr. Mario.gb", root);
    snprintf(state, sizeof(state), "%s/state", root);
    mkdir(root, 0755);
    mkdir(state, 0755);
    mkdir(gb, 0755);
    mkdir(images, 0755);
    {
        char snes[512];
        snprintf(snes, sizeof(snes), "%s/snes", root);
        mkdir(snes, 0755);
    }
    write_text(systems,
               "<?xml version=\"1.0\"?>\n"
               "<systemList>\n"
               "<system>\n"
               "<name>gb</name><fullname>Game Boy</fullname>\n"
               "<path>/storage/roms/gb</path>\n"
               "<extension>.gb .gbc .zip</extension>\n"
               "<command>/usr/bin/runemu.sh %ROM% -P%SYSTEM% --core=%CORE% --emulator=%EMULATOR% --controllers=\"%CONTROLLERSCONFIG%\"</command>\n"
               "<theme>gb</theme>\n"
               "<emulators><emulator name=\"retroarch\"><cores><core default=\"true\">gambatte</core><core>mgba</core></cores></emulator></emulators>\n"
               "</system>\n"
               "<system>\n"
               "<name>snes</name><fullname>Super Nintendo</fullname>\n"
               "<path>/storage/roms/snes</path>\n"
               "<extension>.sfc .zip</extension>\n"
               "<command>/usr/bin/runemu.sh %ROM% -P%SYSTEM% --core=%CORE% --emulator=%EMULATOR%</command>\n"
               "<theme>snes</theme>\n"
               "<emulators><emulator name=\"retroarch\"><cores><core>snes9x</core></cores></emulator></emulators>\n"
               "</system>\n"
               "</systemList>\n");
    write_text(rom, "gb");
    write_text(quoted_rom, "gb");
    {
        char gamelist[512];
        char png[512];
        snprintf(gamelist, sizeof(gamelist), "%s/gamelist.xml", gb);
        snprintf(png, sizeof(png), "%s/Tetris.png", images);
        write_text(gamelist,
                   "<gameList><game><path>./Tetris.gb</path><name>Tetris DX</name><image>./images/Tetris.png</image></game></gameList>\n");
        write_text(png, "not-really-a-png");
    }

    catalog_init(&catalog);
    expect(catalog_load(&catalog, systems, root) == 2, "two systems");
    /* rom_prefix replaces /storage/roms, and root is the parent of roms, so pass root. */
    catalog_free(&catalog);
    catalog_init(&catalog);
    expect(catalog_load(&catalog, systems, root) == 2, "reload systems");
    system = catalog_find_system(&catalog, "gb");
    expect(system && strcmp(system->core, "gambatte") == 0, "default core");
    expect(system && strcmp(system->emulator, "retroarch") == 0, "emulator");
    expect(strcmp(catalog_find_system(&catalog, "snes")->core, "snes9x") == 0, "first core when no default");
    expect(catalog_extension_matches(".gb .zip", "Tetris.GB") == 1, "extension case");
    expect(catalog_extension_matches(".gb .zip", "notes.txt") == 0, "extension miss");
    catalog_onion_icon("snes", icon, sizeof(icon));
    expect(strcmp(icon, "sfc") == 0, "snes icon");
    catalog_onion_icon("megadrive", icon, sizeof(icon));
    expect(strcmp(icon, "md") == 0, "md icon");
    catalog_onion_icon("gb", icon, sizeof(icon));
    expect(strcmp(icon, "gb") == 0, "gb icon");
    catalog_onion_icon("unknownsys", icon, sizeof(icon));
    expect(strcmp(icon, "unknownsys") == 0, "unknown icon");

    expect(catalog_build_command(system, rom, command, sizeof(command)) == 0, "command builds");
    expect(strstr(command, "gambatte") != NULL, "command core");
    expect(strstr(command, "-Pgb") != NULL, "command system");
    expect(strstr(command, "Tetris.gb") != NULL, "command rom");
    expect(catalog_build_command(system, quoted_rom, command, sizeof(command)) == 0, "quoted command");
    expect(strstr(command, "'") != NULL, "shell quotes");

    expect(catalog_scan(&catalog, system, system->path) == 2, "two game boy roms");
    expect(strcmp(catalog.games[0].name, "Dr. Mario.gb") == 0 || strcmp(catalog.games[1].name, "Dr. Mario.gb") == 0, "plain name");
    {
        int found = 0;
        for (i = 0; i < catalog.game_count; i++) {
            if (strcmp(catalog.games[i].name, "Tetris DX") == 0 && strstr(catalog.games[i].image, "Tetris.png"))
                found = 1;
        }
        expect(found, "gamelist name and image");
    }

    snprintf(recent_path, sizeof(recent_path), "%s/recentlist.json", state);
    snprintf(fav_path, sizeof(fav_path), "%s/favourite.json", state);
    gamelist_init(&recents, recent_path);
    gamelist_init(&favorites, fav_path);
    list_entry_from_game(&entry, &catalog.games[0]);
    expect(gamelist_push_front(&recents, &entry) == 0, "push recent");
    list_entry_from_game(&entry, &catalog.games[1]);
    gamelist_push_front(&recents, &entry);
    list_entry_from_game(&entry, &catalog.games[0]);
    gamelist_push_front(&recents, &entry);
    expect(recents.count == 2, "recents deduped");
    expect(strcmp(recents.entries[0].rompath, catalog.games[0].path) == 0, "most recent first");
    expect(gamelist_save(&recents) == 0, "save recents");
    {
        GameList loaded;
        gamelist_init(&loaded, recent_path);
        expect(gamelist_load(&loaded) == 2, "reload recents");
        expect(strcmp(loaded.entries[0].label, recents.entries[0].label) == 0, "recent label roundtrip");
        expect(strstr(loaded.entries[0].command, "runemu.sh") != NULL, "recent command roundtrip");
    }
    list_entry_from_game(&entry, &catalog.games[0]);
    expect(gamelist_toggle(&favorites, &entry) == 1, "favorite on");
    expect(gamelist_toggle(&favorites, &entry) == 0, "favorite off");
    expect(gamelist_toggle(&favorites, &entry) == 1, "favorite on again");
    expect(gamelist_save(&favorites) == 0, "save favourite.json");
    expect(file_exists(fav_path), "favourite spelling");
    {
        char rebuilt[768];
        ListEntry bare;
        memset(&bare, 0, sizeof(bare));
        str_copy(bare.rompath, sizeof(bare.rompath), rom);
        str_copy(bare.system, sizeof(bare.system), "gb");
        expect(list_entry_command(&bare, &catalog, rebuilt, sizeof(rebuilt)) == 0, "rebuild command");
        expect(strstr(rebuilt, "gambatte") != NULL, "rebuilt core");
    }
    catalog_free(&catalog);
}

int main(void)
{
    char root[] = "/tmp/onion-launcher-test-XXXXXX";
    char theme[512];
    if (!mkdtemp(root)) {
        perror("mkdtemp");
        return 1;
    }
    snprintf(theme, sizeof(theme), "%s/theme", root);
    test_json_and_theme(theme);
    test_theme_discover(root);
    test_catalog_and_lists(root);
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
