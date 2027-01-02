#include <stdio.h>
#include <string.h>

#include "levels.h"

#include "../src/draw_distance.h"
#include "../src/settings.h"

#include "fixtures.h"
#include "rs64_test.h"

#define LOW_CAMERA 24.0f
#define HIGH_CAMERA 16.0f
#define REACH_4_3 29.1f
#define REACH_16_9 33.0f
#define REACH_20_9 37.3f
#define CUTSCENE_FLAG 4u
#define HUD_HIDDEN_FLAG 0x100u
#define N64_CELLS 2048
#define LONG_CELLS 5120

enum Level gCurrentLevel;
unsigned char gCinematicActive;
unsigned int gMissionFlags;

static void flight(int step) {
    gCurrentLevel = LEVEL_MOSEISLEY;
    gCinematicActive = 0;
    gMissionFlags = 0;
    rs64_settings_set(RS64_SET_DRAW_DISTANCE, step);
    rs64_mission_cells(N64_CELLS);
}

static float n64_far_plane(float d) {
    return 1.5f * d + 2.0f;
}

static float far_plane(float d, float reach) {
    rs64_draw_ratio(reach);
    return rs64_long_far(n64_far_plane(d));
}

TEST(each_step_sets_the_far_plane) {
    flight(RS64_DIST_N64);
    check(far_plane(LOW_CAMERA, REACH_4_3) == 38.0f && far_plane(HIGH_CAMERA, REACH_4_3) == 26.0f, "n64: 38 low, 26 high");
    flight(RS64_DIST_FAR);
    check(rs64_draw_ratio(REACH_4_3) == 1.5f, "far is 1.5 times");
    check(far_plane(LOW_CAMERA, REACH_4_3) == 56.0f && far_plane(HIGH_CAMERA, REACH_4_3) == 38.0f, "far: 56 low, 38 high");
    flight(RS64_DIST_MAX);
    check(rs64_draw_ratio(REACH_4_3) == 2.0f, "max is 2 times");
    check(far_plane(LOW_CAMERA, REACH_4_3) == 74.0f && far_plane(HIGH_CAMERA, REACH_4_3) == 50.0f, "max: 74 low, 50 high");
}

TEST(max_is_shorter_on_a_wide_picture) {
    flight(RS64_DIST_MAX);
    checkf(near(rs64_draw_ratio(REACH_16_9), 1.9f, 0.05f), "16:9 gives %f", rs64_draw_ratio(REACH_16_9));
    checkf(near(rs64_draw_ratio(REACH_20_9), 1.7f, 0.05f), "20:9 gives %f", rs64_draw_ratio(REACH_20_9));
    flight(RS64_DIST_FAR);
    check(rs64_draw_ratio(REACH_16_9) == 1.5f && rs64_draw_ratio(REACH_20_9) == 1.5f, "far always fits");
}

TEST(ground_never_reaches_past_the_cell_limit) {
    float reach;

    flight(RS64_DIST_MAX);
    for (reach = 1.0f; reach < 100.0f; reach += 0.37f) {
        float got = rs64_draw_ratio(reach);

        checkf(got >= 1.0f && got <= 2.0f, "reach %f: ratio %f", reach, got);
        checkf(got == 1.0f || got * reach < RS64_GROUND_REACH_CELLS + 0.001f, "reach %f: ground ends at %f", reach, got * reach);
        checkf(got == 1.0f || got == 2.0f || got * reach > RS64_GROUND_REACH_CELLS - 0.001f, "reach %f: ground stops short at %f",
               reach, got * reach);
    }
}

TEST(level_10_has_no_ground_to_limit_it) {
    flight(RS64_DIST_MAX);
    gCurrentLevel = LEVEL_TALORAAN;
    check(rs64_draw_ratio(REACH_20_9) == 2.0f && rs64_draw_ratio(100.0f) == 2.0f, "level 10 gets the whole of max");
}

static void stays_n64(const char *what) {
    float d;

    for (d = 10.0f; d < 30.0f; d += 0.137f) {
        float n64 = 2.0f * ((d - d * 0.25f) + 1.0f);
        float got;

        checkf(rs64_draw_ratio(REACH_20_9) == 1.0f, "%s: the ratio is exactly 1", what);
        got = rs64_long_far(n64);
        checkf(memcmp(&got, &n64, sizeof(got)) == 0, "%s: far plane %f becomes %f", what, n64, got);
        got = rs64_n64_far(n64);
        checkf(memcmp(&got, &n64, sizeof(got)) == 0, "%s: the game sees %f as %f", what, n64, got);
    }
}

TEST(a_new_level_starts_at_the_n64_distance) {
    flight(RS64_DIST_MAX);
    rs64_draw_ratio(REACH_4_3);
    check(rs64_long_view(), "max is a long view");
    rs64_mission_cells(N64_CELLS);
    check(!rs64_long_view(), "not before the new level's first ground");
}

TEST(the_n64_step_changes_nothing) {
    flight(RS64_DIST_N64);
    stays_n64("n64");
}

TEST(level_2_and_cutscenes_stay_as_on_the_n64) {
    int step;

    for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
        flight(step);
        gCurrentLevel = LEVEL_NONNAH;
        stays_n64("level 2");
        flight(step);
        gCinematicActive = 1;
        stays_n64("a level cutscene");
        flight(step);
        gMissionFlags = CUTSCENE_FLAG;
        stays_n64("a cutscene in a mission");
        flight(step);
        gMissionFlags = HUD_HIDDEN_FLAG;
        check(rs64_draw_ratio(REACH_4_3) > 1.0f, "a hidden HUD is not a cutscene");
    }
}

TEST(the_game_gets_the_n64_far_plane_back) {
    float d;
    int step;

    for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
        flight(step);
        for (d = HIGH_CAMERA; d <= LOW_CAMERA; d += 0.137f) {
            float n64 = n64_far_plane(d);
            float drawn = far_plane(d, REACH_20_9);

            check(drawn > n64, "the drawn far plane is longer");
            checkf(rs64_n64_far(drawn) == n64, "%f comes back as %f, not %f", drawn, rs64_n64_far(drawn), n64);
        }
        check(rs64_n64_far(93.75f) == 93.75f, "another camera's far plane is left alone");
        check(rs64_n64_far(26.0f) == 26.0f, "an n64 far plane is left alone");
    }
}

TEST(every_level_has_room_for_the_longest_distance) {
    int step;

    for (step = RS64_DIST_N64; step <= RS64_DIST_MAX; step++) {
        flight(step);
        checkf(rs64_mission_cells(N64_CELLS) == LONG_CELLS, "step %d: %d cells", step, rs64_mission_cells(N64_CELLS));
    }
}

TEST(a_level_loaded_at_any_distance_changes_at_once) {
    static const float ratios[] = {1.0f, 1.5f, 2.0f};
    int from;
    int to;

    for (from = RS64_DIST_N64; from <= RS64_DIST_MAX; from++) {
        for (to = RS64_DIST_N64; to <= RS64_DIST_MAX; to++) {
            flight(from);
            rs64_settings_set(RS64_SET_DRAW_DISTANCE, to);
            checkf(rs64_draw_ratio(REACH_4_3) == ratios[to], "step %d to %d: ratio %f", from, to, rs64_draw_ratio(REACH_4_3));
        }
    }
}

TEST(the_game_can_ask_if_the_view_is_long) {
    flight(RS64_DIST_N64);
    rs64_draw_ratio(REACH_4_3);
    check(!rs64_long_view(), "not at n64");
    flight(RS64_DIST_FAR);
    rs64_draw_ratio(REACH_4_3);
    check(rs64_long_view(), "at far");
    gCinematicActive = 1;
    rs64_draw_ratio(REACH_4_3);
    check(!rs64_long_view(), "not in a cutscene");
}
