#include "levels.h"

#include "draw_distance.h"
#include "settings.h"

#define N64_FAR_MARGIN 2.0f
#define MISSION_CUTSCENE 0x4u
#define LONG_CELLS 5120

extern unsigned char gCinematicActive;
extern unsigned int gMissionFlags;

static float ratio = 1.0f;
static float n64_plane;
static float long_plane;
static int cells;

static float step_ratio(void) {
    if (gCurrentLevel == LEVEL_NONNAH || gCinematicActive || (gMissionFlags & MISSION_CUTSCENE)) {
        return 1.0f;
    }
    if (cells < LONG_CELLS && gCurrentLevel != LEVEL_TALORAAN) {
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

int rs64_mission_cells(int n64_cells) {
    ratio = 1.0f;
    cells = rs64_settings_get(RS64_SET_DRAW_DISTANCE) == RS64_DIST_N64 ? n64_cells : LONG_CELLS;
    return cells;
}

float rs64_draw_ratio(float ground_reach) {
    ratio = step_ratio();
    if (gCurrentLevel != LEVEL_TALORAAN && ratio * ground_reach > RS64_GROUND_REACH_CELLS) {
        ratio = RS64_GROUND_REACH_CELLS / ground_reach;
        if (ratio < 1.0f) {
            ratio = 1.0f;
        }
    }
    return ratio;
}

int rs64_long_view(void) {
    return ratio > 1.0f;
}

float rs64_long_far(float n64_far) {
    n64_plane = n64_far;
    long_plane = ratio > 1.0f ? N64_FAR_MARGIN + (n64_far - N64_FAR_MARGIN) * ratio : n64_far;
    return long_plane;
}

float rs64_n64_far(float far_plane) {
    return far_plane == long_plane ? n64_plane : far_plane;
}

static int within(int v, int count) {
    return v < 0 ? 0 : v < count ? v : count - 1;
}

int rs64_shore_tile(int x, int z, int width, int height) {
    if (ratio > 1.0f) {
        x = within(x, width);
        z = within(z, height);
    }
    return x + z * width;
}
