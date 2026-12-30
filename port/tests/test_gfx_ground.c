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

static u32 seed = 1;

static u32 pick(u32 below) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

static Rs64GfxGround any_ground(void) {
    Rs64GfxGround g;
    int i;

    for (i = 0; i < 49; i++) {
        g.around[i / 7][i % 7] = (float)pick(256) - 128.0f;
    }
    g.round = (float)(1 + pick(4)) / 4.0f;
    g.segments = 2 << pick(4);
    for (i = 0; i < 4; i++) {
        int beside = 2 << pick(4);
        g.edge[i] = beside < g.segments ? beside : g.segments;
    }
    return g;
}

static int right_shape(const Rs64GfxGround *g) {
    size_t points = (size_t)(SIDE(g->segments) * SIDE(g->segments));

    rs64_gfx_ground_shape(g->around, g->round, g->segments, g->edge, drawn);
    return memcmp(rs64_gfx_ground_heights(g), drawn, points * sizeof(drawn[0])) == 0;
}

TEST(kept_shapes_are_the_same_as_new_ones) {
    static Rs64GfxGround grounds[6000];
    int bad = 0;
    int round;
    int i;

    for (i = 0; i < 6000; i++) {
        grounds[i] = any_ground();
    }
    for (round = 0; round < 3; round++) {
        for (i = 0; i < 6000; i++) {
            bad += !right_shape(&grounds[i]);
        }
    }
    checkf(bad == 0, "%d of 18000 shapes are wrong", bad);
}

TEST(a_shape_is_worked_out_once) {
    Rs64GfxGround g = any_ground();
    u32 before;

    rs64_gfx_ground_heights(&g);
    before = rs64_gfx_ground_shapes_made();
    check(right_shape(&g) && right_shape(&g), "the kept shape is right");
    check(rs64_gfx_ground_shapes_made() == before, "asking again works nothing out");
}

TEST(any_change_gives_a_new_shape) {
    Rs64GfxGround g = any_ground();
    int i;

    g.segments = 16;
    for (i = 0; i < 4; i++) {
        g.edge[i] = 16;
    }
    rs64_gfx_ground_heights(&g);
    for (i = 0; i < 49; i++) {
        g.around[i / 7][i % 7] += 1.0f;
        checkf(right_shape(&g), "height %d", i);
    }
    for (i = 0; i < 4; i++) {
        g.edge[i] = 4;
        checkf(right_shape(&g), "edge %d", i);
    }
    g.round /= 2.0f;
    check(right_shape(&g), "rounding");
    g.segments = 8;
    check(right_shape(&g), "segments");
}
