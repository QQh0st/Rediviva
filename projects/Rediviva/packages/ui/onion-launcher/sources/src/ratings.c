#include "ratings.h"

#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

void ratings_init(RatingTable *table)
{
    if (!table)
        return;
    memset(table, 0, sizeof(*table));
}

const char *ratings_icon_name(PlayRating level)
{
    switch (level) {
    case RATING_GREAT:
        return "icons/rating-great.png";
    case RATING_GOOD:
        return "icons/rating-good.png";
    case RATING_ROUGH:
        return "icons/rating-rough.png";
    case RATING_EXPERIMENTAL:
        return "icons/rating-experimental.png";
    default:
        return NULL;
    }
}

PlayRating ratings_lookup(const RatingTable *table, const char *system_id)
{
    int i;
    if (!table || !system_id || !system_id[0])
        return RATING_NONE;
    for (i = 0; i < table->count; i++) {
        if (strcmp(table->id[i], system_id) == 0)
            return (PlayRating)table->level[i];
    }
    return RATING_NONE;
}

static char *trim_edge(char *text)
{
    char *end;
    if (!text)
        return text;
    while (*text && isspace((unsigned char)*text))
        text++;
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        end--;
        *end = '\0';
    }
    return text;
}

static int level_from_name(const char *name, PlayRating *level)
{
    if (!name || !level)
        return 0;
    if (strcasecmp(name, "great") == 0)
        *level = RATING_GREAT;
    else if (strcasecmp(name, "good") == 0)
        *level = RATING_GOOD;
    else if (strcasecmp(name, "rough") == 0)
        *level = RATING_ROUGH;
    else if (strcasecmp(name, "experimental") == 0)
        *level = RATING_EXPERIMENTAL;
    else
        return 0;
    return 1;
}

static int already_stored(const RatingTable *table, const char *id)
{
    int i;
    for (i = 0; i < table->count; i++) {
        if (strcmp(table->id[i], id) == 0)
            return 1;
    }
    return 0;
}

static int id_ok(const char *id)
{
    const char *cursor;
    if (!id || !id[0] || strlen(id) >= 64)
        return 0;
    for (cursor = id; *cursor; cursor++) {
        if (isspace((unsigned char)*cursor))
            return 0;
    }
    return 1;
}

static void skip_bad(int line_no, const char *reason)
{
    fprintf(stderr, "onion-launcher: ratings: ignoring bad line %d (%s)\n", line_no, reason);
}

int ratings_load(RatingTable *table, const char *path, const Catalog *catalog)
{
    FILE *file;
    char buf[256];
    int line_no = 0;
    ratings_init(table);
    if (!table || !path || !path[0])
        return -1;
    file = fopen(path, "r");
    if (!file) {
        fprintf(stderr, "onion-launcher: ratings: could not read %s\n", path);
        return -1;
    }
    while (fgets(buf, sizeof(buf), file)) {
        char *line;
        char *split;
        char *level_text;
        size_t length;
        PlayRating level = RATING_NONE;
        line_no++;
        length = strlen(buf);
        if (length > 0 && buf[length - 1] == '\n') {
            buf[--length] = '\0';
            if (length > 0 && buf[length - 1] == '\r')
                buf[--length] = '\0';
        } else if (!feof(file)) {
            int extra;
            /* fgets filled the buffer before the end of the line. */
            skip_bad(line_no, "line is too long");
            while ((extra = fgetc(file)) != EOF && extra != '\n')
                ;
            continue;
        }
        line = trim_edge(buf);
        if (!line[0] || line[0] == '#')
            continue;
        split = strchr(line, '=');
        if (!split || split == line || strchr(split + 1, '=')) {
            skip_bad(line_no, "expected system_id=level");
            continue;
        }
        *split = '\0';
        line = trim_edge(line);
        level_text = trim_edge(split + 1);
        if (!id_ok(line)) {
            skip_bad(line_no, "bad system id");
            continue;
        }
        if (!level_from_name(level_text, &level)) {
            skip_bad(line_no, "unknown level");
            continue;
        }
        if (catalog && !catalog_find_system(catalog, line)) {
            fprintf(stderr, "onion-launcher: ratings: ignoring unknown system '%s'\n", line);
            continue;
        }
        if (already_stored(table, line)) {
            fprintf(stderr, "onion-launcher: ratings: ignoring duplicate system '%s'\n", line);
            continue;
        }
        if (table->count >= RATINGS_MAX) {
            fprintf(stderr, "onion-launcher: ratings: ignoring extra system '%s'\n", line);
            continue;
        }
        str_copy(table->id[table->count], sizeof(table->id[table->count]), line);
        table->level[table->count] = (unsigned char)level;
        table->count++;
    }
    fclose(file);
    fprintf(stderr, "onion-launcher: ratings: loaded %d from ratings.cfg\n", table->count);
    return 0;
}
