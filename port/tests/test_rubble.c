#include <math.h>
#include <string.h>

#include "../src/gfx/rubble.h"

#include "rs64_test.h"

#define SIZES 14
#define PICTURE 16.0f

static const float sizes[SIZES][4] = {
    {3, 3.0f, 0.21f, 1.35f}, {3, 3.49f, 0.14f, 3.19f}, {3, 6.0f, 0.28f, 0.6f}, {3, 0.9f, 1.77f, 0.6f}, {3, 2.1f, 0.5f, 2.1f},
    {3, 1.2f, 0.71f, 3.6f},  {3, 28.5f, 0.18f, 0.49f}, {3, 2.7f, 0.35f, 1.05f}, {1, 2.36f, 2.5f, 1.2f}, {1, 1.18f, 0.2f, 2.0f},
    {2, 6.0f, 0.14f, 6.0f},  {2, 2.0f, 0.7f, 4.0f},    {4, 2.16f, 0.1f, 2.16f}, {4, 1.3f, 0.25f, 1.3f}};
static Rs64Rubble made;
static Rs64Rubble again;

static const Rs64ModelVertex *point(const Rs64Rubble *r, u32 i) {
    return &r->vertices[r->indices[i]];
}

TEST(each_size_is_filled_exactly) {
    int i;

    for (i = 0; i < SIZES; i++) {
        const float *size = &sizes[i][1];
        float low[3] = {1e9f, 1e9f, 1e9f};
        float high[3] = {-1e9f, -1e9f, -1e9f};
        u32 v;

        rs64_rubble_make((u32)sizes[i][0], size, &made);
        for (v = 0; v < made.vertex_count; v++) {
            const float *p = &made.vertices[v].x;
            int k;
            for (k = 0; k < 3; k++) {
                low[k] = fminf(low[k], p[k]);
                high[k] = fmaxf(high[k], p[k]);
            }
        }
        checkf(fabsf(high[0] - low[0] - size[0]) < size[0] * 0.02f && fabsf(high[2] - low[2] - size[2]) < size[2] * 0.02f, "%d: %f by %f", i,
               high[0] - low[0], high[2] - low[2]);
        checkf(fabsf(high[1] - size[1]) < size[1] * 0.08f, "%d: %f high, not %f", i, high[1], size[1]);
        checkf(low[1] < 0.0f && low[1] > -0.2f * made.unit, "%d: reaches %f below the ground", i, low[1]);
    }
}

TEST(no_picture_is_stretched) {
    int i;

    for (i = 0; i < SIZES; i++) {
        u32 bad = 0;
        u32 t;

        rs64_rubble_make((u32)sizes[i][0], &sizes[i][1], &made);
        for (t = 0; t < made.index_count; t += 3) {
            int k;
            for (k = 0; k < 3; k++) {
                const Rs64ModelVertex *a = point(&made, t + k);
                const Rs64ModelVertex *b = point(&made, t + (k + 1) % 3);
                float there = hypotf(hypotf(a->x - b->x, a->y - b->y), a->z - b->z) / made.unit;
                float drawn = hypotf(a->s - b->s, a->t - b->t) * PICTURE;
                bad += there > 0.35f && (drawn < there * 0.5f || drawn > there * 1.7f);
            }
        }
        checkf(bad < made.index_count / 14, "%d: %u of %u edges stretched", i, (unsigned)bad, (unsigned)made.index_count);
    }
}

TEST(faces_look_outwards_and_pictures_stay_inside) {
    int i;

    for (i = 0; i < SIZES; i++) {
        u32 down = 0;
        u32 t;
        u32 v;

        rs64_rubble_make((u32)sizes[i][0], &sizes[i][1], &made);
        for (t = 0; t < made.heap_indices; t += 3) {
            const Rs64ModelVertex *a = point(&made, t);
            const Rs64ModelVertex *b = point(&made, t + 1);
            const Rs64ModelVertex *c = point(&made, t + 2);
            down += (b->z - a->z) * (c->x - a->x) - (b->x - a->x) * (c->z - a->z) < -1e-9f;
        }
        checkf(down == 0, "%d: %u faces of the heap look down", i, (unsigned)down);
        for (v = 0; v < made.vertex_count; v++) {
            const Rs64ModelVertex *p = &made.vertices[v];
            if (p->s < -0.001f || p->s > 1.001f || p->t < -0.001f || p->t > 1.001f) {
                checkf(0, "%d: corner %u at %f %f of the picture", i, (unsigned)v, p->s, p->t);
                break;
            }
        }
    }
}

TEST(the_heap_reaches_the_walls) {
    int i;

    for (i = 0; i < SIZES; i++) {
        const float *size = &sizes[i][1];
        float reach = 0.0f;
        u32 v;

        rs64_rubble_make((u32)sizes[i][0], size, &made);
        for (v = 0; v < made.heap_indices; v++) {
            const Rs64ModelVertex *p = point(&made, v);
            reach = p->y > 0.0f ? fmaxf(reach, fabsf(p->x)) : reach;
        }
        checkf(size[0] * 0.5f - reach < 0.62f * made.unit, "%d: bare for %f of %f", i, (size[0] * 0.5f - reach) / made.unit, size[0] / made.unit);
    }
}

static int first_hit(const float from[3], const float way[3], int *facing, u32 *face) {
    float nearest = 1e9f;
    u32 t;

    for (t = 0; t < made.index_count; t += 3) {
        const float *a = &point(&made, t)->x;
        const float *b = &point(&made, t + 1)->x;
        const float *c = &point(&made, t + 2)->x;
        float p[3], q[3], r[3], n[3], m[3];
        float d, u, v, at;
        int k;

        for (k = 0; k < 3; k++) {
            p[k] = b[k] - a[k];
            q[k] = c[k] - a[k];
            r[k] = from[k] - a[k];
        }
        for (k = 0; k < 3; k++) {
            n[k] = p[(k + 1) % 3] * q[(k + 2) % 3] - p[(k + 2) % 3] * q[(k + 1) % 3];
            m[k] = r[(k + 1) % 3] * way[(k + 2) % 3] - r[(k + 2) % 3] * way[(k + 1) % 3];
        }
        d = -(n[0] * way[0] + n[1] * way[1] + n[2] * way[2]);
        if (fabsf(d) < 1e-12f) {
            continue;
        }
        u = (q[0] * m[0] + q[1] * m[1] + q[2] * m[2]) / d;
        v = -(p[0] * m[0] + p[1] * m[1] + p[2] * m[2]) / d;
        at = (r[0] * n[0] + r[1] * n[1] + r[2] * n[2]) / d;
        if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && at > 0.0f && at < nearest) {
            nearest = at;
            *facing = d > 0.0f;
            *face = t;
        }
    }
    return nearest < 1e9f;
}

TEST(no_face_is_missing_from_any_side) {
    int i;

    for (i = 0; i < SIZES; i++) {
        const float *size = &sizes[i][1];
        int hits = 0;
        int missing[2] = {0, 0};
        int turn;
        int ray;

        rs64_rubble_make((u32)sizes[i][0], size, &made);
        for (turn = 0; turn < 8; turn++) {
            float way[3] = {cosf(turn * 0.7854f + 0.2f) * 0.9f, -0.44f, sinf(turn * 0.7854f + 0.2f) * 0.9f};
            for (ray = 0; ray < 150; ray++) {
                float from[3] = {((ray * 37 % 150) / 150.0f - 0.5f) * size[0], ((ray * 13 % 30) / 30.0f) * size[1], ((ray * 71 % 150) / 150.0f - 0.5f) * size[2]};
                int facing = 0;
                u32 face = 0;
                int k;
                for (k = 0; k < 3; k++) {
                    from[k] -= way[k] * 100.0f;
                }
                if (first_hit(from, way, &facing, &face)) {
                    hits++;
                    missing[face >= made.heap_indices] += !facing;
                }
            }
        }
        checkf(hits > 300 && missing[0] + missing[1] < hits / 50, "%d: of %d rays %d meet the back of the heap and %d of a piece", i, hits, missing[0], missing[1]);
    }
}

TEST(few_triangles) {
    int i;

    for (i = 0; i < SIZES; i++) {
        rs64_rubble_make((u32)sizes[i][0], &sizes[i][1], &made);
        checkf(made.index_count / 3 > 150 && made.index_count / 3 < (i == 6 ? 2500 : 1250), "%d: %u triangles", i, (unsigned)made.index_count / 3);
        checkf(made.heap_indices > 0 && made.heap_indices < made.index_count, "%d: a heap and pieces", i);
    }
}

TEST(the_same_size_gives_the_same_rubble) {
    rs64_rubble_make(3, &sizes[0][1], &made);
    rs64_rubble_make(3, &sizes[0][1], &again);
    check(memcmp(&made, &again, sizeof(made)) == 0, "twice the same");
    rs64_rubble_make(3, &sizes[1][1], &again);
    check(made.vertex_count != again.vertex_count, "another size differs");
}

TEST(only_stretched_wrecks_are_cropped) {
    const float even[3] = {0.25f, 0.27f, 0.25f};
    const float flat[3] = {0.25f, 0.075f, 0.225f};
    const float near_flat[3] = {0.2503f, 0.075f, 0.225f};
    float fit[3];
    u32 model;
    int k;

    check(rs64_rubble_fit(3, flat, fit) == 0, "nothing before the pictures are there");
    rs64_rubble_pictures(5, 6);
    check(rs64_rubble_fit(3, even, fit) == 0, "one of the usual shape keeps its model");
    check(rs64_rubble_fit(0, flat, fit) == 0, "and so does anything else");
    model = rs64_rubble_fit(3, flat, fit);
    check(model != 0 && rs64_rubble_fit(3, near_flat, fit) == model, "nearly the same size shares a model");
    check(strcmp(rs64_rubble_name(model), "bld_c_dst") == 0 && rs64_rubble_name(model + 1000) == NULL, "its name");
    rs64_rubble_fit(3, flat, fit);
    for (k = 0; k < 3; k++) {
        float left = flat[k] * fit[k] / (flat[1] * fit[1]);
        checkf(fabsf(left - 1.0f) < 0.051f, "axis %d is still stretched by %f", k, left);
    }
    {
        const Rs64ModelShape *s = rs64_model_lock(model);
        check(s != NULL && s->group_count == 2 && s->groups[0].tinted && s->groups[0].picture == 5 && s->groups[1].picture == 6, "two pictures in the level's light");
        rs64_model_unlock();
    }
}

TEST(a_wreck_keeps_its_shape_while_the_camera_turns) {
    static const float authored[][4] = {{1, 0.3f, 0.3f, 0.24f},     {3, 0.1f, 0.25f, 0.6f},    {3, 0.125f, 0.1875f, 0.15f}, {3, 0.2f, 0.25f, 0.225f},
                                        {3, 0.25f, 0.225f, 0.2f}, {3, 0.1625f, 0.15f, 0.1875f}, {3, 0.175f, 0.25f, 0.2f}, {4, 0.5f, 0.25f, 0.5f}};
    u32 i;

    rs64_rubble_pictures(5, 6);
    for (i = 0; i < sizeof(authored) / sizeof(authored[0]); i++) {
        float fit[3];
        u32 first = rs64_rubble_fit((u32)authored[i][0], &authored[i][1], fit);
        int changes = 0;
        int k;

        for (k = 0; k < 400; k++) {
            float seen[3];
            int j;
            for (j = 0; j < 3; j++) {
                seen[j] = authored[i][1 + j] * (1.0f + 0.0008f * sinf(k * (1.7f + j) + i));
            }
            changes += rs64_rubble_fit((u32)authored[i][0], seen, fit) != first;
        }
        checkf(changes == 0, "%u: %d of 400 views show another shape", (unsigned)i, changes);
    }
}

TEST(wrecks_are_known_by_name) {
    check(rs64_rubble_kind("bld_a_dst") == 1 && rs64_rubble_kind("fueltnk_dst") == RS64_RUBBLE_TANK, "the wrecks");
    check(rs64_rubble_kind("b_me1_hi") == 0, "and nothing else");
}
