#ifndef ONION_RATINGS_H
#define ONION_RATINGS_H

#include "catalog.h"

/* How well a system is expected to run. RATING_NONE means "draw nothing". */
typedef enum PlayRating {
    RATING_NONE = 0,
    RATING_GREAT,
    RATING_GOOD,
    RATING_ROUGH,
    RATING_EXPERIMENTAL
} PlayRating;

#define RATINGS_MAX 160

typedef struct RatingTable {
    char id[RATINGS_MAX][64];
    unsigned char level[RATINGS_MAX];
    int count;
} RatingTable;

void ratings_init(RatingTable *table);

/* Read a ratings.cfg once. catalog may be NULL. When catalog is set, an
   id that is not an EmulationStation system name is skipped and logged.
   A bad line is skipped and logged. Returns 0 if the file was read. */
int ratings_load(RatingTable *table, const char *path, const Catalog *catalog);

PlayRating ratings_lookup(const RatingTable *table, const char *system_id);

/* Theme-relative path such as icons/rating-great.png, or NULL. */
const char *ratings_icon_name(PlayRating level);

#endif
