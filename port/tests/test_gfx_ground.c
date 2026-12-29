#include <math.h>
#include <string.h>

#include <PR/ultratypes.h>

#include "../src/gfx/ground.h"
#include "rs64_test.h"

#define SIDE(n) ((n) + 1)

static float around[7][7];
static float drawn[17 * 17];

static float wild(int x, int z) {
    return (float)((x * 37 + z * 61 + x * z * 13) % 50 - 25);
}

static void fill(int x, int z, float (*height)(int, int)) {
    int i;
    int j;
    for (j = 0; j < 7; j++) {
        for (i = 0; i < 7; i++) {
            around[j][i] = height(x + i + 40, z + j + 40);
        }
    }
}

static void shape(float round, int n, int edge) {
    int edges[4] = {edge, n, n, n};
    rs64_gfx_ground_shape(around, round, n, edges, drawn);
}

static int same(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

TEST(it_goes_through_every_original_point) {
    int i;
    fill(0, 0, wild);
    shape(1, 16, 16);
    for (i = 0; i < 25; i++) {
        float got = drawn[i / 5 * 4 * SIDE(16) + i % 5 * 4];
        checkf(same(got, around[1 + i / 5][1 + i % 5]), "point %d is %f", i, got);
    }
}

TEST(no_rounding_is_straight_between_points) {
    fill(0, 0, wild);
    shape(0, 8, 8);
    check(same(drawn[1], (around[1][1] + around[1][2]) / 2), "halfway along an edge");
    check(same(drawn[SIDE(8) + 1], (around[1][1] + around[1][2] + around[2][1] + around[2][2]) / 4), "the middle of a square");
}

static float ramp(int x, int z) {
    return (float)(x * 3 - z * 2);
}

static float step_up(int x, int z) {
    return x > 42 ? 20.0f : 0.0f;
}

TEST(even_slopes_and_level_ground_stay_as_they_are) {
    int i;
    fill(0, 0, ramp);
    shape(1, 16, 16);
    for (i = 0; i < SIDE(16) * SIDE(16); i++) {
        float want = around[1][1] + (float)(i % SIDE(16)) * 0.75f - (float)(i / SIDE(16)) * 0.5f;
        checkf(same(drawn[i], want), "%d is %f, not %f", i, drawn[i], want);
    }
    fill(0, 0, step_up);
    shape(1, 16, 16);
    for (i = 0; i < SIDE(16); i++) {
        check(drawn[i] >= 0 && drawn[i] <= 20, "it never passes the points");
        check(i > 4 || drawn[i] == 0, "level ground beside a slope stays level");
    }
}

TEST(a_hill_top_is_rounded) {
    fill(0, 0, step_up);
    around[1][2] = 10;
    around[1][3] = 14;
    around[1][4] = 10;
    shape(1, 16, 16);
    check(drawn[7] > 13 && drawn[7] < 14, "it is above the straight line near the top");
}

TEST(tiles_side_by_side_meet) {
    static const int sizes[2] = {16, 8};
    float edge[17];
    int i;
    int k;

    for (k = 0; k < 2; k++) {
        int n = sizes[k];
        fill(0, 0, wild);
        shape(1, n, n);
        for (i = 0; i <= n; i++) {
            edge[i] = drawn[i * SIDE(n) + n];
        }
        fill(4, 0, wild);
        shape(1, n, n);
        for (i = 0; i <= n; i++) {
            check(drawn[i * SIDE(n)] == edge[i], "the same height on both sides");
        }
    }
}

TEST(a_finer_tile_follows_a_coarser_one) {
    float coarse[3];
    int i;

    fill(0, 0, wild);
    shape(1, 2, 2);
    for (i = 0; i < 3; i++) {
        coarse[i] = drawn[i * SIDE(2)];
    }
    shape(1, 16, 2);
    for (i = 0; i < 3; i++) {
        check(drawn[i * 8 * SIDE(16)] == coarse[i], "its points are the same");
    }
    check(same(drawn[3 * SIDE(16)], coarse[0] + (coarse[1] - coarse[0]) * 3 / 8), "and it is straight between them");
}
