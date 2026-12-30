#include <math.h>
#include <string.h>

#include "../src/debug/model_map.h"

#include "rs64_test.h"

#define WIDE 16
#define TALL 12

static float depth[WIDE * TALL];
static u8 part[WIDE * TALL];
static Rs64ModelMap map = {WIDE, TALL, depth, part};

static const float flat[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 0, 1}};
static const u16 square[6] = {0, 1, 2, 2, 1, 3};

static void corners(Rs64ModelVertex *v, float x0, float y0, float x1, float y1, float z) {
    memset(v, 0, 4 * sizeof(*v));
    v[0].x = v[2].x = x0;
    v[1].x = v[3].x = x1;
    v[0].y = v[1].y = y0;
    v[2].y = v[3].y = y1;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
}

static int near(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

TEST(a_request_is_read_whole_or_refused) {
    Rs64ModelLook look;

    CHECK(rs64_model_look_read("30 12.5 4 0.5 -1 2 1\n", &look));
    CHECK(look.turn == 30 && look.tilt == 12.5f && look.away == 4 && look.middle[0] == 0.5f && look.middle[1] == -1 &&
          look.middle[2] == 2 && look.detail == 1);
    CHECK(!rs64_model_look_read("30 12.5 4 0.5 -1 2", &look));
    CHECK(!rs64_model_look_read("30 12.5 0 0 0 0 1", &look));
    CHECK(!rs64_model_look_read("30 nan 4 0 0 0 1", &look));
    CHECK(!rs64_model_look_read("30 12 4 0 0 0 3", &look));
    CHECK(!rs64_model_look_read("30 91 4 0 0 0 1", &look));
    CHECK(!rs64_model_look_read("", &look));
}

TEST(the_camera_looks_at_the_middle_from_the_front) {
    static const float object[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {10, 20, 30}};
    Rs64ModelLook look = {0, 0, 5, {0, 0, 0}, 0};
    float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};

    CHECK(rs64_model_look_place(&look, object, camera));
    CHECK(near(camera[3][0], 10) && near(camera[3][1], 20) && near(camera[3][2], 35));
    CHECK(near(camera[0][2], 0) && near(camera[1][2], 0) && near(camera[2][2], -1));
}

TEST(a_tilt_goes_above_and_a_turn_goes_round) {
    static const float object[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
    Rs64ModelLook look = {90, 30, 2, {0, 1, 0}, 0};
    float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};

    CHECK(rs64_model_look_place(&look, object, camera));
    CHECK(near(camera[3][1], -2) && near(fabsf(camera[3][0]), sqrtf(3)) && near(camera[3][2], 0));
}

TEST(a_mirrored_camera_stays_mirrored) {
    static const float object[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
    Rs64ModelLook look = {40, 10, 2, {0, 0, 0}, 0};
    float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
    float other[4][3] = {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
    int i;

    CHECK(rs64_model_look_place(&look, object, camera) && rs64_model_look_place(&look, object, other));
    for (i = 0; i < 3; i++) {
        CHECK(near(camera[i][0], -other[i][0]) && near(camera[i][1], other[i][1]) && near(camera[i][2], other[i][2]));
    }
}

TEST(an_object_that_points_straight_up_is_refused) {
    static const float object[4][3] = {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}, {0, 0, 0}};
    Rs64ModelLook look = {0, 0, 2, {0, 0, 0}, 0};
    float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};

    CHECK(!rs64_model_look_place(&look, object, camera));
}

TEST(a_square_covers_its_own_pixels_only) {
    Rs64ModelVertex v[4];
    int x;
    int y;

    rs64_model_map_clear(&map);
    corners(v, 4, 3, 10, 8, 0);
    rs64_model_map_draw(&map, flat, v, square, 6, 7);
    for (y = 0; y < TALL; y++) {
        for (x = 0; x < WIDE; x++) {
            int in = x >= 4 && x < 10 && y >= 3 && y < 8;

            checkf(part[y * WIDE + x] == (in ? 7 : 0), "pixel %d %d is %d", x, y, part[y * WIDE + x]);
            checkf(near(depth[y * WIDE + x], in ? 1 : 0), "depth %d %d", x, y);
        }
    }
}

TEST(the_nearest_face_wins_whatever_the_order) {
    static const float deep[3][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 1, 0}};
    Rs64ModelVertex close[4];
    Rs64ModelVertex far[4];
    float place[3][4];
    int order;

    memcpy(place, deep, sizeof(place));
    place[0][0] = place[1][1] = 1;
    corners(close, 8, 8, 20, 16, 2);
    corners(far, 0, 0, 60, 40, 4);
    for (order = 0; order < 2; order++) {
        rs64_model_map_clear(&map);
        rs64_model_map_draw(&map, place, order ? close : far, square, 6, order ? 1 : 2);
        rs64_model_map_draw(&map, place, order ? far : close, square, 6, order ? 2 : 1);
        CHECK(part[5 * WIDE + 5] == 1 && near(depth[5 * WIDE + 5], 2));
        CHECK(part[1 * WIDE + 1] == 2 && near(depth[1 * WIDE + 1], 4));
    }
}

TEST(a_face_behind_or_off_the_picture_is_left_out) {
    static const float deep[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    Rs64ModelVertex v[4];
    int i;

    rs64_model_map_clear(&map);
    corners(v, 0, 0, 60, 40, -1);
    rs64_model_map_draw(&map, deep, v, square, 6, 1);
    corners(v, -500, -500, -400, -400, 1);
    rs64_model_map_draw(&map, deep, v, square, 6, 1);
    corners(v, 1e9f, 0, 2e9f, 10, 1);
    rs64_model_map_draw(&map, deep, v, square, 6, 1);
    for (i = 0; i < WIDE * TALL; i++) {
        CHECK(part[i] == 0);
    }
}
