#include "catalog.h"

#include "eslist.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static int ignored_dir(const char *name);
static int dirent_kind(const char *full, const struct dirent *entry);

void catalog_init(Catalog *catalog)
{
    memset(catalog, 0, sizeof(*catalog));
}

void catalog_free(Catalog *catalog)
{
    free(catalog->games);
    catalog->games = NULL;
    catalog->game_count = 0;
    catalog->game_cap = 0;
}

static const char *bounded_strstr(const char *start, const char *end, const char *needle)
{
    size_t needle_len = strlen(needle);
    const char *p;
    if (!start || !end || start >= end || needle_len == 0)
        return NULL;
    for (p = start; p + needle_len <= end; p++) {
        if (memcmp(p, needle, needle_len) == 0)
            return p;
    }
    return NULL;
}

static void trim_copy(char *dst, size_t dst_len, const char *start, const char *end)
{
    while (start < end && isspace((unsigned char)*start))
        start++;
    while (end > start && isspace((unsigned char)end[-1]))
        end--;
    size_t len = (size_t)(end - start);
    if (len >= dst_len)
        len = dst_len - 1;
    memcpy(dst, start, len);
    dst[len] = '\0';
}

static int tag_text(const char *block, const char *end, const char *tag, char *dst, size_t dst_len)
{
    char open[72];
    char close[72];
    const char *start;
    const char *stop;
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    start = bounded_strstr(block, end, open);
    if (!start)
        return 0;
    start += strlen(open);
    stop = bounded_strstr(start, end, close);
    if (!stop)
        return 0;
    trim_copy(dst, dst_len, start, stop);
    return dst[0] != '\0' || 1;
}

static void rewrite_rom_prefix(char *path, size_t path_len, const char *rom_prefix)
{
    const char *marker = "/storage/roms";
    size_t marker_len = strlen(marker);
    char rewritten[384];
    if (!rom_prefix || !rom_prefix[0])
        return;
    if (strncmp(path, marker, marker_len) != 0)
        return;
    snprintf(rewritten, sizeof(rewritten), "%s%s", rom_prefix, path + marker_len);
    str_copy(path, path_len, rewritten);
}

static void parse_default_core(const char *block, const char *end, char *emulator, size_t emulator_len,
                               char *core, size_t core_len)
{
    const char *cursor = block;
    const char *chosen = NULL;
    const char *chosen_end = NULL;
    int chosen_default = 0;

    emulator[0] = '\0';
    core[0] = '\0';

    while ((cursor = bounded_strstr(cursor, end, "<core")) != NULL) {
        const char *gt;
        const char *close;
        int is_default = 0;
        /* <cores> contains the letters "<core" but is not a core element. */
        if (cursor[5] != '>' && cursor[5] != ' ' && cursor[5] != '\t' && cursor[5] != '\n' && cursor[5] != '\r') {
            cursor += 5;
            continue;
        }
        gt = memchr(cursor, '>', (size_t)(end - cursor));
        if (!gt)
            break;
        if (bounded_strstr(cursor, gt, "default=\"true\"") ||
            bounded_strstr(cursor, gt, "default='true'"))
            is_default = 1;
        close = bounded_strstr(gt + 1, end, "</core>");
        if (!close)
            break;
        if (!chosen || (is_default && !chosen_default)) {
            chosen = gt + 1;
            chosen_end = close;
            chosen_default = is_default;
        }
        cursor = close + 7;
        if (chosen_default)
            break;
    }

    if (chosen && chosen_end)
        trim_copy(core, core_len, chosen, chosen_end);

    if (chosen) {
        const char *emu = block;
        const char *last = NULL;
        while ((emu = bounded_strstr(emu, chosen, "<emulator")) != NULL) {
            last = emu;
            emu += 9;
        }
        if (last) {
            const char *name = bounded_strstr(last, chosen, "name=\"");
            if (name) {
                const char *value = name + 6;
                const char *stop = memchr(value, '"', (size_t)(chosen - value));
                if (stop)
                    trim_copy(emulator, emulator_len, value, stop);
            }
        }
    }
}

static void parse_system(Catalog *catalog, const char *block, const char *end, const char *rom_prefix)
{
    System *system;
    if (catalog->system_count >= CATALOG_MAX_SYSTEMS)
        return;
    system = &catalog->systems[catalog->system_count];
    memset(system, 0, sizeof(*system));
    tag_text(block, end, "name", system->name, sizeof(system->name));
    tag_text(block, end, "fullname", system->fullname, sizeof(system->fullname));
    tag_text(block, end, "path", system->path, sizeof(system->path));
    tag_text(block, end, "extension", system->extensions, sizeof(system->extensions));
    tag_text(block, end, "command", system->command, sizeof(system->command));
    tag_text(block, end, "theme", system->theme, sizeof(system->theme));
    if (!system->name[0] || !system->path[0])
        return;
    /* es_systems.cfg stores names such as Game &amp; Watch. Decode them
       so the grid and the game list show Game & Watch. */
    {
        char decoded[128];
        catalog_xml_decode(system->fullname, decoded, sizeof(decoded));
        if (decoded[0])
            str_copy(system->fullname, sizeof(system->fullname), decoded);
        catalog_xml_decode(system->name, decoded, sizeof(decoded));
        if (decoded[0])
            str_copy(system->name, sizeof(system->name), decoded);
    }
    if (!system->fullname[0])
        str_copy(system->fullname, sizeof(system->fullname), system->name);
    if (!system->theme[0])
        str_copy(system->theme, sizeof(system->theme), system->name);
    parse_default_core(block, end, system->emulator, sizeof(system->emulator), system->core, sizeof(system->core));
    if (!system->emulator[0])
        str_copy(system->emulator, sizeof(system->emulator), "retroarch");
    rewrite_rom_prefix(system->path, sizeof(system->path), rom_prefix);
    catalog->system_count++;
}

int catalog_load(Catalog *catalog, const char *es_systems_path, const char *rom_prefix)
{
    char *xml;
    const char *cursor;
    catalog->system_count = 0;
    xml = read_file(es_systems_path, NULL);
    if (!xml)
        return -1;
    cursor = xml;
    while ((cursor = strstr(cursor, "<system>")) != NULL) {
        const char *end = strstr(cursor, "</system>");
        if (!end)
            break;
        parse_system(catalog, cursor, end, rom_prefix);
        cursor = end + 9;
    }
    free(xml);
    return catalog->system_count;
}

int catalog_extension_matches(const char *extensions, const char *filename)
{
    char token[64];
    const char *p = extensions;
    if (!extensions || !filename)
        return 0;
    while (*p) {
        size_t n = 0;
        while (*p && isspace((unsigned char)*p))
            p++;
        if (!*p)
            break;
        while (*p && !isspace((unsigned char)*p) && n + 1 < sizeof(token))
            token[n++] = *p++;
        token[n] = '\0';
        if (token[0] && str_ends_with_ci(filename, token))
            return 1;
    }
    return 0;
}

static int shell_quote(char *dst, size_t dst_len, const char *src)
{
    size_t i = 0;
    if (!dst || dst_len < 3)
        return -1;
    dst[i++] = '\'';
    while (*src) {
        if (*src == '\'') {
            if (i + 5 >= dst_len)
                return -1;
            dst[i++] = '\'';
            dst[i++] = '\\';
            dst[i++] = '\'';
            dst[i++] = '\'';
            src++;
        } else {
            if (i + 2 >= dst_len)
                return -1;
            dst[i++] = *src++;
        }
    }
    dst[i++] = '\'';
    dst[i] = '\0';
    return 0;
}

static int replace_token(char *dst, size_t dst_len, const char *src, const char *token, const char *value)
{
    const char *found = strstr(src, token);
    size_t head;
    size_t token_len;
    size_t value_len;
    if (!found) {
        str_copy(dst, dst_len, src);
        return 0;
    }
    head = (size_t)(found - src);
    token_len = strlen(token);
    value_len = strlen(value);
    if (head + value_len + strlen(found + token_len) + 1 > dst_len)
        return -1;
    memcpy(dst, src, head);
    memcpy(dst + head, value, value_len);
    strcpy(dst + head + value_len, found + token_len);
    return 1;
}

int catalog_build_command(const System *system, const char *rom_path, char *dst, size_t dst_len)
{
    char quoted[512];
    char step[768];
    char next[768];
    const char *cursor;
    if (!system || !rom_path || !dst || dst_len == 0)
        return -1;
    if (shell_quote(quoted, sizeof(quoted), rom_path) != 0)
        return -1;
    cursor = system->command[0] ? system->command
                                 : "/usr/bin/runemu.sh %ROM% -P%SYSTEM% --core=%CORE% --emulator=%EMULATOR% --controllers=\"%CONTROLLERSCONFIG%\"";
    str_copy(step, sizeof(step), cursor);
    if (replace_token(next, sizeof(next), step, "%CONTROLLERSCONFIG%", "") < 0)
        return -1;
    if (replace_token(step, sizeof(step), next, "%ROM%", quoted) < 0)
        return -1;
    if (replace_token(next, sizeof(next), step, "%SYSTEM%", system->name) < 0)
        return -1;
    if (replace_token(step, sizeof(step), next, "%CORE%", system->core) < 0)
        return -1;
    if (replace_token(next, sizeof(next), step, "%EMULATOR%", system->emulator) < 0)
        return -1;
    if (!strstr(system->command, "%ROM%") && !strstr(next, quoted)) {
        if (strlen(next) + strlen(quoted) + 2 >= sizeof(next))
            return -1;
        strcat(next, " ");
        strcat(next, quoted);
    }
    str_copy(dst, dst_len, next);
    return 0;
}

static const char *skip_ws(const char *text)
{
    while (*text == ' ' || *text == '\t')
        text++;
    return text;
}

static int take_shell_word(const char **cursor, char *dst, size_t dst_len)
{
    const char *text = skip_ws(*cursor);
    size_t used = 0;
    if (!*text || !dst || dst_len < 2)
        return 0;
    if (*text == '\'') {
        text++;
        while (*text && used + 1 < dst_len) {
            if (*text == '\'') {
                if (text[1] == '\\' && text[2] == '\'' && text[3] == '\'') {
                    dst[used++] = '\'';
                    text += 4;
                    continue;
                }
                text++;
                break;
            }
            dst[used++] = *text++;
        }
    } else {
        while (*text && *text != ' ' && *text != '\t' && used + 1 < dst_len)
            dst[used++] = *text++;
    }
    dst[used] = '\0';
    *cursor = text;
    return used > 0;
}

static int launch_wrapper(const char *token)
{
    const char *base = strrchr(token, '/');
    base = base ? base + 1 : token;
    return strcmp(base, "foot") == 0 || strcmp(base, "run") == 0;
}

int catalog_direct_launch(const char *command, char *dst, size_t dst_len)
{
    const char *cursor;
    char word[768];
    if (!command || !dst || dst_len == 0)
        return 0;
    dst[0] = '\0';
    cursor = command;
    if (!take_shell_word(&cursor, word, sizeof(word)) || !launch_wrapper(word))
        return 0;
    if (!take_shell_word(&cursor, word, sizeof(word)))
        return 0;
    if (strcmp(word, "-F") == 0 || strcmp(word, "-e") == 0 || strcmp(word, "--") == 0) {
        if (!take_shell_word(&cursor, word, sizeof(word)))
            return 0;
    }
    if (word[0] != '/' || skip_ws(cursor)[0] != '\0')
        return 0;
    str_copy(dst, dst_len, word);
    return 1;
}

const System *catalog_find_system(const Catalog *catalog, const char *name)
{
    int i;
    if (!catalog || !name)
        return NULL;
    for (i = 0; i < catalog->system_count; i++) {
        if (strcmp(catalog->systems[i].name, name) == 0)
            return &catalog->systems[i];
    }
    return NULL;
}

const System *catalog_system_for_path(const Catalog *catalog, const char *path)
{
    const System *best = NULL;
    size_t best_len = 0;
    int i;
    if (!catalog || !path)
        return NULL;
    for (i = 0; i < catalog->system_count; i++) {
        size_t len = strlen(catalog->systems[i].path);
        if (len == 0 || len < best_len)
            continue;
        if (strncmp(path, catalog->systems[i].path, len) != 0)
            continue;
        if (path[len] != '\0' && path[len] != '/')
            continue;
        best = &catalog->systems[i];
        best_len = len;
    }
    return best;
}

typedef struct IconMap {
    const char *from;
    const char *to;
} IconMap;

static const IconMap ICON_MAP[] = {
    {"nes", "fc"},
    {"famicom", "fc"},
    {"snes", "sfc"},
    {"sneshd", "sfc"},
    {"megadrive", "md"},
    {"genesis", "md"},
    {"mastersystem", "ms"},
    {"gamegear", "gg"},
    {"psx", "ps"},
    {"playstation", "ps"},
    {"pcengine", "pce"},
    {"pcenginecd", "pcecd"},
    {"pce-cd", "pcecd"},
    {"tg16", "pce"},
    {"tg16cd", "pcecd"},
    {"tg-cd", "pcecd"},
    {"neogeo", "neogeo"},
    {"neogeocd", "neocd"},
    {"ngp", "ngp"},
    {"ngpc", "ngp"},
    {"wonderswan", "ws"},
    {"wonderswancolor", "ws"},
    {"atari2600", "atari"},
    {"atari7800", "7800"},
    {"atari5200", "5200"},
    {"atari800", "atari"},
    {"atarilynx", "lynx"},
    {"atarist", "atarist"},
    {"c64", "c64"},
    {"amiga", "amiga"},
    {"amigacd32", "amiga"},
    {"amstradcpc", "cpc"},
    {"fds", "fds"},
    {"msx", "msx"},
    {"msx2", "msx"},
    {"colecovision", "col"},
    {"vectrex", "vectrex"},
    {"videopac", "ody"},
    {"odyssey2", "ody"},
    {"scummvm", "scummvm"},
    {"dos", "dos"},
    {"ports", "ports"},
    {"arcade", "arcade"},
    {"mame", "arcade"},
    {"fbneo", "arcade"},
    {"cps1", "cps1"},
    {"cps2", "cps2"},
    {"cps3", "cps3"},
    {"segacd", "segacd"},
    {"megacd", "segacd"},
    {"sega32x", "32X"},
    {"saturn", "saturn"},
    {"pico8", "pico"},
    {"tic80", "tic"},
    {"pokemini", "poke"},
    {"supervision", "supervision"},
    {"megaduck", "megaduck"},
    {"virtualboy", "vb"},
    {"gw", "gw"},
    {"gameandwatch", "gw"},
    {"intellivision", "itv"},
    {"channelf", "fairchild"},
    {"n64", "n64"},
    {"nds", "nds"},
    {"gb", "gb"},
    {"gbc", "gbc"},
    {"gba", "gba"},
    {"sgb", "sgb"},
    /* Native theme ids that do not match the approved artwork filenames. */
    {"sg-1000", "segasgone"},
    {"supergrafx", "sgfx"},
    {"zxspectrum", "zxs"},
    {"satellaview", "satella"},
    {"pc", "dos"},
    /* Same-hardware folders. The theme id is not the artwork filename.
       genesis-h is not one of these: the shipped theme id is genh. */
    {"megadrivejp", "md"},
    {"genh", "md"},
    {"megadriveh", "md"},
    {"nesh", "fc"},
    {"snesh", "sfc"},
    {"snes-msu1", "sfc"},
    {"gbh", "gb"},
    {"gbch", "gbc"},
    {"ggh", "gg"},
    {"gbah", "gba"},
    {"gbav", "gba"},
    {NULL, NULL}
};

void catalog_onion_icon(const char *theme_or_name, char *dst, size_t dst_len)
{
    const IconMap *item;
    char folded[64];
    str_tolower_copy(folded, sizeof(folded), theme_or_name ? theme_or_name : "");
    for (item = ICON_MAP; item->from; item++) {
        if (strcmp(folded, item->from) == 0) {
            str_copy(dst, dst_len, item->to);
            return;
        }
    }
    str_copy(dst, dst_len, folded);
}

void catalog_onion_label(const char *stem, const char *fallback, char *dst, size_t dst_len)
{
    static const IconMap labels[] = {
        {"gb", "GB"},
        {"gbc", "GBC"},
        {"gba", "GBA"},
        {"sgb", "SGB"},
        {"fc", "NES"},
        {"sfc", "SNES"},
        {"md", "Genesis"},
        {"gg", "Game Gear"},
        {"ms", "Master System"},
        {"ngp", "NG Pocket"},
        {"ngpc", "NG Pocket"},
        {"neogeo", "Neo Geo"},
        {"pce", "PC Engine"},
        {"pcecd", "PC Engine CD"},
        {"pce-cd", "PC Engine CD"},
        {"tg16", "TG-16"},
        {"tg-cd", "TG-CD"},
        {"pico", "PICO-8"},
        {"7800", "Atari 7800"},
        {"ps", "PS"},
        {"psp", "PSP"},
        {"n64", "N64"},
        {"nds", "NDS"},
        {"arcade", "Arcade"},
        {"lynx", "Lynx"},
        {"ws", "WonderSwan"},
        {"atari", "Atari"},
        {"dos", "DOS"},
        {"ports", "Ports"},
        {NULL, NULL}
    };
    const IconMap *item;
    for (item = labels; item->from; item++) {
        if (stem && strcmp(stem, item->from) == 0) {
            str_copy(dst, dst_len, item->to);
            return;
        }
    }
    catalog_xml_decode(fallback ? fallback : "", dst, dst_len);
}

void catalog_xml_decode(const char *src, char *dst, size_t dst_len)
{
    eslist_xml_decode(src, dst, dst_len);
}

void catalog_system_label(const System *system, char *dst, size_t dst_len)
{
    /* Distinct short names. Several of these share an icon stem, so the
       stem table alone would paint the same caption on both tiles. */
    static const IconMap by_name[] = {
        {"wonderswan", "WonderSwan"},
        {"wonderswancolor", "WonderSwan Color"},
        {"snes", "SNES"},
        {"sfc", "Super Famicom"},
        {"snesmsu1", "SNES MSU-1"},
        {"nes", "NES"},
        {"famicom", "Famicom"},
        {"genesis", "Genesis"},
        {"megadrive", "Mega Drive"},
        {"megadrive-japan", "Mega Drive JP"},
        {"ngp", "NG Pocket"},
        {"ngpc", "NG Pocket Color"},
        {"gba", "GBA"},
        {"gbav", "GBA Video"},
        {"atari2600", "Atari 2600"},
        {"atari800", "Atari 800"},
        {"arcade", "Arcade"},
        {"fbn", "FinalBurn Neo"},
        {"mame", "MAME"},
        {"chip-8", "CHIP-8"},
        {"scv", "SCV"},
        {"gameandwatch", "Game & Watch"},
        {"gb", "GB"},
        {"gbc", "GBC"},
        {"pico-8", "PICO-8"},
        {"pico8", "PICO-8"},
        {"psx", "PS"},
        {"psp", "PSP"},
        {"n64", "N64"},
        {"nds", "NDS"},
        {"pcengine", "PC Engine"},
        {"pcenginecd", "PC Engine CD"},
        {"tg16", "TG-16"},
        {"tg16cd", "TG-CD"},
        /* Remaining systems. Long es_systems full names would clip in a
           160 px column, so each one gets a short caption here. */
        {"3do", "3DO"},
        {"amiga", "Amiga"},
        {"amigacd32", "Amiga CD32"},
        {"amstradcpc", "Amstrad CPC"},
        {"arduboy", "Arduboy"},
        {"atari5200", "Atari 5200"},
        {"atari7800", "Atari 7800"},
        {"atarijaguar", "Jaguar"},
        {"atarilynx", "Lynx"},
        {"atarist", "Atari ST"},
        {"atomiswave", "Atomiswave"},
        {"bbcmicro", "BBC Micro"},
        {"bk", "BK"},
        {"c128", "C128"},
        {"c16", "C16"},
        {"c64", "C64"},
        {"cdi", "CD-i"},
        {"channelf", "Channel F"},
        {"colecovision", "Coleco"},
        {"cps1", "CPS-I"},
        {"cps2", "CPS-II"},
        {"cps3", "CPS-III"},
        {"daphne", "Daphne"},
        {"doom", "Doom"},
        {"dreamcast", "Dreamcast"},
        {"easyrpg", "EasyRPG"},
        {"fds", "FDS"},
        {"gamegear", "Game Gear"},
        {"gp32", "GP32"},
        {"idtech", "iDtech"},
        {"intellivision", "Intellivision"},
        {"j2me", "J2ME"},
        {"macintosh", "Macintosh"},
        {"mastersystem", "Master System"},
        {"megacd", "Mega CD"},
        {"megaduck", "Mega Duck"},
        {"moto", "MO/TO"},
        {"mplayer", "Media Player"},
        {"msx", "MSX"},
        {"msx2", "MSX 2"},
        {"n64dd", "N64DD"},
        {"naomi", "Naomi"},
        {"ndsiware", "DSiWare"},
        {"neocd", "Neo Geo CD"},
        {"neogeo", "Neo Geo"},
        {"odyssey2", "Odyssey 2"},
        {"palm", "Palm OS"},
        {"pc", "DOS"},
        {"pc-8800", "PC-8800"},
        {"pc-9800", "PC-9800"},
        {"pcfx", "PC-FX"},
        {"pet", "PET"},
        {"pokemini", "Poke Mini"},
        {"ports", "Ports"},
        {"pspminis", "PSP Minis"},
        {"satellaview", "Satellaview"},
        {"saturn", "Saturn"},
        {"scummvm", "ScummVM"},
        {"sega32x", "Sega 32X"},
        {"segacd", "Sega CD"},
        {"sg-1000", "SG-1000"},
        {"sufami", "SuFami"},
        {"supergrafx", "SuperGrafx"},
        {"supervision", "Supervision"},
        {"tic-80", "TIC-80"},
        {"uzebox", "Uzebox"},
        {"vectrex", "Vectrex"},
        {"vic20", "VIC-20"},
        {"videopac", "VideoPac"},
        {"vircon32", "Vircon32"},
        {"virtualboy", "Virtual Boy"},
        {"wasm4", "WASM-4"},
        {"x1", "X1"},
        {"x68000", "X68000"},
        {"zmachine", "Z-machine"},
        {"zx81", "ZX81"},
        {"zxspectrum", "ZX Spectrum"},
        {NULL, NULL}
    };
    const IconMap *item;
    const char *key;
    char stem[64];
    char decoded[128];

    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!system)
        return;
    for (item = by_name; item->from; item++) {
        if (strcasecmp(system->name, item->from) == 0) {
            str_copy(dst, dst_len, item->to);
            return;
        }
    }
    key = system->theme[0] ? system->theme : system->name;
    catalog_onion_icon(key, stem, sizeof(stem));
    catalog_onion_label(key, "", dst, dst_len);
    if (dst[0])
        return;
    catalog_xml_decode(system->fullname[0] ? system->fullname : system->name, decoded, sizeof(decoded));
    catalog_onion_label(stem, decoded, dst, dst_len);
}

int catalog_is_hack_system(const System *system)
{
    static const char *ids[] = {
        "gbh", "gbch", "gbah", "ggh", "gamegearh", "nesh", "snesh", "genh",
        "megadriveh", NULL
    };
    int i;
    char folded[128];

    if (!system)
        return 0;
    for (i = 0; ids[i]; i++) {
        if (strcasecmp(system->name, ids[i]) == 0)
            return 1;
    }
    /* Catch a later hacks folder that still uses the (Hacks) full name. */
    str_tolower_copy(folded, sizeof(folded), system->fullname);
    if (strstr(folded, "hack"))
        return 1;
    return 0;
}

int catalog_path_is_hack(const char *rompath)
{
    static const char *ids[] = {
        "gbh", "gbch", "gbah", "ggh", "gamegearh", "nesh", "snesh", "genh",
        "megadriveh", NULL
    };
    int i;

    if (!rompath || !rompath[0])
        return 0;
    for (i = 0; ids[i]; i++) {
        char needle[32];
        const char *found;
        size_t n;
        snprintf(needle, sizeof(needle), "/%s", ids[i]);
        n = strlen(needle);
        found = rompath;
        while ((found = strstr(found, needle)) != NULL) {
            char after = found[n];
            if (after == '/' || after == '\0')
                return 1;
            found += n;
        }
    }
    return 0;
}

static int path_is_file(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int core_file_present(const char *core)
{
    const char *override;
    char path[576];
    static const char *dirs[] = {
        "/tmp/cores",
        "/usr/lib/libretro",
        "/storage/cores",
        NULL
    };
    int i;

    if (!core || !core[0])
        return 0;
    override = getenv("ONION_LIBRETRO_DIR");
    if (override && override[0]) {
        snprintf(path, sizeof(path), "%s/%s_libretro.so", override, core);
        return path_is_file(path);
    }
    for (i = 0; dirs[i]; i++) {
        snprintf(path, sizeof(path), "%s/%s_libretro.so", dirs[i], core);
        if (path_is_file(path))
            return 1;
    }
    return 0;
}

static int bin_file_present(const char *name)
{
    const char *override;
    char path[576];

    if (!name || !name[0])
        return 0;
    override = getenv("ONION_BIN_DIR");
    snprintf(path, sizeof(path), "%s/%s", (override && override[0]) ? override : "/usr/bin", name);
    return path_is_file(path) || access(path, X_OK) == 0;
}

static int retroarch_present(void)
{
    return bin_file_present("retroarch");
}

int catalog_emulator_present(const System *system)
{
    char start[80];
    const char *core;
    const char *dash;

    if (!system)
        return 0;
    /* Host fixtures often omit <emulators>. With no core name there is
       nothing to look up, so the system stays eligible. */
    if (!system->core[0])
        return 1;
    if (!system->emulator[0] || strcasecmp(system->emulator, "retroarch") == 0) {
        /* ffmpeg is compiled into RetroArch. idtech is a folder of launch
           scripts that call the real cores. Neither ships its own .so. */
        if (strcasecmp(system->core, "ffmpeg") == 0 || strcasecmp(system->core, "idtech") == 0)
            return retroarch_present() || bin_file_present("generate-idtech.sh") ||
                   !getenv("ONION_LIBRETRO_DIR");
        if (core_file_present(system->core))
            return 1;
        /* A host with no libretro tree and no override cannot hide every
           system. The device image always has /usr/lib/libretro. */
        if (!getenv("ONION_LIBRETRO_DIR") && !dir_exists("/usr/lib/libretro") &&
            !dir_exists("/tmp/cores") && !dir_exists("/storage/cores"))
            return 1;
        return 0;
    }
    /* Standalone cores start /usr/bin/start_<name>.sh. flycast-sa maps to
       start_flycast.sh. arq_n64 maps to start_arq_n64.sh. */
    core = system->core;
    dash = strrchr(core, '-');
    if (dash && dash != core)
        snprintf(start, sizeof(start), "start_%.*s.sh", (int)(dash - core), core);
    else
        snprintf(start, sizeof(start), "start_%s.sh", core);
    if (bin_file_present(start))
        return 1;
    snprintf(start, sizeof(start), "start_%s.sh", core);
    if (bin_file_present(start))
        return 1;
    if (bin_file_present(system->emulator))
        return 1;
    /* Same host fallback as the libretro path: a checkout has no
       /usr/bin/start_flycast.sh. Tests that need the miss set ONION_BIN_DIR. */
    if (!getenv("ONION_BIN_DIR") && !file_exists("/usr/bin/start_onion.sh"))
        return 1;
    return 0;
}

static int folder_has_games_depth(const char *directory, const char *extensions, int depth)
{
    DIR *dir;
    struct dirent *entry;

    if (!directory || depth > 8)
        return 0;
    dir = opendir(directory);
    if (!dir)
        return 0;
    while ((entry = readdir(dir)) != NULL) {
        char full[512];
        int kind;
        if (entry->d_name[0] == '.')
            continue;
        snprintf(full, sizeof(full), "%s/%s", directory, entry->d_name);
        kind = dirent_kind(full, entry);
        if (kind == 1) {
            if (ignored_dir(entry->d_name))
                continue;
            /* An empty subdirectory is not a game. Look inside it. */
            if (folder_has_games_depth(full, extensions, depth + 1)) {
                closedir(dir);
                return 1;
            }
        } else if (kind == 2) {
            if (!extensions || !extensions[0] || catalog_extension_matches(extensions, entry->d_name)) {
                closedir(dir);
                return 1;
            }
        }
    }
    closedir(dir);
    return 0;
}

int catalog_folder_has_games(const char *directory, const char *extensions)
{
    return folder_has_games_depth(directory, extensions, 0);
}

static void idtech_roms_path(const char *rom_prefix, char *dst, size_t dst_len)
{
    if (rom_prefix && rom_prefix[0])
        snprintf(dst, dst_len, "%s/idtech", rom_prefix);
    else
        str_copy(dst, dst_len, "/storage/roms/idtech");
}

int catalog_system_has_content(const System *system, const char *rom_prefix)
{
    char roms[512];

    if (!system)
        return 0;
    /* ScummVM stays listed when the folder exists so Scan ScummVM Games
       is reachable before the first .scummvm file is written. */
    if (strcasecmp(system->name, "scummvm") == 0)
        return dir_exists(system->path);
    /* iDtech lists launch scripts from /storage/.config/idtech. The game
       files live in roms/idtech. Empty engine folders created by the scan
       script do not count. A copied WAD or PAK does. */
    if (strcasecmp(system->name, "idtech") == 0) {
        idtech_roms_path(rom_prefix, roms, sizeof(roms));
        if (catalog_folder_has_games(roms, NULL))
            return 1;
        return catalog_folder_has_games(system->path, system->extensions);
    }
    if (!dir_exists(system->path))
        return 0;
    return catalog_folder_has_games(system->path, system->extensions);
}

static int tool_has(const char *folded, const char *needle)
{
    return folded && needle && strstr(folded, needle) != NULL;
}

int catalog_tool_order(const char *label)
{
    char folded[192];
    str_tolower_copy(folded, sizeof(folded), label ? label : "");
    if (tool_has(folded, "retroarch"))
        return 0;
    if (tool_has(folded, "start") && tool_has(folded, "scummvm"))
        return 1;
    if (tool_has(folded, "portmaster") || tool_has(folded, "port master"))
        return 2;
    if (tool_has(folded, "file manager") || tool_has(folded, "filemanager"))
        return 3;
    if (tool_has(folded, "rclone") && tool_has(folded, "backup"))
        return 4;
    if (tool_has(folded, "rclone") && tool_has(folded, "restore"))
        return 5;
    if (tool_has(folded, "nfs"))
        return 6;
    if (tool_has(folded, "remove") || tool_has(folded, "._"))
        return 7;
    if (tool_has(folded, "id tech") || tool_has(folded, "idtech"))
        return 8;
    if (tool_has(folded, "scummvm"))
        return 9;
    return 100;
}

void catalog_tool_icon(const char *label, char *dst, size_t dst_len)
{
    char folded[192];
    const char *stem = "tool";
    str_tolower_copy(folded, sizeof(folded), label ? label : "");
    if (tool_has(folded, "retroarch"))
        stem = "retroarch";
    else if (tool_has(folded, "scummvm"))
        stem = "scummvm";
    else if (tool_has(folded, "portmaster") || tool_has(folded, "port master"))
        stem = "ports";
    else if (tool_has(folded, "file manager") || tool_has(folded, "filemanager"))
        stem = "folder";
    else if (tool_has(folded, "rclone"))
        stem = "rclone";
    else if (tool_has(folded, "nfs"))
        stem = "nfs";
    else if (tool_has(folded, "remove") || tool_has(folded, "._"))
        stem = "clean";
    else if (tool_has(folded, "scan") || tool_has(folded, "id tech") || tool_has(folded, "idtech"))
        stem = "scan";
    str_copy(dst, dst_len, stem);
}

static int game_compare(const void *a, const void *b)
{
    const Game *left = a;
    const Game *right = b;
    if (left->is_dir != right->is_dir)
        return right->is_dir - left->is_dir;
    return strcasecmp(left->name, right->name);
}

static int ignored_dir(const char *name)
{
    static const char *skip[] = {
        "images", "imgs", "media", "snaps", "manuals", "boxart", "thumbnails",
        "videos", "downloaded_images", NULL
    };
    int i;
    for (i = 0; skip[i]; i++) {
        if (strcasecmp(name, skip[i]) == 0)
            return 1;
    }
    return 0;
}

/* Ports root is the system folder itself, not a subfolder of ports. */
static int ports_root(const System *system, const char *directory)
{
    if (!system || !directory || !system->path[0])
        return 0;
    if (strcasecmp(system->name, "ports") != 0)
        return 0;
    return strcmp(directory, system->path) == 0;
}

/* PortMaster unpacks into ports/PortMaster. The list pins PortMaster.sh
   and does not show that folder. */
static int ports_root_skip_dir(const System *system, const char *directory, const char *name)
{
    return ports_root(system, directory) && name && strcasecmp(name, "PortMaster") == 0;
}

/* Move PortMaster.sh to the front of a Ports root scan. Other rows keep
   the folders-then-name order from game_compare. */
static void pin_portmaster(Catalog *catalog)
{
    int i;
    Game pinned;

    if (!catalog || catalog->game_count < 2)
        return;
    for (i = 0; i < catalog->game_count; i++) {
        if (!catalog->games[i].is_dir && strcasecmp(catalog->games[i].name, "PortMaster.sh") == 0) {
            if (i == 0)
                return;
            pinned = catalog->games[i];
            memmove(&catalog->games[1], &catalog->games[0], (size_t)i * sizeof(Game));
            catalog->games[0] = pinned;
            return;
        }
    }
}

static void join_path(char *dst, size_t dst_len, const char *dir, const char *name)
{
    size_t len = strlen(dir);
    if (len > 0 && dir[len - 1] == '/')
        snprintf(dst, dst_len, "%s%s", dir, name);
    else
        snprintf(dst, dst_len, "%s/%s", dir, name);
}

/* The list may live in this folder or in a parent (one gamelist.xml at the
   system root, with ./usa/Game.zip entries). Descriptions are not loaded.
   The returned items belong to the eslist cache and must not be freed. */
static int borrow_gamelist(const char *directory, char *list_dir, size_t list_dir_len, const EsEntry **out_items,
                           int *out_count)
{
    *out_items = NULL;
    *out_count = 0;
    list_dir[0] = '\0';
    if (!directory || !eslist_locate(directory, list_dir, list_dir_len))
        return 0;
    return eslist_borrow_dir(list_dir, out_items, out_count);
}

static void apply_entry(Game *game, const EsEntry *entry)
{
    if (!game || !entry)
        return;
    if (entry->name[0])
        str_copy(game->name, sizeof(game->name), entry->name);
    /* choose_image already kept this path only when the file was on disk. */
    if (entry->image[0])
        str_copy(game->image, sizeof(game->image), entry->image);
    game->has_rating = entry->has_rating;
    game->rating = entry->has_rating ? entry->rating : 0;
}

static void guess_image(char *dst, size_t dst_len, const char *directory, const char *filename);

void catalog_display_name(const char *name, char *dst, size_t dst_len)
{
    char *dot;
    const char *ext;
    str_copy(dst, dst_len, name ? name : "");
    dot = strrchr(dst, '.');
    if (!dot || dot == dst)
        return;
    ext = dot + 1;
    if (*ext == '\0' || strlen(ext) > 5)
        return;
    for (; *ext; ext++) {
        if (!isalnum((unsigned char)*ext))
            return;
    }
    *dot = '\0';
}

void catalog_find_image(const char *rompath, char *dst, size_t dst_len)
{
    char directory[512];
    char list_dir[512];
    char filename[384];
    char rel[384];
    const char *slash;
    const EsEntry *arts = NULL;
    int art_count = 0;
    const EsEntry *art;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!rompath || !rompath[0])
        return;
    slash = strrchr(rompath, '/');
    if (!slash || slash == rompath)
        return;
    if ((size_t)(slash - rompath) >= sizeof(directory))
        return;
    memcpy(directory, rompath, (size_t)(slash - rompath));
    directory[slash - rompath] = '\0';
    str_copy(filename, sizeof(filename), slash + 1);
    /* The rom's own folder, not whichever console list was open last.
       A parent gamelist is used when this folder does not have one, and the
       match is the path relative to that file (usa/Game.zip). */
    borrow_gamelist(directory, list_dir, sizeof(list_dir), &arts, &art_count);
    if (!eslist_rom_key(list_dir, rompath, rel, sizeof(rel)))
        str_copy(rel, sizeof(rel), filename);
    art = eslist_find(arts, art_count, rel);
    if (art && art->image[0] && file_exists(art->image))
        str_copy(dst, dst_len, art->image);
    else
        guess_image(dst, dst_len, directory, filename);
}

static void guess_image(char *dst, size_t dst_len, const char *directory, const char *filename)
{
    char stem[384];
    char candidate[1024];
    const char *dot;
    static const char *folders[] = {"images", "Imgs", "media/box2d", "media/screenshot", "media/boxart", NULL};
    static const char *exts[] = {".png", ".jpg", ".jpeg", NULL};
    int f, e;

    dst[0] = '\0';
    str_copy(stem, sizeof(stem), filename);
    dot = strrchr(stem, '.');
    if (dot && dot != stem)
        stem[dot - stem] = '\0';

    for (f = 0; folders[f]; f++) {
        for (e = 0; exts[e]; e++) {
            snprintf(candidate, sizeof(candidate), "%s/%s/%s%s", directory, folders[f], stem, exts[e]);
            if (file_exists(candidate)) {
                str_copy(dst, dst_len, candidate);
                return;
            }
        }
    }
}

/* rest follows the rom stem. Numbered slots are <stem>.<digits>.state.png,
   so the digits sit in front of ".state", not after it. */
static int state_shot_name(const char *stem, const char *name)
{
    size_t stem_len;
    const char *rest;
    if (!stem || !name || !stem[0])
        return 0;
    stem_len = strlen(stem);
    if (strncmp(name, stem, stem_len) != 0)
        return 0;
    rest = name + stem_len;
    if (strcmp(rest, ".state.auto.png") == 0 || strcmp(rest, ".state.png") == 0)
        return 1;
    if (rest[0] != '.')
        return 0;
    rest++;
    if (!isdigit((unsigned char)*rest))
        return 0;
    while (isdigit((unsigned char)*rest))
        rest++;
    return strcmp(rest, ".state.png") == 0;
}

int catalog_find_savestate(const char *dir, const char *rompath, char *dst, size_t dst_len)
{
    char stem[384];
    char best[1024];
    DIR *folder;
    struct dirent *entry;
    time_t best_mtime = 0;
    int found = 0;
    const char *base;
    if (!dst || dst_len == 0)
        return 0;
    dst[0] = '\0';
    if (!dir || !dir[0] || !rompath || !rompath[0] || !dir_exists(dir))
        return 0;
    base = strrchr(rompath, '/');
    base = base ? base + 1 : rompath;
    catalog_display_name(base, stem, sizeof(stem));
    if (!stem[0])
        return 0;
    folder = opendir(dir);
    if (!folder)
        return 0;
    best[0] = '\0';
    while ((entry = readdir(folder)) != NULL) {
        char full[1024];
        struct stat st;
        int wrote;
        if (entry->d_name[0] == '.')
            continue;
        if (!state_shot_name(stem, entry->d_name))
            continue;
        wrote = snprintf(full, sizeof(full), "%s/%s", dir, entry->d_name);
        if (wrote < 0 || (size_t)wrote >= sizeof(full))
            continue;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        if (!found || st.st_mtime > best_mtime) {
            found = 1;
            best_mtime = st.st_mtime;
            str_copy(best, sizeof(best), full);
        }
    }
    closedir(folder);
    if (!found || strlen(best) >= dst_len)
        return 0;
    str_copy(dst, dst_len, best);
    return 1;
}

void catalog_recent_picture(const char *state_dir, const char *rompath, const char *imgpath,
                            char *dst, size_t dst_len)
{
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (catalog_find_savestate(state_dir, rompath, dst, dst_len))
        return;
    if (imgpath && imgpath[0] && file_exists(imgpath)) {
        str_copy(dst, dst_len, imgpath);
        return;
    }
    catalog_find_image(rompath, dst, dst_len);
}

static int ensure_game_cap(Catalog *catalog)
{
    if (catalog->game_count < catalog->game_cap)
        return 0;
    int cap = catalog->game_cap ? catalog->game_cap * 2 : 64;
    if (cap > CATALOG_MAX_GAMES)
        cap = CATALOG_MAX_GAMES;
    if (catalog->game_count >= cap)
        return -1;
    Game *grown = realloc(catalog->games, (size_t)cap * sizeof(Game));
    if (!grown)
        return -1;
    catalog->games = grown;
    catalog->game_cap = cap;
    return 0;
}

#define SCAN_CACHE_SLOTS 4

typedef struct ScanCache {
    char directory[512];
    char system[64];
    time_t dir_sec;
    long dir_nsec;
    char list_path[576];
    time_t list_sec;
    long list_nsec;
    off_t list_size;
    Game *games;
    int count;
    unsigned used;
} ScanCache;

static ScanCache scan_cache[SCAN_CACHE_SLOTS];
static unsigned scan_clock;

void catalog_scan_cache_clear(void)
{
    int i;
    for (i = 0; i < SCAN_CACHE_SLOTS; i++) {
        free(scan_cache[i].games);
        memset(&scan_cache[i], 0, sizeof(scan_cache[i]));
    }
    scan_clock = 0;
}

static int dir_stamp(const char *path, time_t *sec, long *nsec)
{
    struct stat st;
    if (!path || stat(path, &st) != 0 || !S_ISDIR(st.st_mode))
        return 0;
    *sec = st.st_mtime;
#if defined(__APPLE__)
    *nsec = st.st_mtimespec.tv_nsec;
#else
    *nsec = st.st_mtim.tv_nsec;
#endif
    return 1;
}

static int list_file_stamp(const char *list_dir, char *path, size_t path_len, time_t *sec, long *nsec, off_t *size)
{
    struct stat st;
    path[0] = '\0';
    *sec = 0;
    *nsec = 0;
    *size = 0;
    if (!list_dir || !list_dir[0])
        return 1;
    snprintf(path, path_len, "%s/gamelist.xml", list_dir);
    if (stat(path, &st) != 0) {
        snprintf(path, path_len, "%s/miyoogamelist.xml", list_dir);
        if (stat(path, &st) != 0) {
            path[0] = '\0';
            return 1;
        }
    }
    *sec = st.st_mtime;
    *size = st.st_size;
#if defined(__APPLE__)
    *nsec = st.st_mtimespec.tv_nsec;
#else
    *nsec = st.st_mtim.tv_nsec;
#endif
    return 1;
}

static int scan_cache_restore(Catalog *catalog, const System *system, const char *directory)
{
    time_t dir_sec = 0;
    long dir_nsec = 0;
    char list_dir[512];
    char list_path[576];
    time_t list_sec = 0;
    long list_nsec = 0;
    off_t list_size = 0;
    const char *sysname = system ? system->name : "";
    int i;
    if (!dir_stamp(directory, &dir_sec, &dir_nsec))
        return 0;
    list_dir[0] = '\0';
    eslist_locate(directory, list_dir, sizeof(list_dir));
    list_file_stamp(list_dir, list_path, sizeof(list_path), &list_sec, &list_nsec, &list_size);
    for (i = 0; i < SCAN_CACHE_SLOTS; i++) {
        ScanCache *slot = &scan_cache[i];
        Game *copy;
        if (!slot->games || strcmp(slot->directory, directory) != 0 || strcmp(slot->system, sysname) != 0)
            continue;
        if (slot->dir_sec != dir_sec || slot->dir_nsec != dir_nsec)
            continue;
        if (strcmp(slot->list_path, list_path) != 0 || slot->list_sec != list_sec || slot->list_nsec != list_nsec ||
            slot->list_size != list_size)
            continue;
        copy = NULL;
        if (slot->count > 0) {
            copy = malloc((size_t)slot->count * sizeof(Game));
            if (!copy)
                return 0;
            memcpy(copy, slot->games, (size_t)slot->count * sizeof(Game));
        }
        free(catalog->games);
        catalog->games = copy;
        catalog->game_count = slot->count;
        catalog->game_cap = slot->count;
        slot->used = ++scan_clock;
        return 1;
    }
    return 0;
}

static void scan_cache_store(const Catalog *catalog, const System *system, const char *directory)
{
    time_t dir_sec = 0;
    long dir_nsec = 0;
    char list_dir[512];
    char list_path[576];
    time_t list_sec = 0;
    long list_nsec = 0;
    off_t list_size = 0;
    const char *sysname = system ? system->name : "";
    int slot = 0;
    int i;
    Game *copy = NULL;
    if (!dir_stamp(directory, &dir_sec, &dir_nsec))
        return;
    list_dir[0] = '\0';
    eslist_locate(directory, list_dir, sizeof(list_dir));
    list_file_stamp(list_dir, list_path, sizeof(list_path), &list_sec, &list_nsec, &list_size);
    for (i = 0; i < SCAN_CACHE_SLOTS; i++) {
        if (!scan_cache[i].games) {
            slot = i;
            break;
        }
        if (scan_cache[i].used < scan_cache[slot].used)
            slot = i;
        if (strcmp(scan_cache[i].directory, directory) == 0 && strcmp(scan_cache[i].system, sysname) == 0) {
            slot = i;
            break;
        }
    }
    if (catalog->game_count > 0) {
        copy = malloc((size_t)catalog->game_count * sizeof(Game));
        if (!copy)
            return;
        memcpy(copy, catalog->games, (size_t)catalog->game_count * sizeof(Game));
    }
    free(scan_cache[slot].games);
    memset(&scan_cache[slot], 0, sizeof(scan_cache[slot]));
    str_copy(scan_cache[slot].directory, sizeof(scan_cache[slot].directory), directory);
    str_copy(scan_cache[slot].system, sizeof(scan_cache[slot].system), sysname);
    scan_cache[slot].dir_sec = dir_sec;
    scan_cache[slot].dir_nsec = dir_nsec;
    str_copy(scan_cache[slot].list_path, sizeof(scan_cache[slot].list_path), list_path);
    scan_cache[slot].list_sec = list_sec;
    scan_cache[slot].list_nsec = list_nsec;
    scan_cache[slot].list_size = list_size;
    scan_cache[slot].games = copy;
    scan_cache[slot].count = catalog->game_count;
    scan_cache[slot].used = ++scan_clock;
}

/* 1 directory, 2 regular file, 0 other or missing. Uses d_type when the
   filesystem filled it in, and stats only for unknown types and symlinks. */
static int dirent_kind(const char *full, const struct dirent *entry)
{
    struct stat st;
#ifdef DT_DIR
    if (entry->d_type == DT_DIR)
        return 1;
    if (entry->d_type == DT_REG)
        return 2;
    if (entry->d_type != DT_UNKNOWN && entry->d_type != DT_LNK)
        return 0;
#endif
    if (stat(full, &st) != 0)
        return 0;
    if (S_ISDIR(st.st_mode))
        return 1;
    if (S_ISREG(st.st_mode))
        return 2;
    return 0;
}

int catalog_scan(Catalog *catalog, const System *system, const char *directory)
{
    DIR *dir;
    struct dirent *entry;
    const EsEntry *arts = NULL;
    int art_count = 0;
    char list_dir[512];

    catalog->game_count = 0;
    if (!directory || !dir_exists(directory))
        return 0;
    if (scan_cache_restore(catalog, system, directory))
        return catalog->game_count;
    borrow_gamelist(directory, list_dir, sizeof(list_dir), &arts, &art_count);
    dir = opendir(directory);
    if (!dir)
        return -1;

    while ((entry = readdir(dir)) != NULL) {
        char full[512];
        Game *game;
        int kind;
        if (entry->d_name[0] == '.')
            continue;
        join_path(full, sizeof(full), directory, entry->d_name);
        kind = dirent_kind(full, entry);
        if (kind == 1) {
            if (ignored_dir(entry->d_name))
                continue;
            if (ports_root_skip_dir(system, directory, entry->d_name))
                continue;
            if (ensure_game_cap(catalog) != 0)
                break;
            game = &catalog->games[catalog->game_count++];
            memset(game, 0, sizeof(*game));
            str_copy(game->name, sizeof(game->name), entry->d_name);
            str_copy(game->path, sizeof(game->path), full);
            game->is_dir = 1;
            if (system)
                str_copy(game->system, sizeof(game->system), system->name);
            continue;
        }
        if (kind != 2)
            continue;
        if (system && !catalog_extension_matches(system->extensions, entry->d_name))
            continue;
        if (ensure_game_cap(catalog) != 0)
            break;
        game = &catalog->games[catalog->game_count++];
        memset(game, 0, sizeof(*game));
        str_copy(game->name, sizeof(game->name), entry->d_name);
        str_copy(game->path, sizeof(game->path), full);
        if (system) {
            str_copy(game->system, sizeof(game->system), system->name);
            catalog_build_command(system, full, game->command, sizeof(game->command));
        }
        {
            char rel[384];
            const EsEntry *art;
            if (!eslist_rom_key(list_dir, full, rel, sizeof(rel)))
                str_copy(rel, sizeof(rel), entry->d_name);
            art = eslist_find(arts, art_count, rel);
            apply_entry(game, art);
        }
        /* Folder art is resolved when the row is selected. Probing images/
           for every ROM stalls menu entry on a large list. */
    }
    closedir(dir);
    if (catalog->game_count > 1)
        qsort(catalog->games, (size_t)catalog->game_count, sizeof(Game), game_compare);
    if (ports_root(system, directory))
        pin_portmaster(catalog);
    scan_cache_store(catalog, system, directory);
    return catalog->game_count;
}
