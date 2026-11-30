#include "catalog.h"

#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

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
    str_copy(dst, dst_len, fallback ? fallback : "");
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

static void join_path(char *dst, size_t dst_len, const char *dir, const char *name)
{
    size_t len = strlen(dir);
    if (len > 0 && dir[len - 1] == '/')
        snprintf(dst, dst_len, "%s%s", dir, name);
    else
        snprintf(dst, dst_len, "%s/%s", dir, name);
}

static void basename_copy(char *dst, size_t dst_len, const char *path)
{
    const char *slash = strrchr(path, '/');
    str_copy(dst, dst_len, slash ? slash + 1 : path);
}

typedef struct ArtName {
    char path[384];
    char name[192];
    char image[384];
} ArtName;

/* "./Imgs/a.png" and "Imgs/a.png" are rooted at the rom directory, which is
   the system folder that holds gamelist.xml. An absolute path is kept. */
static void resolve_media_path(char *dst, size_t dst_len, const char *directory, const char *raw)
{
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!directory || !raw || !raw[0])
        return;
    if (raw[0] == '/') {
        str_copy(dst, dst_len, raw);
        return;
    }
    if (strncmp(raw, "./", 2) == 0)
        raw += 2;
    join_path(dst, dst_len, directory, raw);
}

static int load_gamelist(const char *directory, ArtName **out_items, int *out_count)
{
    char gamelist_path[512];
    char *xml;
    const char *cursor;
    ArtName *items = NULL;
    int count = 0;
    int cap = 0;

    *out_items = NULL;
    *out_count = 0;
    snprintf(gamelist_path, sizeof(gamelist_path), "%s/gamelist.xml", directory);
    xml = read_file(gamelist_path, NULL);
    if (!xml) {
        snprintf(gamelist_path, sizeof(gamelist_path), "%s/miyoogamelist.xml", directory);
        xml = read_file(gamelist_path, NULL);
    }
    if (!xml)
        return 0;

    cursor = xml;
    while (cursor && *cursor) {
        const char *plain = strstr(cursor, "<game>");
        const char *attr = strstr(cursor, "<game ");
        const char *end;
        char rel_path[384];
        char name[192];
        char image[384];
        char thumb[384];
        char resolved[384];
        char base[384];
        if (plain && (!attr || plain <= attr))
            cursor = plain;
        else
            cursor = attr;
        if (!cursor)
            break;
        if (strncmp(cursor, "<gameList", 9) == 0) {
            cursor += 9;
            continue;
        }
        end = strstr(cursor, "</game>");
        if (!end)
            break;
        rel_path[0] = name[0] = image[0] = thumb[0] = '\0';
        tag_text(cursor, end, "path", rel_path, sizeof(rel_path));
        tag_text(cursor, end, "name", name, sizeof(name));
        tag_text(cursor, end, "image", image, sizeof(image));
        tag_text(cursor, end, "thumbnail", thumb, sizeof(thumb));
        if (rel_path[0]) {
            if (count == cap) {
                cap = cap ? cap * 2 : 32;
                ArtName *grown = realloc(items, (size_t)cap * sizeof(*items));
                if (!grown)
                    break;
                items = grown;
            }
            basename_copy(base, sizeof(base), rel_path);
            memset(&items[count], 0, sizeof(items[count]));
            str_copy(items[count].path, sizeof(items[count].path), base);
            str_copy(items[count].name, sizeof(items[count].name), name);
            /* <image> wins when that file is there. A missing file falls
               through to <thumbnail>. A path that is not on disk is left
               empty so the caller can try images/ and Imgs/. */
            resolve_media_path(resolved, sizeof(resolved), directory, image);
            if (!resolved[0] || !file_exists(resolved))
                resolve_media_path(resolved, sizeof(resolved), directory, thumb);
            if (resolved[0] && file_exists(resolved))
                str_copy(items[count].image, sizeof(items[count].image), resolved);
            count++;
        }
        cursor = end + 7;
    }
    free(xml);
    *out_items = items;
    *out_count = count;
    return 0;
}

static const ArtName *find_art(const ArtName *items, int count, const char *filename)
{
    int i;
    if (!items || !filename)
        return NULL;
    for (i = 0; i < count; i++) {
        if (strcasecmp(items[i].path, filename) == 0)
            return &items[i];
    }
    return NULL;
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
    char filename[384];
    const char *slash;
    ArtName *arts = NULL;
    int art_count = 0;
    const ArtName *art;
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
    /* The rom's own folder, not whichever console list was open last. */
    load_gamelist(directory, &arts, &art_count);
    art = find_art(arts, art_count, filename);
    if (art && art->image[0] && file_exists(art->image))
        str_copy(dst, dst_len, art->image);
    else
        guess_image(dst, dst_len, directory, filename);
    free(arts);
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

int catalog_scan(Catalog *catalog, const System *system, const char *directory)
{
    DIR *dir;
    struct dirent *entry;
    ArtName *arts = NULL;
    int art_count = 0;

    catalog->game_count = 0;
    if (!directory || !dir_exists(directory))
        return 0;
    load_gamelist(directory, &arts, &art_count);
    dir = opendir(directory);
    if (!dir) {
        free(arts);
        return -1;
    }

    while ((entry = readdir(dir)) != NULL) {
        char full[512];
        struct stat st;
        Game *game;
        if (entry->d_name[0] == '.')
            continue;
        join_path(full, sizeof(full), directory, entry->d_name);
        if (stat(full, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (ignored_dir(entry->d_name))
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
        if (!S_ISREG(st.st_mode))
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
            const ArtName *art = find_art(arts, art_count, entry->d_name);
            if (art) {
                if (art->name[0])
                    str_copy(game->name, sizeof(game->name), art->name);
                if (art->image[0] && file_exists(art->image))
                    str_copy(game->image, sizeof(game->image), art->image);
            }
        }
        if (!game->image[0])
            guess_image(game->image, sizeof(game->image), directory, entry->d_name);
    }
    closedir(dir);
    free(arts);
    if (catalog->game_count > 1)
        qsort(catalog->games, (size_t)catalog->game_count, sizeof(Game), game_compare);
    return catalog->game_count;
}
