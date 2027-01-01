#include "mission_overlay/level_objective_handling/lv_6.c"
#include "mission_overlay/level_objective_handling/lv_f.c"

#include <string.h>

#include "rs64_test.h"

static s32 counts[0x100];
static s32 booleans[0x100];
static u32 ticked;
static int won;

s32 getObjectiveCount(s32 index) {
    return counts[index];
}

s32 getObjectiveBoolean(s32 index) {
    return booleans[index];
}

u32 setObjectiveBoolean(s32 index, u8 value) {
    s32 old = booleans[index];

    booleans[index] = value;
    return old;
}

u32 increaseObjectiveCount(s32 index, s32 amount) {
    counts[index] += amount;
    return counts[index];
}

void activateObjectiveCompleteFlag(s32 objective) {
    ticked |= 1u << objective;
}

void requestMissionComplete(void) {
    won = 1;
}

void requestMissionFailed(void) {
}

void playObjectiveVoiceLine2(u32 line, f32 delay) {
    (void)line;
    (void)delay;
}

s32 getMissionDifficulty(void) {
    return 1;
}

f32 calculateDatItemDistanceToPlayer(const char *name) {
    (void)name;
    return 100.0f;
}

static void start(void) {
    memset(counts, 0, sizeof(counts));
    memset(booleans, 0, sizeof(booleans));
    ticked = 0;
    won = 0;
}

static int is_ticked(int objective) {
    return ticked >> objective & 1;
}

static void construction_yard_building(int site, int flag) {
    counts[0x32]++;
    counts[site]++;
    if (flag != 0) {
        booleans[flag] = 1;
    }
    lv6_checkComplexObjectives(0.0f);
}

TEST(the_at_at_factory_ticks_when_its_whole_site_is_down) {
    static const int flags[3] = { 0x7D, 0x79, 0 };
    int first;

    for (first = 0; first < 3; first++) {
        start();
        construction_yard_building(0x5A, flags[first]);
        checkf(!is_ticked(3), "building %d of the AT-AT site alone ticks the objective", first);
        construction_yard_building(0x5A, flags[(first + 1) % 3]);
        checkf(!is_ticked(3), "two buildings of the AT-AT site tick the objective, from building %d", first);
        construction_yard_building(0x5A, flags[(first + 2) % 3]);
        checkf(is_ticked(3), "the whole AT-AT site ticks the objective, from building %d", first);
        check(!is_ticked(2), "the AT-AT site does not tick the AT-ST factory");
    }
}

TEST(the_at_st_factory_ticks_on_its_own_building) {
    start();
    construction_yard_building(0x5B, 0x28);
    check(is_ticked(2), "the AT-ST factory ticks");
    check(!is_ticked(3), "the AT-ST factory does not tick the AT-AT site");
}

TEST(the_construction_yard_win_ticks_every_objective) {
    start();
    counts[0x62] = 6;
    construction_yard_building(0x5B, 0x28);
    construction_yard_building(0x5A, 0x7D);
    construction_yard_building(0x5A, 0x79);
    check(!won, "three of four buildings do not win");
    construction_yard_building(0x5A, 0);
    check(won, "the fourth building wins");
    checkf(ticked == 0xE, "the win ticks objectives %x, want e", ticked);
}

TEST(the_devastators_tick_while_fighters_are_left) {
    start();
    gLvFMissionEnded = 0;
    gLvFMusicTrack = 2;
    gLvFDevastatorsStoppedPlayed = 1;
    counts[0x78] = 1;
    counts[0x79] = 1;
    counts[0x7A] = 1;
    counts[2] = 2;
    lvf_checkComplexObjectives(0.0f);
    check(ticked == 0, "two Devastators tick nothing");
    counts[2] = 3;
    lvf_checkComplexObjectives(0.0f);
    check(is_ticked(1), "the third Devastator ticks objective 1");
    check(!is_ticked(2) && !won, "the city is not safe while fighters are left");
    counts[0xA] = 0x14;
    lvf_checkComplexObjectives(0.0f);
    check(is_ticked(2) && won, "the last fighter wins");
}
