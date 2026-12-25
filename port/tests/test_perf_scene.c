#include "rs64_test.h"

#include "../src/perf_scene.h"

unsigned char gMenuOverlayActive;
unsigned char gCinematicActive;
unsigned int gMissionFlags;
unsigned int gMissionMode;
int gCurrentLevel;

static int panel;
static int flying;

int rs64_panel_open(void) {
    return panel;
}

int rs64_frame_rate_in_flight(void) {
    return flying;
}

static int activity(void) {
    Rs64PerfScene s;

    rs64_perf_scene_read(&s);
    return s.activity;
}

static void start(void) {
    gMenuOverlayActive = 0;
    gCinematicActive = 0;
    gMissionFlags = 0;
    gMissionMode = 0;
    gCurrentLevel = 3;
    panel = 0;
    flying = 1;
}

TEST(flying_on_a_level) {
    Rs64PerfScene s;

    start();
    rs64_perf_scene_read(&s);
    check(s.level == 3 && s.activity == RS64_ACTIVITY_FLYING, "flying on level 3");
}

TEST(both_pause_screens_are_paused) {
    start();
    panel = 1;
    check(activity() == RS64_ACTIVITY_PAUSED, "the settings panel stops the game");
    start();
    flying = 0;
    gMissionMode = 5;
    gMissionFlags = 0x101;
    check(activity() == RS64_ACTIVITY_PAUSED, "the game's own pause menu, though it raises the cutscene flag");
}

TEST(cutscenes) {
    start();
    flying = 0;
    gMissionFlags = 0x100;
    check(activity() == RS64_ACTIVITY_CUTSCENE, "a cutscene in the middle of a mission");
    start();
    flying = 0;
    gCinematicActive = 1;
    check(activity() == RS64_ACTIVITY_CUTSCENE, "a cutscene before a mission");
}

TEST(menus_have_no_level) {
    Rs64PerfScene s;

    start();
    flying = 0;
    gMenuOverlayActive = 1;
    gMissionMode = 5;
    rs64_perf_scene_read(&s);
    check(s.activity == RS64_ACTIVITY_MENU && s.level == -1, "the menu, whatever the last mission left behind");
}

TEST(anything_else_is_other) {
    start();
    flying = 0;
    check(activity() == RS64_ACTIVITY_OTHER, "loading, respawning and demos");
}
