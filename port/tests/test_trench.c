#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>

#include "../src/gfx/static_model.h"
#include "../src/land.h"
#include "../src/trench.h"

#include "rs64_test.h"

#define ACROSS 8
#define TILE 30
#define LEVEL 17

static u8 tiles[2 * TILE];
static u16 map[ACROSS * ACROSS];
static u8 picture[RS64_TRENCH_PICTURE * RS64_TRENCH_PICTURE * 4];

static void level(int number, int trench) {
    int i;

    memset(tiles, 0, sizeof(tiles));
    memset(tiles + TILE + 5, 127, 25);
    for (i = 0; i < ACROSS * ACROSS; i++) {
        map[i] = (u16)(trench && i % ACROSS >= 3 && i % ACROSS <= 5);
    }
    rs64_land_load(number, map, tiles, ACROSS, ACROSS, 16.0f, 0.9f, -8.0f, -8.0f);
}

TEST(only_the_trench_run_has_one) {
    float sun[3];

    level(LEVEL, 1);
    check(!rs64_trench_here() && !rs64_trench_sun(sun), "not at OFF");
    rs64_trench_set(1);
    check(rs64_trench_here(), "at ON");
    level(0, 1);
    check(!rs64_trench_here() && !rs64_trench_sun(sun), "not on another level");
}

TEST(the_sun_is_low_and_crosses_both_directions) {
    float sun[3] = {0};

    level(LEVEL, 1);
    check(rs64_trench_sun(sun), "there is a sun");
    checkf(fabsf(hypotf(hypotf(sun[0], sun[1]), sun[2]) - 1.0f) < 0.002f, "one long");
    check(sun[1] < -0.3f && sun[1] > -0.5f, "low above the surface, for y grows downwards");
    check(fabsf(sun[0]) > 0.5f && fabsf(sun[2]) > 0.5f, "it lights a wall in every section");
}

TEST(flat_ground_has_no_shell) {
    Rs64TrenchShell s;

    level(LEVEL, 0);
    check(!rs64_trench_shell(&s) && s.corners == NULL && s.part_count == 0, "nothing to build");
}

TEST(every_part_holds_its_corners) {
    Rs64TrenchShell s;
    u32 total = 0;
    u32 wrong = 0;
    u32 i;
    u32 k;
    int a;

    level(LEVEL, 1);
    check(rs64_trench_shell(&s), "a shell");
    checkf(s.index_count > 3000, "many panels: %u", s.index_count);
    for (i = 0; i < s.part_count; i++) {
        const Rs64TrenchPart *p = &s.parts[i];
        check(p->first_index == total, "the parts follow each other");
        total += p->index_count;
        check(p->large_count > 0 && p->large_count <= p->index_count && p->large_count % 3 == 0, "the large pieces come first");
        for (k = p->first_index; k < total; k++) {
            const Rs64TrenchCorner *c = &s.corners[s.indices[k]];
            wrong += s.indices[k] >= s.corner_count;
            for (a = 0; a < 3; a++) {
                wrong += c->place[a] < p->low[a] || c->place[a] > p->high[a];
            }
        }
    }
    check(total == s.index_count && wrong == 0, "all of it, inside the bounds");
    rs64_trench_free(&s);
}

TEST(nothing_stands_where_a_ship_can_fly) {
    Rs64TrenchShell s;
    int across;
    int down;
    float left;
    float top;
    u32 made;
    float *heights;
    float bottom;
    float worst = 0.0f;
    float low = INFINITY;
    float high = -INFINITY;
    u32 i;

    level(LEVEL, 1);
    heights = rs64_land_heights(&across, &down, &left, &top, &made);
    check(heights != NULL && rs64_trench_shell(&s), "a shell");
    bottom = -heights[(down / 2) * across + across / 2];
    for (i = 0; i < (u32)across; i++) {
        if (heights[(down / 2) * across + i] < -bottom * 0.5f) {
            low = fminf(low, left + i * 0.5f);
            high = fmaxf(high, left + i * 0.5f);
        }
    }
    check(high - low > 4.0f, "the trench is wide");
    for (i = 0; i < s.corner_count; i++) {
        const float *at = s.corners[i].place;
        if (at[0] > low + 0.01f && at[0] < high - 0.01f && fabsf(at[2] - top - (down - 1) * 0.25f) < (down - 1) * 0.25f - 0.25f) {
            worst = fmaxf(worst, bottom - at[1]);
        }
    }
    checkf(worst < 0.17f, "nothing reaches into the trench: %f", worst);
    check(s.generation == made, "it knows which level it is");
    rs64_trench_free(&s);
    free(heights);
}

TEST(the_same_level_is_built_the_same) {
    Rs64TrenchShell a;
    Rs64TrenchShell b;

    level(LEVEL, 1);
    check(rs64_trench_shell(&a) && rs64_trench_shell(&b), "two shells");
    check(a.corner_count == b.corner_count && memcmp(a.corners, b.corners, a.corner_count * sizeof(*a.corners)) == 0, "alike");
    rs64_trench_free(&a);
    rs64_trench_free(&b);
}

TEST(the_picture_has_light_shade_and_lamps) {
    u32 lit = 0;
    u32 dark = 0;
    u32 lamps = 0;
    u32 texels = RS64_TRENCH_PICTURE * RS64_TRENCH_PICTURE;
    u32 i;

    check(rs64_trench_picture(picture), "a picture");
    for (i = 0; i < texels; i++) {
        lit += picture[i * 4 + 1] > 100;
        dark += picture[i * 4 + 1] < 20;
        lamps += picture[i * 4 + 3] == 255;
    }
    checkf(lit > texels / 2, "most is lit: %u", lit);
    checkf(dark > texels / 100 && dark < texels / 3, "relief casts shadows: %u", dark);
    checkf(lamps > 20 && lamps < texels / 500, "a few tiny lights: %u", lamps);
}

TEST(only_the_blocks_get_new_models) {
    u32 one = rs64_trench_block("i_mod5");

    check(one != 0 && rs64_trench_block("i_mod5") == one, "made once");
    check(rs64_trench_block("i_bld2") != 0 && rs64_trench_block("i_bld2") != one, "each its own");
    check(rs64_trench_block("i_mod") == 0 && rs64_trench_block("xwing") == 0, "nothing else");
}
