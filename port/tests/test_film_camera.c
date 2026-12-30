#include <math.h>
#include <string.h>

#include "../src/debug/film_camera.h"

#include "rs64_test.h"

static const float ship[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 10, 20, 30};

static struct Rs64FilmCamera move(float turn0, float turn1, float tilt) {
    struct Rs64FilmCamera c;

    memset(&c, 0, sizeof(c));
    strcpy(c.target, "player");
    c.distance = 2.0f;
    c.turn[0] = turn0;
    c.turn[1] = turn1;
    c.tilt[0] = c.tilt[1] = tilt;
    c.frames = 10;
    return c;
}

static void old_view(float (*m)[3], float right) {
    memset(m, 0, 12 * sizeof(float));
    m[0][0] = right;
    m[1][1] = 1.0f;
    m[2][2] = 1.0f;
}

static float determinant(float (*m)[3]) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

static void check_looks_at(float (*m)[3], const float *at) {
    float to[3];
    float length = 0.0f;
    float along = 0.0f;
    int i;

    for (i = 0; i < 3; i++) {
        to[i] = at[i] - m[3][i];
        length += to[i] * to[i];
    }
    length = sqrtf(length);
    for (i = 0; i < 3; i++) {
        along += to[i] / length * m[i][2];
    }
    checkf(along > 0.9999f, "the view is %.4f along the line to the target", along);
}

TEST(the_camera_starts_ahead_and_looks_back) {
    struct Rs64FilmCamera c = move(0.0f, 90.0f, 0.0f);
    float eye[3];
    float m[4][3];

    old_view(m, 1.0f);
    CHECK(rs64_film_camera_place(&c, 0, ship, eye, m));
    CHECK(fabsf(m[3][0] - 10.0f) < 1e-4f && fabsf(m[3][1] - 20.0f) < 1e-4f && fabsf(m[3][2] - 32.0f) < 1e-4f);
    check_looks_at(m, ship + 9);
}

TEST(it_turns_to_the_end_and_stays) {
    struct Rs64FilmCamera c = move(0.0f, 90.0f, 30.0f);
    float eye[3];
    float m[4][3];
    float later[4][3];

    old_view(m, 1.0f);
    old_view(later, 1.0f);
    rs64_film_camera_place(&c, 0, ship, eye, m);
    rs64_film_camera_place(&c, 10, ship, eye, m);
    rs64_film_camera_place(&c, 50, ship, eye, later);
    CHECK(memcmp(m, later, sizeof(m)) == 0);
    CHECK(fabsf(m[3][1] - 21.0f) < 1e-3f);
    CHECK(fabsf(fabsf(m[3][0] - 10.0f) - sqrtf(3.0f)) < 1e-3f);
    check_looks_at(m, ship + 9);
}

TEST(a_mirrored_view_stays_mirrored) {
    struct Rs64FilmCamera c = move(40.0f, 40.0f, 10.0f);
    float eye[3];
    float m[4][3];

    old_view(m, 1.0f);
    rs64_film_camera_place(&c, 0, ship, eye, m);
    CHECK(fabsf(determinant(m) - 1.0f) < 1e-3f);
    old_view(m, -1.0f);
    rs64_film_camera_place(&c, 0, ship, eye, m);
    CHECK(fabsf(determinant(m) + 1.0f) < 1e-3f);
}

TEST(a_fixed_camera_watches_the_ship_go_by) {
    struct Rs64FilmCamera c = move(0.0f, 0.0f, 0.0f);
    float gone[12];
    float eye[3];
    float m[4][3];

    c.fixed = 1;
    memcpy(gone, ship, sizeof(gone));
    gone[9] += 1.0f;
    gone[11] += 5.0f;
    old_view(m, 1.0f);
    rs64_film_camera_place(&c, 0, ship, eye, m);
    rs64_film_camera_place(&c, 5, gone, eye, m);
    CHECK(fabsf(m[3][0] - 10.0f) < 1e-4f && fabsf(m[3][2] - 32.0f) < 1e-4f);
    check_looks_at(m, gone + 9);
}

TEST(a_ship_pointing_straight_up_has_no_view) {
    static const float up[12] = {1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0};
    struct Rs64FilmCamera c = move(0.0f, 0.0f, 0.0f);
    float eye[3];
    float m[4][3];

    old_view(m, 1.0f);
    CHECK(!rs64_film_camera_place(&c, 0, up, eye, m));
}
