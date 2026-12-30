#include <math.h>
#include <string.h>

#include "../src/debug/film_camera.h"

#include "rs64_test.h"

static const float ship[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 10, 20, 30};

static struct Rs64FilmCamera move(float turn0, float turn1, float tilt) {
    struct Rs64FilmCamera c;

    memset(&c, 0, sizeof(c));
    strcpy(c.target, "player");
    c.distance[0] = c.distance[1] = 2.0f;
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
    struct Rs64FilmView view = {0};
    float m[4][3];

    old_view(m, 1.0f);
    CHECK(rs64_film_camera_place(&c, 0, ship, NULL, &view, m));
    CHECK(fabsf(m[3][0] - 10.0f) < 1e-4f && fabsf(m[3][1] - 20.0f) < 1e-4f && fabsf(m[3][2] - 32.0f) < 1e-4f);
    check_looks_at(m, ship + 9);
}

TEST(it_turns_to_the_end_and_stays) {
    struct Rs64FilmCamera c = move(0.0f, 90.0f, 30.0f);
    struct Rs64FilmView view = {0};
    float m[4][3];
    float later[4][3];

    old_view(m, 1.0f);
    old_view(later, 1.0f);
    rs64_film_camera_place(&c, 0, ship, NULL, &view, m);
    rs64_film_camera_place(&c, 10, ship, NULL, &view, m);
    rs64_film_camera_place(&c, 50, ship, NULL, &view, later);
    CHECK(memcmp(m, later, sizeof(m)) == 0);
    CHECK(fabsf(m[3][1] - 21.0f) < 1e-3f);
    CHECK(fabsf(fabsf(m[3][0] - 10.0f) - sqrtf(3.0f)) < 1e-3f);
    check_looks_at(m, ship + 9);
}

TEST(a_mirrored_view_stays_mirrored) {
    struct Rs64FilmCamera c = move(40.0f, 40.0f, 10.0f);
    struct Rs64FilmView view = {0};
    float m[4][3];

    old_view(m, 1.0f);
    rs64_film_camera_place(&c, 0, ship, NULL, &view, m);
    CHECK(fabsf(determinant(m) - 1.0f) < 1e-3f);
    old_view(m, -1.0f);
    rs64_film_camera_place(&c, 0, ship, NULL, &view, m);
    CHECK(fabsf(determinant(m) + 1.0f) < 1e-3f);
}

TEST(a_fixed_camera_watches_the_ship_go_by) {
    struct Rs64FilmCamera c = move(0.0f, 0.0f, 0.0f);
    float gone[12];
    struct Rs64FilmView view = {0};
    float m[4][3];

    c.kind = RS64_FILM_FIXED;
    memcpy(gone, ship, sizeof(gone));
    gone[9] += 1.0f;
    gone[11] += 5.0f;
    old_view(m, 1.0f);
    rs64_film_camera_place(&c, 0, ship, NULL, &view, m);
    rs64_film_camera_place(&c, 5, gone, NULL, &view, m);
    CHECK(fabsf(m[3][0] - 10.0f) < 1e-4f && fabsf(m[3][2] - 32.0f) < 1e-4f);
    check_looks_at(m, gone + 9);
}

TEST(a_ship_pointing_straight_up_has_no_view) {
    static const float up[12] = {1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0};
    struct Rs64FilmCamera c = move(0.0f, 0.0f, 0.0f);
    struct Rs64FilmView view = {0};
    float m[4][3];

    old_view(m, 1.0f);
    CHECK(!rs64_film_camera_place(&c, 0, up, NULL, &view, m));
}

static void run(const struct Rs64FilmCamera *c, int steps, const float *from, const float *speed, float (*m)[3]) {
    struct Rs64FilmView view = {0};
    float at[12];
    int i;

    memcpy(at, from, sizeof(at));
    for (i = 0; i <= steps; i++) {
        old_view(m, 1.0f);
        CHECK(rs64_film_camera_place(c, i, at, NULL, &view, m));
        at[9] += speed[0];
        at[10] += speed[1];
        at[11] += speed[2];
    }
}

static const float ahead[3] = {0.0f, 0.0f, 0.5f};

TEST(a_still_camera_never_turns) {
    struct Rs64FilmCamera c = move(90.0f, 90.0f, 0.0f);
    float early[4][3];
    float late[4][3];
    static const float crossing[3] = {10, 20, 34};

    c.kind = RS64_FILM_STILL;
    c.ahead = 4.0f;
    run(&c, 0, ship, ahead, early);
    run(&c, 10, ship, ahead, late);
    CHECK(memcmp(early, late, sizeof(early)) == 0);
    check_looks_at(early, crossing);
}

TEST(a_ride_keeps_its_place_on_the_ship) {
    static const float banked[12] = {0, -1, 0, 1, 0, 0, 0, 0, 1, 10, 20, 30};
    struct Rs64FilmCamera c = move(180.0f, 180.0f, 0.0f);
    static const float far_off[3] = {10, 20, 80};
    struct Rs64FilmView view = {0};
    float m[4][3];

    c.kind = RS64_FILM_RIDE;
    c.lift = 0.5f;
    c.ahead = 50.0f;
    old_view(m, 1.0f);
    CHECK(rs64_film_camera_place(&c, 0, banked, NULL, &view, m));
    CHECK(fabsf(m[3][0] - 9.5f) < 1e-3f && fabsf(m[3][1] - 20.0f) < 1e-3f && fabsf(m[3][2] - 28.0f) < 1e-3f);
    check_looks_at(m, far_off);
    CHECK(fabsf(m[0][1] + 1.0f) < 0.01f);
}

TEST(distance_changes_over_the_shot) {
    struct Rs64FilmCamera c = move(0.0f, 0.0f, 0.0f);
    static const float none[3];
    float m[4][3];

    c.distance[1] = 6.0f;
    run(&c, 5, ship, none, m);
    CHECK(fabsf(m[3][2] - 34.0f) < 1e-3f);
}

TEST(the_ship_can_sit_off_centre) {
    struct Rs64FilmCamera c = move(180.0f, 180.0f, 0.0f);
    static const float none[3];
    float across;
    float m[4][3];

    c.across[0] = c.across[1] = 0.25f;
    run(&c, 0, ship, none, m);
    across = -m[0][0] * (m[3][0] - 10.0f) - m[2][0] * (m[3][2] - 30.0f);
    CHECK(across > 0.4f && across < 0.6f);
}

TEST(the_view_rolls_but_looks_the_same_way) {
    struct Rs64FilmCamera c = move(180.0f, 180.0f, 0.0f);
    static const float none[3];
    float m[4][3];

    c.roll[0] = c.roll[1] = 30.0f;
    run(&c, 0, ship, none, m);
    check_looks_at(m, ship + 9);
    CHECK(fabsf(m[1][1] - cosf(30.0f * 0.0174532925f)) < 1e-3f);
    CHECK(fabsf(determinant(m) - 1.0f) < 1e-3f);
}

TEST(a_loose_camera_swings_round_late) {
    static const float turned_ship[12] = {0, 0, 1, 0, 1, 0, -1, 0, 0, 10, 20, 30};
    struct Rs64FilmCamera c = move(180.0f, 180.0f, 0.0f);
    struct Rs64FilmView view = {0};
    float m[4][3];
    int i;

    c.lag = 10.0f;
    old_view(m, 1.0f);
    rs64_film_camera_place(&c, 0, ship, NULL, &view, m);
    rs64_film_camera_place(&c, 1, turned_ship, NULL, &view, m);
    CHECK(m[3][2] < 28.2f);
    for (i = 2; i < 90; i++) {
        rs64_film_camera_place(&c, i, turned_ship, NULL, &view, m);
    }
    CHECK(fabsf(m[3][0] - 8.0f) < 0.05f && fabsf(m[3][2] - 30.0f) < 0.05f);
}

TEST(the_view_turns_from_the_first_craft_to_the_target) {
    static const float hunter[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 14, 20, 26};
    struct Rs64FilmCamera c = move(90.0f, 90.0f, 0.0f);
    struct Rs64FilmView view = {0};
    float m[4][3];

    old_view(m, 1.0f);
    rs64_film_camera_place(&c, 0, ship, hunter, &view, m);
    check_looks_at(m, hunter + 9);
    rs64_film_camera_place(&c, 10, ship, hunter, &view, m);
    check_looks_at(m, ship + 9);
}
