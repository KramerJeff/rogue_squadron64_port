#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>

#include "rs64_native.h"
#include "../src/land.h"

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

TEST(dark_and_snowy_levels_get_less_grain) {
    static const u8 dark[] = {2, 7, 17};
    static const u8 snow[] = {11, 14, 18};
    int level;

    for (level = 0; level <= 20; level++) {
        float grain = memchr(dark, level, sizeof(dark)) ? 0.5f : memchr(snow, level, sizeof(snow)) ? 0.25f : 1.0f;
        free(land.texels);
        rs64_land_load(level, map, tiles, 4, 3, 64.0f, 1.0f, 10.0f, -4.0f);
        check(rs64_land_map(&land), "there is a map");
        checkf(land.grain == grain, "level %d has grain %f", level, land.grain);
    }
}
