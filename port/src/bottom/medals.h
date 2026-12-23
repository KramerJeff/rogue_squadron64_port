#ifndef RS64_BOTTOM_MEDALS_H
#define RS64_BOTTOM_MEDALS_H

#include "PR/ultratypes.h"
#include "levels.h"
#include <medals.h>
#include "mission_stats.h"

#define RS64_MEDAL_COUNT 3
#define RS64_OBJECTIVE_COUNTS 0x80

enum { RS64_MEASURE_TIME, RS64_MEASURE_KILLS, RS64_MEASURE_ACCURACY, RS64_MEASURE_SAVED, RS64_MEASURE_BONUS, RS64_MEASURE_COUNT };

typedef enum { RS64_MEDALS_NONE, RS64_MEDALS_BY_TARGETS, RS64_MEDALS_BY_PLACE } Rs64MedalRule;

typedef enum { RS64_MEDAL_NO_TARGET, RS64_MEDAL_OPEN, RS64_MEDAL_MET, RS64_MEDAL_LOST } Rs64MedalState;

typedef struct {
    int loaded;
    struct asset_medal_info level[NUM_LEVELS][RS64_MEDAL_COUNT];
} Rs64MedalTable;

typedef struct {
    Rs64MedalState state;
    struct {
        u32 target;
        Rs64MedalState state;
    } measure[RS64_MEASURE_COUNT];
} Rs64Medal;

typedef struct {
    Rs64MedalRule rule;
    u32 now[RS64_MEASURE_COUNT];
    u8 place;
    u8 earned;
    u8 best_left;
    Rs64Medal medal[RS64_MEDAL_COUNT];
} Rs64Medals;

int rs64_medals_load(Rs64MedalTable *table);
u8 rs64_medals_saved(int level, const s32 *counts, u8 stored);
void rs64_medals_live(int level, float elapsed, const struct mission_stats *stats, const s32 *counts, struct mission_stats *live);
void rs64_medals_judge(int level, const Rs64MedalTable *table, const struct mission_stats *live, Rs64Medals *out);

#endif
