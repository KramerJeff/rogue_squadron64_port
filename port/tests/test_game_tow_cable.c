#include "mission_overlay/tow_cable.c"

#include "rs64_test.h"

RS64_ZERO_STUB(sampleTerrainHeightAtWorldXz);

static struct TowCableSegment segments[0x3C];
static Mat4x3 legs[4];

static void lay_cable(int count) {
    int i;

    __builtin_memset(segments, 0, sizeof(segments));
    __builtin_memset(&gTowCableState, 0, sizeof(gTowCableState));
    gTowCableSegments = segments;
    gTowCableState.state = 3;
    gTowCableState.count = count;
    gTowCableState.head = count - 1;
    for (i = 0; i < count; i++) {
        segments[i].active = 1;
        segments[i].pos[0] = -2000.0f * (count - 1 - i);
        segments[i].matrix[2][2] = 1.0f;
    }
    for (i = 0; i < 4; i++) {
        legs[i][0][0] = -4000.0f;
        legs[i][0][1] = 0.0f;
        legs[i][0][2] = 10.0f;
    }
}

TEST(a_segment_near_a_leg_is_pulled_to_it) {
    f32 origin[3] = {0.0f, 0.0f, 0.0f};

    lay_cable(4);
    updateTowCable(origin, legs, 1.0f);
    checkf(segments[1].pos[2] > 0.4f && segments[1].pos[2] < 0.45f, "pulled by %f, want 0.42", segments[1].pos[2]);
}

TEST(a_segment_far_from_every_leg_stays) {
    f32 origin[3] = {0.0f, 0.0f, 0.0f};

    lay_cable(4);
    updateTowCable(origin, legs, 1.0f);
    checkf(segments[0].pos[0] == -6000.0f && segments[0].pos[1] == 0.0f && segments[0].pos[2] == 0.0f,
           "the far segment moved to %f %f %f", segments[0].pos[0], segments[0].pos[1], segments[0].pos[2]);
}
