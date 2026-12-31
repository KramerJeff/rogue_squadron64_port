#include <math.h>
#include <string.h>

#include "../src/lamps.h"

#include "rs64_test.h"

static float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {-100, 0, -200}};
static const float origin[3] = {10, 1, 20};
static const float warm[3] = {255, 51, 0};
static Rs64Lamp seen[RS64_LAMPS];
static int keys[RS64_LAMPS * 4];

static int look(void) {
    u32 words[RS64_LAMPS * RS64_LAMP_WORDS];
    int count = rs64_lamp_words(1, camera, words);
    memcpy(seen, words, (size_t)count * sizeof(seen[0]));
    return count;
}

static void put(int key, float x, float y, float z, float range) {
    float grid[3] = {(x - origin[0]) / 2, (y - origin[1]) / 2, (z - origin[2]) / 2};
    rs64_lamp_lit(&keys[key], grid, range / 2, warm, origin);
}

static int near(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

static void begin(void) {
    rs64_lamps_clear();
    rs64_lamps_set(1);
}

TEST(a_lamp_is_sent_in_the_worlds_own_units) {
    begin();
    put(0, 101, 3, 210, 6);
    check(look() == 1, "one lamp");
    check(near(seen[0].place[0], 101) && near(seen[0].place[1], 3) && near(seen[0].place[2], 210), "its place");
    check(near(seen[0].range, 6), "its reach");
    check(near(seen[0].colour[0], 1) && near(seen[0].colour[1], 0.2f) && near(seen[0].colour[2], 0), "its colour");
}

TEST(nothing_is_sent_while_it_is_off) {
    u32 words[RS64_LAMPS * RS64_LAMP_WORDS];
    begin();
    put(0, 101, 3, 210, 6);
    check(rs64_lamp_words(0, camera, words) == 0, "another camera gets none");
    rs64_lamps_set(0);
    check(look() == 0, "off");
}

TEST(a_lamp_moves_and_goes_out) {
    begin();
    put(0, 101, 3, 210, 6);
    put(0, 104, 3, 210, 6);
    check(look() == 1 && near(seen[0].place[0], 104), "the same lamp in a new place");
    rs64_lamp_out(&keys[0]);
    check(look() == 0, "it goes out");
    put(1, 101, 3, 210, 6);
    rs64_lamps_clear();
    check(look() == 0, "a new level starts without the old one's");
}

TEST(a_lamp_that_takes_light_away_is_left_out) {
    static const float dark[3] = {-80, -80, -80};
    static const float grid[3] = {45, 0, 95};
    begin();
    rs64_lamp_lit(&keys[0], grid, 3, dark, origin);
    check(look() == 0, "no light, no lamp");
}

TEST(lamps_the_camera_cannot_see_the_light_of_are_left_out) {
    begin();
    put(0, 100, 0, 190, 6);
    check(look() == 0, "behind the camera");
    put(0, 100, 0, 197, 6);
    check(look() == 1, "behind it, but its light reaches past it");
    put(0, 100, 0, 600, 6);
    check(look() == 0, "too far away to matter");
}

TEST(a_far_lamp_fades_in) {
    float last = 0;
    int i;
    begin();
    for (i = 0; i < 40; i++) {
        float now;
        put(0, 100, 0, 200 + 130.0f - (float)i * 2, 6);
        now = look() ? seen[0].colour[0] : 0;
        checkf(now >= last && now - last < 0.25f, "step %d from %f to %f", i, last, now);
        last = now;
    }
    check(near(last, 1), "full light close by");
}

TEST(the_nearest_lamps_are_kept_and_the_last_one_fades) {
    int i;
    begin();
    for (i = 0; i < RS64_LAMPS + 8; i++) {
        put(i, 100, 0, 201 + (float)i, 2);
    }
    check(look() == RS64_LAMPS, "no more than there is room for");
    for (i = 0; i < RS64_LAMPS; i++) {
        check(seen[i].place[2] < 201 + RS64_LAMPS, "a near one");
    }
    check(near(seen[0].colour[0], 1), "the nearest is at full strength");
    check(seen[RS64_LAMPS - 1].colour[0] < 0.6f, "the last one is nearly gone, so nothing pops");
}

TEST(more_lamps_than_it_can_hold_do_no_harm) {
    static char many[1000];
    static const float grid[3] = {45, 0, 95};
    int i;
    begin();
    for (i = 0; i < 1000; i++) {
        rs64_lamp_lit(&many[i], grid, 3, warm, origin);
    }
    check(look() == RS64_LAMPS, "it keeps what it can");
    rs64_lamps_clear();
}
