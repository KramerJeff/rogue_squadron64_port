#include <math.h>
#include <stdio.h>
#include <string.h>

#include "levels.h"

#include "../src/draw_distance.h"
#include "../src/settings.h"

#include "fixtures.h"
#include "rs64_test.h"

#define PI 3.14159265f
#define FLIGHT_FOV 65.0f
#define LOW_CAMERA 24.0f
#define HIGH_CAMERA 16.0f
#define CUTSCENE_FLAG 4u
#define HUD_HIDDEN_FLAG 0x100u

enum Level gCurrentLevel;
unsigned char gCinematicActive;
unsigned int gMissionFlags;

static const float shapes[] = {1.0f, 4.0f / 3.0f, 5.0f / 3.0f};

static void flight(int step) {
    gCurrentLevel = LEVEL_MOSEISLEY;
    gCinematicActive = 0;
    gMissionFlags = 0;
    rs64_settings_set(RS64_SET_DRAW_DISTANCE, step);
}

static float n64_far_plane(float d) {
    return 1.5f * d + 2.0f;
}

static float far_plane(float d, float wide) {
    rs64_draw_ratio(d, 1.0f, FLIGHT_FOV, wide);
    return rs64_long_far(n64_far_plane(d));
}

static float farthest_corner(float d, float scale, float wide) {
    float half = (FLIGHT_FOV + 4.0f) / 2.0f * PI / 180.0f;
    float ray[3] = {4.0f * scale, 3.0f, 3.0f / tanf(half)};
    float edge = d * scale / cosf(half) / sqrtf(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
    float most = 0.0f;
    float pitch;
    float yaw;
    int side;

    for (pitch = -PI / 2.0f; pitch <= PI / 2.0f; pitch += 0.02f) {
        for (yaw = 0.0f; yaw < PI; yaw += 0.02f) {
            for (side = -1; side <= 1; side += 2) {
                float x = side * ray[0] * wide * edge;
                float z = ray[1] * edge * sinf(pitch) + ray[2] * edge * cosf(pitch);
                float along_x = fabsf(x * cosf(yaw) + z * sinf(yaw));

                most = fmaxf(most, along_x);
            }
        }
    }
    return most;
}

TEST(each_step_sets_the_far_plane) {
    flight(RS64_DIST_N64);
    check(far_plane(LOW_CAMERA, 1.0f) == 38.0f && far_plane(HIGH_CAMERA, 1.0f) == 26.0f, "n64: 38 low, 26 high");
    flight(RS64_DIST_FAR);
    check(rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, 1.0f) == 1.5f, "far is 1.5 times");
    check(far_plane(LOW_CAMERA, 1.0f) == 56.0f && far_plane(HIGH_CAMERA, 1.0f) == 38.0f, "far: 56 low, 38 high");
    flight(RS64_DIST_MAX);
    check(rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, 1.0f) == 2.0f, "max is 2 times");
    check(far_plane(LOW_CAMERA, 1.0f) == 74.0f && far_plane(HIGH_CAMERA, 1.0f) == 50.0f, "max: 74 low, 50 high");
}

TEST(max_is_shorter_on_a_wide_picture) {
    int i;

    flight(RS64_DIST_MAX);
    checkf(near(rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, shapes[1]), 1.9f, 0.05f), "16:9 gives %f",
           rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, shapes[1]));
    checkf(near(rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, shapes[2]), 1.7f, 0.05f), "20:9 gives %f",
           rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, shapes[2]));
    flight(RS64_DIST_FAR);
    for (i = 0; i < 3; i++) {
        check(rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, shapes[i]) == 1.5f, "far always fits");
    }
}

TEST(ground_never_reaches_past_62_cells) {
    static const float distances[] = {HIGH_CAMERA, 20.0f, LOW_CAMERA, 30.0f, 50.0f};
    static const float scales[] = {1.0f, 1.3176471f};
    int i;
    int j;
    int k;

    flight(RS64_DIST_MAX);
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 3; k++) {
                float ratio = rs64_draw_ratio(distances[i], scales[j], FLIGHT_FOV, shapes[k]);
                float reach = farthest_corner(distances[i], scales[j], shapes[k]) * ratio;

                checkf(ratio >= 1.0f && ratio <= 2.0f, "distance %.0f: ratio %f", distances[i], ratio);
                checkf(ratio == 1.0f || reach < 62.01f, "distance %.0f at %.2f: ground reaches %f cells", distances[i],
                       shapes[k], reach);
                checkf(ratio == 1.0f || ratio == 2.0f || reach > 61.9f, "distance %.0f at %.2f: ground stops at %f cells",
                       distances[i], shapes[k], reach);
            }
        }
    }
}

static void stays_n64(const char *what) {
    float d;

    for (d = 10.0f; d < 30.0f; d += 0.137f) {
        float n64 = 2.0f * ((d - d * 0.25f) + 1.0f);
        float got;

        checkf(rs64_draw_ratio(d, 1.0f, FLIGHT_FOV, shapes[2]) == 1.0f, "%s: the ratio is exactly 1", what);
        got = rs64_long_far(n64);
        checkf(memcmp(&got, &n64, sizeof(got)) == 0, "%s: far plane %f becomes %f", what, n64, got);
        got = rs64_n64_far(n64);
        checkf(memcmp(&got, &n64, sizeof(got)) == 0, "%s: the game sees %f as %f", what, n64, got);
    }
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
        check(rs64_draw_ratio(LOW_CAMERA, 1.0f, FLIGHT_FOV, 1.0f) > 1.0f, "a hidden HUD is not a cutscene");
    }
}

TEST(the_game_gets_the_n64_far_plane_back) {
    float d;
    int step;

    for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
        flight(step);
        for (d = HIGH_CAMERA; d <= LOW_CAMERA; d += 0.137f) {
            float n64 = n64_far_plane(d);
            float drawn = far_plane(d, shapes[2]);

            check(drawn > n64, "the drawn far plane is longer");
            checkf(rs64_n64_far(drawn) == n64, "%f comes back as %f, not %f", drawn, rs64_n64_far(drawn), n64);
        }
        check(rs64_n64_far(93.75f) == 93.75f, "another camera's far plane is left alone");
        check(rs64_n64_far(26.0f) == 26.0f, "an n64 far plane is left alone");
    }
}
