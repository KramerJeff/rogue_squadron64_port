#include <stdlib.h>
#include <string.h>

#include "game_settings.h"
#include "levels.h"
#include "mission_state.h"
#include "mission_stats.h"

#include "../src/bottom/medal_live.h"
#include "../src/bottom/medals.h"

#include "rs64_test.h"

struct GameSettings gGameSettings;
struct MissionState gMissionState;
struct mission_stats missionStats;
enum Level gCurrentLevel;
u32 gMissionMode;
u32 gMissionEventRequests;
f32 gMissionElapsedTime;
s32 gObjectiveCounts[RS64_OBJECTIVE_COUNTS];

static u32 asset_size;

int rs64_bottom_rom_asset(const char *path, u8 **data, u32 *size) {
    static const u8 rows[3][12] = {
        {0x40, 0xA0, 0, 0, 0, 27, 0, 5, 0, 45, 0, 0},
        {0x40, 0x80, 0, 0, 0, 27, 0, 10, 0, 49, 0, 0},
        {0x40, 0x40, 0, 0, 0, 31, 0, 15, 0, 50, 0, 0},
    };
    u32 i;

    *data = NULL;
    *size = asset_size;
    if (asset_size == 0 || strcmp(path, "medal_info") != 0) {
        return 0;
    }
    *data = malloc(asset_size);
    for (i = 0; i < asset_size; i++) {
        (*data)[i] = rows[i / 12 % 3][i % 12];
    }
    return 1;
}

static Rs64Medals read_now(void) {
    Rs64Medals m;

    memset(&m, 0xCD, sizeof(m));
    rs64_medal_live_read(&m);
    return m;
}

static void setup(void) {
    asset_size = 684;
    rs64_medal_live_load();
    memset(&gGameSettings, 0, sizeof(gGameSettings));
    memset(&gMissionState, 0, sizeof(gMissionState));
    memset(&missionStats, 0, sizeof(missionStats));
    memset(gObjectiveCounts, 0, sizeof(gObjectiveCounts));
    gCurrentLevel = LEVEL_MOSEISLEY;
    gMissionMode = 0;
    gMissionEventRequests = 0;
    gMissionElapsedTime = 10.5f;
}

static int all_are(const Rs64Medals *m, Rs64MedalState state) {
    return m->medal[0].state == state && m->medal[1].state == state && m->medal[2].state == state;
}

TEST(reads_the_mission_as_it_is) {
    Rs64Medals m;

    setup();
    missionStats.enemies_destroyed = 28;
    missionStats.shots_fired = 100;
    missionStats.shots_landed = 12;
    gObjectiveCounts[1] = 3;
    m = read_now();
    check(m.rule == RS64_MEDALS_BY_TARGETS, "level 0 goes by targets");
    check(m.now[RS64_MEASURE_TIME] == 10 && m.now[RS64_MEASURE_KILLS] == 28 && m.now[RS64_MEASURE_ACCURACY] == 12 &&
              m.now[RS64_MEASURE_SAVED] == 48,
          "the clock, kills, accuracy and saved");
    check(m.medal[0].state == RS64_MEDAL_MET && m.medal[1].state == RS64_MEDAL_LOST && m.medal[2].state == RS64_MEDAL_LOST,
          "bronze met, the others lost with three friendlies gone");
    check(missionStats.friendlies_saved == 0 && missionStats.completion_time == 0, "the game's own numbers are untouched");
}

TEST(no_page_in_demos_and_on_levels_without_medals) {
    setup();
    gGameSettings.unlockAndSettingsFlags[1] = 0x20;
    check(read_now().rule == RS64_MEDALS_NONE, "a demo has none");
    setup();
    gCurrentLevel = 19;
    check(read_now().rule == RS64_MEDALS_NONE, "level 19");
    gCurrentLevel = LEVEL_ATST;
    check(read_now().rule == RS64_MEDALS_NONE, "level 20");
    gCurrentLevel = LEVEL_BEGGARS_CANYON;
    check(read_now().rule == RS64_MEDALS_BY_PLACE, "level 16 goes by place");
    gCurrentLevel = LEVEL_HOTH;
    check(read_now().rule == RS64_MEDALS_BY_TARGETS, "level 18 has targets");
}

TEST(a_table_that_does_not_load_gives_no_page) {
    setup();
    asset_size = 683;
    rs64_medal_live_load();
    check(read_now().rule == RS64_MEDALS_NONE, "a short table");
    asset_size = 0;
    rs64_medal_live_load();
    check(read_now().rule == RS64_MEDALS_NONE, "no table");
}

static void failed(const char *what) {
    Rs64Medals m;

    missionStats.enemies_destroyed = 40;
    missionStats.shots_fired = missionStats.shots_landed = 10;
    m = read_now();
    checkf(all_are(&m, RS64_MEDAL_LOST), "%s: every medal is lost", what);
    checkf(m.earned == 0 && m.best_left == 0, "%s: none is left", what);
    checkf(m.medal[0].measure[RS64_MEASURE_KILLS].state == RS64_MEDAL_MET, "%s: the numbers stay as they are", what);
}

TEST(a_failed_mission_loses_every_medal) {
    setup();
    gMissionEventRequests = 4;
    failed("asked to fail");
    gMissionMode = 7;
    failed("asked to fail in a cutscene");
    setup();
    gMissionMode = 4;
    failed("the failed mode");
    setup();
    gMissionState.missionResult = 2;
    gMissionEventRequests = 1;
    failed("asked to leave, failed");
    gMissionEventRequests = 0;
    gMissionMode = 6;
    failed("fading out, failed");
    gMissionState.missionResult = 3;
    failed("fading out, no lives left");
}

TEST(other_ends_lose_nothing) {
    static const u8 results[3] = {0, 1, 4};
    Rs64Medals m;
    int i;

    for (i = 0; i < 3; i++) {
        setup();
        gMissionMode = 6;
        gMissionState.missionResult = results[i];
        m = read_now();
        checkf(all_are(&m, RS64_MEDAL_OPEN), "result %d", results[i]);
    }
}

TEST(the_result_of_the_last_try_does_not_count) {
    Rs64Medals m;

    setup();
    gMissionState.missionResult = 2;
    m = read_now();
    check(all_are(&m, RS64_MEDAL_OPEN), "a retry after a failed mission starts with every medal open");
    gMissionMode = 1;
    m = read_now();
    check(all_are(&m, RS64_MEDAL_OPEN), "and a respawn in it too");
}

TEST(a_failed_race_shows_nothing_lost) {
    Rs64Medals m;

    setup();
    gCurrentLevel = LEVEL_BEGGARS_CANYON;
    gMissionMode = 4;
    m = read_now();
    check(m.rule == RS64_MEDALS_BY_PLACE && all_are(&m, RS64_MEDAL_OPEN), "level 16 has no lost medal");
}
