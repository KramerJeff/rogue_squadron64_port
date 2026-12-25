#include <math.h>
#include <string.h>

#include <PR/ultratypes.h>

#include "rs64_native.h"
#include "../src/water.h"

#include "rs64_test.h"

typedef struct {
    u8 pad[5];
    u8 heights[25];
} Tile;

static Tile tiles[2][4];
static float at_level = 10.0f;

static float wave(int col, int row, float amplitude, float px, float pz) {
    return sinf(px + col * 0.7853982f) * sinf(pz + row * 0.7853982f) * amplitude;
}

static int waves(int slot, float px, float pz) {
    int t;
    int i;
    for (t = 0; t < 4; t++) {
        for (i = 0; i < 25; i++) {
            tiles[slot][t].heights[i] =
                (u8)(int)(at_level + wave((t & 1) * 4 + i % 5, (t >> 1) * 4 + i / 5, 6.0f, px, pz));
        }
    }
    return rs64_water_waves(slot, tiles[slot][0].heights, (int)at_level, 6.0f, px, pz, 1.0f / 30.0f);
}

static void start(int mode) {
    rs64_water_reset();
    rs64_water_set(mode, RS64_SHINE_MEDIUM);
}

TEST(n64_changes_nothing) {
    s16 out[25];
    start(RS64_WATER_N64);
    check(waves(0, 0.3f, 0.7f) == 0, "the game keeps its own waves");
    check(rs64_water_tile_heights((const s8 *)tiles[0][1].heights, out) == 0, "no smooth heights");
    check(rs64_water_height((const s8 *)tiles[0][1].heights, 24) == (s8)tiles[0][1].heights[24] * 16, "far tiles keep whole heights");
    check(rs64_water_mark(3) == 0, "nothing goes in the display list");
}

TEST(smooth_heights_are_sixteenths_of_the_wave) {
    s16 out[25];
    int t;
    int i;
    start(RS64_WATER_SMOOTH);
    check(waves(1, 0.3f, 0.7f) == 1, "the port's waves are used");
    for (t = 0; t < 4; t++) {
        check(rs64_water_tile_heights((const s8 *)tiles[1][t].heights, out) == 1, "every water tile is known");
        for (i = 0; i < 25; i++) {
            float want = 16.0f * (at_level - 0.5f + wave((t & 1) * 4 + i % 5, (t >> 1) * 4 + i / 5, 6.0f, 0.3f, 0.7f));
            checkf(fabsf(out[i] - want) <= 0.51f, "tile %d point %d is %d, want %.2f", t, i, out[i], want);
            check(rs64_water_height((const s8 *)tiles[1][t].heights, i) == out[i], "a far tile has the near tile's height");
        }
    }
}

TEST(smooth_tiles_meet) {
    s16 a[25];
    s16 b[25];
    int i;
    int right[4] = {1, 0, 3, 2};
    int below[4] = {2, 3, 0, 1};
    int t;
    start(RS64_WATER_SMOOTH);
    waves(0, 1234.5f, 77.7f);
    for (t = 0; t < 4; t++) {
        rs64_water_tile_heights((const s8 *)tiles[0][t].heights, a);
        rs64_water_tile_heights((const s8 *)tiles[0][right[t]].heights, b);
        for (i = 0; i < 5; i++) {
            checkf(a[i * 5 + 4] == b[i * 5], "tile %d row %d meets the next: %d and %d", t, i, a[i * 5 + 4], b[i * 5]);
        }
        rs64_water_tile_heights((const s8 *)tiles[0][below[t]].heights, b);
        for (i = 0; i < 5; i++) {
            checkf(a[20 + i] == b[i], "tile %d column %d meets the next: %d and %d", t, i, a[20 + i], b[i]);
        }
    }
}

TEST(a_shore_tile_keeps_land_and_takes_smooth_waves) {
    static u8 blend[3 * 25];
    s8 land[25];
    s16 wave_heights[25];
    s16 out[25];
    int i;
    start(RS64_WATER_SMOOTH);
    waves(0, 0.3f, 0.7f);
    for (i = 0; i < 25; i++) {
        land[i] = (s8)(i - 5);
        blend[50 + i] = land[i] < 10 ? (u8)land[i] : tiles[0][3].heights[i];
    }
    rs64_water_shore(2, blend + 50, land, 3);
    rs64_water_tile_heights((const s8 *)tiles[0][3].heights, wave_heights);
    check(rs64_water_tile_heights((const s8 *)blend + 50, out) == 1, "the shore tile is known");
    for (i = 0; i < 25; i++) {
        checkf(out[i] == (land[i] < 10 ? land[i] * 16 : wave_heights[i]), "point %d is %d", i, out[i]);
    }
    check(rs64_water_tile_heights(land, out) == 0, "a land tile is not water");
    check(rs64_water_height(land, 7) == land[7] * 16, "land keeps its whole heights");
}

TEST(normals_follow_the_exact_wave) {
    static float normals[30][3];
    u16 blocks[5] = {25, 20, 15, 10, 5};
    float dx, dz, up = 256.0f / 40.0f, len;
    start(RS64_WATER_SMOOTH);
    waves(0, 0.3f, 0.7f);
    rs64_water_normals(1, blocks, normals, 40.0f);
    dx = wave(5, 1, 6.0f, 0.3f, 0.7f) - wave(7, 1, 6.0f, 0.3f, 0.7f);
    dz = wave(6, 0, 6.0f, 0.3f, 0.7f) - wave(6, 2, 6.0f, 0.3f, 0.7f);
    len = sqrtf(dx * dx + up * up + dz * dz);
    checkf(fabsf(normals[17][0] - dx / len) < 1e-4f && fabsf(normals[17][1] - up / len) < 1e-4f &&
               fabsf(normals[17][2] - dz / len) < 1e-4f,
           "point 7 is the third of its block: %f %f %f", normals[17][0], normals[17][1], normals[17][2]);
}

static const u16 map[8 * 2] = {0x4000 | 100, 9, 101, 9, 102, 9, 103, 9, 0x4000 | 200, 9, 201, 9, 202, 9, 203, 9};

TEST(pictures_fade_on_one_clock) {
    const Rs64WaterView *v;
    int a = -1, b = -1, c = -1, d = -1;
    float mix = -1.0f, other = -1.0f;
    start(RS64_WATER_SMOOTH);
    waves(0, 0.0f, 0.0f);
    rs64_water_picture_list(0, map, 4, 6.25f);
    rs64_water_picture_list(1, map + 8, 4, 6.25f + 0.06666667f);
    v = rs64_water_view(rs64_water_mark(3));
    check(v != NULL && v->level == 3, "the view knows its level");
    check(rs64_water_fade(v, 101, &a, &b, &mix) == 1 && a == 102 && b == 103, "picture 2 fades into 3");
    check(rs64_water_fade(v, 203, &c, &d, &other) == 1 && c == 202 && d == 203, "the other list is at the same place");
    checkf(fabsf(mix - 0.25f) < 1e-3f && fabsf(other - 0.25f) < 1e-3f, "mixes %f and %f", mix, other);
    rs64_water_picture_list(0, map, 4, 7.5f);
    rs64_water_fade(v, 100, &a, &b, &mix);
    check(a == 103 && b == 100, "the last picture fades into the first");
    check(rs64_water_fade(v, 99, &a, &b, &mix) == 0, "a still picture is left alone");
    rs64_water_picture_list(1, map + 8, 4, 0.0f);
    check(rs64_water_fade(v, 200, &a, &b, &mix) == 1 && a == 200 && mix == 0.0f, "a clock before the start waits");
}

TEST(frames_do_not_mix) {
    const Rs64WaterView *old;
    float x;
    start(RS64_WATER_REAL);
    waves(0, 0.0f, 0.0f);
    rs64_water_origin(12.5f, 7.0f);
    old = rs64_water_view(rs64_water_mark(4));
    x = old->time;
    rs64_water_set(RS64_WATER_N64, RS64_SHINE_HIGH);
    waves(1, 0.1f, 0.1f);
    check(rs64_water_mark(4) == 0, "the new frame is N64");
    check(old->mode == RS64_WATER_REAL && old->shine == RS64_SHINE_MEDIUM && old->time == x && old->origin_x == 12.5f &&
              old->origin_z == 7.0f,
          "the frame being drawn keeps its own values");
}

TEST(time_runs_with_the_game) {
    float first;
    start(RS64_WATER_REAL);
    waves(0, 0.0f, 0.0f);
    first = rs64_water_view(rs64_water_mark(2))->time;
    waves(1, 0.0f, 0.0f);
    checkf(fabsf(rs64_water_view(rs64_water_mark(2))->time - first - 1.0f / 30.0f) < 1e-5f, "a frame adds its time");
    rs64_water_waves(0, tiles[0][0].heights, 10, 6.0f, 0.0f, 0.0f, 0.0f);
    checkf(fabsf(rs64_water_view(rs64_water_mark(2))->time - first - 1.0f / 30.0f) < 1e-5f, "a pause adds none");
    check(rs64_water_view(0) == NULL, "no mark, no view");
}


TEST(the_terrain_can_ask_where_the_water_is) {
    rs64_water_mark_always(1);
    start(RS64_WATER_N64);
    waves(0, 0.3f, 0.7f);
    check(rs64_water_mark(3) != 0 && rs64_water_view(rs64_water_mark(3))->mode == RS64_WATER_N64, "N64 water is marked too");
    rs64_water_mark_always(0);
    start(RS64_WATER_N64);
    check(rs64_water_mark(3) == 0, "and is not once it is off");
}
