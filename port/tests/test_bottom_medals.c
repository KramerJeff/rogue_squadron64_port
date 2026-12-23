#include <stdio.h>
#include <string.h>

void free(void *p);
int access(const char *path, int mode);

#include "menu_overlay/medals_and_rank.h"
#include "mission_overlay/objective_tracking.h"

#include "../src/bottom/art.h"
#include "../src/bottom/medals.h"
#include "../src/os/os_internal.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

#define LEVELS 21
#define ROUNDS 20000

extern struct asset_medal_info *medalInfo;

struct mission_stats missionStats;
s32 gObjectiveCounts[RS64_OBJECTIVE_COUNTS];
enum Level gCurrentLevel;

static Rs64MedalTable table;
static u64 seed;

static u32 next(u32 below) {
    seed = seed * 6364136223846793005ull + 1442695040888963407ull;
    return (u32)(seed >> 33) % below;
}

static u32 near(u32 target, u32 most) {
    u32 v = target + next(3);

    v = v == 0 ? 0 : v - 1;
    return v > most ? most : v;
}

static void fill_table(void) {
    int level, k;

    for (level = 0; level < NUM_LEVELS; level++) {
        for (k = 0; k < RS64_MEDAL_COUNT; k++) {
            struct asset_medal_info *t = &table.level[level][k];
            t->completion_time = (f32)(2 + next(56)) * 0.25f;
            t->enemies_destroyed = (u16)next(120);
            t->accuracy = (u16)next(101);
            t->friendlies_saved = (u16)next(101);
            t->bonus_collected = (u16)next(2);
        }
    }
    table.loaded = 1;
    medalInfo = &table.level[0][0];
}

static void random_stats(int level, struct mission_stats *s) {
    const struct asset_medal_info *t = &table.level[level < NUM_LEVELS ? level : 0][next(RS64_MEDAL_COUNT)];

    s->completion_time = next(4) == 0 ? next(1200) : near((u32)(t->completion_time * 60.0f), 100000);
    s->enemies_destroyed = (u16)(next(4) == 0 ? next(65536) : near(t->enemies_destroyed, 65535));
    s->friendlies_saved = (u8)(next(4) == 0 ? next(256) : near(t->friendlies_saved, 255));
    s->bonus_collected = (u8)next(3);
    s->shots_fired = next(8) == 0 ? 0 : 1 + next(400);
    switch (next(4)) {
        case 0:
            s->shots_landed = next(2000);
            break;
        case 1:
            s->shots_landed = s->shots_fired * (250 + next(12)) / 100;
            break;
        default:
            s->shots_landed = near((s->shots_fired * t->accuracy + 99) / 100, 100000);
            break;
    }
}

static struct mission_stats stats_of(u32 time, u32 kills, u32 accuracy, u32 saved, u32 bonus) {
    struct mission_stats s;

    s.completion_time = time;
    s.shots_fired = 100;
    s.shots_landed = accuracy;
    s.enemies_destroyed = (u16)kills;
    s.friendlies_saved = (u8)saved;
    s.bonus_collected = (u8)bonus;
    return s;
}

static void moseisley_table(void) {
    static const struct asset_medal_info rows[RS64_MEDAL_COUNT] = {
        {5.0f, 27, 5, 45, 0}, {4.0f, 27, 10, 49, 0}, {3.0f, 31, 15, 50, 1}};

    memset(&table, 0, sizeof(table));
    memcpy(table.level[0], rows, sizeof(rows));
    table.loaded = 1;
}

static void states_are(const Rs64Medal *m, Rs64MedalState whole, Rs64MedalState time, Rs64MedalState kills,
                       Rs64MedalState accuracy, Rs64MedalState saved, Rs64MedalState bonus, const char *what) {
    checkf(m->state == whole && m->measure[RS64_MEASURE_TIME].state == time && m->measure[RS64_MEASURE_KILLS].state == kills &&
               m->measure[RS64_MEASURE_ACCURACY].state == accuracy && m->measure[RS64_MEASURE_SAVED].state == saved &&
               m->measure[RS64_MEASURE_BONUS].state == bonus,
           "%s: medal %d, measures %d %d %d %d %d", what, m->state, m->measure[0].state, m->measure[1].state,
           m->measure[2].state, m->measure[3].state, m->measure[4].state);
}

TEST(measures_are_met_open_or_lost) {
    struct mission_stats s = stats_of(192, 29, 12, 47, 0);
    Rs64Medals m;

    moseisley_table();
    rs64_medals_judge(LEVEL_MOSEISLEY, &table, &s, &m);
    check(m.rule == RS64_MEDALS_BY_TARGETS, "a mission goes by targets");
    check(m.now[RS64_MEASURE_TIME] == 192 && m.now[RS64_MEASURE_KILLS] == 29 && m.now[RS64_MEASURE_ACCURACY] == 12 &&
              m.now[RS64_MEASURE_SAVED] == 47 && m.now[RS64_MEASURE_BONUS] == 0,
          "the live values are passed on");
    check(m.medal[2].measure[RS64_MEASURE_TIME].target == 180 && m.medal[2].measure[RS64_MEASURE_KILLS].target == 31 &&
              m.medal[2].measure[RS64_MEASURE_ACCURACY].target == 15 && m.medal[2].measure[RS64_MEASURE_SAVED].target == 50 &&
              m.medal[2].measure[RS64_MEASURE_BONUS].target == 1,
          "gold's targets, the time in seconds");
    states_are(&m.medal[0], RS64_MEDAL_MET, RS64_MEDAL_MET, RS64_MEDAL_MET, RS64_MEDAL_MET, RS64_MEDAL_MET, RS64_MEDAL_MET, "bronze");
    states_are(&m.medal[1], RS64_MEDAL_LOST, RS64_MEDAL_MET, RS64_MEDAL_MET, RS64_MEDAL_MET, RS64_MEDAL_LOST, RS64_MEDAL_MET, "silver");
    states_are(&m.medal[2], RS64_MEDAL_LOST, RS64_MEDAL_LOST, RS64_MEDAL_OPEN, RS64_MEDAL_OPEN, RS64_MEDAL_LOST, RS64_MEDAL_OPEN, "gold");
    check(m.earned == MEDAL_BRONZE && m.best_left == MEDAL_BRONZE, "bronze is earned and the best left");
}

TEST(mission_start_leaves_every_medal_open) {
    struct mission_stats s = stats_of(0, 0, 0, 51, 0);
    Rs64Medals m;

    moseisley_table();
    s.shots_fired = 0;
    rs64_medals_judge(LEVEL_MOSEISLEY, &table, &s, &m);
    check(m.medal[0].state == RS64_MEDAL_OPEN && m.medal[1].state == RS64_MEDAL_OPEN && m.medal[2].state == RS64_MEDAL_OPEN,
          "all three are open");
    check(m.earned == MEDAL_NONE && m.best_left == MEDAL_GOLD, "none is earned and gold is the best left");
}

TEST(time_is_lost_one_second_past_the_target) {
    struct mission_stats s = stats_of(180, 31, 15, 50, 1);
    Rs64Medals m;

    moseisley_table();
    rs64_medals_judge(LEVEL_MOSEISLEY, &table, &s, &m);
    check(m.earned == MEDAL_GOLD && m.best_left == MEDAL_GOLD, "gold at exactly every target");
    s.completion_time = 181;
    rs64_medals_judge(LEVEL_MOSEISLEY, &table, &s, &m);
    check(m.medal[2].state == RS64_MEDAL_LOST && m.earned == MEDAL_SILVER, "gold slips to silver a second later");
    s.completion_time = 301;
    rs64_medals_judge(LEVEL_MOSEISLEY, &table, &s, &m);
    check(m.earned == MEDAL_NONE && m.best_left == MEDAL_NONE, "nothing is left after bronze's time");
}

TEST(race_goes_by_place) {
    struct mission_stats s = stats_of(500, 0, 0, 0, 0);
    Rs64Medals m;
    int place, k;

    moseisley_table();
    for (place = 0; place <= 3; place++) {
        s.friendlies_saved = (u8)place;
        rs64_medals_judge(LEVEL_BEGGARS_CANYON, &table, &s, &m);
        checkf(m.rule == RS64_MEDALS_BY_PLACE && m.place == place && m.earned == place, "place medal %d is the result", place);
        checkf(m.best_left == (place == 0 ? MEDAL_GOLD : place), "place medal %d: best left %d", place, m.best_left);
        check(m.now[RS64_MEASURE_TIME] == 500 && m.now[RS64_MEASURE_SAVED] == 0, "the race shows its time, not friendlies");
        for (k = 0; k < RS64_MEDAL_COUNT; k++) {
            Rs64MedalState want = place == 0 ? RS64_MEDAL_OPEN : k < place ? RS64_MEDAL_MET : RS64_MEDAL_LOST;
            states_are(&m.medal[k], want, RS64_MEDAL_NO_TARGET, RS64_MEDAL_NO_TARGET, RS64_MEDAL_NO_TARGET,
                       RS64_MEDAL_NO_TARGET, RS64_MEDAL_NO_TARGET, "race");
        }
    }
}

TEST(levels_without_targets_have_no_medals) {
    static const int levels[] = {-1, NUM_LEVELS, NUM_LEVELS + 1, 255};
    static const Rs64MedalTable empty;
    struct mission_stats s = stats_of(10, 99, 99, 99, 9);
    Rs64Medals m, none;
    u32 i;

    moseisley_table();
    memset(&none, 0, sizeof(none));
    for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
        memset(&m, 0xFF, sizeof(m));
        rs64_medals_judge(levels[i], &table, &s, &m);
        checkf(m.rule == RS64_MEDALS_NONE && memcmp(&m, &none, sizeof(m)) == 0, "level %d has none", levels[i]);
    }
    memset(&m, 0xFF, sizeof(m));
    rs64_medals_judge(LEVEL_MOSEISLEY, &empty, &s, &m);
    check(memcmp(&m, &none, sizeof(m)) == 0, "an unloaded table has none");
}

TEST(medal_matches_the_game) {
    int seen[4] = {0};
    int wrapped = 0;
    int bad = 0;
    int i, k;

    seed = 0x4D31;
    for (i = 0; i < ROUNDS && bad < 5; i++) {
        struct mission_stats s;
        struct mission_stats before;
        Rs64Medals m;
        int level = (int)next(NUM_LEVELS);
        u8 medal;

        if (i % 200 == 0) {
            fill_table();
        }
        random_stats(level, &s);
        if (level == LEVEL_BEGGARS_CANYON) {
            s.friendlies_saved = (u8)next(4);
        } else if (next(3) == 0) {
            struct game_medal_info *t = getMedalInfo((u8)level, (u8)(1 + next(RS64_MEDAL_COUNT)));
            s = stats_of(t->completion_time, t->enemies_destroyed, t->accuracy, t->friendlies_saved, t->bonus_collected);
            if (next(2) == 0) {
                s.completion_time++;
            }
        }
        before = s;
        rs64_medals_judge(level, &table, &s, &m);
        bad += !check(memcmp(&before, &s, sizeof(s)) == 0, "the stats are only read");
        medal = getMissionMedal((u8)level, &s);
        seen[medal]++;
        bad += !checkf(m.earned == medal, "round %d level %d: medal %d, the game says %d", i, level, m.earned, medal);
        bad += !checkf(m.now[RS64_MEASURE_ACCURACY] == calculateShotAccuracy(&s), "round %d: %u of %u is %u%%, the game says %u%%", i,
                       s.shots_landed, s.shots_fired, m.now[RS64_MEASURE_ACCURACY], calculateShotAccuracy(&s));
        wrapped += s.shots_fired != 0 && s.shots_landed * 100 / s.shots_fired > 255;
        for (k = 0; k < RS64_MEDAL_COUNT && level != LEVEL_BEGGARS_CANYON; k++) {
            struct game_medal_info *t = getMedalInfo((u8)level, (u8)(k + 1));
            u32 targets[RS64_MEASURE_COUNT] = {t->completion_time, t->enemies_destroyed, t->accuracy, t->friendlies_saved,
                                               t->bonus_collected};
            u8 met = compareStatstoMedalInfo(t, &s);
            int j;
            for (j = 0; j < RS64_MEASURE_COUNT; j++) {
                Rs64MedalState want = (met >> j) & 1 ? RS64_MEDAL_MET
                                      : j == RS64_MEASURE_TIME || j == RS64_MEASURE_SAVED ? RS64_MEDAL_LOST
                                                                                         : RS64_MEDAL_OPEN;
                bad += !checkf(m.medal[k].measure[j].target == targets[j] && m.medal[k].measure[j].state == want,
                               "round %d level %d medal %d measure %d: target %u state %d, want %u %d", i, level, k + 1, j,
                               m.medal[k].measure[j].target, m.medal[k].measure[j].state, targets[j], want);
            }
        }
    }
    checkf(seen[0] > 100 && seen[1] > 100 && seen[2] > 100 && seen[3] > 100 && wrapped > 100,
           "the rounds cover no medal, bronze, silver, gold and wrapped accuracy: %d %d %d %d %d", seen[0], seen[1], seen[2],
           seen[3], wrapped);
}

static s32 random_count(void) {
    switch (next(8)) {
        case 0:
            return -(s32)next(300);
        case 1:
            return (s32)next(0x20000000);
        case 2:
            return -(s32)next(0x20000000);
        case 3:
            return (s32)(250 + next(12));
        case 4:
        case 5:
            return (s32)next(110);
        default:
            return (s32)next(6);
    }
}

TEST(saved_matches_every_level_handler) {
    int seen_low[LEVELS] = {0};
    int seen_mid[LEVELS] = {0};
    int bad = 0;
    int i, k;

    seed = 0x4D32;
    for (i = 0; i < ROUNDS && bad < 5; i++) {
        s32 before[RS64_OBJECTIVE_COUNTS];
        struct mission_stats stats;
        struct mission_stats live;
        u8 stored = (u8)next(256);
        f32 elapsed = (f32)next(90000) * 0.01f;

        gCurrentLevel = (enum Level)(i % LEVELS);
        for (k = 0; k < RS64_OBJECTIVE_COUNTS; k++) {
            gObjectiveCounts[k] = random_count();
        }
        random_stats(gCurrentLevel, &missionStats);
        missionStats.friendlies_saved = stored;
        stats = missionStats;
        memcpy(before, gObjectiveCounts, sizeof(before));
        rs64_medals_live(gCurrentLevel, elapsed, &missionStats, gObjectiveCounts, &live);
        bad += !check(memcmp(before, gObjectiveCounts, sizeof(before)) == 0 && memcmp(&stats, &missionStats, sizeof(stats)) == 0,
                      "the counters and stats are only read");
        missionStats.completion_time = elapsed;
        calculateFriendliesSaved();
        bad += !checkf(live.friendlies_saved == missionStats.friendlies_saved, "round %d level %d: saved %d, the game says %d", i,
                       gCurrentLevel, live.friendlies_saved, missionStats.friendlies_saved);
        bad += !check(memcmp(&live, &missionStats, sizeof(live)) == 0, "the live stats are the end-of-mission stats");
        seen_low[gCurrentLevel] += missionStats.friendlies_saved == 0;
        seen_mid[gCurrentLevel] += missionStats.friendlies_saved > 0 && missionStats.friendlies_saved < 255;
    }
    for (k = 0; k < LEVELS; k++) {
        checkf(seen_low[k] > 0 && seen_mid[k] > 0, "level %d is tried clamped and unclamped: %d %d", k, seen_low[k], seen_mid[k]);
    }
}

TEST(saved_reads_each_counter_at_its_edges) {
    static const s32 edges[] = {-256, -255, -1, 0, 1, 2, 3, 6, 7, 18, 19, 20, 37, 38, 39, 50, 51, 52, 59, 60, 92, 93, 99, 100, 101, 255, 256};
    int bad = 0;
    int level, k;
    u32 e;

    for (level = 0; level < LEVELS; level++) {
        gCurrentLevel = (enum Level)level;
        for (k = 0; k < RS64_OBJECTIVE_COUNTS; k++) {
            for (e = 0; e < sizeof(edges) / sizeof(edges[0]) && bad < 5; e++) {
                u8 saved;
                memset(gObjectiveCounts, 0, sizeof(gObjectiveCounts));
                gObjectiveCounts[k] = edges[e];
                missionStats.friendlies_saved = 77;
                saved = rs64_medals_saved(level, gObjectiveCounts, missionStats.friendlies_saved);
                calculateFriendliesSaved();
                bad += !checkf(saved == missionStats.friendlies_saved, "level %d counter 0x%X at %d: saved %d, the game says %d", level,
                               k + 1, edges[e], saved, missionStats.friendlies_saved);
            }
        }
    }
}

static int rom_table(const char *rom) {
    static const struct {
        int level, medal;
        struct asset_medal_info want;
    } known[] = {
        {0, 0, {5.0f, 27, 5, 45, 0}},    {0, 2, {3.0f, 31, 15, 50, 0}},    {1, 1, {5.75f, 25, 30, 8, 0}},
        {3, 1, {12.75f, 30, 15, 92, 0}}, {9, 2, {10.5f, 103, 40, 35, 1}},  {10, 2, {7.0f, 90, 70, 1, 1}},
        {15, 2, {5.5f, 24, 25, 87, 0}},  {18, 2, {3.75f, 29, 60, 0, 0}},
    };
    static const s32 no_counts[RS64_OBJECTIVE_COUNTS];
    char err[256] = "";
    u8 *raw = NULL;
    u32 size = 0;
    u32 i;
    int level, k, j;

    if (access(rom, 4) != 0) {
        printf("SKIP: no ROM at %s\n", rom);
        return 77;
    }
    table.loaded = 1;
    check(rs64_medals_load(&table) == 0 && table.loaded == 0, "no table before the ROM is loaded");
    if (rs64_rom_load(rom, err, sizeof(err)) != 0) {
        fprintf(stderr, "FAIL rom: %s\n", err);
        return 1;
    }
    check(rs64_medals_load(&table) == 1 && table.loaded == 1, "the table loads from the ROM");
    check(rs64_bottom_rom_asset("medal_info", &raw, &size) == 1 && size == sizeof(table.level), "the asset fills the table");
    free(raw);
    for (i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        checkf(memcmp(&table.level[known[i].level][known[i].medal], &known[i].want, sizeof(known[i].want)) == 0,
               "level %d medal %d has the known targets", known[i].level, known[i].medal + 1);
    }
    medalInfo = &table.level[0][0];
    for (level = 0; level < NUM_LEVELS; level++) {
        struct mission_stats start = {0};
        struct mission_stats live;
        Rs64Medals m;

        rs64_medals_live(level, 0.0f, &start, no_counts, &live);
        rs64_medals_judge(level, &table, &live, &m);
        checkf(m.best_left == MEDAL_GOLD && m.medal[0].state == RS64_MEDAL_OPEN && m.medal[1].state == RS64_MEDAL_OPEN,
               "level %d starts with every medal open", level);
        for (k = 0; k < RS64_MEDAL_COUNT && level != LEVEL_BEGGARS_CANYON; k++) {
            struct game_medal_info t = *getMedalInfo((u8)level, (u8)(k + 1));
            struct mission_stats s = stats_of(t.completion_time, t.enemies_destroyed, t.accuracy, t.friendlies_saved, t.bonus_collected);
            for (j = 0; j < 3; j++) {
                s.completion_time = t.completion_time - 1 + (u32)j;
                rs64_medals_judge(level, &table, &s, &m);
                checkf(m.earned == getMissionMedal((u8)level, &s), "level %d medal %d at time %+d: %d, the game says %d", level,
                       k + 1, j - 1, m.earned, getMissionMedal((u8)level, &s));
            }
        }
    }
    return failures != 0;
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "rom") == 0) {
        int result = rom_table(argv[2]);

        if (result != 77) {
            rs64_test_report("rom_table", rs64_checks, failures);
        }
        return result;
    }
    return rs64_test_run();
}
