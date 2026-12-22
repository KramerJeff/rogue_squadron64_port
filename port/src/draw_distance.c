#include <math.h>

#include "levels.h"

#include "draw_distance.h"
#include "settings.h"

#define GROUND_REACH_CELLS 62.0f
#define N64_FAR_MARGIN 2.0f
#define RADIANS (3.14159265f / 180.0f)
#define MISSION_CUTSCENE 0x4u

extern unsigned char gCinematicActive;
extern unsigned int gMissionFlags;

static float ratio = 1.0f;
static float n64_plane;
static float long_plane;

static float step_ratio(void) {
    if (gCurrentLevel == LEVEL_NONNAH || gCinematicActive || (gMissionFlags & MISSION_CUTSCENE)) {
        return 1.0f;
    }
    switch (rs64_settings_get(RS64_SET_DRAW_DISTANCE)) {
        case RS64_DIST_FAR:
            return 1.5f;
        case RS64_DIST_MAX:
            return 2.0f;
        default:
            return 1.0f;
    }
}

static float farthest_ground(float d, float scale, float fov, float wide) {
    float half_view = (fov + 4.0f) * 0.5f * RADIANS;
    float across = 4.0f * scale;
    float up = 3.0f;
    float ahead = 3.0f / tanf(half_view);
    float edge = d * scale / cosf(half_view);
    float still = up * up + ahead * ahead;

    return edge * sqrtf((across * across * wide * wide + still) / (across * across + still));
}

float rs64_draw_ratio(float d, float scale, float fov, float wide) {
    float limit;

    ratio = step_ratio();
    if (ratio > 1.0f) {
        limit = GROUND_REACH_CELLS / farthest_ground(d, scale, fov, wide);
        ratio = fmaxf(1.0f, fminf(ratio, limit));
    }
    return ratio;
}

float rs64_long_far(float n64_far) {
    n64_plane = n64_far;
    long_plane = ratio > 1.0f ? N64_FAR_MARGIN + (n64_far - N64_FAR_MARGIN) * ratio : n64_far;
    return long_plane;
}

float rs64_n64_far(float far_plane) {
    return far_plane == long_plane ? n64_plane : far_plane;
}
