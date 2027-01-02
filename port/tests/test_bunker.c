#include <math.h>

#include "../src/gfx/bunker.h"
#include "../src/gfx/rubble.h"

#include "rs64_test.h"

#define SHAPES 3

static const Rs64BunkerShape shapes[SHAPES] = {{{4147, 1152, 2765}, 11}, {{6912, 1152, 4608}, 12}, {{5184, 1152, 10368}, 13}};

static void finished(const float size[3], const float stretch[3], const float fit[3], const Rs64BunkerShape *shape) {
    int k;

    for (k = 0; k < 3; k++) {
        float wanted = size[k] * stretch[k];
        float got = shape->size[k] * stretch[k] * fit[k];

        checkf(fabsf(got / wanted - 1.0f) < 0.001f, "axis %d is %f, the original %f", k, got, wanted);
    }
}

TEST(nothing_is_chosen_before_the_models_are_there) {
    const float size[3] = {4147, 1152, 2765};
    const float even[3] = {1, 1, 1};
    float fit[3];

    check(rs64_bunker_fit(rs64_bunker_kind(size), even, fit) == 0, "no model yet");
    rs64_bunker_shapes(shapes, SHAPES);
}

TEST(the_finished_size_chooses_the_model) {
    const float usual[3] = {4147, 1152, 2765};
    const float wide[3] = {2880, 691, 2304};
    const float even[3] = {0.05f, 0.05f, 0.05f};
    const float doubled[3] = {0.0833f, 0.05f, 0.0833f};
    const float deep[3] = {0.0625f, 0.05f, 0.1875f};
    const float flat[3] = {0.072f, 0.05f, 0.06f};
    u32 kind = rs64_bunker_kind(usual);
    u32 other = rs64_bunker_kind(wide);
    float fit[3];

    check(kind > RS64_RUBBLE_KINDS && kind < 8 && other != kind, "a kind of their own");
    check(rs64_bunker_kind(usual) == kind, "the same size keeps its kind");
    check(rs64_bunker_fit(kind, even, fit) == 11, "the usual one");
    finished(usual, even, fit, &shapes[0]);
    check(rs64_bunker_fit(kind, doubled, fit) == 12, "a wide placement");
    finished(usual, doubled, fit, &shapes[1]);
    check(rs64_bunker_fit(kind, deep, fit) == 13, "a long placement");
    finished(usual, deep, fit, &shapes[2]);
    check(rs64_bunker_fit(other, flat, fit) == 12, "a level's own stretched one in its own placement");
    finished(wide, flat, fit, &shapes[1]);
}

TEST(a_bad_size_gives_nothing) {
    const float nothing[3] = {0, 0, 0};
    const float usual[3] = {4147, 1152, 2765};
    float fit[3];

    check(rs64_bunker_kind(nothing) == 0, "no size, no kind");
    check(rs64_bunker_fit(rs64_bunker_kind(usual), nothing, fit) == 0, "squashed flat");
    check(rs64_bunker_fit(1, usual, fit) == 0, "a wreck is no bunker");
}

TEST(a_dark_level_darkens_the_bunker) {
    check(rs64_bunker_tint(0xFF687076) == 0xFF808080, "the level it was approved in");
    check(rs64_bunker_tint(0xFF34383B) == 0xFF404040, "half the light");
    check(rs64_bunker_tint(0xFFFFFFFF) == 0xFF9A9A9A, "a bright level, up to a limit");
}
