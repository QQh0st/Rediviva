#include "about.h"
#include "bgm.h"
#include "catalog.h"
#include "clock.h"
#include "contrast.h"
#include "dsperate.h"
#include "eslist.h"
#include "hide.h"
#include "json.h"
#include "keyboard.h"
#include "lists.h"
#include "proc.h"
#include "ratings.h"
#include "services.h"
#include "theme.h"
#include "theme_create.h"
#include "upgrade.h"
#include "util.h"

#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failures = 0;

static void expect(int cond, const char *message)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", message);
        failures++;
    }
}

static void expect_max(int value, int max, const char *message)
{
    if (value > max) {
        fprintf(stderr, "FAIL %s (%d > %d)\n", message, value, max);
        failures++;
    }
}

static int png_wh(const char *path, int *width, int *height);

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
    char fonts[512];
    char dummy_font[576];
    Json *root;
    Theme theme;
    ThemeColor color;
    char asset[512];
    FILE *fontf;

    snprintf(config, sizeof(config), "%s/theme.json", dir);
    snprintf(fonts, sizeof(fonts), "%s/fonts", dir);
    mkdir(dir, 0755);
    mkdir(fonts, 0755);
    snprintf(dummy_font, sizeof(dummy_font), "%s/Open.ttf", fonts);
    fontf = fopen(dummy_font, "wb");
    if (fontf) {
        /* Minimal placeholder so file_exists succeeds; SDL not used in these tests. */
        fputs("OTTO", fontf);
        fclose(fontf);
    }
    write_text(config,
               "{\n"
               "  \"format\": 1,\n"
               "  \"name\": \"Blueprint\",\n"
               "  \"hideLabels\": { \"icons\": false, \"hints\": true },\n"
               "  \"colors\": {\n"
               "    \"background\": \"#121420\",\n"
               "    \"highlight\": \"#7A4ED6\",\n"
               "    \"title\": \"#FFFFFF\",\n"
               "    \"hint\": \"#112233\",\n"
               "    \"page\": \"#010203\",\n"
               "    \"total\": \"#00FF00\",\n"
               "    \"battery\": \"#AABBCC\",\n"
               "    \"grid\": \"#FFFFFF\",\n"
               "    \"gridSelected\": \"#FFFF00\",\n"
               "    \"list\": \"#F0F0F0\"\n"
               "  },\n"
               "  \"fonts\": {\n"
               "    \"title\": { \"file\": \"missing.ttf\", \"size\": 36, \"bold\": false, \"outline\": 0 },\n"
               "    \"hint\": { \"file\": \"Open.ttf\", \"size\": 40 },\n"
               "    \"list\": { \"file\": \"Open.ttf\", \"size\": 25, \"bold\": true, \"outline\": 0,\n"
               "               \"shadow\": { \"dx\": 1, \"dy\": 1, \"color\": \"#000000\", \"alpha\": 160 } },\n"
               "    \"grid\": { \"file\": \"Open.ttf\", \"size\": 22 },\n"
               "    \"battery\": { \"file\": \"Open.ttf\", \"size\": 11 }\n"
               "  },\n"
               "  \"battery\": { \"visible\": true },\n"
               "  \"layout\": { \"grid1x4\": 25, \"grid3x4\": 18 }\n"
               "}\n");
    root = json_parse("{\"label\":\"A\",\"type\":5}");
    expect(root && json_as_int(json_object_get(root, "type"), 0) == 5, "json type");
    expect(strcmp(json_as_string(json_object_get(root, "label")), "A") == 0, "json label");
    json_free(root);
    expect(json_parse("{\"a\":1,}") == NULL, "json rejects trailing comma");

    setenv("ONION_SHARE", dir, 1); /* no share fonts; Open.ttf is in theme fonts/ */
    expect(theme_load(&theme, dir) == 0, "theme loads");
    expect(strcmp(theme.name, "Blueprint") == 0, "theme name");
    expect(theme.title_size == 36, "title size");
    expect(theme.list_size == 25, "list size");
    expect(theme.list.bold == 1, "list bold");
    expect(theme.list.shadow.alpha == 160 && theme.list.shadow.dx == 1, "list shadow");
    expect(theme.grid1x4 == 25 && theme.grid3x4 == 18, "grid sizes");
    expect(theme.hide_hints == 1 && theme.hide_icon_labels == 0, "hide labels");
    expect(theme.battery_visible == 1 && theme.battery.size == 11, "battery block");
    expect(theme.clock_visible == 1 && theme.wifi_visible == 1, "clock and wifi default visible");
    expect(theme.battery_color.r == 0xAA && theme.battery_color.g == 0xBB && theme.battery_color.b == 0xCC, "short color");
    expect(theme.page_color.r == 1 && theme.page_color.g == 2 && theme.page_color.b == 3, "page color");
    expect(theme.highlight.r == 122 && theme.highlight.g == 78 && theme.highlight.b == 214, "highlight");
    expect(theme.background.r == 18 && theme.background.g == 20 && theme.background.b == 32, "background");
    expect(theme.grid_selected.r == 255 && theme.grid_selected.g == 255 && theme.grid_selected.b == 0, "custom gridSelected kept");
    expect(theme.icon.set == 0, "omitted icon color stays unset");
    expect(theme.osd_opacity == 85, "missing osd block keeps 85 percent");
    expect(theme.osd_fill.r == theme.highlight.r && theme.osd_fill.g == theme.highlight.g &&
               theme.osd_fill.b == theme.highlight.b,
           "osd fill falls back to highlight");
    expect(theme.osd_track.r == theme.background.r && theme.osd_track.b == theme.background.b,
           "osd track falls back to background");
    expect(theme.osd_border.r == 0x11 && theme.osd_border.g == 0x22 && theme.osd_border.b == 0x33,
           "osd border falls back to hint");
    expect(theme.osd_text.r == 255 && theme.osd_text.g == 255 && theme.osd_text.b == 255,
           "osd text falls back to title");
    expect(theme.osd_icon.r == 0x11 && theme.osd_icon.g == 0x22 && theme.osd_icon.b == 0x33,
           "osd icon falls back to hint when colors.icon is unset");
    expect(strstr(theme.list_font, "Open.ttf") != NULL, "list font from theme fonts/");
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
    char defdir[512];
    char pack[512];
    char lone[512];
    char onion_legacy[512];
    ThemeInfo found[8];
    const char *roots[1];
    int n;
    int i;
    int saw_default = 0;
    int saw_pack = 0;

    snprintf(themes, sizeof(themes), "%s/picker", root);
    snprintf(defdir, sizeof(defdir), "%s/default", themes);
    snprintf(pack, sizeof(pack), "%s/pack", themes);
    snprintf(lone, sizeof(lone), "%s/lone", root);
    snprintf(onion_legacy, sizeof(onion_legacy), "%s/OldOnion", themes);
    mkdir(themes, 0755);
    mkdir(defdir, 0755);
    mkdir(pack, 0755);
    mkdir(lone, 0755);
    mkdir(onion_legacy, 0755);
    {
        char config[512];
        snprintf(config, sizeof(config), "%s/theme.json", defdir);
        write_text(config,
                   "{ \"format\": 1, \"name\": \"Default\",\n"
                   "  \"colors\": { \"highlight\": \"#7A4ED6\", \"background\": \"#12141C\" } }\n");
        snprintf(config, sizeof(config), "%s/theme.json", pack);
        write_text(config, "{ \"format\": 1, \"name\": \"Super Pocket\" }\n");
        snprintf(config, sizeof(config), "%s/theme.json", lone);
        write_text(config, "{ \"format\": 1, \"name\": \"Lone Pack\" }\n");
        /* Legacy Onion pack: config.json only — must be ignored. */
        snprintf(config, sizeof(config), "%s/config.json", onion_legacy);
        write_text(config, "{ \"name\": \"Should Not Appear\" }\n");
    }
    roots[0] = themes;
    n = theme_discover(roots, 1, found, 8);
    expect(n == 2, "two child themes (legacy Onion skipped)");
    for (i = 0; i < n; i++) {
        if (strcmp(found[i].name, "Default") == 0)
            saw_default = 1;
        if (strcmp(found[i].name, "Super Pocket") == 0)
            saw_pack = 1;
        expect(strcmp(found[i].name, "Should Not Appear") != 0, "config.json-only theme ignored");
    }
    expect(saw_default && saw_pack, "theme names come from theme.json");
    {
        const char *both[2];
        both[0] = themes;
        both[1] = themes;
        n = theme_discover(both, 2, found, 8);
        expect(n == 2, "the same theme folder is listed once");
    }
    roots[0] = lone;
    n = theme_discover(roots, 1, found, 8);
    expect(n == 1 && strcmp(found[0].name, "Lone Pack") == 0, "root theme uses theme.json name");
    {
        Theme loaded;
        expect(theme_load(&loaded, defdir) == 0, "highlight theme loads");
        expect(loaded.highlight.r == 0x7A && loaded.highlight.g == 0x4E && loaded.highlight.b == 0xD6, "highlight color");
        expect(loaded.background.r == 0x12 && loaded.background.g == 0x14 && loaded.background.b == 0x1C, "background color");
        expect(strcmp(loaded.name, "Default") == 0, "default display name");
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
    catalog_onion_icon("ngpc", icon, sizeof(icon));
    expect(strcmp(icon, "ngp") == 0, "neo geo pocket color uses the ngp icon");
    catalog_onion_icon("pce-cd", icon, sizeof(icon));
    expect(strcmp(icon, "pcecd") == 0, "pc engine cd theme uses pcecd.png");
    catalog_onion_icon("tg-cd", icon, sizeof(icon));
    expect(strcmp(icon, "pcecd") == 0, "turbografx cd theme uses pcecd.png");
    catalog_onion_label("pce-cd", "", icon, sizeof(icon));
    expect(strcmp(icon, "PC Engine CD") == 0, "pce-cd label");
    catalog_onion_label("tg-cd", "", icon, sizeof(icon));
    expect(strcmp(icon, "TG-CD") == 0, "tg-cd label");
    catalog_onion_icon("sg-1000", icon, sizeof(icon));
    expect(strcmp(icon, "segasgone") == 0, "sg-1000 uses segasgone.png");
    catalog_onion_icon("supergrafx", icon, sizeof(icon));
    expect(strcmp(icon, "sgfx") == 0, "supergrafx uses sgfx.png");
    catalog_onion_icon("zxspectrum", icon, sizeof(icon));
    expect(strcmp(icon, "zxs") == 0, "zx spectrum uses zxs.png");
    catalog_onion_icon("pc", icon, sizeof(icon));
    expect(strcmp(icon, "dos") == 0, "dos theme id pc uses dos.png");
    catalog_onion_icon("satellaview", icon, sizeof(icon));
    expect(strcmp(icon, "satella") == 0, "satellaview uses satella.png");
    catalog_onion_icon("saturn", icon, sizeof(icon));
    expect(strcmp(icon, "saturn") == 0, "saturn uses its own art");
    catalog_onion_icon("genh", icon, sizeof(icon));
    expect(strcmp(icon, "md") == 0, "genh uses the genesis art");
    catalog_onion_icon("genesis-h", icon, sizeof(icon));
    expect(strcmp(icon, "genesis-h") == 0, "genesis-h is not a shipped theme id");
    catalog_onion_icon("megadrivejp", icon, sizeof(icon));
    expect(strcmp(icon, "md") == 0, "megadrive japan theme uses md.png");
    catalog_onion_icon("megadriveh", icon, sizeof(icon));
    expect(strcmp(icon, "md") == 0, "megadrive hacks use md.png");
    catalog_onion_icon("nesh", icon, sizeof(icon));
    expect(strcmp(icon, "fc") == 0, "nes hacks use fc.png");
    catalog_onion_icon("snesh", icon, sizeof(icon));
    expect(strcmp(icon, "sfc") == 0, "snes hacks use sfc.png");
    catalog_onion_icon("snes-msu1", icon, sizeof(icon));
    expect(strcmp(icon, "sfc") == 0, "msu-1 uses sfc.png");
    catalog_onion_icon("gbh", icon, sizeof(icon));
    expect(strcmp(icon, "gb") == 0, "gb hacks use gb.png");
    catalog_onion_icon("gbch", icon, sizeof(icon));
    expect(strcmp(icon, "gbc") == 0, "gbc hacks use gbc.png");
    catalog_onion_icon("ggh", icon, sizeof(icon));
    expect(strcmp(icon, "gg") == 0, "game gear hacks use gg.png");
    catalog_onion_icon("gbah", icon, sizeof(icon));
    expect(strcmp(icon, "gba") == 0, "gba hacks use gba.png");
    catalog_onion_icon("gbav", icon, sizeof(icon));
    expect(strcmp(icon, "gba") == 0, "gba video uses gba.png");
    catalog_onion_label("psp", "PlayStation Portable", icon, sizeof(icon));
    expect(strcmp(icon, "PSP") == 0, "psp caption is PSP");
    catalog_onion_icon("videopac", icon, sizeof(icon));
    expect(strcmp(icon, "ody") == 0, "videopac stays on ody.png");
    catalog_onion_icon("vdp", icon, sizeof(icon));
    expect(strcmp(icon, "vdp") == 0, "vdp is not remapped");
    catalog_onion_icon("unknownsys", icon, sizeof(icon));
    expect(strcmp(icon, "unknownsys") == 0, "unknown icon");
    catalog_onion_label("gb", "Game Boy", icon, sizeof(icon));
    expect(strcmp(icon, "GB") == 0, "gb label");
    catalog_onion_label("ngp", "Neo Geo Pocket", icon, sizeof(icon));
    expect(strcmp(icon, "NG Pocket") == 0, "ngp label");
    catalog_onion_label("ngpc", "Neo Geo Pocket Color", icon, sizeof(icon));
    expect(strcmp(icon, "NG Pocket") == 0, "ngpc label");
    catalog_display_name("Atomic Punk (USA).gb", icon, sizeof(icon));
    expect(strcmp(icon, "Atomic Punk (USA)") == 0, "rom extension is hidden");
    catalog_display_name("Dr. Mario.gb", icon, sizeof(icon));
    expect(strcmp(icon, "Dr. Mario") == 0, "dot in the title stays");
    catalog_display_name("Tetris DX", icon, sizeof(icon));
    expect(strcmp(icon, "Tetris DX") == 0, "gamelist name stays");
    catalog_onion_label("md", "Mega Drive", icon, sizeof(icon));
    expect(strcmp(icon, "Genesis") == 0, "genesis label");
    catalog_onion_label("music", "Music Player", icon, sizeof(icon));
    expect(strcmp(icon, "Music Player") == 0, "unknown label stays");
    {
        System named;
        memset(&named, 0, sizeof(named));
        str_copy(named.name, sizeof(named.name), "wonderswan");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "WonderSwan") == 0, "wonderswan label");
        str_copy(named.name, sizeof(named.name), "wonderswancolor");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "WonderSwan Color") == 0, "wonderswan color label");
        str_copy(named.name, sizeof(named.name), "snes");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "SNES") == 0, "snes label");
        str_copy(named.name, sizeof(named.name), "sfc");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Super Famicom") == 0, "super famicom label");
        str_copy(named.name, sizeof(named.name), "snesmsu1");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "SNES MSU-1") == 0, "snes msu-1 label");
        str_copy(named.name, sizeof(named.name), "nes");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "NES") == 0, "nes label");
        str_copy(named.name, sizeof(named.name), "famicom");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Famicom") == 0, "famicom label");
        str_copy(named.name, sizeof(named.name), "genesis");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Genesis") == 0, "genesis system label");
        str_copy(named.name, sizeof(named.name), "megadrive");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Mega Drive") == 0, "mega drive label");
        str_copy(named.name, sizeof(named.name), "megadrive-japan");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Mega Drive JP") == 0, "mega drive japan label");
        str_copy(named.name, sizeof(named.name), "ngpc");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "NG Pocket Color") == 0, "ng pocket color label");
        str_copy(named.name, sizeof(named.name), "gbav");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "GBA Video") == 0, "gba video label");
        str_copy(named.name, sizeof(named.name), "atari2600");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Atari 2600") == 0, "atari 2600 label");
        str_copy(named.name, sizeof(named.name), "atari800");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Atari 800") == 0, "atari 800 label");
        str_copy(named.name, sizeof(named.name), "arcade");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "Arcade") == 0, "arcade label");
        str_copy(named.name, sizeof(named.name), "fbn");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "FinalBurn Neo") == 0, "finalburn neo label");
        str_copy(named.name, sizeof(named.name), "mame");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "MAME") == 0, "mame label");
        str_copy(named.name, sizeof(named.name), "chip-8");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "CHIP-8") == 0, "chip-8 label");
        str_copy(named.name, sizeof(named.name), "scv");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "SCV") == 0, "scv label");
        str_copy(named.name, sizeof(named.name), "fds");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "FDS") == 0, "fds label");
        str_copy(named.name, sizeof(named.name), "n64dd");
        catalog_system_label(&named, icon, sizeof(icon));
        expect(strcmp(icon, "N64DD") == 0, "n64dd label");
        catalog_xml_decode("Game &amp; Watch", icon, sizeof(icon));
        expect(strcmp(icon, "Game & Watch") == 0, "xml entity in a system name");
    }

    expect(catalog_build_command(system, rom, command, sizeof(command)) == 0, "command builds");
    expect(strstr(command, "gambatte") != NULL, "command core");
    expect(strstr(command, "-Pgb") != NULL, "command system");
    expect(strstr(command, "Tetris.gb") != NULL, "command rom");
    expect(catalog_build_command(system, quoted_rom, command, sizeof(command)) == 0, "quoted command");
    expect(strstr(command, "'") != NULL, "shell quotes");
    expect(catalog_direct_launch("/usr/bin/foot '/storage/.config/modules/Remove ._ Files.sh'", command, sizeof(command)) == 1, "foot script is direct");
    expect(strcmp(command, "/storage/.config/modules/Remove ._ Files.sh") == 0, "foot script path");
    expect(catalog_direct_launch("/usr/bin/run -F '/storage/roms/ports/PortMaster.sh'", command, sizeof(command)) == 1, "run -F script is direct");
    expect(catalog_direct_launch("/usr/bin/runemu.sh '/storage/roms/gb/Tetris.gb' -Pgb --core=gambatte --emulator=retroarch", command, sizeof(command)) == 0, "runemu stays a shell command");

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
    catalog_find_image(rom, command, sizeof(command));
    expect(strstr(command, "Tetris.png") != NULL, "rom art is found beside the file");
    catalog_find_image(quoted_rom, command, sizeof(command));
    expect(command[0] == '\0', "missing art stays empty");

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

static void test_services(void)
{
    const char *cfg =
        "ssh.enabled=1\n"
        "samba.enabled=0\n"
        "# syncthing.enabled=1\n"
        "simplehttp.enabled=1\n"
        "wifi.enabled=1\n";
    ServicePlan plan;
    const ServiceDef *ssh = service_by_id("ssh");
    const ServiceDef *samba = service_by_id("samba");
    const ServiceDef *sync = service_by_id("syncthing");
    const ServiceDef *web = service_by_id("web");

    expect(service_count() == 4, "four services");
    expect(service_setting_enabled("1") == 1, "one is enabled");
    expect(service_setting_enabled(" 1\n") == 1, "trimmed one");
    expect(service_setting_enabled("0") == 0, "zero is disabled");
    expect(service_setting_enabled("10") == 0, "ten is not one");
    expect(service_setting_enabled("") == 0, "empty is disabled");
    expect(service_setting_enabled(NULL) == 0, "missing is disabled");
    expect(service_cfg_enabled(cfg, "ssh.enabled") == 1, "ssh on in cfg");
    expect(service_cfg_enabled(cfg, "samba.enabled") == 0, "samba off in cfg");
    expect(service_cfg_enabled(cfg, "syncthing.enabled") == 0, "comment is not a setting");
    expect(service_cfg_enabled(cfg, "simplehttp.enabled") == 1, "web on in cfg");
    expect(service_cfg_enabled(cfg, "tailscale.enabled") == 0, "unknown key");
    expect(ssh && samba && sync && web, "known service ids");
    expect(service_plan_toggle(ssh, 1, &plan) == 0, "plan ssh off");
    expect(strcmp(plan.setting, "ssh.enabled") == 0 && strcmp(plan.value, "0") == 0, "ssh setting off");
    expect(plan.start == 0 && plan.conf_present == 0, "ssh stop and drop conf");
    expect(strcmp(plan.conf_path, "/storage/.cache/services/sshd.conf") == 0, "sshd conf path");
    expect(plan.unit_count == 1 && strcmp(plan.units[0], "sshd") == 0, "sshd unit");
    expect(plan.samba_runtime == 0, "ssh skips samba runtime");
    expect(strstr(plan.conf_path, "disabled") == NULL, "ssh does not write a disabled flag");
    expect(service_plan_toggle(samba, 0, &plan) == 0, "plan samba on");
    expect(strcmp(plan.value, "1") == 0 && plan.start == 1 && plan.samba_runtime == 1, "samba starts with runtime");
    expect(plan.conf_present == 1 && strcmp(plan.conf_path, "/storage/.cache/services/smb.conf") == 0, "samba conf");
    expect(strstr(plan.conf_path, "samba.disabled") == NULL, "samba does not write samba.disabled");
    expect(plan.unit_count == 2 && strcmp(plan.units[0], "nmbd") == 0 && strcmp(plan.units[1], "smbd") == 0, "samba units");
    expect(service_plan_toggle(sync, 1, &plan) == 0, "plan syncthing off");
    expect(strcmp(plan.setting, "syncthing.enabled") == 0 && plan.conf_present == -1, "syncthing has no cache file");
    expect(plan.unit_count == 1 && strcmp(plan.units[0], "syncthing") == 0, "syncthing unit");
    expect(service_plan_toggle(web, 0, &plan) == 0, "plan web on");
    expect(strcmp(plan.setting, "simplehttp.enabled") == 0 && strcmp(plan.value, "1") == 0, "web setting on");
    expect(plan.conf_present == -1 && plan.conf_path[0] == '\0', "web has no cache file");
    expect(strcmp(plan.units[0], "simple-http-server") == 0, "web unit");
    expect(strcmp(service_badge(1), "Enabled") == 0 && strcmp(service_badge(0), "Disabled") == 0, "service badges");
    expect(service_plan_toggle(NULL, 1, &plan) != 0, "plan rejects null");
    expect(service_menu_count() == 5, "four toggles plus USB transfer");
    expect(service_menu_is_toggle(3) == 1, "web server stays a toggle");
    expect(strcmp(service_menu_id(3), "web") == 0, "web id");
    expect(strcmp(service_menu_label(3), "Web Server") == 0, "web label");
    expect(service_menu_is_toggle(4) == 0, "USB transfer is not a toggle");
    expect(strcmp(service_menu_id(4), "usb-mtp") == 0, "USB transfer id");
    expect(strcmp(service_menu_label(4), "Transfer Your Games Over USB (MTP)") == 0, "USB transfer label");
    expect(service_by_id("usb-mtp") == NULL, "USB transfer is not a saved service");
    expect(service_menu_id(5) == NULL && service_menu_label(5) == NULL, "menu ends after USB transfer");
    expect(service_menu_is_toggle(5) == 0 && service_menu_is_toggle(-1) == 0, "out of range is not a toggle");
}

static void test_font_resolution(const char *root)
{
    char theme_dir[512];
    char share[512];
    char fonts_theme[576];
    char fonts_share[576];
    char path[576];
    char cfg[576];
    Theme theme;
    FILE *f;

    snprintf(theme_dir, sizeof(theme_dir), "%s/font-theme", root);
    snprintf(share, sizeof(share), "%s/share", root);
    snprintf(fonts_theme, sizeof(fonts_theme), "%s/fonts", theme_dir);
    snprintf(fonts_share, sizeof(fonts_share), "%s/fonts", share);
    mkdir(theme_dir, 0755);
    mkdir(fonts_theme, 0755);
    mkdir(share, 0755);
    mkdir(fonts_share, 0755);

    /* Theme-local font wins. */
    f = fopen((snprintf(path, sizeof(path), "%s/unispace.ttf", fonts_theme), path), "wb");
    if (f) { fputs("FONT", f); fclose(f); }
    f = fopen((snprintf(path, sizeof(path), "%s/Exo2-Bold.ttf", fonts_share), path), "wb");
    if (f) { fputs("EXO2", f); fclose(f); }
    f = fopen((snprintf(path, sizeof(path), "%s/other.ttf", fonts_share), path), "wb");
    if (f) { fputs("OTH", f); fclose(f); }

    expect(theme_resolve_font(theme_dir, share, "unispace.ttf", path, sizeof(path)) == 0, "resolve theme fonts/");
    expect(strstr(path, "/font-theme/fonts/unispace.ttf") != NULL, "theme fonts path");

    expect(theme_resolve_font(theme_dir, share, "other.ttf", path, sizeof(path)) == 0, "resolve share fonts/");
    expect(strstr(path, "/share/fonts/other.ttf") != NULL, "share fonts path");

    expect(theme_resolve_font(theme_dir, share, "/mnt/SDCARD/miyoo/app/wqy.ttc", path, sizeof(path)) != 0,
           "reject absolute font path");
    expect(theme_resolve_font(theme_dir, share, "../evil.ttf", path, sizeof(path)) != 0,
           "reject relative font path");

    /* Missing basename falls through to Exo2 in share. */
    expect(theme_resolve_font(theme_dir, share, "missing.ttf", path, sizeof(path)) == 0, "fallback Exo2");
    expect(strstr(path, "Exo2-Bold.ttf") != NULL, "Exo2 fallback path");

    /* Liberation is searched before Noto. A typo still ends at Exo 2,
       even when Noto and Liberation Bold are installed. */
    {
        char launcher[576];
        char liberation[576];
        char noto[576];
        snprintf(launcher, sizeof(launcher), "%s/launcher-fonts", root);
        snprintf(liberation, sizeof(liberation), "%s/liberation-fonts", root);
        snprintf(noto, sizeof(noto), "%s/noto-fonts", root);
        mkdir(launcher, 0755);
        mkdir(liberation, 0755);
        mkdir(noto, 0755);
        f = fopen((snprintf(path, sizeof(path), "%s/Roboto-Regular.ttf", launcher), path), "wb");
        if (f) { fputs("ROB", f); fclose(f); }
        f = fopen((snprintf(path, sizeof(path), "%s/LiberationSans-Regular.ttf", liberation), path), "wb");
        if (f) { fputs("LIB", f); fclose(f); }
        f = fopen((snprintf(path, sizeof(path), "%s/LiberationSans-Bold.ttf", liberation), path), "wb");
        if (f) { fputs("LIBB", f); fclose(f); }
        f = fopen((snprintf(path, sizeof(path), "%s/NotoSansCJKsc-Regular.otf", noto), path), "wb");
        if (f) { fputs("NOTO", f); fclose(f); }
        setenv("ONION_FONT_LAUNCHER", launcher, 1);
        setenv("ONION_FONT_LIBERATION", liberation, 1);
        setenv("ONION_FONT_NOTO", noto, 1);

        expect(theme_resolve_font(theme_dir, share, "Roboto-Regular.ttf", path, sizeof(path)) == 0,
               "resolve Roboto from launcher fonts");
        expect(strstr(path, "/launcher-fonts/Roboto-Regular.ttf") != NULL, "Roboto launcher path");

        expect(theme_resolve_font(theme_dir, share, "LiberationSans-Regular.ttf", path, sizeof(path)) == 0,
               "resolve Liberation by name");
        expect(strstr(path, "/liberation-fonts/LiberationSans-Regular.ttf") != NULL, "Liberation path");
        expect(strstr(path, "NotoSans") == NULL, "Liberation name is not Noto");

        expect(theme_resolve_font(theme_dir, share, "NotoSansCJKsc-Regular.otf", path, sizeof(path)) == 0,
               "resolve Noto by name");
        expect(strstr(path, "/noto-fonts/NotoSansCJKsc-Regular.otf") != NULL, "Noto path");

        expect(theme_resolve_font(theme_dir, share, "not-a-font.ttf", path, sizeof(path)) == 0,
               "misspelled name still resolves");
        expect(strstr(path, "Exo2-Bold.ttf") != NULL, "misspelled name ends at Exo 2");
        expect(strstr(path, "NotoSans") == NULL, "misspelled name is not Noto");
        expect(strstr(path, "Liberation") == NULL, "misspelled name is not Liberation Bold");

        unsetenv("ONION_FONT_LAUNCHER");
        unsetenv("ONION_FONT_LIBERATION");
        unsetenv("ONION_FONT_NOTO");
    }

    snprintf(cfg, sizeof(cfg), "%s/theme.json", theme_dir);
    write_text(cfg,
               "{ \"format\": 1, \"name\": \"T\",\n"
               "  \"fonts\": { \"list\": { \"file\": \"/mnt/SDCARD/miyoo/app/wqy-microhei.ttc\", \"size\": 24, \"bold\": true } } }\n");
    setenv("ONION_SHARE", share, 1);
    expect(theme_load(&theme, theme_dir) == 0, "theme loads with rejected absolute list font");
    expect(strstr(theme.list_font, "/mnt/SDCARD/") == NULL, "absolute path not kept");
    expect(strstr(theme.list_font, "Exo2-Bold.ttf") != NULL, "rejected path falls back to Exo2");
    expect(theme.list.bold == 1, "list bold preserved");
}

static double test_lin(unsigned char channel)
{
    double value = channel / 255.0;
    if (value <= 0.04045)
        return value / 12.92;
    return pow((value + 0.055) / 1.055, 2.4);
}

static int contrast_centi(unsigned char r1, unsigned char g1, unsigned char b1,
                          unsigned char r2, unsigned char g2, unsigned char b2)
{
    double left = 0.2126 * test_lin(r1) + 0.7152 * test_lin(g1) + 0.0722 * test_lin(b1);
    double right = 0.2126 * test_lin(r2) + 0.7152 * test_lin(g2) + 0.0722 * test_lin(b2);
    double hi = left > right ? left : right;
    double lo = left > right ? right : left;
    return (int)(((hi + 0.05) / (lo + 0.05)) * 100.0 + 0.5);
}

static int font_has_table(const char *path, const char tag[4])
{
    FILE *file;
    unsigned char header[12];
    unsigned char rec[16];
    unsigned tables;
    unsigned i;
    file = fopen(path, "rb");
    if (!file)
        return -1;
    if (fread(header, 1, 12, file) != 12) {
        fclose(file);
        return -1;
    }
    tables = ((unsigned)header[4] << 8) | header[5];
    for (i = 0; i < tables; i++) {
        if (fread(rec, 1, 16, file) != 16) {
            fclose(file);
            return -1;
        }
        if (memcmp(rec, tag, 4) == 0) {
            fclose(file);
            return 1;
        }
    }
    fclose(file);
    return 0;
}

static void test_default_palette(void)
{
    const char *dir = NULL;
    Theme theme;
    char ofl[256];
    char face[256];
    char *text;
    const char *font_root;
    static const char *faces[] = {"Roboto-Regular.ttf", "Roboto-Medium.ttf", "Roboto-Bold.ttf"};
    int i;
    if (file_exists("themes/default/theme.json"))
        dir = "themes/default";
    else if (file_exists("sources/themes/default/theme.json"))
        dir = "sources/themes/default";
    expect(dir != NULL, "shipped Default theme.json is reachable");
    if (!dir)
        return;
    setenv("ONION_SHARE", dir[0] == 't' ? "." : "sources", 1);
    expect(theme_load(&theme, dir) == 0, "Default theme loads");
    expect(strcmp(theme.name, "Default") == 0, "Default name");
    expect(theme.background.r == 0x2B && theme.background.g == 0x2A && theme.background.b == 0x28, "charcoal background");
    expect(theme.highlight.r == 0xE8 && theme.highlight.g == 0xA0 && theme.highlight.b == 0xCC, "orchid highlight");
    expect(theme.list_color.r == 0xF4 && theme.list_color.g == 0xEB && theme.list_color.b == 0xDD, "ivory list");
    expect(theme.title_color.r == 0xF4 && theme.title_color.g == 0xEB && theme.title_color.b == 0xDD, "ivory title");
    expect(theme.hint_color.r == 0xD8 && theme.hint_color.g == 0xBC && theme.hint_color.b == 0x7E, "gold hint");
    expect(theme.page_color.r == 0xD8 && theme.battery_color.r == 0xD8 && theme.grid_color.r == 0xF4, "page battery grid");
    expect(theme.battery_green.r == 139 && theme.battery_green.g == 195 && theme.battery_green.b == 74,
           "battery green is the fill already drawn on the widget");
    expect(theme.battery_amber.r == 242 && theme.battery_amber.g == 193 && theme.battery_amber.b == 78,
           "battery amber is the fill already drawn on the widget");
    expect(theme.battery_red.r == 229 && theme.battery_red.g == 96 && theme.battery_red.b == 77,
           "battery red is the fill already drawn on the widget");
    expect(theme.grid_selected.r == 0x2B && theme.grid_selected.g == 0x2A && theme.grid_selected.b == 0x28, "charcoal on fill");
    expect(theme.icon.set == 1 && theme.icon.r == 0xD8 && theme.icon.g == 0xBC && theme.icon.b == 0x7E, "gold icons");
    expect(theme.osd_opacity == 85, "Default OSD opacity is 85");
    expect(theme.osd_fill.r == 0xE8 && theme.osd_fill.g == 0xA0 && theme.osd_fill.b == 0xCC, "Default OSD fill is highlight");
    expect(theme.osd_track.r == 0x2B && theme.osd_track.g == 0x2A && theme.osd_track.b == 0x28, "Default OSD track is background");
    expect(theme.osd_border.r == 0xD8 && theme.osd_border.g == 0xBC && theme.osd_border.b == 0x7E, "Default OSD border is hint");
    expect(theme.osd_text.r == 0xF4 && theme.osd_text.g == 0xEB && theme.osd_text.b == 0xDD, "Default OSD text is title");
    expect(theme.osd_icon.r == 0xD8 && theme.osd_icon.g == 0xBC && theme.osd_icon.b == 0x7E, "Default OSD icon uses colors.icon");
    expect(theme.list.bold == 0 && theme.title.bold == 0, "Default does not faux-bold Roboto");
    expect(strstr(theme.list.name, "Roboto-Regular.ttf") != NULL, "list face is Roboto Regular");
    expect(strstr(theme.title.name, "Roboto-Medium.ttf") != NULL, "title face is Roboto Medium");
    expect(strstr(theme.battery.name, "Roboto-Medium.ttf") != NULL, "battery face is Roboto Medium");
    expect(strstr(theme.list.file, "Roboto-Regular.ttf") != NULL, "Roboto Regular resolved");
    expect(contrast_centi(0xF4, 0xEB, 0xDD, 0x2B, 0x2A, 0x28) == 1214, "ivory/charcoal 12.14");
    expect(contrast_centi(0xE8, 0xA0, 0xCC, 0x2B, 0x2A, 0x28) == 705, "pink/charcoal 7.05");
    expect(contrast_centi(0xD8, 0xBC, 0x7E, 0x2B, 0x2A, 0x28) == 779, "gold/charcoal 7.79");
    expect(contrast_centi(0xF4, 0xEB, 0xDD, 0xE8, 0xA0, 0xCC) < 450, "ivory on pink fails");
    expect(contrast_centi(0x2B, 0x2A, 0x28, 0xE8, 0xA0, 0xCC) >= 450, "charcoal on pink passes");
    expect(contrast_centi(255, 107, 107, 0x2B, 0x2A, 0x28) >= 450, "error red on charcoal");
    expect(contrast_centi(0x7A, 0x1C, 0x28, 0xE8, 0xA0, 0xCC) >= 450, "error red on pink");
    expect(contrast_centi(46, 184, 92, 0x2B, 0x2A, 0x28) >= 450, "ok green on charcoal");
    expect(contrast_centi(0x0A, 0x4F, 0x22, 0xE8, 0xA0, 0xCC) >= 450, "ok green on pink");
    expect(contrast_centi(0, 255, 215, 0x2B, 0x2A, 0x28) >= 450, "adjuster cyan on charcoal");
    expect(contrast_centi(0x0E, 0x4F, 0x4A, 0xE8, 0xA0, 0xCC) >= 450, "adjuster teal on pink");
    font_root = dir[0] == 't' ? "fonts" : "sources/fonts";
    for (i = 0; i < 3; i++) {
        snprintf(face, sizeof(face), "%s/%s", font_root, faces[i]);
        expect(file_exists(face), "Roboto static file shipped");
        expect(font_has_table(face, "fvar") == 0, "Roboto file is not a variable font");
        expect(font_has_table(face, "glyf") == 1, "Roboto file has TrueType outlines");
    }
    snprintf(ofl, sizeof(ofl), "%s/Roboto-OFL.txt", font_root);
    text = read_file(ofl, NULL);
    expect(text && strncmp(text, "Copyright 2011 The Roboto Project Authors", 40) == 0, "Roboto OFL copyright");
    expect(text && strstr(text, "SIL OPEN FONT LICENSE Version 1.1") != NULL, "Roboto OFL 1.1");
    free(text);
    snprintf(face, sizeof(face), "%s/Exo2-Bold.ttf", font_root);
    expect(file_exists(face), "Exo 2 still shipped");
    snprintf(face, sizeof(face), "%s/OFL.txt", font_root);
    expect(file_exists(face), "Exo 2 OFL still shipped");
    expect(strcmp(theme.asset_background, "backgrounds/home.png") == 0, "menu background asset unchanged");
    expect(strstr(theme.asset_background, "rediviva-art-deco") == NULL, "branding jpeg is not the menu background");
}

static void test_branding_jpeg(void)
{
    const char *path = "branding/rediviva-art-deco.jpg";
    const char *expect_sha = "5e2554ecfeecd3e81059e3fb05ba29d02a43066bb42409fa14bc3cc2ec7912f2";
    char cmd[768];
    char line[128];
    FILE *pipe;
    size_t len = 0;
    char *bytes;
    unsigned char magic[4];
    if (!file_exists(path) && file_exists("sources/branding/rediviva-art-deco.jpg"))
        path = "sources/branding/rediviva-art-deco.jpg";
    bytes = read_file(path, &len);
    expect(bytes != NULL && len == 275754, "branding jpeg size");
    if (!bytes)
        return;
    memcpy(magic, bytes, 4);
    expect(magic[0] == 0xFF && magic[1] == 0xD8 && magic[2] == 0xFF && magic[3] == 0xE0, "branding jpeg magic");
    expect(memmem(bytes, len, "Grok Imagine", 12) != NULL, "c2pa software agent");
    expect(memmem(bytes, len, "trainedAlgorithmicMedia", 24) != NULL, "c2pa digital source type");
    expect(memmem(bytes, len, "SpaceXAI", 8) != NULL, "c2pa author");
    expect(memmem(bytes, len, "c2pa.created", 12) != NULL, "c2pa created action");
    free(bytes);
    snprintf(cmd, sizeof(cmd), "sha256sum %s", path);
    pipe = popen(cmd, "r");
    expect(pipe != NULL, "sha256sum starts");
    if (!pipe)
        return;
    line[0] = '\0';
    expect(fgets(line, (int)sizeof(line), pipe) != NULL, "sha256sum output");
    pclose(pipe);
    expect(strncmp(line, expect_sha, 64) == 0, "branding jpeg sha256");
    {
        char note_path[512];
        char *note;
        const char *slash = strrchr(path, '/');
        if (slash) {
            snprintf(note_path, sizeof(note_path), "%.*s/PROVENANCE.txt", (int)(slash - path), path);
        } else {
            snprintf(note_path, sizeof(note_path), "PROVENANCE.txt");
        }
        note = read_file(note_path, NULL);
        expect(note && strstr(note, "Rediviva Art Deco bitterroot — Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0.") != NULL, "poster attribution");
        expect(note && strstr(note, "Grok Imagine") != NULL, "poster stays generated-media provenance");
        free(note);
        if (slash)
            snprintf(note_path, sizeof(note_path), "%.*s/CC-BY-4.0.txt", (int)(slash - path), path);
        else
            snprintf(note_path, sizeof(note_path), "CC-BY-4.0.txt");
        note = read_file(note_path, NULL);
        expect(note && strstr(note, "Attribution 4.0 International") != NULL, "poster license text");
        free(note);
    }
}

static int page_skip(int index, void *user)
{
    const int *flags = user;
    return flags[index];
}

static void test_clock_and_paging(void)
{
    struct tm tm;
    struct tm utc;
    TzEntry *zones;
    int count;
    int i;
    int chicago = -1;
    int salem = -1;
    int kolkata = -1;
    int saw_utc = 0;
    char label[96];
    char offset[16];
    char text[48];
    int selected;
    int scroll;
    int flags[8];
    time_t now;

    expect(days_in_month(2026, 2) == 28, "2026 is not a leap year");
    expect(days_in_month(2024, 2) == 29, "2024 is a leap year");
    expect(days_in_month(2000, 2) == 29, "2000 is a leap year");
    expect(days_in_month(1900, 2) == 28, "1900 is not a leap year");
    expect(days_in_month(2026, 11) == 30, "November has 30 days");

    memset(&tm, 0, sizeof(tm));
    tm.tm_year = 2026 - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 31;
    clock_nudge_field(&tm, CLOCK_EDIT_DATE, 0, 1, 0);
    expect(tm.tm_mon == 1 && tm.tm_mday == 28, "Jan 31 steps to Feb 28 in 2026");
    tm.tm_year = 2024 - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 31;
    clock_nudge_field(&tm, CLOCK_EDIT_DATE, 0, 1, 0);
    expect(tm.tm_mon == 1 && tm.tm_mday == 29, "Jan 31 steps to Feb 29 in 2024");
    tm.tm_mon = 1;
    tm.tm_mday = 29;
    clock_nudge_field(&tm, CLOCK_EDIT_DATE, 2, 1, 0);
    expect(tm.tm_year == 2025 - 1900 && tm.tm_mday == 28, "Feb 29 year step clamps the day");

    tm.tm_hour = 23;
    tm.tm_min = 59;
    clock_nudge_field(&tm, CLOCK_EDIT_TIME, 0, 1, 0);
    expect(tm.tm_hour == 12, "11 PM hour wraps to 12 PM");
    clock_nudge_field(&tm, CLOCK_EDIT_TIME, 2, 1, 0);
    expect(tm.tm_hour == 0, "PM flips to AM");
    clock_nudge_field(&tm, CLOCK_EDIT_TIME, 1, 1, 0);
    expect(tm.tm_min == 0, "minute 59 wraps to 0");
    tm.tm_hour = 0;
    clock_nudge_field(&tm, CLOCK_EDIT_TIME, 0, -1, 1);
    expect(tm.tm_hour == 23, "24-hour 0 wraps to 23");

    tz_label_from_id("America/Chicago", label, sizeof(label));
    expect(strcmp(label, "Chicago (America)") == 0, "Chicago label");
    tz_label_from_id("America/North_Dakota/New_Salem", label, sizeof(label));
    expect(strcmp(label, "New Salem (America/North Dakota)") == 0, "New Salem label");
    tz_format_offset(0, offset, sizeof(offset));
    expect(strcmp(offset, "UTC") == 0, "zero offset");
    tz_format_offset(-360, offset, sizeof(offset));
    expect(strcmp(offset, "UTC-6") == 0, "hour offset");
    tz_format_offset(330, offset, sizeof(offset));
    expect(strcmp(offset, "UTC+5:30") == 0, "minute offset");

    memset(&tm, 0, sizeof(tm));
    tm.tm_year = 2026 - 1900;
    tm.tm_mon = 10;
    tm.tm_mday = 17;
    tm.tm_hour = 14;
    tm.tm_min = 35;
    clock_format_time(&tm, 0, text, sizeof(text));
    expect(strcmp(text, "2:35 PM") == 0, "12-hour time");
    clock_format_time(&tm, 1, text, sizeof(text));
    expect(strcmp(text, "14:35") == 0, "24-hour time");
    clock_format_date(&tm, text, sizeof(text));
    expect(strcmp(text, "Nov 17, 2026") == 0, "date line");

    memset(&utc, 0, sizeof(utc));
    utc.tm_year = 2026 - 1900;
    utc.tm_mon = 10;
    utc.tm_mday = 17;
    utc.tm_hour = 20;
    utc.tm_min = 35;
    now = timegm(&utc);
    zones = calloc(640, sizeof(TzEntry));
    expect(zones != NULL, "zone buffer");
    if (!zones)
        return;
    count = tz_load(zones, 640, now);
    expect(count > 300, "zone list is the full set");
    for (i = 0; i < count; i++) {
        expect(strncmp(zones[i].id, "Etc/", 4) != 0, "no Etc zone");
        expect(strcmp(zones[i].id, "Factory") != 0, "no Factory zone");
        if (i > 0)
            expect(zones[i].offset_min > zones[i - 1].offset_min ||
                       (zones[i].offset_min == zones[i - 1].offset_min &&
                        strcasecmp(zones[i].label, zones[i - 1].label) >= 0),
                   "zones sorted west to east then by name");
        if (strcmp(zones[i].id, "UTC") == 0)
            saw_utc++;
        if (strcmp(zones[i].id, "America/Chicago") == 0)
            chicago = i;
        if (strcmp(zones[i].id, "America/North_Dakota/New_Salem") == 0)
            salem = i;
        if (strcmp(zones[i].id, "Asia/Kolkata") == 0)
            kolkata = i;
    }
    expect(saw_utc == 1, "one UTC row");
    expect(chicago >= 0 && zones[chicago].offset_min == -360, "Chicago is UTC-6 in November");
    expect(salem >= 0 && strcmp(zones[salem].label, "New Salem (America/North Dakota)") == 0, "New Salem is listed");
    expect(kolkata >= 0 && zones[kolkata].offset_min == 330, "Kolkata is UTC+5:30");
    free(zones);

    selected = 0;
    scroll = 0;
    list_page_move(&selected, &scroll, 30, 7, -1, NULL, NULL);
    expect(selected == 0 && scroll == 0, "first page stays on the first item");
    list_page_move(&selected, &scroll, 30, 7, 1, NULL, NULL);
    expect(selected == 7 && scroll == 7, "first page down moves one window");
    selected = 10;
    scroll = 7;
    list_page_move(&selected, &scroll, 30, 7, 1, NULL, NULL);
    expect(selected == 17 && scroll == 14 && selected - scroll == 3, "middle page keeps the row");
    selected = 17;
    scroll = 14;
    list_page_move(&selected, &scroll, 20, 7, 1, NULL, NULL);
    expect(selected == 19, "last partial page lands on the last item");
    selected = 1;
    scroll = 0;
    list_page_move(&selected, &scroll, 3, 7, 1, NULL, NULL);
    expect(selected == 2 && scroll == 0, "short list page down lands on the last item");
    list_page_move(&selected, &scroll, 3, 7, -1, NULL, NULL);
    expect(selected == 0 && scroll == 0, "short list page up lands on the first item");
    memset(flags, 0, sizeof(flags));
    flags[5] = 1;
    selected = 0;
    scroll = 0;
    list_page_move(&selected, &scroll, 6, 7, 1, page_skip, flags);
    expect(selected == 4 && scroll == 0, "short list skips an unselectable last row");

    /* Services: 7 rows, 6 fit, last row is Root Password (info). */
    memset(flags, 0, sizeof(flags));
    flags[6] = 1;
    selected = 0;
    scroll = 0;
    list_reveal_trailing(selected, &scroll, 7, 6, page_skip, flags);
    expect(scroll == 0, "services first row keeps the trailing info row hidden");
    selected = 5;
    scroll = 0;
    list_reveal_trailing(selected, &scroll, 7, 6, page_skip, flags);
    expect(scroll == 1, "last selectable services row reveals Root Password");
    selected = 5;
    scroll = 0;
    list_reveal_trailing(selected, &scroll, 6, 6, NULL, NULL);
    expect(scroll == 0, "a full page of selectable rows does not slide");
}

static void test_rediviva_pack(void)
{
    const char *dir = "themes/default";
    char path[512];
    Theme theme;
    if (!file_exists("themes/default/theme.json") && file_exists("sources/themes/default/theme.json"))
        dir = "sources/themes/default";
    snprintf(path, sizeof(path), "%s/theme.json", dir);
    expect(file_exists(path), "shipped Default theme.json present");
    if (!file_exists(path))
        return;
    setenv("ONION_SHARE", file_exists("fonts/Roboto-Regular.ttf") ? "." : "..", 1);
    expect(theme_load(&theme, dir) == 0, "shipped Default loads");
    expect(strcmp(theme.name, "Default") == 0, "fresh image theme name is Default");
    expect(theme.background.r == 0x2B && theme.highlight.r == 0xE8 && theme.list_color.r == 0xF4, "Default palette");
    expect(theme.grid_selected.r == 0x2B && theme.hint_color.r == 0xD8, "Default selected and hint");
    expect(strstr(theme.list.name, "Roboto-Regular.ttf") != NULL, "Default asks for bundled Roboto");
    expect(strstr(theme.list.file, "Roboto-Regular.ttf") != NULL, "Default resolves shared Roboto");
    expect(theme.list.bold == 0, "Default list is not faux bold");
    snprintf(path, sizeof(path), "%s/fonts/unispace.ttf", dir);
    expect(file_exists(path) == 0, "no font copied into Default");
    snprintf(path, sizeof(path), "%s/backgrounds/home.png", dir);
    expect(file_exists(path) == 0, "no menu background shipped");
    snprintf(path, sizeof(path), "%s/background.png", dir);
    expect(file_exists(path) == 0, "gb icon does not add a full-screen background");
    snprintf(path, sizeof(path), "%s/icons/gb.png", dir);
    expect(file_exists(path) == 1, "gb system illustration ships");
    snprintf(path, sizeof(path), "%s/icons/megaduck.png", dir);
    expect(file_exists(path) == 1, "native megaduck illustration ships");
    snprintf(path, sizeof(path), "%s/icons/n64.png", dir);
    expect(file_exists(path) == 1, "n64 illustration ships");
    snprintf(path, sizeof(path), "%s/icons/dreamcast.png", dir);
    expect(file_exists(path) == 1, "dreamcast illustration ships");
    snprintf(path, sizeof(path), "%s/icons/saturn.png", dir);
    expect(file_exists(path) == 1, "saturn illustration ships");
    snprintf(path, sizeof(path), "%s/icons/psp.png", dir);
    expect(file_exists(path) == 1, "psp illustration ships");
    snprintf(path, sizeof(path), "%s/icons/arduboy.png", dir);
    expect(file_exists(path) == 1, "arduboy illustration ships");
    snprintf(path, sizeof(path), "%s/icons/chip-8.png", dir);
    expect(file_exists(path) == 1, "chip-8 illustration ships");
    snprintf(path, sizeof(path), "%s/icons/scv.png", dir);
    expect(file_exists(path) == 1, "scv illustration ships");
    snprintf(path, sizeof(path), "%s/icons/doom.png", dir);
    expect(file_exists(path) == 1, "doom illustration ships");
    snprintf(path, sizeof(path), "%s/icons/daphne.png", dir);
    expect(file_exists(path) == 1, "daphne illustration ships");
    snprintf(path, sizeof(path), "%s/icons/easyrpg.png", dir);
    expect(file_exists(path) == 1, "easyrpg illustration ships");
    snprintf(path, sizeof(path), "%s/icons/uzebox.png", dir);
    expect(file_exists(path) == 1, "uzebox illustration ships");
    snprintf(path, sizeof(path), "%s/icons/wasm4.png", dir);
    expect(file_exists(path) == 1, "wasm4 illustration ships");
    snprintf(path, sizeof(path), "%s/icons/idtech.png", dir);
    expect(file_exists(path) == 1, "idtech illustration ships");
    snprintf(path, sizeof(path), "%s/icons/vircon32.png", dir);
    expect(file_exists(path) == 1, "vircon32 illustration ships");
    snprintf(path, sizeof(path), "%s/icons/rating-great.png", dir);
    expect(file_exists(path) == 1, "great badge ships");
    snprintf(path, sizeof(path), "%s/icons/rating-rough.png", dir);
    expect(file_exists(path) == 1, "rough badge ships");
    snprintf(path, sizeof(path), "%s/icons/rating-experimental.png", dir);
    expect(file_exists(path) == 1, "experimental badge ships");
    snprintf(path, sizeof(path), "%s/icons/ic-game-n.png", dir);
    expect(file_exists(path) == 1, "home games icon ships");
    snprintf(path, sizeof(path), "%s/icons/ic-game-f.png", dir);
    expect(file_exists(path) == 1, "home games selected icon ships");
    snprintf(path, sizeof(path), "%s/icons/icon-shutdown-n.png", dir);
    expect(file_exists(path) == 1, "shutdown normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-shutdown-f.png", dir);
    expect(file_exists(path) == 1, "shutdown focused icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-clock-n.png", dir);
    expect(file_exists(path) == 1, "clock normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-clock-f.png", dir);
    expect(file_exists(path) == 1, "clock focused icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-stickleds-n.png", dir);
    expect(file_exists(path) == 1, "stick LED normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-stickleds-f.png", dir);
    expect(file_exists(path) == 1, "stick LED focused icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-upgrade-n.png", dir);
    expect(file_exists(path) == 1, "upgrade normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-upgrade-f.png", dir);
    expect(file_exists(path) == 1, "upgrade focused icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-rumble-n.png", dir);
    expect(file_exists(path) == 1, "rumble normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-rumble-f.png", dir);
    expect(file_exists(path) == 1, "rumble focused icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-device-n.png", dir);
    expect(file_exists(path) == 1, "device normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-device-f.png", dir);
    expect(file_exists(path) == 1, "device focused icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-system-n.png", dir);
    expect(file_exists(path) == 1, "system normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-about-n.png", dir);
    expect(file_exists(path) == 1, "about normal icon ships with Default");
    snprintf(path, sizeof(path), "%s/icons/icon-audiooutput-n.png", dir);
    expect(file_exists(path) == 1, "audio output normal icon ships with Default");
    {
        const char *normal = NULL;
        const char *focused = NULL;
        expect(theme_settings_icon("device", "Device", &normal, &focused) == 1, "Device icon mapping");
        expect(normal && strcmp(normal, "icon-device-n.png") == 0, "Device uses icon-device");
        expect(theme_settings_icon("system", "System", &normal, &focused) == 1, "System icon mapping");
        expect(normal && strcmp(normal, "icon-system-n.png") == 0, "System uses icon-system");
        expect(theme_settings_icon("about", "About", &normal, &focused) == 1, "About icon mapping");
        expect(normal && strcmp(normal, "icon-about-n.png") == 0, "About uses icon-about");
        expect(theme_settings_icon("audiooutput", "Audio Output", &normal, &focused) == 1,
               "Audio Output icon mapping");
        expect(normal && strcmp(normal, "icon-audiooutput-n.png") == 0, "Audio Output uses icon-audiooutput");
    }
    {
        int clock_w = 0;
        int clock_h = 0;
        int up_w = 0;
        int up_h = 0;
        char clock_path[512];
        char up_path[512];
        snprintf(clock_path, sizeof(clock_path), "%s/icons/icon-clock-n.png", dir);
        snprintf(up_path, sizeof(up_path), "%s/icons/icon-upgrade-n.png", dir);
        expect(png_wh(clock_path, &clock_w, &clock_h) == 1, "clock icon is a PNG");
        expect(png_wh(up_path, &up_w, &up_h) == 1, "upgrade icon is a PNG");
        expect(up_w == clock_w && up_h == clock_h && up_w == 48 && up_h == 48, "upgrade icon matches the 48x48 settings size");
    }
    snprintf(path, sizeof(path), "%s/CC0-1.0.txt", dir);
    expect(file_exists(path) == 1, "icon CC0 notice ships with Default");
    {
    char *text;
    snprintf(path, sizeof(path), "%s/CC-BY-4.0.txt", dir);
    text = read_file(path, NULL);
    expect(text && strstr(text, "Attribution 4.0 International") != NULL, "CC BY 4.0 legal text ships with Default");
    expect(text && strstr(text, "Patent and trademark rights are not licensed under this") != NULL, "CC BY text keeps the trademark limit");
    free(text);
    snprintf(path, sizeof(path), "%s/LICENSE-SYSTEM-ART.txt", dir);
    text = read_file(path, NULL);
    expect(text && strstr(text, "Rediviva system and home-screen artwork — Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0.") != NULL, "system art attribution");
    expect(text && strstr(text, "megaduck.png") != NULL, "CC BY scope includes megaduck");
    expect(text && strstr(text, "ic-game-n.png") != NULL && strstr(text, "ic-setting-f.png") != NULL, "CC BY scope includes the eight home icons");
    expect(text && strstr(text, "The 8 home-screen pictures are code-drawn original art.") != NULL, "home icons are code-drawn");
    expect(text && strstr(text, "No pixels were copied from that photo.") != NULL, "cartridge reference was not copied");
    expect(text && strstr(text, "stay under CC0 1.0") != NULL, "settings icons stay CC0");
    expect(text && strstr(text, "not chosen") == NULL, "no pending-license wording on the system art");
    expect(text && strstr(text, "n64.png") != NULL && strstr(text, "saturn.png") != NULL, "CC BY scope includes the v2 tiles");
    expect(text && strstr(text, "dreamcast.png") != NULL && strstr(text, "psp.png") != NULL, "CC BY scope includes dreamcast and psp");
    expect(text && strstr(text, "arduboy.png") != NULL && strstr(text, "chip-8.png") != NULL, "CC BY scope includes arduboy and chip-8");
    expect(text && strstr(text, "vircon32.png") != NULL && strstr(text, "wasm4.png") != NULL, "CC BY scope includes vircon32 and wasm4");
    free(text);
    snprintf(path, sizeof(path), "%s/LICENSE-EMOJI.txt", dir);
    text = read_file(path, NULL);
    expect(text && strstr(text, "Noto Color Emoji") != NULL, "emoji attribution names Noto");
    expect(text && strstr(text, "SIL Open Font License") != NULL, "emoji license is the OFL");
    expect(text && strstr(text, "rating-great.png") != NULL, "emoji note names the badge files");
    free(text);
    }
    {
        char custom[] = "/tmp/onion-custom-theme-XXXXXX";
        char config[576];
        Theme custom_theme;
        if (!mkdtemp(custom)) {
            expect(0, "custom theme directory");
            return;
        }
        snprintf(config, sizeof(config), "%s/theme.json", custom);
        write_text(config,
                   "{ \"format\": 1, \"name\": \"Pocket Custom\",\n"
                   "  \"colors\": { \"highlight\": \"#112233\", \"background\": \"#445566\" } }\n");
        expect(theme_load(&custom_theme, custom) == 0, "custom theme still loads");
        expect(strcmp(custom_theme.name, "Pocket Custom") == 0, "saved custom theme name is kept");
        expect(custom_theme.highlight.r == 0x11, "custom highlight is not replaced by Default");
        expect(theme_load(&theme, dir) == 0, "Default still loads after a custom theme");
    }
}

static void test_ratings(const char *root)
{
    char path[512];
    char share[512];
    char deficons[576];
    char custom[512];
    char custom_icons[576];
    char resolved[576];
    RatingTable table;
    Catalog catalog;
    Theme theme;
    const char *shipped = "data/ratings.cfg";

    snprintf(path, sizeof(path), "%s/ratings.cfg", root);
    write_text(path,
               "# comment\n"
               "\n"
               "gb = great\n"
               "snes=good\n"
               "nope=rough\n"
               "gba=perfect\n"
               "not a line\n"
               "gb=experimental\n"
               "saturn=rough\n");
    catalog_init(&catalog);
    {
        char systems[512];
        snprintf(systems, sizeof(systems), "%s/ratings-systems.cfg", root);
        write_text(systems,
                   "<systemList><system><name>gb</name><path>/storage/roms/gb</path></system>"
                   "<system><name>snes</name><path>/storage/roms/snes</path></system>"
                   "<system><name>saturn</name><path>/storage/roms/saturn</path></system>"
                   "</systemList>\n");
        expect(catalog_load(&catalog, systems, NULL) == 3, "ratings fixture systems");
    }
    expect(ratings_load(&table, path, &catalog) == 0, "ratings file reads");
    expect(table.count == 3, "unknown id, bad level, and duplicate are dropped");
    expect(ratings_lookup(&table, "gb") == RATING_GREAT, "first gb rating is kept");
    expect(ratings_lookup(&table, "snes") == RATING_GOOD, "snes rating");
    expect(ratings_lookup(&table, "saturn") == RATING_ROUGH, "saturn rating");
    expect(ratings_lookup(&table, "nope") == RATING_NONE, "unknown id is not stored");
    expect(ratings_lookup(&table, "gba") == RATING_NONE, "unknown level is not stored");
    expect(ratings_load(&table, path, NULL) == 0, "ratings without a catalog keep well formed ids");
    expect(ratings_lookup(&table, "nope") == RATING_ROUGH, "unknown id is kept when no catalog is passed");
    expect(ratings_lookup(&table, "gba") == RATING_NONE, "bad level stays dropped without a catalog");

    if (!file_exists(shipped) && file_exists("sources/data/ratings.cfg"))
        shipped = "sources/data/ratings.cfg";
    expect(file_exists(shipped), "shipped ratings.cfg is present");
    if (file_exists(shipped)) {
        expect(ratings_load(&table, shipped, NULL) == 0, "shipped ratings read");
        expect(table.count == 44, "v1 file has one line per rated system");
        expect(ratings_lookup(&table, "nes") == RATING_GREAT, "nes is great");
        expect(ratings_lookup(&table, "megadrive-japan") == RATING_GREAT, "es name megadrive-japan is rated");
        expect(ratings_lookup(&table, "snesmsu1") == RATING_GREAT, "es name snesmsu1 is rated");
        expect(ratings_lookup(&table, "gbav") == RATING_GREAT, "gba video is rated");
        expect(ratings_lookup(&table, "gbah") == RATING_NONE, "gba hacks are not a rated system");
        expect(ratings_lookup(&table, "n64") == RATING_GOOD && ratings_lookup(&table, "dreamcast") == RATING_GOOD, "good systems");
        expect(ratings_lookup(&table, "nds") == RATING_GOOD, "nds is good");
        expect(ratings_lookup(&table, "psp") == RATING_ROUGH && ratings_lookup(&table, "saturn") == RATING_ROUGH, "rough systems");
        expect(ratings_lookup(&table, "megacd") == RATING_GREAT, "megacd is rated");
        expect(ratings_lookup(&table, "virtualboy") == RATING_NONE, "virtual boy stays unrated");
        expect(ratings_lookup(&table, "gameandwatch") == RATING_NONE, "game and watch stays unrated");
        expect(ratings_lookup(&table, "gamecube") == RATING_NONE, "gamecube is not rated");
        expect(strcmp(ratings_icon_name(RATING_GREAT), "icons/rating-great.png") == 0, "great badge name");
        expect(ratings_icon_name(RATING_NONE) == NULL, "unrated has no badge name");
    }

    snprintf(share, sizeof(share), "%s/share", root);
    snprintf(deficons, sizeof(deficons), "%s/themes", share);
    mkdir(share, 0755);
    mkdir(deficons, 0755);
    snprintf(deficons, sizeof(deficons), "%s/themes/default", share);
    mkdir(deficons, 0755);
    snprintf(deficons, sizeof(deficons), "%s/themes/default/icons", share);
    mkdir(deficons, 0755);
    snprintf(custom, sizeof(custom), "%s/custom-badges", root);
    snprintf(custom_icons, sizeof(custom_icons), "%s/icons", custom);
    mkdir(custom, 0755);
    mkdir(custom_icons, 0755);
    snprintf(path, sizeof(path), "%s/rating-great.png", deficons);
    write_text(path, "default-great");
    snprintf(path, sizeof(path), "%s/theme.json", custom);
    write_text(path, "{ \"format\": 1, \"name\": \"Plain\" }\n");
    expect(theme_load(&theme, custom) == 0, "badge fallback theme loads");
    expect(theme_asset_or_default(&theme, share, "icons/rating-great.png", resolved, sizeof(resolved)) == 1,
           "missing badge falls back to Default");
    expect(strstr(resolved, "/themes/default/icons/rating-great.png") != NULL, "fallback path is the Default copy");
    snprintf(path, sizeof(path), "%s/rating-great.png", custom_icons);
    write_text(path, "custom-great");
    expect(theme_asset_or_default(&theme, share, "icons/rating-great.png", resolved, sizeof(resolved)) == 1,
           "theme badge wins over Default");
    expect(strstr(resolved, "/custom-badges/icons/rating-great.png") != NULL, "active theme path is used");
    expect(theme_asset_or_default(&theme, share, "icons/rating-missing.png", resolved, sizeof(resolved)) == 0,
           "missing badge in both themes draws nothing");
    catalog_free(&catalog);
}

/* Favourites keep an imgpath that contains spaces and parentheses, and a
   missing imgpath is filled from that rom's own gamelist, not another
   system's. */
static void test_box_art_paths(const char *root)
{
    char gg[512];
    char snes[512];
    char box[512];
    char imgs[512];
    char snes_box[512];
    char ax_rom[512];
    char ax_png[512];
    char other_rom[512];
    char other_png[512];
    char plain_rom[512];
    char plain_png[512];
    char thumb_rom[512];
    char thumb_png[512];
    char abs_rom[512];
    char not_ax[512];
    char gamelist[512];
    char state[512];
    char fav[512];
    char image[512];
    char xml[4096];
    const char *ax = "Ax Battler - A Legend of Golden Axe (USA, Europe, Brazil) (En)";
    GameList favorites;
    FILE *file;
    int i;

    snprintf(gg, sizeof(gg), "%s/gamegear", root);
    snprintf(snes, sizeof(snes), "%s/snes-art", root);
    snprintf(box, sizeof(box), "%s/box", gg);
    snprintf(imgs, sizeof(imgs), "%s/Imgs", gg);
    snprintf(snes_box, sizeof(snes_box), "%s/box", snes);
    mkdir(gg, 0755);
    mkdir(snes, 0755);
    mkdir(box, 0755);
    mkdir(imgs, 0755);
    mkdir(snes_box, 0755);

    snprintf(ax_rom, sizeof(ax_rom), "%s/%s.gg", gg, ax);
    snprintf(ax_png, sizeof(ax_png), "%s/%s.png", box, ax);
    snprintf(not_ax, sizeof(not_ax), "%s/not-ax.png", box);
    snprintf(other_rom, sizeof(other_rom), "%s/Other (USA).sfc", snes);
    snprintf(other_png, sizeof(other_png), "%s/Other (USA).png", snes_box);
    snprintf(plain_rom, sizeof(plain_rom), "%s/Plain (USA).gg", gg);
    snprintf(plain_png, sizeof(plain_png), "%s/Plain (USA).png", imgs);
    snprintf(thumb_rom, sizeof(thumb_rom), "%s/Thumb Only (USA).gg", gg);
    snprintf(thumb_png, sizeof(thumb_png), "%s/Thumb Only (USA).png", box);
    snprintf(abs_rom, sizeof(abs_rom), "%s/Abs (USA).gg", gg);
    write_text(ax_rom, "gg");
    write_text(ax_png, "png");
    write_text(not_ax, "png");
    write_text(other_rom, "sfc");
    write_text(other_png, "png");
    write_text(plain_rom, "gg");
    write_text(plain_png, "png");
    write_text(thumb_rom, "gg");
    write_text(thumb_png, "png");
    write_text(abs_rom, "gg");

    snprintf(gamelist, sizeof(gamelist), "%s/gamelist.xml", gg);
    snprintf(xml, sizeof(xml),
             "<gameList>\n"
             "<game><path>./%s.gg</path><name>Ax Battler</name>"
             "<image>./box/%s.png</image>"
             "<thumbnail>./box/not-ax.png</thumbnail></game>\n"
             "<game><path>./Thumb Only (USA).gg</path><name>Thumb Only (USA)</name>"
             "<thumbnail>./box/Thumb Only (USA).png</thumbnail></game>\n"
             "<game><path>./Image Missing (USA).gg</path><name>Image Missing (USA)</name>"
             "<image>./box/nope.png</image>"
             "<thumbnail>./box/Thumb Only (USA).png</thumbnail></game>\n"
             "<game><path>./Abs (USA).gg</path><name>Abs (USA)</name>"
             "<image>%s</image></game>\n"
             "</gameList>\n",
             ax, ax, ax_png);
    write_text(gamelist, xml);
    snprintf(gamelist, sizeof(gamelist), "%s/gamelist.xml", snes);
    write_text(gamelist,
               "<gameList><game><path>./Other (USA).sfc</path><name>Other (USA)</name>"
               "<image>./box/Other (USA).png</image></game></gameList>\n");

    catalog_find_image(ax_rom, image, sizeof(image));
    expect(strcmp(image, ax_png) == 0, "gamelist image wins over thumbnail for a name with spaces and parentheses");
    catalog_find_image(thumb_rom, image, sizeof(image));
    expect(strcmp(image, thumb_png) == 0, "thumbnail is used when image is absent");
    snprintf(plain_rom, sizeof(plain_rom), "%s/Image Missing (USA).gg", gg);
    write_text(plain_rom, "gg");
    catalog_find_image(plain_rom, image, sizeof(image));
    expect(strcmp(image, thumb_png) == 0, "a missing image file falls through to thumbnail");
    catalog_find_image(abs_rom, image, sizeof(image));
    expect(strcmp(image, ax_png) == 0, "an absolute gamelist image is kept");
    snprintf(plain_rom, sizeof(plain_rom), "%s/Plain (USA).gg", gg);
    catalog_find_image(plain_rom, image, sizeof(image));
    expect(strcmp(image, plain_png) == 0, "Imgs fallback keeps spaces and parentheses");
    catalog_find_image(other_rom, image, sizeof(image));
    expect(strcmp(image, other_png) == 0, "art lookup uses that rom's folder, not another system");

    snprintf(state, sizeof(state), "%s/art-state", root);
    mkdir(state, 0755);
    snprintf(fav, sizeof(fav), "%s/favourite.json", state);
    file = fopen(fav, "w");
    if (!file) {
        perror(fav);
        exit(1);
    }
    fprintf(file,
            "{\"label\":\"%s\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
            "\"imgpath\":\"%s\",\"rompath\":\"%s\",\"system\":\"gamegear\",\"command\":\"\"}\n",
            ax, ax_png, ax_rom);
    fprintf(file,
            "{\"label\":\"Thumb Only (USA)\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
            "\"imgpath\":\"\",\"rompath\":\"%s\",\"system\":\"gamegear\",\"command\":\"\"}\n",
            thumb_rom);
    fprintf(file,
            "{\"label\":\"Other (USA)\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
            "\"imgpath\":\"%s/gone (USA).png\",\"rompath\":\"%s\",\"system\":\"snes\",\"command\":\"\"}\n",
            snes, other_rom);
    fclose(file);

    gamelist_init(&favorites, fav);
    expect(gamelist_load(&favorites) == 3, "favourite.json with parentheses loads");
    expect(strcmp(favorites.entries[0].imgpath, ax_png) == 0, "imgpath keeps spaces and parentheses");
    expect(strcmp(favorites.entries[0].rompath, ax_rom) == 0, "rompath keeps spaces and parentheses");
    expect(strcmp(favorites.entries[0].system, "gamegear") == 0, "favorite keeps its own system");
    for (i = 0; i < favorites.count; i++) {
        const ListEntry *entry = &favorites.entries[i];
        str_copy(image, sizeof(image), entry->imgpath);
        if (!image[0] || !file_exists(image))
            catalog_find_image(entry->rompath, image, sizeof(image));
        if (i == 0)
            expect(strcmp(image, ax_png) == 0, "favorite draws the stored imgpath");
        else if (i == 1)
            expect(strcmp(image, thumb_png) == 0, "empty imgpath uses that rom's gamelist");
        else
            expect(strcmp(image, other_png) == 0, "a missing imgpath does not borrow another system's art");
    }
}

static int set_mtime(const char *path, time_t when)
{
    struct timespec times[2];
    times[0].tv_sec = when;
    times[0].tv_nsec = 0;
    times[1].tv_sec = when;
    times[1].tv_nsec = 0;
    return utimensat(AT_FDCWD, path, times, 0);
}

static void expect_recent_page(int count, int selected, int want_scroll, int want_page, int want_pages,
                               const char *message)
{
    int scroll = -1;
    int page = -1;
    int pages = -1;
    recents_page(count, selected, &scroll, &page, &pages);
    expect(scroll == want_scroll && page == want_page && pages == want_pages, message);
}

/* Left and right move one tile and clamp. The page changes when the step
   crosses the edge of the two-wide page. */
static int tile_step(int selected, int count, int delta)
{
    selected += delta;
    if (selected < 0)
        selected = 0;
    if (count <= 0)
        return 0;
    if (selected >= count)
        selected = count - 1;
    return selected;
}

static void test_recent_shots(const char *root)
{
    const char *stem = "Ax Battler - A Legend of Golden Axe (USA, Europe, Brazil) (En)";
    char state_dir[512];
    char rom_dir[512];
    char rom[512];
    char plain_rom[512];
    char bare_rom[512];
    char image[768];
    char winner[768];
    char box[512];
    char imgs[512];
    char path[768];
    char gamelist[512];
    int selected;

    snprintf(state_dir, sizeof(state_dir), "%s/savestates/gb", root);
    snprintf(rom_dir, sizeof(rom_dir), "%s/gb-recent", root);
    snprintf(imgs, sizeof(imgs), "%s/Imgs", rom_dir);
    snprintf(path, sizeof(path), "%s/savestates", root);
    mkdir(path, 0755);
    mkdir(state_dir, 0755);
    mkdir(rom_dir, 0755);
    mkdir(imgs, 0755);

    snprintf(rom, sizeof(rom), "%s/%s.gg", rom_dir, stem);
    snprintf(plain_rom, sizeof(plain_rom), "%s/Plain (USA).gg", rom_dir);
    snprintf(bare_rom, sizeof(bare_rom), "%s/Bare (USA).gg", rom_dir);
    write_text(rom, "gg");
    write_text(plain_rom, "gg");
    write_text(bare_rom, "gg");
    snprintf(box, sizeof(box), "%s/Plain (USA).png", imgs);
    write_text(box, "png");

    snprintf(path, sizeof(path), "%s/%s.0.png", state_dir, stem);
    write_text(path, "skip");
    expect(set_mtime(path, 9000) == 0, "mtime on the ignored slot png");
    snprintf(path, sizeof(path), "%s/%s.0.state.png", state_dir, stem);
    write_text(path, "old");
    expect(set_mtime(path, 1000) == 0, "mtime on slot 0");
    snprintf(path, sizeof(path), "%s/%s.state.png", state_dir, stem);
    write_text(path, "manual");
    expect(set_mtime(path, 1500) == 0, "mtime on the manual state");
    snprintf(path, sizeof(path), "%s/%s.state.auto.png", state_dir, stem);
    write_text(path, "auto");
    expect(set_mtime(path, 2000) == 0, "mtime on the auto state");
    snprintf(path, sizeof(path), "%s/%s.3.state.png", state_dir, stem);
    write_text(path, "slot3");
    expect(set_mtime(path, 4000) == 0, "mtime on slot 3");
    snprintf(winner, sizeof(winner), "%s/%s.12.state.png", state_dir, stem);
    write_text(winner, "slot12");
    expect(set_mtime(winner, 4500) == 0, "mtime on slot 12");
    snprintf(path, sizeof(path), "%s/Other Game.3.state.png", state_dir);
    write_text(path, "other");
    expect(set_mtime(path, 8000) == 0, "mtime on a different stem");

    expect(catalog_find_savestate(state_dir, rom, image, sizeof(image)) == 1, "a state shot is found");
    expect(strcmp(image, winner) == 0, "newest state png wins when the stem has spaces and parentheses");
    catalog_recent_picture(state_dir, rom, box, image, sizeof(image));
    expect(strcmp(image, winner) == 0, "a state shot wins over box art");

    snprintf(path, sizeof(path), "%s/Plain (USA).0.png", state_dir);
    write_text(path, "skip");
    expect(set_mtime(path, 9000) == 0, "mtime on a plain sibling png");
    snprintf(gamelist, sizeof(gamelist), "%s/gamelist.xml", rom_dir);
    write_text(gamelist,
               "<gameList><game><path>./Plain (USA).gg</path><name>Plain (USA)</name>"
               "<image>./Imgs/Plain (USA).png</image></game></gameList>\n");
    catalog_recent_picture(state_dir, plain_rom, "", image, sizeof(image));
    expect(strcmp(image, box) == 0, "no state shot falls through to that rom's gamelist image");

    catalog_recent_picture(state_dir, bare_rom, "", image, sizeof(image));
    expect(image[0] == '\0', "no state shot and no box art leaves the placeholder");

    catalog_recent_picture("", bare_rom, box, image, sizeof(image));
    expect(strcmp(image, box) == 0, "an imgpath file is used when there is no state shot");

    expect_recent_page(0, 0, 0, 0, 0, "empty recents has no page");
    expect_recent_page(1, 0, 0, 1, 1, "one game is the left slot of page 1/1");
    expect_recent_page(2, 0, 0, 1, 1, "two games fill page 1/1");
    expect_recent_page(2, 1, 0, 1, 1, "the right tile stays on page 1/1");
    expect_recent_page(3, 0, 0, 1, 2, "three games open on page 1/2");
    expect_recent_page(3, 1, 0, 1, 2, "the right tile of three stays on page 1/2");
    expect_recent_page(3, 2, 2, 2, 2, "the third game is the left slot of page 2/2");
    {
        int scroll = 0;
        recents_page(3, 2, &scroll, NULL, NULL);
        expect(scroll + 1 >= 3, "page 2 of three games has only the left slot");
    }
    expect_recent_page(5, 0, 0, 1, 3, "five games are page 1/3");

    selected = 0;
    selected = tile_step(selected, 0, -1);
    expect(selected == 0, "an empty list does not move");
    selected = 0;
    selected = tile_step(selected, 1, 1);
    expect(selected == 0, "right from the only tile does not wrap");
    selected = tile_step(selected, 1, -1);
    expect(selected == 0, "left from the first tile does not wrap");
    selected = tile_step(0, 2, 1);
    expect_recent_page(2, selected, 0, 1, 1, "right on a full page stays on that page");
    selected = tile_step(selected, 2, 1);
    expect(selected == 1, "right from the last tile of a full page does not wrap");
    selected = tile_step(1, 3, 1);
    expect_recent_page(3, selected, 2, 2, 2, "right from the right tile opens the next page");
    selected = tile_step(selected, 3, 1);
    expect(selected == 2, "right from the short page does not wrap");
    selected = tile_step(selected, 3, -1);
    expect_recent_page(3, selected, 0, 1, 2, "left from the next page returns to the right tile");
    selected = tile_step(0, 3, 2);
    expect_recent_page(3, selected, 2, 2, 2, "down moves a page and keeps the left column");
    selected = tile_step(1, 3, 2);
    expect(selected == 2, "down from the right tile stops on the last game");
    selected = tile_step(2, 3, -2);
    expect_recent_page(3, selected, 0, 1, 2, "up moves a page and keeps the left column");
}

static void test_osd_theme(const char *root)
{
    char dir[512];
    char config[576];
    Theme theme;
    Theme plain;

    snprintf(dir, sizeof(dir), "%s/osd-theme", root);
    mkdir(dir, 0755);
    snprintf(config, sizeof(config), "%s/theme.json", dir);
    write_text(config,
               "{\n"
               "  \"name\": \"OSD Sample\",\n"
               "  \"colors\": {\n"
               "    \"background\": \"#111111\",\n"
               "    \"highlight\": \"#222222\",\n"
               "    \"hint\": \"#333333\",\n"
               "    \"title\": \"#444444\",\n"
               "    \"icon\": \"#555555\"\n"
               "  },\n"
               "  \"osd\": {\n"
               "    \"fill\": \"#ABC\",\n"
               "    \"track\": \"#010203\",\n"
               "    \"border\": \"#0A0B0C\",\n"
               "    \"text\": \"#ABCDEF\",\n"
               "    \"icon\": \"#102030\",\n"
               "    \"opacity\": 50\n"
               "  }\n"
               "}\n");
    expect(theme_load(&theme, dir) == 0, "osd theme loads");
    expect(theme.osd_fill.r == 0xAA && theme.osd_fill.g == 0xBB && theme.osd_fill.b == 0xCC,
           "osd fill accepts #RGB");
    expect(theme.osd_track.r == 1 && theme.osd_track.g == 2 && theme.osd_track.b == 3, "osd track");
    expect(theme.osd_border.r == 0x0A && theme.osd_border.g == 0x0B && theme.osd_border.b == 0x0C, "osd border");
    expect(theme.osd_text.r == 0xAB && theme.osd_text.g == 0xCD && theme.osd_text.b == 0xEF, "osd text");
    expect(theme.osd_icon.r == 0x10 && theme.osd_icon.g == 0x20 && theme.osd_icon.b == 0x30, "osd icon");
    expect(theme.osd_opacity == 50, "osd opacity");
    expect(theme.highlight.r == 0x22, "highlight stays available as the fill fallback");

    write_text(config,
               "{ \"name\": \"OSD Clamp\",\n"
               "  \"colors\": { \"highlight\": \"#222222\", \"icon\": \"#555555\" },\n"
               "  \"osd\": { \"fill\": \"nope\", \"opacity\": 140 } }\n");
    expect(theme_load(&theme, dir) == 0, "clamped osd theme loads");
    expect(theme.osd_fill.r == 0x22 && theme.osd_fill.g == 0x22 && theme.osd_fill.b == 0x22,
           "bad osd fill is ignored");
    expect(theme.osd_icon.r == 0x55, "osd icon still falls back to colors.icon");
    expect(theme.osd_opacity == 100, "opacity above 100 clamps to 100");

    write_text(config, "{ \"name\": \"OSD Low\", \"osd\": { \"opacity\": -4 } }\n");
    expect(theme_load(&theme, dir) == 0, "low opacity theme loads");
    expect(theme.osd_opacity == 0, "opacity below 0 clamps to 0");
    expect(theme.osd_fill.r == 0xE8 && theme.osd_fill.g == 0xA0, "missing colors keep the built-in highlight");

    write_text(config, "{ \"name\": \"OSD Bad\", \"osd\": { \"opacity\": 85.5 } }\n");
    expect(theme_load(&theme, dir) == 0, "fractional opacity theme loads");
    expect(theme.osd_opacity == 85, "a fractional opacity is ignored");

    write_text(config, "{ \"name\": \"OSD Text\", \"osd\": { \"opacity\": \"90\" } }\n");
    expect(theme_load(&theme, dir) == 0, "string opacity theme loads");
    expect(theme.osd_opacity == 85, "a string opacity is ignored");

    write_text(config,
               "{ \"name\": \"OSD Font\",\n"
               "  \"colors\": { \"title\": \"#111111\" },\n"
               "  \"fonts\": { \"title\": { \"color\": \"#EEEEEE\" } }\n"
               "}\n");
    expect(theme_load(&theme, dir) == 0, "font color theme loads");
    expect(theme.title.color.r == 0xEE && theme.title.color.g == 0xEE && theme.title.color.b == 0xEE,
           "a font role color replaces the title color");
    expect(theme.osd_text.r == 0x11 && theme.osd_text.g == 0x11 && theme.osd_text.b == 0x11,
           "osd text stays on colors.title when a font role sets its own color");

    theme_defaults(&plain);
    expect(plain.osd_opacity == 85, "defaults include OSD opacity");
    expect(plain.osd_fill.r == plain.highlight.r && plain.osd_icon.r == plain.hint.color.r,
           "defaults wire OSD colors before a file is read");
    expect(plain.icon.set == 0, "default icon color stays unset");
}

static void write_u16(FILE *file, unsigned value)
{
    unsigned char bytes[2];
    bytes[0] = (unsigned char)value;
    bytes[1] = (unsigned char)(value >> 8);
    fwrite(bytes, 1, 2, file);
}

static void write_u32(FILE *file, unsigned value)
{
    unsigned char bytes[4];
    bytes[0] = (unsigned char)value;
    bytes[1] = (unsigned char)(value >> 8);
    bytes[2] = (unsigned char)(value >> 16);
    bytes[3] = (unsigned char)(value >> 24);
    fwrite(bytes, 1, 4, file);
}

/* 16-bit mono PCM. The sample values are the readable source for the MP3. */
static int write_wav_mono(const char *path, int rate, const int16_t *pcm, int frames)
{
    FILE *file;
    unsigned data_bytes = (unsigned)frames * 2u;
    file = fopen(path, "wb");
    if (!file)
        return -1;
    fwrite("RIFF", 1, 4, file);
    write_u32(file, 36u + data_bytes);
    fwrite("WAVE", 1, 4, file);
    fwrite("fmt ", 1, 4, file);
    write_u32(file, 16);
    write_u16(file, 1);
    write_u16(file, 1);
    write_u32(file, (unsigned)rate);
    write_u32(file, (unsigned)rate * 2u);
    write_u16(file, 2);
    write_u16(file, 16);
    fwrite("data", 1, 4, file);
    write_u32(file, data_bytes);
    if (fwrite(pcm, sizeof(int16_t), (size_t)frames, file) != (size_t)frames) {
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0)
        return -1;
    return 0;
}

/* How many near-zero samples in a row the loop join contains.
   The window is the end of the buffer followed by the start, which is
   what playback hears when it wraps. */
static int seam_silence(const int16_t *pcm, int frames, int channels, int window, int thresh)
{
    int run = 0;
    int longest = 0;
    int i;
    if (!pcm || frames < window * 2 || channels <= 0 || window <= 0)
        return window * 2;
    for (i = 0; i < window * 2; i++) {
        int idx = (frames - window + i) % frames;
        int sample = pcm[idx * channels];
        if (sample > -thresh && sample < thresh) {
            run++;
            if (run > longest)
                longest = run;
        } else {
            run = 0;
        }
    }
    return longest;
}

static int seam_step(const int16_t *pcm, int frames, int channels)
{
    int delta;
    if (!pcm || frames < 2 || channels <= 0)
        return 0;
    delta = (int)pcm[0] - (int)pcm[(frames - 1) * channels];
    if (delta < 0)
        delta = -delta;
    return delta;
}

static void test_resample_wrap(void)
{
    int16_t ramp[4] = { 0, 1000, 2000, 3000 };
    int16_t held[160];
    int16_t *out;
    int frames = 0;
    int i;
    int bad;
    /* 22050 Hz doubles to 44100. The last output sample sits halfway
       between the last source sample and the first. Clamping it to the
       last source sample would leave a step at the wrap. */
    out = bgm_resample_loop(ramp, 4, 1, 22050, &frames);
    expect(out && frames == 8, "22050 Hz loop doubles to eight frames");
    if (out && frames == 8) {
        expect(out[0] == 0 && out[1] == 0, "resample starts on the first sample");
        expect(out[14] == 1500 && out[15] == 1500, "last frame blends into the first");
    }
    free(out);
    for (i = 0; i < 160; i++)
        held[i] = 8000;
    out = bgm_resample_loop(held, 160, 1, 48000, &frames);
    /* 160 * 44100 / 48000 = 147, so the rate stays exact and the loop closes. */
    expect(out && frames == 147, "160 frames at 48 kHz become 147 at 44100 Hz");
    bad = 0;
    if (out) {
        for (i = 0; i < frames * BGM_CH; i++) {
            if (out[i] != 8000)
                bad++;
        }
    }
    expect(bad == 0, "resampling a constant loop does not insert silence or a click");
    free(out);
}

static void test_bgm_gapless(const char *root)
{
    const int rate = 48000;
    const int cycles = 48;
    const int tone_frames = 23040; /* divisible by 1152 and by 160 */
    int16_t *tone;
    char wav[512];
    char mp3[512];
    char plain[512];
    char cmd[1200];
    BgmPcm decoded;
    BgmPcm untagged;
    int16_t *play = NULL;
    int play_frames = 0;
    int i;
    int edge;
    memset(&decoded, 0, sizeof(decoded));
    memset(&untagged, 0, sizeof(untagged));
    test_resample_wrap();
    if (system("command -v ffmpeg >/dev/null 2>&1") != 0) {
        fprintf(stderr, "FAIL ffmpeg is required to build the gapless test MP3\n");
        failures++;
        return;
    }
    tone = malloc((size_t)tone_frames * sizeof(int16_t));
    expect(tone != NULL, "tone buffer");
    if (!tone)
        return;
    /* Integer number of cycles, so sample 0 and the last sample are both
       the cosine peak. A leftover encoder delay is a run of zeros there. */
    for (i = 0; i < tone_frames; i++) {
        double x = cos(6.283185307179586 * (double)cycles * (double)i / (double)tone_frames) * 20000.0;
        if (x >= 0.0)
            tone[i] = (int16_t)(x + 0.5);
        else
            tone[i] = (int16_t)(x - 0.5);
    }
    snprintf(wav, sizeof(wav), "%s/gapless.wav", root);
    snprintf(mp3, sizeof(mp3), "%s/gapless.mp3", root);
    snprintf(plain, sizeof(plain), "%s/nogap.mp3", root);
    expect(write_wav_mono(wav, rate, tone, tone_frames) == 0, "write the test tone");
    snprintf(cmd, sizeof(cmd),
             "ffmpeg -y -hide_banner -loglevel error -i '%s' -codec:a libmp3lame -b:a 160k -ar %d -ac 1 '%s'",
             wav, rate, mp3);
    expect(system(cmd) == 0, "ffmpeg writes an MP3 with a LAME/Xing header");
    snprintf(cmd, sizeof(cmd),
             "ffmpeg -y -hide_banner -loglevel error -i '%s' -codec:a libmp3lame -b:a 160k -write_xing 0 '%s'",
             wav, plain);
    expect(system(cmd) == 0, "ffmpeg writes an MP3 with no Xing header");
    expect(bgm_decode_native(mp3, &decoded) == 0, "decode the tagged MP3");
    if (decoded.samples) {
        expect(decoded.gapless == 1, "decoder applied the LAME/Xing tag");
        expect(decoded.delay > 0 && decoded.padding > 0, "tag carries encoder delay and padding");
        expect(decoded.rate == rate && decoded.channels == 1, "tagged MP3 stays 48 kHz mono");
        expect(decoded.frames == tone_frames, "trimmed sample count matches the original PCM length");
        edge = 0;
        if (decoded.frames == tone_frames) {
            for (i = 0; i < 32; i++) {
                if (decoded.samples[i] < 8000 || decoded.samples[decoded.frames - 1 - i] < 8000)
                    edge++;
            }
        }
        expect(edge == 0, "trimmed edges are the cosine peak, not silence");
        expect_max(seam_silence(decoded.samples, decoded.frames, 1, 32, 64), 0,
                   "native loop seam has no silence run");
        play = bgm_resample_loop(decoded.samples, decoded.frames, decoded.channels, decoded.rate,
                                 &play_frames);
        expect(play != NULL, "resample the trimmed tone");
        expect(play_frames == tone_frames * BGM_RATE / rate, "48 kHz loop lands on an exact 44100 Hz length");
        expect((long long)play_frames * rate == (long long)decoded.frames * BGM_RATE,
               "resampling does not drop or insert samples at the wrap");
        if (play) {
            expect(play[0] == play[1], "mono tone is copied to both channels");
            expect_max(seam_silence(play, play_frames, BGM_CH, 32, 64), 0,
                       "playback loop seam has no silence run");
            expect_max(seam_step(play, play_frames, BGM_CH), 4000,
                       "playback wrap is not a click");
        }
        free(play);
        play = NULL;
    }
    expect(bgm_decode_native(plain, &untagged) == 0, "decode the untagged MP3");
    if (untagged.samples) {
        expect(untagged.gapless == 0, "no LAME/Xing header leaves the audio untouched");
        expect(untagged.frames > tone_frames, "untagged audio keeps the encoder delay and padding");
    }
    free(decoded.samples);
    free(untagged.samples);
    free(tone);

    /* The shipped menu track. 44.1 kHz stereo, LAME delay 576, padding 1152.
       Gapless length is 80.000 s at the device rate: 3,528,000 frames.
       Playback is already 44.1 kHz stereo, so the resample is a copy. */
    {
        BgmPcm ship;
        const char *shipped = "themes/default/sound/bgm.mp3";
        memset(&ship, 0, sizeof(ship));
        expect(bgm_decode_native(shipped, &ship) == 0, "decode the shipped menu track");
        if (ship.samples) {
            expect(ship.rate == 44100 && ship.channels == 2, "shipped track is 44.1 kHz stereo");
            expect(ship.gapless == 1, "shipped track has a LAME/Xing header");
            expect(ship.delay == 576 && ship.padding == 1152, "shipped encoder delay and padding");
            expect(ship.frames == 3528000, "shipped track trims to 80 s at 44100 Hz");
            expect_max(seam_silence(ship.samples, ship.frames, 2, 2048, 8), 8,
                       "shipped native seam has no silence run");
            play = bgm_resample_loop(ship.samples, ship.frames, ship.channels, ship.rate, &play_frames);
            expect(play && play_frames == ship.frames, "44.1 kHz stereo loop is not resampled");
            if (play) {
                expect_max(seam_silence(play, play_frames, BGM_CH, 2048, 8), 8,
                           "shipped playback seam has no silence run");
                expect_max(seam_step(play, play_frames, BGM_CH),
                           seam_step(ship.samples, ship.frames, 2) + 200,
                           "resampling does not add a click at the wrap");
            }
            free(play);
        }
        free(ship.samples);
    }

    /* Dot Matrix menu track. 44.1 kHz stereo, about 18.46 s at 104 BPM.
       Gapless length is the generator's 814154 frames. */
    {
        BgmPcm ship;
        const char *shipped = "themes/dot-matrix/sound/bgm.mp3";
        memset(&ship, 0, sizeof(ship));
        expect(bgm_decode_native(shipped, &ship) == 0, "decode the Dot Matrix menu track");
        if (ship.samples) {
            expect(ship.rate == 44100 && ship.channels == 2, "Dot Matrix track is 44.1 kHz stereo");
            expect(ship.gapless == 1, "Dot Matrix track has a LAME/Xing header");
            expect(ship.frames == 814154, "Dot Matrix track trims to the 8-bar loop");
            expect_max(seam_silence(ship.samples, ship.frames, 2, 2048, 8), 8,
                       "Dot Matrix native seam has no silence run");
            play = bgm_resample_loop(ship.samples, ship.frames, ship.channels, ship.rate, &play_frames);
            expect(play && play_frames == ship.frames, "Dot Matrix 44.1 kHz loop is not resampled");
            if (play) {
                expect_max(seam_silence(play, play_frames, BGM_CH, 2048, 8), 8,
                           "Dot Matrix playback seam has no silence run");
                expect_max(seam_step(play, play_frames, BGM_CH),
                           seam_step(ship.samples, ship.frames, 2) + 200,
                           "Dot Matrix resampling does not add a click at the wrap");
            }
            free(play);
        }
        free(ship.samples);
    }
}

static void expect_label(int has, float rating, const char *want, const char *message)
{
    const char *got = eslist_rating_label(has, rating);
    if (!want)
        expect(got == NULL, message);
    else
        expect(got && strcmp(got, want) == 0, message);
}

static const EsEntry *entry_named(const EsEntry *items, int count, const char *name)
{
    int i;
    for (i = 0; i < count; i++) {
        if (strcmp(items[i].name, name) == 0)
            return &items[i];
    }
    return NULL;
}

/* EmulationStation gamelist.xml, read as written. No Rediviva tags. */
static void test_es_gamelist(const char *root)
{
    char decoded[128];
    char date[64];
    EsEntry *items = NULL;
    int count = 0;
    const EsEntry *usa;
    const EsEntry *japan;
    const EsEntry *root_game;
    const EsEntry *only;
    const char *xml =
        "<?xml version=\"1.0\"?>\n"
        "<gameList>\n"
        "<game id=\"7\" source=\"screenscraper\">\n"
        "<path>./usa/Game.zip</path>\n"
        "<name>USA &amp; Game</name>\n"
        "<desc><![CDATA[A < B &amp; C]]></desc>\n"
        "<rating>0.85</rating>\n"
        "<releasedate>19940418T153000</releasedate>\n"
        "<developer>Dev &lt;X&gt;</developer>\n"
        "<publisher>&quot;Pub&quot;</publisher>\n"
        "<genre>Puzzle</genre>\n"
        "<players>1-2</players>\n"
        "<video>./movies/ignored.mp4</video>\n"
        "<image>./images/usa.png</image>\n"
        "</game>\n"
        "<game>\n"
        "<path>./japan/Game.zip</path>\n"
        "<name>Japan Game</name>\n"
        "<desc>Rock &#169; &#xA9;</desc>\n"
        "<rating>0.19</rating>\n"
        "<releasedate>19940101T000000</releasedate>\n"
        "</game>\n"
        "<game id='root'>\n"
        "<path>./Game.zip</path>\n"
        "<name>Root Game</name>\n"
        "<rating></rating>\n"
        "</game>\n"
        "<game>\n"
        "<path>./folder/Unique.zip</path>\n"
        "<name>Unique Title</name>\n"
        "<rating>nope</rating>\n"
        "</game>\n"
        "<game>\n"
        "<path>./Empty Rate.zip</path>\n"
        "<name>Empty Rate</name>\n"
        "<rating>   </rating>\n"
        "</game>\n"
        "<game>\n"
        "<path>./High.zip</path>\n"
        "<name>High</name>\n"
        "<rating>1.5</rating>\n"
        "</game>\n"
        "<game>\n"
        "<path>./Low.zip</path>\n"
        "<name>Low</name>\n"
        "<rating>-0.1</rating>\n"
        "</game>\n"
        "<!-- <game><path>./Hidden.zip</path><name>Hidden</name></game> -->\n"
        "</gameList>\n";

    eslist_cache_clear();
    eslist_xml_decode("Rock &amp; Roll &lt;3&gt; &quot;Q&quot; &apos;s", decoded, sizeof(decoded));
    expect(strcmp(decoded, "Rock & Roll <3> \"Q\" 's") == 0, "named entities decode once");
    eslist_xml_decode("&#60;&#x3e;", decoded, sizeof(decoded));
    expect(strcmp(decoded, "<>") == 0, "decimal and hex references");
    eslist_xml_decode("&#169;", decoded, sizeof(decoded));
    expect(strcmp(decoded, "\xC2\xA9") == 0, "decimal reference is UTF-8");
    eslist_xml_decode("&#xA9;", decoded, sizeof(decoded));
    expect(strcmp(decoded, "\xC2\xA9") == 0, "hex reference is UTF-8");
    eslist_xml_decode("<![CDATA[A < B &amp; C]]>", decoded, sizeof(decoded));
    expect(strcmp(decoded, "A < B &amp; C") == 0, "CDATA is literal, including an entity");
    eslist_xml_decode("A &amp; <![CDATA[B < C]]> D", decoded, sizeof(decoded));
    expect(strcmp(decoded, "A & B < C D") == 0, "text and CDATA are concatenated");
    eslist_xml_decode("&amp;lt;", decoded, sizeof(decoded));
    expect(strcmp(decoded, "&lt;") == 0, "a double-escaped entity is one pass");

    expect(eslist_parse(xml, NULL, 1, NULL, &items, &count) == 0, "gamelist parses");
    expect(count == 7, "attribute games are read and a comment is not");
    usa = eslist_find(items, count, "usa/Game.zip");
    japan = eslist_find(items, count, "./japan/Game.zip");
    root_game = eslist_find(items, count, "Game.zip");
    only = eslist_find(items, count, "Unique.zip");
    expect(usa && strcmp(usa->name, "USA & Game") == 0, "relative path picks the usa subfolder");
    expect(usa && strcmp(usa->desc, "A < B &amp; C") == 0, "description CDATA is kept");
    expect(usa && usa->has_rating && usa->rating >= 0.85f && usa->rating < 0.86f, "rating 0.85 parses");
    expect(usa && strcmp(usa->releasedate, "April 18, 1994") == 0, "full release date");
    expect(usa && strcmp(usa->developer, "Dev <X>") == 0, "developer entities");
    expect(usa && strcmp(usa->publisher, "\"Pub\"") == 0, "publisher quotes");
    expect(usa && strcmp(usa->genre, "Puzzle") == 0, "genre");
    expect(usa && strcmp(usa->players, "1-2") == 0, "players");
    expect(usa && strcmp(usa->image, "./images/usa.png") == 0, "image path is kept when no directory is given");
    expect(usa && strstr(usa->name, "ignored") == NULL, "unknown tags are not the name");
    expect(japan && strcmp(japan->name, "Japan Game") == 0, "japan subfolder does not collide with usa");
    expect(japan && japan->desc && strstr(japan->desc, "\xC2\xA9") != NULL, "numeric references in a description");
    expect(japan && strcmp(japan->releasedate, "1994") == 0, "January 1 is the year only");
    expect(root_game && strcmp(root_game->name, "Root Game") == 0, "root Game.zip is not a subfolder entry");
    expect(root_game && !root_game->has_rating, "empty rating is no rating");
    expect(only && strcmp(only->name, "Unique Title") == 0, "file name fallback when the relative path misses");
    expect(entry_named(items, count, "Empty Rate") && !entry_named(items, count, "Empty Rate")->has_rating,
           "whitespace rating is no rating");
    expect(entry_named(items, count, "High") && !entry_named(items, count, "High")->has_rating,
           "a rating above 1 is unparsable");
    expect(entry_named(items, count, "Low") && !entry_named(items, count, "Low")->has_rating,
           "a rating below 0 is unparsable");
    expect(eslist_find(items, count, "Hidden.zip") == NULL, "a commented game is ignored");
    eslist_free(items, count);
    items = NULL;

    expect_label(1, 0.85f, "Very Positive", "0.85 is Very Positive");
    expect_label(1, 0.84f, "Positive", "0.84 is Positive");
    expect_label(1, 0.80f, "Positive", "0.80 is Positive");
    expect_label(1, 0.70f, "Mostly Positive", "0.70 is Mostly Positive");
    expect_label(1, 0.40f, "Mixed", "0.40 is Mixed");
    expect_label(1, 0.20f, "Mostly Negative", "0.20 is Mostly Negative");
    expect_label(1, 0.19f, "Negative", "0.19 is Negative");
    expect_label(0, 0.90f, NULL, "missing rating has no label");
    expect_label(1, 0.0f, "Negative", "a real zero is Negative");

    expect(eslist_format_releasedate("19940418T000000", date, sizeof(date)) == 1 &&
               strcmp(date, "April 18, 1994") == 0,
           "YYYYMMDDTHHMMSS");
    expect(eslist_format_releasedate("19940101T120000", date, sizeof(date)) == 1 && strcmp(date, "1994") == 0,
           "January 1 with a time is still the year");
    expect(eslist_format_releasedate("20000229T000000", date, sizeof(date)) == 1 &&
               strcmp(date, "February 29, 2000") == 0,
           "a leap day parses");
    expect(eslist_format_releasedate("19940229T000000", date, sizeof(date)) == 0 && date[0] == '\0',
           "a non-leap February 29 is unparsable");
    expect(eslist_format_releasedate("1994-04-18", date, sizeof(date)) == 0, "a dashed date is unparsable");
    expect(eslist_format_releasedate("19941301T000000", date, sizeof(date)) == 0, "month 13 is unparsable");
    expect(eslist_format_releasedate("", date, sizeof(date)) == 0, "an empty date is unparsable");

    {
        char snes[512];
        char usa_dir[512];
        char japan_dir[512];
        char list[512];
        char rom[512];
        char image[512];
        char png[512];
        Catalog catalog;
        System system;
        EsEntry one;
        int i;
        int saw_usa = 0;
        snprintf(snes, sizeof(snes), "%s/snes-es", root);
        snprintf(usa_dir, sizeof(usa_dir), "%s/usa", snes);
        snprintf(japan_dir, sizeof(japan_dir), "%s/japan", snes);
        snprintf(png, sizeof(png), "%s/images", snes);
        mkdir(snes, 0755);
        mkdir(usa_dir, 0755);
        mkdir(japan_dir, 0755);
        mkdir(png, 0755);
        snprintf(rom, sizeof(rom), "%s/Game.zip", usa_dir);
        write_text(rom, "zip");
        snprintf(rom, sizeof(rom), "%s/Game.zip", japan_dir);
        write_text(rom, "zip");
        snprintf(rom, sizeof(rom), "%s/Game.zip", snes);
        write_text(rom, "zip");
        snprintf(image, sizeof(image), "%s/usa.png", png);
        write_text(image, "png");
        snprintf(list, sizeof(list), "%s/gamelist.xml", snes);
        write_text(list,
                   "<gameList>\n"
                   "<game><path>./usa/Game.zip</path><name>USA Cart</name>"
                   "<image>./images/usa.png</image><rating>0.84</rating>"
                   "<releasedate>19910623T000000</releasedate>"
                   "<desc>A long blurb.</desc></game>\n"
                   "<game><path>./japan/Game.zip</path><name>Japan Cart</name><rating>0.20</rating></game>\n"
                   "<game><path>./Game.zip</path><name>Root Cart</name><rating>0.40</rating></game>\n"
                   "</gameList>\n");
        eslist_cache_clear();
        memset(&system, 0, sizeof(system));
        str_copy(system.name, sizeof(system.name), "snes");
        str_copy(system.fullname, sizeof(system.fullname), "Super Nintendo");
        str_copy(system.path, sizeof(system.path), snes);
        str_copy(system.extensions, sizeof(system.extensions), ".zip");
        catalog_init(&catalog);
        expect(catalog_scan(&catalog, &system, usa_dir) == 1, "subfolder scan sees one rom");
        expect(catalog.game_count == 1 && strcmp(catalog.games[0].name, "USA Cart") == 0,
               "parent gamelist matches usa/Game.zip");
        expect(catalog.games[0].has_rating && catalog.games[0].rating >= 0.84f && catalog.games[0].rating < 0.85f,
               "scan keeps the rating and not the description");
        expect(strstr(catalog.games[0].image, "usa.png") != NULL, "subfolder image resolves from the list directory");
        catalog_scan(&catalog, &system, japan_dir);
        expect(catalog.game_count == 1 && strcmp(catalog.games[0].name, "Japan Cart") == 0,
               "japan/Game.zip does not reuse the usa entry");
        catalog_scan(&catalog, &system, snes);
        for (i = 0; i < catalog.game_count; i++) {
            if (strcmp(catalog.games[i].name, "Root Cart") == 0)
                saw_usa = 1;
            expect(strcmp(catalog.games[i].name, "USA Cart") != 0, "a directory is not renamed from a nested rom");
        }
        expect(saw_usa, "the root rom uses the root gamelist entry");
        snprintf(rom, sizeof(rom), "%s/usa/Game.zip", snes);
        expect(eslist_read_game(rom, &one) == 1, "info lookup finds the subfolder entry");
        expect(strcmp(one.name, "USA Cart") == 0, "info name");
        expect(one.desc && strcmp(one.desc, "A long blurb.") == 0, "description is loaded for one game");
        expect(strcmp(one.releasedate, "June 23, 1991") == 0, "info date");
        free(one.desc);
        snprintf(list, sizeof(list), "%s/miyoogamelist.xml", japan_dir);
        write_text(list,
                   "<gameList><game><path>./Game.zip</path><name>Miyoo Cart</name><rating>0.70</rating></game></gameList>\n");
        eslist_cache_clear();
        catalog_scan(&catalog, &system, japan_dir);
        expect(catalog.game_count == 1 && strcmp(catalog.games[0].name, "Miyoo Cart") == 0,
               "miyoogamelist.xml is the fallback when gamelist.xml is absent");
        expect(catalog.games[0].has_rating == 1, "miyoo rating is read");
        catalog_free(&catalog);
    }
}

static int png_wh(const char *path, int *width, int *height)
{
    unsigned char hdr[24];
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    if (fread(hdr, 1, sizeof(hdr), file) != sizeof(hdr)) {
        fclose(file);
        return 0;
    }
    fclose(file);
    if (memcmp(hdr, "\x89PNG\r\n\x1a\n", 8) != 0 || memcmp(hdr + 12, "IHDR", 4) != 0)
        return 0;
    if (width)
        *width = (hdr[16] << 24) | (hdr[17] << 16) | (hdr[18] << 8) | hdr[19];
    if (height)
        *height = (hdr[20] << 24) | (hdr[21] << 16) | (hdr[22] << 8) | hdr[23];
    return 1;
}

static void expect_version(const char *ymd, const char *want, const char *message)
{
    char display[16];
    int rc = upgrade_format_version(ymd, display, sizeof(display));
    if (strcmp(want, "Unknown") == 0)
        expect(rc != 0 && strcmp(display, "Unknown") == 0, message);
    else
        expect(rc == 0 && strcmp(display, want) == 0, message);
}

static void test_about(void)
{
    char value[64];
    const char *os =
        "OS_VERSION=\"20261213\"\n"
        "BUILD_DATE=\"2026-12-13\"\n"
        "BUILD_ID=\"abcdef1234567890\"\n"
        "BUILD_BRANCH=\"main\"\n";

    expect(about_os_field(os, "OS_VERSION", value, sizeof(value)) == 0, "OS_VERSION field");
    expect(strcmp(value, "20261213") == 0, "OS_VERSION value");
    expect(about_os_field(os, "BUILD_DATE", value, sizeof(value)) == 0, "BUILD_DATE field");
    expect(strcmp(value, "2026-12-13") == 0, "BUILD_DATE value");
    expect(about_os_field(os, "BUILD_ID", value, sizeof(value)) == 0, "BUILD_ID field");
    {
        char short_id[16];
        about_short_build_id(value, short_id, sizeof(short_id));
        expect(strcmp(short_id, "abcdef1") == 0, "short BUILD_ID is 7 characters");
    }
    expect(about_os_field(os, "BUILD_BRANCH", value, sizeof(value)) == 0, "BUILD_BRANCH field");
    expect(strcmp(value, "main") == 0, "BUILD_BRANCH value");
    expect(about_os_field(os, "MISSING", value, sizeof(value)) != 0 && value[0] == '\0',
           "missing os-release key");

    about_ddr_type(1200000, value, sizeof(value));
    expect(strcmp(value, "LPDDR3") == 0, "1200000 microvolts is LPDDR3");
    about_ddr_type(1100000, value, sizeof(value));
    expect(strcmp(value, "LPDDR4") == 0, "1100000 microvolts is LPDDR4");
    about_ddr_type(1000000, value, sizeof(value));
    expect(strcmp(value, "Unknown") == 0, "other DRAM voltage is Unknown");

    /* 900 MiB rounds up to 1 GB. 1800 MiB rounds up to 2 GB. */
    about_marketed_memory(900ull * 1024ull * 1024ull, value, sizeof(value));
    expect(strcmp(value, "1 GB") == 0, "900 MiB markets as 1 GB");
    about_marketed_memory(1800ull * 1024ull * 1024ull, value, sizeof(value));
    expect(strcmp(value, "2 GB") == 0, "1800 MiB markets as 2 GB");
    about_marketed_memory(0, value, sizeof(value));
    expect(strcmp(value, "Unknown") == 0, "zero memory is Unknown");
}

static void test_upgrade(void)
{
    UpgradeRelease release;
    char ymd[16];
    char display[16];
    char digest[65];
    const char *os_quoted =
        "NAME=\"Rediviva\"\n"
        "OS_VERSION=\"20261213\"\n"
        "OS_BUILD=release\n";
    const char *os_plain = "OS_VERSION=20240229\r\n";
    const char *os_spaced = "OS_VERSION = '20260105'\n";
    const char *os_comment = "# OS_VERSION=20261213\nOS_VERSION=\n";
    const char *os_bad = "OS_VERSION=\"20260229\"\n";
    const char *os_nov = "OS_VERSION=20241131\n";
    const char *latest =
        "{\n"
        "  \"tag_name\": \"20261213\",\n"
        "  \"assets\": [\n"
        "    {\"name\": \"notes.txt\", \"browser_download_url\": \"https://example.invalid/notes.txt\", \"size\": 12},\n"
        "    {\"name\": \"Rediviva-H700.aarch64-20260101.tar\",\n"
        "     \"browser_download_url\": \"https://github.com/QQh0st/Rediviva/releases/download/20260101/Rediviva-H700.aarch64-20260101.tar\",\n"
        "     \"size\": 10},\n"
        "    {\"name\": \"Rediviva-H700.aarch64-20260101.tar.sha256\",\n"
        "     \"browser_download_url\": \"https://github.com/QQh0st/Rediviva/releases/download/20260101/old.tar.sha256\",\n"
        "     \"size\": 80},\n"
        "    {\"name\": \"Rediviva-H700.aarch64-20261213.tar.sha256\",\n"
        "     \"browser_download_url\": \"https://github.com/QQh0st/Rediviva/releases/download/20261213/Rediviva-H700.aarch64-20261213.tar.sha256\",\n"
        "     \"size\": 90},\n"
        "    {\"name\": \"Rediviva-H700.aarch64-20261213.tar\",\n"
        "     \"browser_download_url\": \"https://github.com/QQh0st/Rediviva/releases/download/20261213/Rediviva-H700.aarch64-20261213.tar\",\n"
        "     \"size\": 891289600},\n"
        "    {\"name\": \"Rediviva-H700.aarch64-20261213.tar.gz\",\n"
        "     \"browser_download_url\": \"https://github.com/QQh0st/Rediviva/releases/download/20261213/nope.tar.gz\",\n"
        "     \"size\": 5},\n"
        "    {\"name\": \"Rediviva-H700.aarch64-20261340.tar\",\n"
        "     \"browser_download_url\": \"https://github.com/QQh0st/Rediviva/releases/download/bad/nope.tar\",\n"
        "     \"size\": 5}\n"
        "  ]\n"
        "}\n";
    const char *no_tar =
        "{\"assets\":[{\"name\":\"readme\",\"browser_download_url\":\"https://example.invalid/a\",\"size\":1}]}";
    const char *no_sha =
        "{\"assets\":[{\"name\":\"Rediviva-H700.aarch64-20261213.tar\","
        "\"browser_download_url\":\"https://example.invalid/a.tar\",\"size\":42}]}";
    const char *http_only =
        "{\"assets\":[{\"name\":\"Rediviva-H700.aarch64-20261213.tar\","
        "\"browser_download_url\":\"http://example.invalid/a.tar\",\"size\":42}]}";
    const char *hex = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    const char *line =
        "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA  "
        "Rediviva-H700.aarch64-20261213.tar\n";
    const char *other = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab";
    const long long headroom = 256LL * 1024LL * 1024LL;
    const long long fallback = (12LL * 1024LL * 1024LL * 1024LL) / 10LL;

    expect_version("20261213", "12-13-2026", "build date 20261213");
    expect_version("20260101", "01-01-2026", "build date 20260101");
    expect_version("20241231", "12-31-2024", "build date 20241231");
    expect_version("20240229", "02-29-2024", "leap day 2024");
    expect_version("20260229", "Unknown", "2026 is not a leap year");
    expect_version("20241131", "Unknown", "November has 30 days");
    expect_version("20261301", "Unknown", "month 13");
    expect_version("20260001", "Unknown", "month 0");
    expect_version("20261200", "Unknown", "day 0");
    expect_version("20261232", "Unknown", "day 32");
    expect_version("2026121", "Unknown", "seven digits");
    expect_version("202612130", "Unknown", "nine digits");
    expect_version("abcdefgh", "Unknown", "letters");
    expect_version("2026-12-13", "Unknown", "dashes are not YYYYMMDD");
    expect_version("", "Unknown", "empty version");
    expect_version(NULL, "Unknown", "missing version");

    expect(upgrade_installed_version(os_quoted, ymd, sizeof(ymd), display, sizeof(display)) == 0, "quoted OS_VERSION");
    expect(strcmp(ymd, "20261213") == 0 && strcmp(display, "12-13-2026") == 0, "quoted date");
    expect(upgrade_installed_version(os_plain, ymd, sizeof(ymd), display, sizeof(display)) == 0, "plain OS_VERSION");
    expect(strcmp(display, "02-29-2024") == 0, "plain leap day");
    expect(upgrade_installed_version(os_spaced, ymd, sizeof(ymd), display, sizeof(display)) == 0, "spaced OS_VERSION");
    expect(strcmp(ymd, "20260105") == 0 && strcmp(display, "01-05-2026") == 0, "single quoted date");
    expect(upgrade_installed_version(os_comment, ymd, sizeof(ymd), display, sizeof(display)) != 0, "comment and empty value");
    expect(ymd[0] == '\0' && strcmp(display, "Unknown") == 0, "empty OS_VERSION stays unknown");
    expect(upgrade_installed_version(os_bad, ymd, sizeof(ymd), display, sizeof(display)) != 0, "non-leap OS_VERSION");
    expect(strcmp(display, "Unknown") == 0, "non-leap display");
    expect(upgrade_installed_version(os_nov, ymd, sizeof(ymd), display, sizeof(display)) != 0, "short month OS_VERSION");
    expect(upgrade_installed_version(NULL, ymd, sizeof(ymd), display, sizeof(display)) != 0, "missing os-release");
    expect(strcmp(display, "Unknown") == 0 && ymd[0] == '\0', "missing os-release display");
    expect(upgrade_installed_version("NAME=Rediviva\n", ymd, sizeof(ymd), display, sizeof(display)) != 0, "no OS_VERSION key");

    expect(upgrade_parse_latest(latest, &release) == 0, "latest release parses");
    expect(strcmp(release.name, "Rediviva-H700.aarch64-20261213.tar") == 0, "newest tar name");
    expect(strcmp(release.url,
                  "https://github.com/QQh0st/Rediviva/releases/download/20261213/Rediviva-H700.aarch64-20261213.tar") == 0,
           "newest tar url");
    expect(release.size == 891289600LL, "tar size");
    expect(strcmp(release.ymd, "20261213") == 0 && strcmp(release.display, "12-13-2026") == 0, "tar date");
    expect(release.has_sha == 1, "matching checksum asset");
    expect(strcmp(release.sha_url,
                  "https://github.com/QQh0st/Rediviva/releases/download/20261213/Rediviva-H700.aarch64-20261213.tar.sha256") == 0,
           "checksum url matches the chosen tar");
    expect(upgrade_parse_latest("{", &release) == -1, "broken JSON");
    expect(upgrade_parse_latest("{\"tag_name\":\"x\"}", &release) == -1, "JSON without assets");
    expect(upgrade_parse_latest(no_tar, &release) == -2, "no system image asset");
    expect(release.name[0] == '\0', "failed parse clears the release");
    expect(upgrade_parse_latest(no_sha, &release) == 0 && release.has_sha == 0, "tar without a checksum");
    expect(release.size == 42 && strcmp(release.display, "12-13-2026") == 0, "checksum-less tar still has a date");
    expect(upgrade_parse_latest(http_only, &release) == -2, "http download url is refused");
    expect(upgrade_is_image_tar("Rediviva-H700.aarch64-20261213.tar.sha256", ymd, sizeof(ymd)) == 0,
           "checksum name is not the image");
    expect(upgrade_is_image_tar("Rediviva-H700.aarch64-20261213.tar", ymd, sizeof(ymd)) == 1, "image name");
    expect(strcmp(ymd, "20261213") == 0, "image name date");

    expect(upgrade_parse_digest(hex, digest, sizeof(digest)) == 0, "bare digest");
    expect(strcmp(digest, hex) == 0, "bare digest is lowercase");
    expect(upgrade_parse_digest(line, digest, sizeof(digest)) == 0, "sha256sum line");
    expect(upgrade_digests_match(hex, line) == 1, "checksum compare ignores case and the file name");
    expect(upgrade_digests_match(hex, other) == 0, "one different digit does not match");
    expect(upgrade_parse_digest("abcd", digest, sizeof(digest)) != 0, "short digest");
    expect(upgrade_parse_digest(
               "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
               digest, sizeof(digest)) != 0,
           "65 hex digits are not a digest");
    expect(upgrade_digests_match("", hex) == 0, "empty checksum does not match");
    expect(upgrade_digests_match(NULL, hex) == 0, "missing checksum does not match");

    expect(upgrade_is_newer("20261201", "20261213") == 1, "newer image");
    expect(upgrade_is_newer("20261213", "20261213") == 0, "same date is not newer");
    expect(upgrade_is_newer("20261213", "20260101") == 0, "older image is not newer");
    expect(upgrade_is_newer("", "20261213") == 1, "missing installed date can still update");
    expect(upgrade_is_newer("20261213", "20260229") == 0, "impossible remote date is not newer");
    expect(upgrade_bytes_required(0) == fallback, "unknown size needs 1.2 GiB");
    expect(upgrade_bytes_required(-4) == fallback, "negative size uses the fallback");
    expect(upgrade_bytes_required(100) == 100 + headroom, "known size keeps a 256 MiB margin");
}

static void put_list_entry(ListEntry *entry, const char *label, const char *rom, const char *system)
{
    memset(entry, 0, sizeof(*entry));
    str_copy(entry->label, sizeof(entry->label), label);
    str_copy(entry->rompath, sizeof(entry->rompath), rom);
    str_copy(entry->system, sizeof(entry->system), system);
    str_copy(entry->launch, sizeof(entry->launch), "/usr/bin/runemu.sh");
    entry->type = 5;
}

static int near_rating(float value, float want)
{
    float delta = value - want;
    if (delta < 0)
        delta = -delta;
    return delta < 0.0001f;
}

/* The favorite line keeps a rating, including the no-rating value.
   An older line has no field. recentlist.json uses the same saver and
   must not grow a rating field. */
static void test_favorite_ratings(const char *root)
{
    char dir[512];
    char gb[512];
    char snes[512];
    char gg[512];
    char rated_rom[512];
    char plain_rom[512];
    char bad_rom[512];
    char fav[512];
    char recent[512];
    char text[4096];
    GameList list;
    ListEntry entry;
    struct stat st;
    char *raw;

    snprintf(dir, sizeof(dir), "%s/favrate", root);
    snprintf(gb, sizeof(gb), "%s/gb", dir);
    snprintf(snes, sizeof(snes), "%s/snes", dir);
    snprintf(gg, sizeof(gg), "%s/gg", dir);
    mkdir(dir, 0755);
    mkdir(gb, 0755);
    mkdir(snes, 0755);
    mkdir(gg, 0755);
    snprintf(rated_rom, sizeof(rated_rom), "%s/Rated.gb", gb);
    snprintf(plain_rom, sizeof(plain_rom), "%s/Plain.sfc", snes);
    snprintf(bad_rom, sizeof(bad_rom), "%s/Bad.gg", gg);
    write_text(rated_rom, "gb");
    write_text(plain_rom, "sfc");
    write_text(bad_rom, "gg");
    snprintf(text, sizeof(text), "%s/gamelist.xml", gb);
    write_text(text,
               "<gameList><game><path>./Rated.gb</path><name>Rated</name>"
               "<rating>0.50</rating></game></gameList>\n");
    snprintf(text, sizeof(text), "%s/gamelist.xml", snes);
    write_text(text,
               "<gameList><game><path>./Plain.sfc</path><name>Plain</name></game></gameList>\n");
    snprintf(text, sizeof(text), "%s/gamelist.xml", gg);
    write_text(text,
               "<gameList><game><path>./Bad.gg</path><name>Bad</name>"
               "<rating>nope</rating></game></gameList>\n");

    snprintf(recent, sizeof(recent), "%s/recentlist.json", dir);
    gamelist_init(&list, recent);
    put_list_entry(&entry, "Rated", rated_rom, "gb");
    expect(gamelist_push_front(&list, &entry) == 0, "recent push");
    expect(list.entries[0].rating_known == 0, "a recent has no rating field");
    expect(gamelist_save(&list) == 0, "save recentlist.json");
    raw = read_file(recent, NULL);
    expect(raw && strstr(raw, "rating") == NULL, "recentlist.json has no rating field");
    free(raw);
    gamelist_init(&list, recent);
    expect(gamelist_load(&list) == 1, "recentlist.json still loads");
    expect(list.entries[0].rating_known == 0, "a loaded recent is not a stored rating");

    snprintf(fav, sizeof(fav), "%s/favourite.json", dir);
    gamelist_init(&list, fav);
    put_list_entry(&entry, "Rated", rated_rom, "gb");
    list_entry_set_rating(&entry, 1, 0.5f);
    gamelist_push_front(&list, &entry);
    put_list_entry(&entry, "Zero", rated_rom, "gb");
    /* A real 0 is a rating. It is not the no-rating value. This is a
       second rom so the line is not the same path as Rated.gb. */
    list_entry_set_rating(&entry, 1, 0.0f);
    entry.rompath[strlen(entry.rompath) - 1] = 'x';
    write_text(entry.rompath, "x");
    gamelist_push_front(&list, &entry);
    put_list_entry(&entry, "None", plain_rom, "snes");
    list_entry_set_rating(&entry, 0, 0);
    gamelist_push_front(&list, &entry);
    put_list_entry(&entry, "High", bad_rom, "gg");
    list_entry_set_rating(&entry, 1, 1.5f);
    gamelist_push_front(&list, &entry);
    expect(gamelist_save(&list) == 0, "save ratings");
    raw = read_file(fav, NULL);
    expect(raw && strstr(raw, "\"rating\":0.5000") != NULL, "0.50 is written as a number");
    expect(raw && strstr(raw, "\"rating\":0.0000") != NULL, "0 is written as a number");
    expect(raw && strstr(raw, "\"rating\":null") != NULL, "no rating is null");
    free(raw);
    gamelist_init(&list, fav);
    expect(gamelist_load(&list) == 4, "favourite.json with ratings loads");
    expect(list.entries[3].rating_known && list.entries[3].has_rating &&
               near_rating(list.entries[3].rating, 0.5f),
           "stored 0.50 reads back");
    expect(list.entries[2].rating_known && list.entries[2].has_rating &&
               near_rating(list.entries[2].rating, 0.0f),
           "stored 0 reads back as a rating");
    expect(list.entries[1].rating_known && !list.entries[1].has_rating, "stored null is no rating");
    expect(list.entries[0].rating_known && !list.entries[0].has_rating, "an out-of-range value is stored as no rating");

    /* Older lines. The first open looks each one up, then later opens do not. */
    eslist_cache_clear();
    gamelist_init(&list, fav);
    {
        FILE *file = fopen(fav, "w");
        if (!file) {
            perror(fav);
            exit(1);
        }
        fprintf(file,
                "{\"label\":\"Rated\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
                "\"imgpath\":\"\",\"rompath\":\"%s\",\"system\":\"gb\",\"command\":\"\"}\n",
                rated_rom);
        fprintf(file,
                "{\"label\":\"Plain\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
                "\"imgpath\":\"\",\"rompath\":\"%s\",\"system\":\"snes\",\"command\":\"\"}\n",
                plain_rom);
        fprintf(file,
                "{\"label\":\"Bad\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
                "\"imgpath\":\"\",\"rompath\":\"%s\",\"system\":\"gg\",\"command\":\"\"}\n",
                bad_rom);
        fprintf(file,
                "{\"label\":\"Kept\",\"launch\":\"/usr/bin/runemu.sh\",\"type\":5,"
                "\"imgpath\":\"\",\"rompath\":\"%s\",\"system\":\"gb\",\"command\":\"\","
                "\"rating\":0.2500}\n",
                rated_rom);
        fclose(file);
    }
    /* Two lines share Rated.gb. Load keeps both because the file exists. */
    expect(gamelist_load(&list) == 4, "older favourite.json loads");
    expect(!list.entries[0].rating_known && !list.entries[1].rating_known && !list.entries[2].rating_known,
           "older lines have no rating field");
    expect(list.entries[3].rating_known && list.entries[3].has_rating && near_rating(list.entries[3].rating, 0.25f),
           "a line that already has a rating is kept");
    expect(gamelist_fill_ratings(&list) == 3, "three older lines are filled");
    expect(list.entries[0].has_rating && near_rating(list.entries[0].rating, 0.5f), "gb rating is 0.50");
    expect(list.entries[1].rating_known && !list.entries[1].has_rating, "a gamelist with no rating stores null");
    expect(list.entries[2].rating_known && !list.entries[2].has_rating, "an invalid gamelist rating stores null");
    expect(list.entries[3].has_rating && near_rating(list.entries[3].rating, 0.25f),
           "the stored 0.25 is not replaced");
    gamelist_init(&list, fav);
    expect(gamelist_load(&list) == 4, "filled favourite.json loads");
    expect(list.entries[0].rating_known && list.entries[1].rating_known && list.entries[2].rating_known,
           "filled lines have the field");
    if (stat(fav, &st) != 0) {
        expect(0, "favourite.json stat");
        eslist_cache_clear();
        return;
    }
    if (set_mtime(fav, 5000) != 0)
        expect(0, "favourite.json mtime");
    snprintf(text, sizeof(text), "%s/gamelist.xml", gb);
    write_text(text,
               "<gameList><game><path>./Rated.gb</path><name>Rated</name>"
               "<rating>0.10</rating></game></gameList>\n");
    eslist_cache_clear();
    expect(gamelist_fill_ratings(&list) == 0, "a second open does not look ratings up");
    expect(list.entries[0].has_rating && near_rating(list.entries[0].rating, 0.5f),
           "a later gamelist edit does not change the stored rating");
    expect(stat(fav, &st) == 0 && st.st_mtime == 5000, "the second open does not rewrite favourite.json");
    eslist_cache_clear();
}

/* Select sorts the displayed title, ignoring case, and keeps equal titles
   in their old order. The highlighted rom is found again after the move. */
static void test_favorite_sort(const char *root)
{
    char dir[512];
    char fav[512];
    char path[512];
    GameList list;
    ListEntry entry;
    char keep[384];
    int after;
    static const char *names[] = {
        "zeta.gb",
        "Same.gb",
        "Alpha (USA).gg",
        "beta.sfc",
        "Same.gg",
        "alpha.gb",
        "Alpha (Japan).md"
    };
    static const char *systems[] = {"gb", "gb", "gg", "snes", "gg", "gb", "md"};
    static const char *order[] = {
        "alpha.gb",
        "Alpha (Japan).md",
        "Alpha (USA).gg",
        "beta.sfc",
        "Same.gb",
        "Same.gg",
        "zeta.gb"
    };
    int i;

    snprintf(dir, sizeof(dir), "%s/favsort", root);
    mkdir(dir, 0755);
    snprintf(fav, sizeof(fav), "%s/favourite.json", dir);
    gamelist_init(&list, fav);
    for (i = 0; i < 7; i++) {
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        write_text(path, "rom");
        put_list_entry(&entry, names[i], path, systems[i]);
        list.entries[list.count++] = entry;
    }
    expect(list.count == 7, "seven favorites");
    str_copy(keep, sizeof(keep), list.entries[0].rompath);
    expect(strcmp(list.entries[0].label, "zeta.gb") == 0, "zeta starts first");
    expect(strcmp(list.entries[1].label, "Same.gb") == 0 && strcmp(list.entries[4].label, "Same.gg") == 0,
           "the two Same titles start in that order");
    gamelist_sort_by_title(&list);
    expect(gamelist_save(&list) == 0, "save sorted favourite.json");
    for (i = 0; i < 7; i++)
        expect(strcmp(list.entries[i].label, order[i]) == 0, "sorted by displayed title");
    after = gamelist_find_rom(&list, keep);
    expect(after == 6, "the highlighted rom moved to its sorted place");
    expect(after >= 0 && strcmp(list.entries[after].label, "zeta.gb") == 0, "the highlighted rom is still zeta");
    /* Same.gb was listed before Same.gg. Equal titles stay in that order. */
    expect(strcmp(list.entries[4].label, "Same.gb") == 0 && strcmp(list.entries[5].label, "Same.gg") == 0,
           "equal titles keep their order");
    gamelist_init(&list, fav);
    expect(gamelist_load(&list) == 7, "sorted favourite.json loads");
    for (i = 0; i < 7; i++)
        expect(strcmp(list.entries[i].label, order[i]) == 0, "saved order is the sorted order");
}

/* The picture cache reloads one path when its mtime or size changes.
   This is that check without SDL. The nav dump checks the texture.
   An auto save overwrites one png, so the path stays put. */
static char *reload_picture(char *key, size_t key_len, FileStamp *stamp, int *have, char **bytes,
                            const char *path, int *reloaded)
{
    FileStamp now;
    int live = path_stamp(path, &now);
    if (reloaded)
        *reloaded = 0;
    if (*have && key[0] && strcmp(key, path) == 0) {
        if (live && path_stamp_equal(stamp, &now))
            return *bytes;
        free(*bytes);
        *bytes = NULL;
        *have = 0;
        key[0] = '\0';
        if (!live)
            return NULL;
    } else if (!live) {
        return NULL;
    }
    free(*bytes);
    *bytes = read_file(path, NULL);
    if (!*bytes)
        return NULL;
    str_copy(key, key_len, path);
    *stamp = now;
    *have = 1;
    if (reloaded)
        *reloaded = 1;
    return *bytes;
}

static void test_picture_reload(const char *root)
{
    char path[512];
    char key[512];
    FileStamp stamp;
    char *bytes = NULL;
    int have = 0;
    int reloaded = 0;
    const char *got;

    snprintf(path, sizeof(path), "%s/shot.png", root);
    write_text(path, "red-pixels");
    expect(set_mtime(path, 1000) == 0, "picture mtime");
    key[0] = '\0';
    got = reload_picture(key, sizeof(key), &stamp, &have, &bytes, path, &reloaded);
    expect(reloaded == 1 && got && strcmp(got, "red-pixels") == 0, "the first load reads the picture");
    got = reload_picture(key, sizeof(key), &stamp, &have, &bytes, path, &reloaded);
    expect(reloaded == 0 && got && strcmp(got, "red-pixels") == 0, "an unchanged picture stays cached");
    write_text(path, "green-pixels");
    expect(set_mtime(path, 2000) == 0, "newer picture mtime");
    got = reload_picture(key, sizeof(key), &stamp, &have, &bytes, path, &reloaded);
    expect(reloaded == 1 && got && strcmp(got, "green-pixels") == 0, "a changed picture is reloaded");
    write_text(path, "BLUE");
    expect(set_mtime(path, 3000) == 0, "same-size-class mtime");
    got = reload_picture(key, sizeof(key), &stamp, &have, &bytes, path, &reloaded);
    expect(reloaded == 1 && got && strcmp(got, "BLUE") == 0, "a newer file with a new stamp is reloaded");
    /* Same size and the old stamp: the cache cannot see the write. */
    write_text(path, "GRAY");
    expect(set_mtime(path, 3000) == 0, "stamp restored");
    got = reload_picture(key, sizeof(key), &stamp, &have, &bytes, path, &reloaded);
    expect(reloaded == 0 && got && strcmp(got, "BLUE") == 0, "a matching stamp keeps the cached picture");
    unlink(path);
    got = reload_picture(key, sizeof(key), &stamp, &have, &bytes, path, &reloaded);
    expect(got == NULL && reloaded == 0, "a removed picture drops out of the cache");
    free(bytes);
}

static void test_shared_chrome(void)
{
    OnionRect games = onion_title_rect(90, 32, 460);
    OnionRect recents = onion_title_rect(150, 32, 460);
    OnionRect wide = onion_title_rect(900, 28, 460);
    OnionRect tall = onion_title_rect(40, 80, 460);

    expect(games.x == 16 && recents.x == 16 && games.x == recents.x, "title x is 16 on every screen");
    expect(games.y == recents.y && games.y == 30 - 16, "title is centered on y=30");
    expect(games.w == 90 && recents.w == 150 && games.h == 32, "a short title keeps its measured size");
    expect(wide.x == games.x && wide.y == 30 - 14 && wide.w == 460, "a long title uses the shared clip");
    expect(tall.y == 2 && tall.x == 16, "a tall title stays on screen");
    expect(onion_footer_top(480) == 454, "footer legend and page share y = 480 - 26");
}

static void test_ui_ready(const char *root)
{
    char path[576];
    char first[64];
    char second[64];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/rediviva-ui-ready", root);
    setenv("REDIVIVA_UI_READY_PATH", path, 1);
    note_ui_ready();
    fp = fopen(path, "r");
    expect(fp != NULL, "ui ready file is written");
    if (!fp)
        return;
    expect(fgets(first, sizeof(first), fp) != NULL, "ui ready file has uptime");
    fclose(fp);
    expect(first[0] >= '0' && first[0] <= '9', "ui ready stamp starts with seconds");

    /* A later call must not replace the first stamp. */
    fp = fopen(path, "w");
    if (fp) {
        fputs("already-written\n", fp);
        fclose(fp);
    }
    note_ui_ready();
    fp = fopen(path, "r");
    expect(fp != NULL, "ui ready file stays after the second call");
    if (!fp)
        return;
    expect(fgets(second, sizeof(second), fp) != NULL, "ui ready file still readable");
    fclose(fp);
    expect(strcmp(second, "already-written\n") == 0, "ui ready is written once");
}

static void test_dsperate_version(const char *root)
{
    char version[512];
    char states[512];
    char state_file[576];
    char text[32];
    FILE *fp;

    snprintf(version, sizeof(version), "%s/dsperate/version", root);
    snprintf(states, sizeof(states), "%s/savestates-nds", root);
    mkdir(states, 0755);
    setenv("ONION_DSPERATE_VERSION", version, 1);
    setenv("ONION_DSPERATE_STATES", states, 1);

    expect(dsperate_is_nds_launch("nds", NULL), "nds system is an NDS launch");
    expect(dsperate_is_nds_launch("ndsiware", NULL), "ndsiware system is an NDS launch");
    expect(dsperate_is_nds_launch("", "/usr/bin/runemu.sh game.nds -Pnds --core=dsperate"),
           "nds platform on the command is an NDS launch");
    expect(!dsperate_is_nds_launch("gba", "/usr/bin/runemu.sh game.gba -Pgba"),
           "gba is not an NDS launch");

    unlink(version);
    expect(dsperate_prepare_launch() == DSPERATE_PREPARE_LAUNCH,
           "no version and no old states launches");
    fp = fopen(version, "r");
    expect(fp != NULL, "silent latest writes the version file");
    if (fp) {
        expect(fgets(text, sizeof(text), fp) != NULL, "silent latest version is readable");
        fclose(fp);
        expect(strcmp(text, "latest\n") == 0, "silent latest writes latest");
    }

    unlink(version);
    snprintf(state_file, sizeof(state_file), "%s/ABCD.0.dss", states);
    write_text(state_file, "old-state");
    expect(dsperate_prepare_launch() == DSPERATE_PREPARE_PROMPT,
           "no version and an old .dss state prompts");
    expect(!file_exists(version), "prompt does not write the version file");

    expect(dsperate_prompt_choice(DSPERATE_BUTTON_A) == DSPERATE_CHOICE_IGNORE,
           "printed A is ignored on the DSperate popup");
    expect(dsperate_apply_choice(DSPERATE_CHOICE_IGNORE) == 0, "ignored A writes nothing");
    expect(!file_exists(version), "ignored A leaves the version file missing");

    expect(dsperate_prompt_choice(DSPERATE_BUTTON_B) == DSPERATE_CHOICE_CANCEL,
           "printed B cancels the DSperate popup");
    expect(dsperate_apply_choice(DSPERATE_CHOICE_CANCEL) == 0, "cancel writes nothing");
    expect(!file_exists(version), "cancel leaves the version file missing");

    expect(dsperate_prompt_choice(DSPERATE_BUTTON_X) == DSPERATE_CHOICE_LEGACY,
           "printed X keeps the older DSperate");
    expect(dsperate_apply_choice(DSPERATE_CHOICE_LEGACY) == 0, "X writes the version file");
    fp = fopen(version, "r");
    expect(fp != NULL, "legacy version file exists");
    if (fp) {
        expect(fgets(text, sizeof(text), fp) != NULL, "legacy version is readable");
        fclose(fp);
        expect(strcmp(text, "legacy\n") == 0, "X writes legacy");
    }
    expect(dsperate_prepare_launch() == DSPERATE_PREPARE_LAUNCH,
           "saved legacy skips the prompt");

    write_text(version, "latest\n");
    expect(dsperate_prepare_launch() == DSPERATE_PREPARE_LAUNCH,
           "saved latest skips the prompt");

    unlink(version);
    expect(dsperate_prompt_choice(DSPERATE_BUTTON_Y) == DSPERATE_CHOICE_LATEST,
           "printed Y uses the newer DSperate");
    expect(dsperate_apply_choice(DSPERATE_CHOICE_LATEST) == 0, "Y writes the version file");
    fp = fopen(version, "r");
    expect(fp != NULL, "latest version file exists after Y");
    if (fp) {
        expect(fgets(text, sizeof(text), fp) != NULL, "Y version is readable");
        fclose(fp);
        expect(strcmp(text, "latest\n") == 0, "Y writes latest");
    }

    unsetenv("ONION_DSPERATE_VERSION");
    unsetenv("ONION_DSPERATE_STATES");
}

static double mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void test_large_catalog(const char *root)
{
    char roms[512];
    char list[576];
    char images[576];
    char path[640];
    Catalog catalog;
    System system;
    FILE *xml;
    int i;
    int named = 0;
    double t0, first_ms, again_ms;
    EsEntry *items = NULL;
    int count = 0;

    snprintf(roms, sizeof(roms), "%s/snes-large", root);
    snprintf(images, sizeof(images), "%s/images", roms);
    mkdir(roms, 0755);
    mkdir(images, 0755);
    snprintf(list, sizeof(list), "%s/gamelist.xml", roms);
    xml = fopen(list, "w");
    if (!xml) {
        expect(0, "large gamelist create");
        return;
    }
    fputs("<gameList>\n", xml);
    for (i = 0; i < 3000; i++) {
        FILE *rom;
        snprintf(path, sizeof(path), "%s/Game%04d.sfc", roms, i);
        rom = fopen(path, "w");
        if (rom) {
            fputs("rom", rom);
            fclose(rom);
        }
        if (i % 4 == 0) {
            FILE *png;
            snprintf(path, sizeof(path), "%s/Game%04d.png", images, i);
            png = fopen(path, "w");
            if (png) {
                fputs("png", png);
                fclose(png);
            }
        }
        fprintf(xml,
                "<game><path>./Game%04d.sfc</path><name>Title %04d</name>"
                "<image>./images/Game%04d.png</image><rating>0.75</rating></game>\n",
                i, i, i);
    }
    fputs("</gameList>\n", xml);
    fclose(xml);

    memset(&system, 0, sizeof(system));
    str_copy(system.name, sizeof(system.name), "snes");
    str_copy(system.path, sizeof(system.path), roms);
    str_copy(system.extensions, sizeof(system.extensions), ".sfc");
    catalog_init(&catalog);
    eslist_cache_clear();
    catalog_scan_cache_clear();

    t0 = mono_ms();
    expect(catalog_scan(&catalog, &system, roms) == 3000, "large scan sees 3000 roms");
    first_ms = mono_ms() - t0;
    for (i = 0; i < catalog.game_count; i++) {
        if (strcmp(catalog.games[i].name, "Title 0042") == 0) {
            named = 1;
            expect(catalog.games[i].has_rating, "large scan keeps the gamelist rating");
        }
    }
    expect(named, "large scan matched Title 0042");
    named = 0;
    for (i = 0; i < catalog.game_count; i++) {
        if (strcmp(catalog.games[i].name, "Title 0000") == 0 && strstr(catalog.games[i].image, "Game0000.png"))
            named = 1;
    }
    expect(named, "large scan keeps gamelist art for Title 0000");
    expect(eslist_load_dir(roms, &items, &count) == 0 && count == 3000, "large gamelist loads 3000 entries");
    expect(eslist_find(items, count, "Game2999.sfc") != NULL, "copied list still finds the last rom");
    eslist_free(items, count);

    t0 = mono_ms();
    expect(catalog_scan(&catalog, &system, roms) == 3000, "cached rescan still sees 3000 roms");
    again_ms = mono_ms() - t0;
    expect(again_ms <= first_ms + 5.0 || again_ms < 40.0, "a second scan reuses the directory cache");

    /* A gamelist rewrite must miss the cache even if the folder listing is unchanged. */
    write_text(list,
               "<gameList><game><path>./Game0000.sfc</path><name>Renamed Zero</name>"
               "<rating>0.10</rating></game></gameList>\n");
    expect(catalog_scan(&catalog, &system, roms) == 3000, "scan after gamelist edit still lists the roms");
    named = 0;
    for (i = 0; i < catalog.game_count; i++) {
        if (strcmp(catalog.games[i].name, "Renamed Zero") == 0)
            named = 1;
        expect(strcmp(catalog.games[i].name, "Title 0042") != 0, "stale gamelist titles are not reused");
    }
    expect(named, "gamelist mtime change reloads metadata");

    snprintf(path, sizeof(path), "%s/Game3000.sfc", roms);
    write_text(path, "rom");
    expect(catalog_scan(&catalog, &system, roms) == 3001, "directory mtime change picks up a new rom");

    printf("large_catalog first_ms=%.1f cached_ms=%.1f\n", first_ms, again_ms);
    catalog_free(&catalog);
    catalog_scan_cache_clear();
    eslist_cache_clear();
}

static int snapshot_tree(const char *dir, char *dst, size_t dst_len)
{
    DIR *folder;
    struct dirent *entry;
    size_t used = 0;

    if (!dst || dst_len == 0)
        return -1;
    dst[0] = '\0';
    folder = opendir(dir);
    if (!folder)
        return -1;
    while ((entry = readdir(folder)) != NULL) {
        char line[320];
        int n;
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        n = snprintf(line, sizeof(line), "%s\n", entry->d_name);
        if (n < 0 || used + (size_t)n + 1 > dst_len) {
            closedir(folder);
            return -1;
        }
        memcpy(dst + used, line, (size_t)n);
        used += (size_t)n;
        dst[used] = '\0';
    }
    closedir(folder);
    return 0;
}

static void test_hide_and_ports(const char *root)
{
    char cfg[512];
    char ports[512];
    char game[576];
    char folder[576];
    char launcher[576];
    char before[1024];
    char after[1024];
    char systems_cfg[512];
    char roms[512];
    Catalog catalog;
    System *ports_sys = NULL;
    int i;

    snprintf(cfg, sizeof(cfg), "%s/system.cfg", root);
    snprintf(ports, sizeof(ports), "%s/hide-roms/ports", root);
    snprintf(game, sizeof(game), "%s/Game.sh", ports);
    snprintf(folder, sizeof(folder), "%s/PortMaster", ports);
    snprintf(launcher, sizeof(launcher), "%s/PortMaster.sh", ports);
    mkdir(root, 0755);
    snprintf(roms, sizeof(roms), "%s/hide-roms", root);
    mkdir(roms, 0755);
    mkdir(ports, 0755);
    mkdir(folder, 0755);
    write_text(game, "rom");
    write_text(launcher, "#!/bin/sh\n");
    write_text(cfg, "audio.volume=40\nlauncher.hide.scummvm=0\n");
    setenv("ONION_SYSTEM_CFG", cfg, 1);

    expect(!hide_system_hidden("ports"), "ports starts visible");
    expect(hide_system_hidden("naomi"), "naomi starts hidden");
    expect(hide_any_hidden(), "default-hidden systems count as hidden");
    expect(snapshot_tree(ports, before, sizeof(before)) == 0, "snapshot ports before hide");
    expect(hide_system("ports") == 0, "hide ports");
    expect(hide_system_hidden("ports"), "ports flag is set even when another hide key follows");
    expect(hide_any_hidden(), "a system is hidden");
    expect(snapshot_tree(ports, after, sizeof(after)) == 0, "snapshot ports after hide");
    expect(strcmp(before, after) == 0, "hiding ports changes nothing in the ports folder");
    expect(file_exists(game) && file_exists(launcher) && dir_exists(folder),
           "hiding ports leaves the rom, launcher, and PortMaster folder");
    {
        char *text = read_file(cfg, NULL);
        expect(text && strstr(text, "audio.volume=40"), "hide keeps the other system.cfg keys");
        expect(text && strstr(text, "launcher.hide.ports=1"), "hide writes launcher.hide.ports");
        free(text);
    }
    expect(hide_entry_hidden("ports", game), "recents skip a hidden ports path");
    expect(hide_unhide_system("ports") == 0, "unhide ports");
    expect(!hide_system_hidden("ports"), "ports is visible again");

    {
        char pico[512];
        char cart[576];
        char splore[576];
        snprintf(pico, sizeof(pico), "%s/hide-roms/pico-8", root);
        snprintf(cart, sizeof(cart), "%s/Game.p8", pico);
        snprintf(splore, sizeof(splore), "%s/Splore.png", pico);
        mkdir(pico, 0755);
        write_text(cart, "cart");
        write_text(splore, "splore");
        expect(hide_is_pico8("pico-8") && hide_is_pico8("pico8"),
               "pico-8 and pico8 are the same system");
        expect(!hide_is_pico8("ports"), "ports is not PICO-8");
        expect(!hide_system_hidden("pico-8"), "pico-8 starts visible");
        expect(snapshot_tree(pico, before, sizeof(before)) == 0, "snapshot pico-8 before hide");
        expect(hide_system("pico-8") == 0, "hide pico-8");
        expect(hide_system_hidden("pico-8"), "pico-8 flag is set");
        expect(hide_system_hidden("pico8"), "pico8 is hidden with pico-8");
        expect(snapshot_tree(pico, after, sizeof(after)) == 0, "snapshot pico-8 after hide");
        expect(strcmp(before, after) == 0, "hiding pico-8 changes nothing in the pico-8 folder");
        expect(file_exists(cart) && file_exists(splore), "hiding pico-8 leaves the cart and Splore.png");
        {
            char *text = read_file(cfg, NULL);
            expect(text && strstr(text, "launcher.hide.pico8=1"), "hide writes launcher.hide.pico8");
            free(text);
        }
        expect(hide_entry_hidden("pico-8", cart), "recents skip a hidden pico-8 cart");
        expect(hide_entry_hidden("pico8", cart), "recents skip a hidden pico8 cart");
        expect(hide_entry_hidden(NULL, "/storage/roms/pico-8/Game.p8"),
               "recents skip a hidden pico-8 path");
        expect(hide_unhide_system("pico-8") == 0, "unhide pico-8");
        expect(!hide_system_hidden("pico-8") && !hide_system_hidden("pico8"),
               "pico-8 is visible again");
    }

    snprintf(systems_cfg, sizeof(systems_cfg), "%s/hide-systems.cfg", root);
    write_text(systems_cfg,
               "<?xml version=\"1.0\"?>\n<systemList>\n"
               "<system><name>ports</name><fullname>Ports</fullname>"
               "<path>/storage/roms/ports</path><extension>.sh</extension>"
               "<command>/bin/true %ROM%</command><theme>ports</theme></system>\n"
               "</systemList>\n");
    catalog_init(&catalog);
    expect(catalog_load(&catalog, systems_cfg, roms) == 1, "load ports system");
    for (i = 0; i < catalog.system_count; i++) {
        if (strcmp(catalog.systems[i].name, "ports") == 0)
            ports_sys = &catalog.systems[i];
    }
    expect(ports_sys != NULL, "ports system is present");
    if (ports_sys) {
        catalog_scan_cache_clear();
        expect(catalog_scan(&catalog, ports_sys, ports_sys->path) == 2, "ports root lists the launcher and the game");
        expect(strcmp(catalog.games[0].name, "PortMaster.sh") == 0, "PortMaster.sh is pinned first");
        for (i = 0; i < catalog.game_count; i++)
            expect(!(catalog.games[i].is_dir && strcasecmp(catalog.games[i].name, "PortMaster") == 0),
                   "PortMaster folder is skipped at the ports root");
    }
    catalog_free(&catalog);
    unsetenv("ONION_SYSTEM_CFG");
}

static void test_library_filters(const char *root)
{
    char cfg[512];
    char roms[512];
    char systems[512];
    char cores[512];
    char bins[512];
    char gb[512];
    char empty[512];
    char nested[512];
    char rom[576];
    char idtech_roms[512];
    char wad[576];
    char scripts[512];
    char script[576];
    Catalog catalog;
    System hack;
    System gw;
    const System *system;
    char label[64];

    snprintf(cfg, sizeof(cfg), "%s/library.cfg", root);
    snprintf(roms, sizeof(roms), "%s/library-roms", root);
    snprintf(systems, sizeof(systems), "%s/library-systems.cfg", root);
    snprintf(cores, sizeof(cores), "%s/library-cores", root);
    snprintf(bins, sizeof(bins), "%s/library-bins", root);
    snprintf(gb, sizeof(gb), "%s/gb", roms);
    snprintf(empty, sizeof(empty), "%s/snes", roms);
    snprintf(nested, sizeof(nested), "%s/snes/saves", empty);
    snprintf(rom, sizeof(rom), "%s/Tetris.gb", gb);
    snprintf(idtech_roms, sizeof(idtech_roms), "%s/idtech", roms);
    snprintf(wad, sizeof(wad), "%s/doom.wad", idtech_roms);
    snprintf(scripts, sizeof(scripts), "%s/idtech-scripts", root);
    snprintf(script, sizeof(script), "%s/Doom.sh", scripts);

    mkdir(roms, 0755);
    mkdir(gb, 0755);
    mkdir(empty, 0755);
    mkdir(nested, 0755);
    mkdir(cores, 0755);
    mkdir(bins, 0755);
    mkdir(idtech_roms, 0755);
    mkdir(scripts, 0755);
    write_text(rom, "gb");
    write_text(cfg, "audio.volume=10\n");
    setenv("ONION_SYSTEM_CFG", cfg, 1);

    /* Hidden by default, and an explicit 0 overrides that default. */
    expect(hide_system_hidden("naomi"), "naomi hidden by default");
    expect(hide_system_hidden("atomiswave"), "atomiswave hidden by default");
    expect(hide_system_hidden("pspminis"), "psp minis hidden by default");
    expect(hide_system_hidden("n64dd"), "n64dd hidden by default");
    expect(hide_system_hidden("ndsiware"), "dsiware hidden by default");
    expect(hide_system_hidden("imageviewer"), "screenshots stay hidden");
    expect(hide_unhide_system("naomi") == 0, "show naomi");
    expect(!hide_system_hidden("naomi"), "explicit 0 overrides the naomi default");
    expect(hide_system("naomi") == 0, "hide naomi again");
    expect(hide_system_hidden("naomi"), "explicit 1 keeps naomi hidden");
    expect(hide_unhide_system("naomi") == 0, "leave naomi shown for later checks");

    memset(&hack, 0, sizeof(hack));
    str_copy(hack.name, sizeof(hack.name), "gbh");
    str_copy(hack.fullname, sizeof(hack.fullname), "Game Boy (Hacks)");
    expect(catalog_is_hack_system(&hack), "gbh is a hack folder");
    str_copy(hack.name, sizeof(hack.name), "ggh");
    expect(catalog_is_hack_system(&hack), "ggh is a hack folder");
    str_copy(hack.name, sizeof(hack.name), "gamegearh");
    expect(catalog_is_hack_system(&hack), "gamegearh is a hack folder");
    str_copy(hack.name, sizeof(hack.name), "snesh");
    expect(catalog_is_hack_system(&hack), "snesh is a hack folder");
    str_copy(hack.name, sizeof(hack.name), "gb");
    str_copy(hack.fullname, sizeof(hack.fullname), "Game Boy");
    expect(!catalog_is_hack_system(&hack), "gb is not a hack folder");
    expect(catalog_path_is_hack("/storage/roms/gbh/Hack.gb"), "hack path on the roms overlay");
    expect(catalog_path_is_hack("/storage/games-external/roms/snesh/Hack.sfc"),
           "hack path on the second card");
    expect(!catalog_path_is_hack("/storage/roms/gb/Tetris.gb"), "plain gb path is not a hack");

    expect(catalog_folder_has_games(gb, ".gb") == 1, "a rom file counts as content");
    expect(catalog_folder_has_games(empty, ".sfc") == 0, "an empty subdirectory is not content");
    write_text(wad, "wad");
    {
        System idtech;
        memset(&idtech, 0, sizeof(idtech));
        str_copy(idtech.name, sizeof(idtech.name), "idtech");
        str_copy(idtech.path, sizeof(idtech.path), scripts);
        str_copy(idtech.extensions, sizeof(idtech.extensions), ".sh");
        expect(catalog_system_has_content(&idtech, roms),
               "idtech counts a game file under roms/idtech");
        unlink(wad);
        expect(!catalog_system_has_content(&idtech, roms),
               "idtech ignores empty script and rom folders");
        write_text(script, "#!/bin/sh\n");
        expect(catalog_system_has_content(&idtech, roms),
               "idtech still counts a generated launch script");
    }

    write_text(systems,
               "<?xml version=\"1.0\"?>\n<systemList>\n"
               "<system><name>gb</name><fullname>Game Boy</fullname>"
               "<path>/storage/roms/gb</path><extension>.gb</extension>"
               "<theme>gb</theme>"
               "<emulators><emulator name=\"retroarch\"><cores>"
               "<core default=\"true\">gambatte</core></cores></emulator></emulators>"
               "</system>\n"
               "<system><name>gameandwatch</name><fullname>Game &amp; Watch</fullname>"
               "<path>/storage/roms/gameandwatch</path><extension>.mgw</extension>"
               "<theme>gw</theme></system>\n"
               /* C64 stays in the image. Its core is absent from this fixture. */
               "<system><name>c64</name><fullname>Commodore 64</fullname>"
               "<path>/storage/roms/c64</path><extension>.d64</extension>"
               "<emulators><emulator name=\"retroarch\"><cores>"
               "<core default=\"true\">vice_x64</core></cores></emulator></emulators></system>\n"
               "</systemList>\n");

    {
        char so[576];
        snprintf(so, sizeof(so), "%s/gambatte_libretro.so", cores);
        write_text(so, "core");
    }
    setenv("ONION_LIBRETRO_DIR", cores, 1);
    setenv("ONION_BIN_DIR", bins, 1);

    catalog_init(&catalog);
    expect(catalog_load(&catalog, systems, roms) > 2, "load library filter systems");
    system = catalog_find_system(&catalog, "gb");
    expect(system && catalog_emulator_present(system), "gb stays when gambatte is present");
    system = catalog_find_system(&catalog, "gameandwatch");
    expect(system && strcmp(system->fullname, "Game & Watch") == 0,
           "Game &amp; Watch decodes to Game & Watch");
    memset(&gw, 0, sizeof(gw));
    if (system)
        gw = *system;
    catalog_system_label(&gw, label, sizeof(label));
    expect(strcmp(label, "Game & Watch") == 0, "game and watch label");

    system = catalog_find_system(&catalog, "c64");
    expect(system && !catalog_emulator_present(system),
           "c64 hides when vice_x64 is absent");

    catalog_free(&catalog);
    unsetenv("ONION_LIBRETRO_DIR");
    unsetenv("ONION_BIN_DIR");
    unsetenv("ONION_SYSTEM_CFG");
}

static void test_proc_cancel(void)
{
    ProcJob job;
    char buf[64];
    char *argv[] = {"sleep", "8", NULL};
    double t0;
    int spins;
    pid_t pid;

    proc_job_init(&job);
    expect(proc_start(&job, argv, buf, sizeof(buf)) == 0, "slow helper starts");
    expect(job.running, "slow helper is running");
    pid = job.pid;
    t0 = mono_ms();
    for (spins = 0; spins < 5; spins++)
        expect(proc_poll(&job) == 1, "poll stays non-blocking while the helper sleeps");
    expect(mono_ms() - t0 < 500.0, "five polls do not wait for the helper");
    proc_cancel(&job);
    expect(!job.running, "cancel stops the helper");
    expect(job.fd < 0, "cancel closes the capture pipe");
    expect(pid > 0 && waitpid(pid, NULL, WNOHANG) < 0, "cancel leaves no unreaped child");
}

static void test_theme_creator(const char *root)
{
    const ThemeSwatch *bgs = theme_backgrounds();
    int i;
    int filtered[THEME_ACCENT_COUNT];
    ThemeDraft draft;
    Theme theme;
    HexEdit hex;
    Keyboard kb;
    char folder[80];
    char path[576];
    char json_path[608];
    Rgb paper = {0xF2, 0xEE, 0xE6};
    Rgb charcoal = {0x2B, 0x2A, 0x28};
    Rgb ivory = {0xF4, 0xEB, 0xDD};
    Rgb green = {139, 195, 74};
    Rgb adjusted;

    expect(contrast_centi(0xF4, 0xEB, 0xDD, 0x2B, 0x2A, 0x28) == 1214, "creator contrast ivory/charcoal");
    expect((int)(contrast_ratio_rgb(ivory, charcoal) * 100.0 + 0.5) == 1214, "shared contrast math");
    expect(contrast_passes_text(ivory, charcoal), "ivory passes on charcoal");
    expect(!contrast_passes_text(ivory, paper), "ivory fails on paper");

    for (i = 0; i < THEME_BG_COUNT; i++) {
        int n = theme_filter_accents(bgs[i].color, filtered, THEME_ACCENT_COUNT);
        int want = strcmp(bgs[i].name, "DMG Green") == 0 ? 15 : 16;
        if (n != want) {
            fprintf(stderr, "FAIL %s has %d accents, expected %d\n", bgs[i].name, n, want);
            failures++;
        }
    }
    expect(theme_filter_accents(bgs[8].color, filtered, THEME_ACCENT_COUNT) == 15, "DMG Green drops Deep Orchid");
    expect(strcmp(theme_accent_name((Rgb){0xE8, 0xA0, 0xCC}), "Orchid") == 0, "orchid has a name");
    expect(strcmp(theme_accent_name((Rgb){0xA8, 0x32, 0x6E}), "Deep Orchid") == 0, "deep orchid has a name");
    expect(theme_accent_name((Rgb){0x12, 0x34, 0x56}) == NULL, "custom hex has no swatch name");

    theme_draft_defaults(&draft, root);
    expect(strcmp(draft.name, "Custom 1") == 0, "first custom name");
    draft.bg_index = 6;
    draft.highlight = (Rgb){0xE8, 0xA0, 0xCC};
    theme_draft_cycle_bg(&draft, 1); /* Charcoal -> Slate, Orchid still passes */
    expect(draft.highlight.r == 0xE8, "orchid stays on slate");
    /* Direct Charcoal to Paper: each light accent takes its dark pair. */
    theme_draft_defaults(&draft, root);
    draft.bg_index = 11;
    theme_draft_refilter(&draft);
    expect(!contrast_passes_text(ivory, paper), "ivory fails on Paper");
    expect(draft.highlight.r == 0xA8 && draft.highlight.g == 0x32 && draft.highlight.b == 0x6E,
           "Orchid maps to Deep Orchid on Paper");
    expect(draft.list.r == 0x24 && draft.list.g == 0x21 && draft.list.b == 0x1F,
           "Ivory maps to Espresso on Paper");
    expect(draft.hint.r == 0x5E && draft.hint.g == 0x4B && draft.hint.b == 0x2A,
           "Champagne maps to Antique Gold on Paper");
    expect(contrast_passes_text(draft.list, paper), "list color passes after background jump");
    expect(theme_nearest_passing(ivory, paper) >= 0, "nearest passing swatch exists");

    theme_draft_defaults(&draft, root);
    for (i = 0; i < THEME_BG_COUNT; i++) {
        Rgb bg;
        theme_draft_cycle_bg(&draft, 1);
        bg = bgs[draft.bg_index].color;
        if (draft.highlight.r == draft.list.r && draft.highlight.g == draft.list.g &&
            draft.highlight.b == draft.list.b) {
            fprintf(stderr, "FAIL highlight and list match on %s\n", bgs[draft.bg_index].name);
            failures++;
        }
        if (draft.highlight.r == draft.hint.r && draft.highlight.g == draft.hint.g &&
            draft.highlight.b == draft.hint.b) {
            fprintf(stderr, "FAIL highlight and hint match on %s\n", bgs[draft.bg_index].name);
            failures++;
        }
        if (draft.list.r == draft.hint.r && draft.list.g == draft.hint.g &&
            draft.list.b == draft.hint.b) {
            fprintf(stderr, "FAIL list and hint match on %s\n", bgs[draft.bg_index].name);
            failures++;
        }
        if (!contrast_passes_text(draft.highlight, bg) || !contrast_passes_text(draft.list, bg) ||
            !contrast_passes_text(draft.hint, bg)) {
            fprintf(stderr, "FAIL accent contrast on %s\n", bgs[draft.bg_index].name);
            failures++;
        }
    }

    hex_edit_open(&hex, TC_HIGHLIGHT, ivory);
    expect(hex_edit_warns(&hex, paper), "hex warning on paper ivory");
    hex_edit_nudge(&hex, 1);
    hex_edit_move(&hex, 1);
    expect(hex.slot == 1, "hex slot moves");

    adjusted = contrast_adjust_ui(green, paper);
    expect(contrast_passes_ui(adjusted, paper), "battery green darkens on paper");

    keyboard_open(&kb, KEYBOARD_WIFI, "");
    kb.row = 1;
    kb.col = 0;
    keyboard_press(&kb);
    expect(kb.text[0] == 'q', "wifi keyboard types q");
    kb.row = 4;
    kb.col = 0;
    keyboard_press(&kb);
    kb.row = 1;
    kb.col = 0;
    keyboard_press(&kb);
    expect(kb.text[1] == 'Q', "shift types capital");
    kb.symbols = 1;
    kb.shift = 0;
    kb.row = 1;
    kb.col = 0;
    keyboard_press(&kb);
    expect(strchr(kb.text, '-') != NULL, "wifi symbols include hyphen");
    keyboard_open(&kb, KEYBOARD_NAME, "");
    keyboard_type(&kb, '/');
    keyboard_type(&kb, 'A');
    keyboard_type(&kb, ' ');
    keyboard_type(&kb, '1');
    expect(strcmp(kb.text, "A 1") == 0, "name keyboard rejects slash");
    keyboard_sanitize_name(folder, sizeof(folder), "  My/Theme*  ");
    expect(strcmp(folder, "MyTheme") == 0, "folder sanitizing");

    keyboard_open(&kb, KEYBOARD_WIFI, "ab");
    expect(keyboard_shortcut(&kb, KEY_SPACE) == 0 && strcmp(kb.text, "ab ") == 0,
           "wifi Y/Space inserts a space");
    expect(keyboard_shortcut(&kb, KEY_DELETE) == 0 && strcmp(kb.text, "ab") == 0,
           "wifi X/Delete removes a character");
    expect(keyboard_shortcut(&kb, KEY_SHIFT) == 0 && kb.shift == 1, "wifi L1/Shift toggles");
    kb.row = 1;
    kb.col = 0;
    keyboard_press(&kb);
    expect(kb.text[2] == 'Q', "wifi shift types a capital");
    expect(keyboard_shortcut(&kb, KEY_SYMBOLS) == 0 && kb.symbols == 1, "wifi R1/Sym toggles");
    expect(keyboard_shortcut(&kb, KEY_CONFIRM) == 1, "wifi Start/Connect confirms");

    keyboard_open(&kb, KEYBOARD_NAME, "Hi");
    expect(keyboard_shortcut(&kb, KEY_SPACE) == 0 && strcmp(kb.text, "Hi ") == 0,
           "name Y/Space inserts a space");
    expect(keyboard_shortcut(&kb, KEY_DELETE) == 0 && strcmp(kb.text, "Hi") == 0,
           "name X/Delete removes a character");
    expect(keyboard_shortcut(&kb, KEY_SHIFT) == 0 && kb.shift == 1, "name L1/Shift toggles");
    kb.row = 1;
    kb.col = 0;
    keyboard_press(&kb);
    expect(kb.text[2] == 'Q', "name shift types a capital");
    expect(keyboard_shortcut(&kb, KEY_SYMBOLS) == 0 && kb.symbols == 1, "name R1/Sym toggles");
    expect(keyboard_shortcut(&kb, KEY_CONFIRM) == 1, "name Start/Done confirms");

    snprintf(path, sizeof(path), "%s/created", root);
    mkdir(path, 0755);
    theme_draft_defaults(&draft, root);
    str_copy(draft.name, sizeof(draft.name), "Round Trip");
    draft.battery_visible = 0;
    draft.clock_visible = 0;
    draft.wifi_visible = 1;
    snprintf(json_path, sizeof(json_path), "%s/theme.json", path);
    expect(theme_draft_write_json(&draft, json_path) == 0, "write theme.json");
    setenv("ONION_SHARE", file_exists("fonts/Roboto-Regular.ttf") ? "." : "..", 1);
    expect(theme_load(&theme, path) == 0, "created theme loads");
    expect(theme.battery_visible == 0 && theme.clock_visible == 0 && theme.wifi_visible == 1,
           "visible flags round trip");
    expect(theme.background.r == 0x2B, "created background is charcoal");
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
    test_osd_theme(root);
    test_theme_discover(root);
    test_catalog_and_lists(root);
    test_box_art_paths(root);
    test_recent_shots(root);
    test_ratings(root);
    test_services();
    test_font_resolution(root);
    test_default_palette();
    test_branding_jpeg();
    test_clock_and_paging();
    test_rediviva_pack();
    test_es_gamelist(root);
    test_favorite_ratings(root);
    test_favorite_sort(root);
    test_picture_reload(root);
    test_about();
    test_upgrade();
    test_shared_chrome();
    test_bgm_gapless(root);
    test_ui_ready(root);
    test_dsperate_version(root);
    test_large_catalog(root);
    test_hide_and_ports(root);
    test_library_filters(root);
    test_proc_cancel();
    test_theme_creator(root);
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
