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
static u8 lights[RS64_TRENCH_PICTURE * RS64_TRENCH_PICTURE];

static void level(int number, int trench) {
    int i;

    memset(tiles, 0, sizeof(tiles));
    memset(tiles + TILE + 5, 127, 25);
    for (i = 0; i < ACROSS * ACROSS; i++) {
        map[i] = (u16)(trench && i % ACROSS >= 3 && i % ACROSS <= 5);
    }
    rs64_land_load(number, map, tiles, ACROSS, ACROSS, 16.0f, 0.9f, -8.0f, -8.0f);
}

static void bent_level(void) {
    int i;

    level(LEVEL, 1);
    for (i = 0; i < ACROSS * ACROSS; i++) {
        int shift = i / ACROSS >= 4;
        map[i] = (u16)(i % ACROSS >= 3 - shift && i % ACROSS <= 5 - shift);
    }
    rs64_land_load(LEVEL, map, tiles, ACROSS, ACROSS, 16.0f, 0.9f, -8.0f, -8.0f);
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

    check(rs64_trench_picture(picture, lights), "a picture");
    for (i = 0; i < texels; i++) {
        lit += picture[i * 4 + 1] > 100;
        dark += picture[i * 4 + 1] < 20;
        lamps += lights[i] == 255;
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

TEST(only_small_pieces_sink_into_their_panel) {
    Rs64TrenchShell s;
    u32 moving = 0;
    u32 wrong = 0;
    u32 i;
    u32 k;

    level(LEVEL, 1);
    check(rs64_trench_shell(&s), "a shell");
    for (i = 0; i < s.part_count; i++) {
        const Rs64TrenchPart *p = &s.parts[i];
        for (k = 0; k < p->index_count; k++) {
            const Rs64TrenchCorner *c = &s.corners[s.indices[p->first_index + k]];
            int sinks = c->sink[0] != 0 || c->sink[1] != 0 || c->sink[2] != 0;
            moving += sinks;
            wrong += k < p->large_count && sinks;
        }
    }
    check(moving > 1000, "the small pieces sink");
    checkf(wrong == 0, "whole panels stay: %u", wrong);
    rs64_trench_free(&s);
}

TEST(a_sunken_piece_is_flat) {
    Rs64TrenchShell s;
    u32 wrong = 0;
    u32 i;
    u32 k;
    int a;

    level(LEVEL, 1);
    check(rs64_trench_shell(&s), "a shell");
    for (i = 0; i < s.part_count; i++) {
        const Rs64TrenchPart *p = &s.parts[i];
        for (k = p->first_index + p->large_count; k < p->first_index + p->index_count; k += 30) {
            float low[3] = {INFINITY, INFINITY, INFINITY};
            float high[3] = {-INFINITY, -INFINITY, -INFINITY};
            float thin = INFINITY;
            u32 n;
            for (n = k; n < k + 30; n++) {
                const Rs64TrenchCorner *c = &s.corners[s.indices[n]];
                for (a = 0; a < 3; a++) {
                    float at = c->place[a] + c->sink[a] * RS64_TRENCH_SINK;
                    low[a] = fminf(low[a], at);
                    high[a] = fmaxf(high[a], at);
                }
            }
            for (a = 0; a < 3; a++) {
                thin = fminf(thin, high[a] - low[a]);
            }
            wrong += thin > 0.01f;
        }
    }
    checkf(wrong == 0, "nothing is left standing: %u", wrong);
    rs64_trench_free(&s);
}

typedef struct {
    int way;
    float plane, low[2], high[2];
} Face;

static int by_plane(const void *a, const void *b) {
    const Face *x = a;
    const Face *y = b;

    return x->way != y->way ? x->way - y->way : (x->plane > y->plane) - (x->plane < y->plane);
}

static void look_for_fights(void) {
    Rs64TrenchShell s;
    Face *faces;
    u32 count;
    u32 fights = 0;
    u32 i;
    u32 k;

    check(rs64_trench_shell(&s), "a shell");
    count = s.corner_count / 4;
    faces = calloc(count, sizeof(*faces));
    for (i = 0; i < count; i++) {
        const Rs64TrenchCorner *c = &s.corners[i * 4];
        int axis = c->normal[0] ? 0 : c->normal[1] ? 1 : 2;
        int a;
        faces[i].way = axis * 2 + (c->normal[axis] > 0);
        faces[i].plane = c->place[axis];
        for (a = 0; a < 2; a++) {
            faces[i].low[a] = c[0].place[(axis + 1 + a) % 3];
            faces[i].high[a] = c[3].place[(axis + 1 + a) % 3];
        }
    }
    qsort(faces, count, sizeof(*faces), by_plane);
    for (i = 0; i < count; i++) {
        for (k = i + 1; faces[i].way != 3 && k < count && faces[k].way == faces[i].way && faces[k].plane - faces[i].plane < 0.012f; k++) {
            float wide = fminf(faces[i].high[0], faces[k].high[0]) - fmaxf(faces[i].low[0], faces[k].low[0]);
            float tall = fminf(faces[i].high[1], faces[k].high[1]) - fmaxf(faces[i].low[1], faces[k].low[1]);
            if (wide > 0.02f && tall > 0.02f) {
                fights++;
                if (fights < 12) {
                    printf("way %d plane %.3f: %.2f %.2f to %.2f %.2f and %.2f %.2f to %.2f %.2f\n", faces[i].way, faces[i].plane,
                           faces[i].low[0], faces[i].low[1], faces[i].high[0], faces[i].high[1], faces[k].low[0], faces[k].low[1],
                           faces[k].high[0], faces[k].high[1]);
                }
            }
        }
    }
    checkf(fights * 300 < count, "%u of %u faces fight", fights, count);
    free(faces);
    rs64_trench_free(&s);
}

TEST(no_two_faces_fight_for_the_same_plane) {
    level(LEVEL, 1);
    look_for_fights();
}

TEST(no_two_faces_fight_where_the_trench_steps) {
    bent_level();
    look_for_fights();
}

static int stops(const Rs64TrenchShell *s, const float from[3], const float way[3], float reach) {
    u32 i;

    for (i = 0; i < s->corner_count; i += 4) {
        const Rs64TrenchCorner *c = &s->corners[i];
        int axis = c->normal[0] ? 0 : c->normal[1] ? 1 : 2;
        int inside = 1;
        float t;
        int a;

        if (way[axis] == 0.0f) {
            continue;
        }
        t = (c->place[axis] - from[axis]) / way[axis];
        if (t < 0.0f || t > reach) {
            continue;
        }
        for (a = 1; a < 3; a++) {
            int k = (axis + a) % 3;
            float at = from[k] + t * way[k];
            inside &= at >= fminf(c[0].place[k], c[3].place[k]) && at <= fmaxf(c[0].place[k], c[3].place[k]);
        }
        if (inside) {
            return 1;
        }
    }
    return 0;
}

static int deep_cell(const float *heights, int across, int i, int j) {
    const float *at = &heights[j * across + i];

    return fmaxf(fmaxf(at[0], at[1]), fmaxf(at[across], at[across + 1])) < -4.0f;
}

TEST(no_light_shows_through_an_inner_corner) {
    Rs64TrenchShell s;
    int across;
    int down;
    float left;
    float top;
    u32 made;
    float *heights;
    u32 corners = 0;
    u32 gaps = 0;
    int i;
    int j;
    int k;
    int n;

    bent_level();
    heights = rs64_land_heights(&across, &down, &left, &top, &made);
    check(heights != NULL && rs64_trench_shell(&s), "a shell");
    for (j = 1; j < down - 2; j++) {
        for (i = 1; i < across - 2; i++) {
            for (k = 0; k < 4; k++) {
                int dx = k & 1 ? 1 : -1;
                int dz = k & 2 ? 1 : -1;
                float x = left + (float)(i + (dx > 0)) * 0.5f;
                float z = top + (float)(j + (dz > 0)) * 0.5f;
                if (!deep_cell(heights, across, i, j) || deep_cell(heights, across, i + dx, j) || deep_cell(heights, across, i, j + dz)) {
                    continue;
                }
                corners++;
                for (n = 0; n < 60; n++) {
                    float slope = 0.2f + (float)(n % 6) * 0.3f;
                    float way[3] = {(float)dx, 0.0f, (float)dz * slope};
                    float from[3] = {x - way[0] * 0.3f, 1.2f + (float)(n / 6) * 0.7f, z - way[2] * 0.3f};
                    gaps += !stops(&s, from, way, 3.0f);
                }
            }
        }
    }
    check(corners >= 2, "the trench has inner corners");
    checkf(gaps == 0, "%u of %u lines get through %u corners", gaps, corners * 60, corners);
    free(heights);
    rs64_trench_free(&s);
}
