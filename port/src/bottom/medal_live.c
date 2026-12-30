#include <stdio.h>

#include "game_settings.h"
#include "levels.h"
#include "mission_state.h"
#include "mission_stats.h"

#include "medal_live.h"
#include "medals.h"

#define DEMO_RUNNING 0x20
#define MODE_FAILED 4
#define MODE_EXIT 6
#define ASKS_EXIT 1
#define ASKS_FAILED 4
#define RESULT_FAILED 2
#define RESULT_GAME_OVER 3

extern u32 gMissionMode;
extern u32 gMissionEventRequests;
extern f32 gMissionElapsedTime;
extern s32 gObjectiveCounts[RS64_OBJECTIVE_COUNTS];

static Rs64MedalTable table;

void rs64_medal_live_load(void) {
    if (!rs64_medals_load(&table)) {
        fprintf(stderr, "rs64: no medal targets in the ROM for the bottom screen\n");
    }
}

static int mission_failed(void) {
    int leaving = gMissionMode == MODE_EXIT || (gMissionEventRequests & ASKS_EXIT);
    int result = gMissionState.missionResult;

    return gMissionMode == MODE_FAILED || (gMissionEventRequests & ASKS_FAILED) ||
           (leaving && (result == RESULT_FAILED || result == RESULT_GAME_OVER));
}

int rs64_medal_live_demo(void) {
    return (gGameSettings.unlockAndSettingsFlags[1] & DEMO_RUNNING) != 0;
}

void rs64_medal_live_read(Rs64Medals *out) {
    int level = rs64_medal_live_demo() ? -1 : (int)gCurrentLevel;
    struct mission_stats live;
    int k;

    rs64_medals_live(level, gMissionElapsedTime, &missionStats, gObjectiveCounts, &live);
    rs64_medals_judge(level, &table, &live, out);
    if (out->rule != RS64_MEDALS_BY_TARGETS || !mission_failed()) {
        return;
    }
    out->earned = 0;
    out->best_left = 0;
    for (k = 0; k < RS64_MEDAL_COUNT; k++) {
        out->medal[k].state = RS64_MEDAL_LOST;
    }
}
