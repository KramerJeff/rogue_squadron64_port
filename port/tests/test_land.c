#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>

#include "rs64_native.h"
#include "../src/land.h"
#include "../src/land_look.h"

#include "rs64_test.h"

#define TILE 30

static u8 tiles[2 * TILE];
static u16 map[4 * 3];
static Rs64LandMap land;

static void ramp(int tile, int from, int across) {
    int i;
    for (i = 0; i < 25; i++) {
        tiles[tile * TILE + 5 + i] = (u8)(s8)(from + i % 5 * across);
    }
}

static const float *texel(float x, float z) {
    int column = (int)lroundf((x - land.x) * 4.0f);
    int row = (int)lroundf((z - land.z) * 4.0f);
    return &land.texels[(row * land.width + column) * 4];
}

static int near(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

static void load(void) {
    free(land.texels);
    memset(&land, 0, sizeof(land));
    rs64_land_load(0, map, tiles, 4, 3, 64.0f, 1.0f, 10.0f, -4.0f);
    check(rs64_land_map(&land), "there is a map");
}

TEST(nothing_before_a_level) {
    check(rs64_land_generation() == 0 && !rs64_land_map(&land), "no map");
}

TEST(flat_ground_has_no_slope) {
    memset(tiles, 7, sizeof(tiles));
    load();
    check(land.width == 33 && land.height == 25, "two texels for each pair of points");
    check(near(texel(14, -1)[0], 0) && near(texel(14, -1)[1], 0) && near(texel(14, -1)[2], 0), "level and no hollow");
    check(land.x == 10 && land.z == -4, "it starts where the level does");
}

TEST(a_ridge_slopes_up_to_its_top) {
    int i;
    ramp(0, 0, -8);
    ramp(1, -32, 8);
    for (i = 0; i < 12; i++) {
        map[i] = i % 2 ? 0xA001 : 0x8000;
    }
    load();
    checkf(near(texel(11, -1)[0], 4) && near(texel(11, -1)[1], 0), "up towards x, for heights grow downwards: %f", texel(11, -1)[0]);
    checkf(near(texel(13, -1)[0], -4), "and down after it: %f", texel(13, -1)[0]);
    check(near(texel(12, -1)[0], 0), "the top is level");
    check(texel(12, -1)[2] < 0 && texel(14, -1)[2] > 0, "a top is no hollow and a valley is one");
}

TEST(a_new_level_is_a_new_map) {
    u32 before = rs64_land_generation();
    load();
    check(rs64_land_generation() != before && land.generation == rs64_land_generation(), "the generation moves");
}

TEST(the_map_says_which_level_it_is) {
    free(land.texels);
    rs64_land_load(7, map, tiles, 4, 3, 64.0f, 1.0f, 10.0f, -4.0f);
    check(rs64_land_map(&land), "there is a map");
    checkf(land.level == 7, "level %d", land.level);
}

static Rs64GfxGround part;

static int tile(float x, float z, float eye_x, float eye_z) {
    return rs64_land_tile(x, z, eye_x, eye_z, &part);
}

TEST(a_tile_comes_with_the_points_around_it) {
    static Rs64LandLook round;

    ramp(0, 0, -8);
    ramp(1, -32, 8);
    load();
    round.round = 0.5f;
    rs64_land_look_override = &round;
    check(tile(12, -2, 12, -2), "it is found");
    check(part.round == 0.5f, "with the level's rounding");
    checkf(near(part.around[1][1], -32) && near(part.around[1][2], -24) && near(part.around[1][0], -24), "%f %f %f",
           part.around[1][0], part.around[1][1], part.around[1][2]);
    check(tile(10, -4, 12, -2) && near(part.around[0][0], 0), "the level's edge repeats");
    check(!tile(11, -2, 12, -2) && !tile(8, -2, 12, -2) && !tile(18, -2, 12, -2), "nothing between tiles or outside");
    round.round = 0;
    check(!tile(12, -2, 12, -2), "nothing without rounding");
    rs64_land_look_override = NULL;
}

TEST(near_tiles_are_finer_and_neighbours_agree) {
    static Rs64LandLook round;
    int here;
    int edge;
    int i;

    round.round = 1;
    rs64_land_look_override = &round;
    check(tile(10, -4, 11, -3) && part.segments == 16, "the nearest");
    check(tile(10, -4, 300, -3) && part.segments == 2, "the farthest");
    for (i = 0; i < 60; i++) {
        float eye = 11.0f + (float)i * 0.7f;
        check(tile(10, -4, eye, -3), "one tile");
        here = part.segments;
        edge = part.edge[1];
        check(tile(12, -4, eye, -3), "and the next");
        check(edge == part.edge[0], "the shared edge is the same");
        check(edge == (here < part.segments ? here : part.segments), "and is the coarser of the two");
    }
    rs64_land_look_override = NULL;
}

static void ridge(void) {
    static const s8 up[5] = {0, -32, -32, -32, 0};
    int i;

    memset(tiles, 0, sizeof(tiles));
    for (i = 0; i < 25; i++) {
        tiles[TILE + 5 + i] = (u8)up[i % 5];
    }
    for (i = 0; i < 12; i++) {
        map[i] = i % 4 == 2;
    }
}

static void shade(const float *towards) {
    free(land.texels);
    rs64_land_load(0, map, tiles, 4, 3, 16.0f, 1.0f, 10.0f, -4.0f);
    check(rs64_land_shade(towards, &land), "there are shades");
}

TEST(a_ridge_shades_the_ground_behind_it) {
    static const float east[3] = {0.7071f, -0.7071f, 0};
    static const float west[3] = {-0.7071f, -0.7071f, 0};
    static const float high[3] = {0, -1, 0};

    ridge();
    shade(east);
    check(land.width == 33 && land.height == 25 && land.x == 10 && land.z == -4, "as large as the other map");
    checkf(texel(13.5f, -1)[0] > 0.5f, "in the shade: %f", texel(13.5f, -1)[0]);
    checkf(texel(11.5f, -1)[0] < 0 && texel(17, -1)[0] < 0 && texel(15, -1)[0] < 0, "beyond it, before it and on top: %f %f %f",
           texel(11.5f, -1)[0], texel(17, -1)[0], texel(15, -1)[0]);
    checkf(fabsf(texel(13, -1)[1] - texel(13.5f, -1)[1] - 0.5f) < 0.01f, "the shade gets lower by the sun's own slope: %f",
           texel(13, -1)[1] - texel(13.5f, -1)[1]);
    checkf(near(texel(13.5f, -1)[1], 1.0f - texel(13.5f, -1)[0]), "its top is a place in the world: %f", texel(13.5f, -1)[1]);
    checkf(near(texel(12, -1)[3], 0.7071f) && texel(14.25f, -1)[3] < 0.3f && texel(15.75f, -1)[3] > 0.9f, "how far it faces the sun: %f %f %f",
           texel(12, -1)[3], texel(14.25f, -1)[3], texel(15.75f, -1)[3]);
    check(texel(12.75f, -1)[2] > texel(13.75f, -1)[2], "softer further away");
    shade(west);
    check(texel(16.5f, -1)[0] > 0.5f && texel(13.5f, -1)[0] < 0, "the other way round");
    shade(high);
    check(texel(13.75f, -1)[0] < 0 && texel(16.25f, -1)[0] < 0, "a sun overhead makes none");
}

TEST(the_trench_run_keeps_its_light) {
    static const float east[3] = {0.7071f, -0.7071f, 0};

    ridge();
    rs64_land_load(17, map, tiles, 4, 3, 16.0f, 1.0f, 10.0f, -4.0f);
    free(land.texels);
    check(!rs64_land_shade(east, &land), "its walls cast nothing");
}

TEST(kile_ii_keeps_some_sun_in_the_shade) {
    static const float east[3] = {0.7071f, -0.7071f, 0};

    ridge();
    shade(east);
    check(land.strength == 1.0f, "other levels are shaded fully");
    free(land.texels);
    rs64_land_load(7, map, tiles, 4, 3, 16.0f, 1.0f, 10.0f, -4.0f);
    check(rs64_land_shade(east, &land), "its canyon still has shade");
    checkf(land.strength > 0.0f && land.strength < 0.6f, "but keeps its orange light: %f", land.strength);
}

TEST(a_slanting_sun_shades_along_its_way) {
    static const float slant[3] = {0.5f, -0.5f, 0.5f};

    ridge();
    map[2] = 0;
    shade(slant);
    checkf(texel(13.75f, 0)[0] > 0.3f, "behind the ridge: %f", texel(13.75f, 0)[0]);
    checkf(texel(13.5f, -3.75f)[0] < 0, "not where the ridge has ended: %f", texel(13.5f, -3.75f)[0]);
}
