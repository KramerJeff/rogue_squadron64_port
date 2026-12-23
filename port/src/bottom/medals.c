#include "medals.h"

#include "../assets/medal_info_load.h"
#include "art.h"

void free(void *p);

typedef struct {
    u8 counted;
    u8 base;
    u8 losses[3];
} SavedRule;

static const SavedRule saved_rules[NUM_LEVELS] = {
    [0] = {1, 51, {0x02, 0x03}},  [1] = {1, 19, {0x28, 0x0D, 0x29}}, [2] = {1, 1, {0x28}},
    [3] = {1, 100, {0x1B, 0x1C}}, [4] = {1, 6, {0x28, 0x0F}},        [5] = {1, 7, {0x28, 0x02}},
    [7] = {1, 0, {0x80, 0x80}},   [8] = {1, 6, {0x06}},              [9] = {1, 38, {0x25, 0x26}},
    [10] = {1, 1, {0x73}},        [11] = {1, 7, {0x56, 0x58}},       [12] = {1, 4, {0x0A}},
    [14] = {1, 59, {0x1E, 0x1F}}, [15] = {1, 92, {0x01, 0x05}},      [17] = {1, 0, {0x80, 0x80}},
};

int rs64_medals_load(Rs64MedalTable *table) {
    u8 *data;
    u32 size;

    __builtin_memset(table, 0, sizeof(*table));
    if (!rs64_bottom_rom_asset("medal_info", &data, &size)) {
        return 0;
    }
    if (size == sizeof(table->level)) {
        rs64_medal_info_swap(data, size);
        __builtin_memcpy(table->level, data, size);
        table->loaded = 1;
    }
    free(data);
    return table->loaded;
}

u8 rs64_medals_saved(int level, const s32 *counts, u8 stored) {
    const SavedRule *rule;
    u32 left;
    s32 saved;
    int i;

    if (level < 0 || level >= NUM_LEVELS || !saved_rules[level].counted) {
        return stored;
    }
    rule = &saved_rules[level];
    left = rule->base;
    for (i = 0; i < 3 && rule->losses[i] != 0; i++) {
        left -= (u32)counts[rule->losses[i] - 1];
    }
    saved = (s32)left;
    return (u8)(saved < 0 ? 0 : saved > 0xFF ? 0xFF : saved);
}

void rs64_medals_live(int level, float elapsed, const struct mission_stats *stats, const s32 *counts, struct mission_stats *live) {
    *live = *stats;
    live->completion_time = (u32)elapsed;
    live->friendlies_saved = rs64_medals_saved(level, counts, stats->friendlies_saved);
}

static u8 accuracy_of(const struct mission_stats *s) {
    u8 percent;

    if (s->shots_fired == 0) {
        return 0;
    }
    percent = (u8)(s->shots_landed * 100 / s->shots_fired);
    return percent > 100 ? 100 : percent;
}

static void judge_place(u8 place, Rs64Medals *out) {
    int k;

    out->rule = RS64_MEDALS_BY_PLACE;
    out->place = place;
    out->now[RS64_MEASURE_SAVED] = 0;
    for (k = 0; k < RS64_MEDAL_COUNT; k++) {
        out->medal[k].state = place == MEDAL_NONE ? RS64_MEDAL_OPEN : k < place ? RS64_MEDAL_MET : RS64_MEDAL_LOST;
    }
}

static void judge_targets(const struct asset_medal_info *info, const u32 *now, Rs64Medal *medal) {
    const u32 targets[RS64_MEASURE_COUNT] = {
        [RS64_MEASURE_TIME] = (u32)(info->completion_time * 60.0f),
        [RS64_MEASURE_KILLS] = info->enemies_destroyed,
        [RS64_MEASURE_ACCURACY] = (u8)info->accuracy,
        [RS64_MEASURE_SAVED] = (u8)info->friendlies_saved,
        [RS64_MEASURE_BONUS] = (u8)info->bonus_collected,
    };
    int i;

    medal->state = RS64_MEDAL_MET;
    for (i = 0; i < RS64_MEASURE_COUNT; i++) {
        int met = i == RS64_MEASURE_TIME ? now[i] <= targets[i] : now[i] >= targets[i];
        int can_recover = i != RS64_MEASURE_TIME && i != RS64_MEASURE_SAVED;
        Rs64MedalState state = met ? RS64_MEDAL_MET : can_recover ? RS64_MEDAL_OPEN : RS64_MEDAL_LOST;

        medal->measure[i].target = targets[i];
        medal->measure[i].state = state;
        if (state == RS64_MEDAL_LOST || (state == RS64_MEDAL_OPEN && medal->state == RS64_MEDAL_MET)) {
            medal->state = state;
        }
    }
}

void rs64_medals_judge(int level, const Rs64MedalTable *table, const struct mission_stats *live, Rs64Medals *out) {
    int k;

    __builtin_memset(out, 0, sizeof(*out));
    if (level < 0 || level >= NUM_LEVELS || (level != LEVEL_BEGGARS_CANYON && !table->loaded)) {
        return;
    }
    out->now[RS64_MEASURE_TIME] = live->completion_time;
    out->now[RS64_MEASURE_KILLS] = live->enemies_destroyed;
    out->now[RS64_MEASURE_ACCURACY] = accuracy_of(live);
    out->now[RS64_MEASURE_SAVED] = live->friendlies_saved;
    out->now[RS64_MEASURE_BONUS] = live->bonus_collected;
    if (level == LEVEL_BEGGARS_CANYON) {
        judge_place(live->friendlies_saved, out);
    } else {
        out->rule = RS64_MEDALS_BY_TARGETS;
        for (k = 0; k < RS64_MEDAL_COUNT; k++) {
            judge_targets(&table->level[level][k], out->now, &out->medal[k]);
        }
    }
    for (k = 0; k < RS64_MEDAL_COUNT; k++) {
        if (out->medal[k].state == RS64_MEDAL_MET) {
            out->earned = (u8)(k + 1);
        }
        if (out->medal[k].state != RS64_MEDAL_LOST) {
            out->best_left = (u8)(k + 1);
        }
    }
}
