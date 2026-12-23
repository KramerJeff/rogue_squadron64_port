#ifndef RS64_BOTTOM_MEDALS_H
#define RS64_BOTTOM_MEDALS_H

#include "PR/ultratypes.h"
#include "levels.h"
#include <medals.h>
#include "mission_stats.h"
#include "medal_state.h"

#define RS64_OBJECTIVE_COUNTS 0x80

typedef struct {
    int loaded;
    struct asset_medal_info level[NUM_LEVELS][RS64_MEDAL_COUNT];
} Rs64MedalTable;

int rs64_medals_load(Rs64MedalTable *table);
u8 rs64_medals_saved(int level, const s32 *counts, u8 stored);
void rs64_medals_live(int level, float elapsed, const struct mission_stats *stats, const s32 *counts, struct mission_stats *live);
void rs64_medals_judge(int level, const Rs64MedalTable *table, const struct mission_stats *live, Rs64Medals *out);

#endif
