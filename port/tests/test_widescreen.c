#include <math.h>
#include <stdio.h>

#include "../src/present.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

static int near(float a, float b) {
    return fabsf(a - b) < 1e-5f;
}

static void hud(int x, float aspect, int want, const char *what) {
    int got = rs64_widescreen_hud_x(x, aspect);

    checkf(got == want, "%s: x %d at %f gives %d, want %d", what, x, aspect, got, want);
}

TEST(test_aspect_values) {
    check(near(rs64_widescreen_aspect(RS64_WIDE_OFF, 2400, 1080), 4.0f / 3.0f), "off is 4:3");
    check(near(rs64_widescreen_aspect(RS64_WIDE_16_9, 2400, 1080), 16.0f / 9.0f), "16:9 is 16:9");
    check(near(rs64_widescreen_aspect(RS64_WIDE_FILL, 2400, 1080), 2400.0f / 1080.0f), "fill follows the screen");
}

TEST(test_x_scale_values) {
    check(near(rs64_widescreen_x_scale(4.0f / 3.0f), 1.0f), "4:3 x scale is 1");
    check(near(rs64_widescreen_x_scale(16.0f / 9.0f), 0.75f), "16:9 x scale is 0.75");
}

TEST(test_hud_left_item_moves_left) {
    hud(10, 16.0f / 9.0f, -43, "left item at 16:9");
}

TEST(test_hud_right_item_moves_right) {
    hud(300, 16.0f / 9.0f, 353, "right item at 16:9");
}

TEST(test_hud_fill_thor_shift) {
    hud(10, 2400.0f / 1080.0f, -97, "left item at Thor fill");
}

TEST(test_hud_centre_item_stays) {
    hud(160, 16.0f / 9.0f, 160, "centre item at 16:9");
    hud(160, 2400.0f / 1080.0f, 160, "centre item at Thor fill");
}

TEST(test_off_changes_nothing) {
    int x;

    for (x = 0; x < 320; x++) {
        checkf(rs64_widescreen_hud_x(x, 4.0f / 3.0f) == x, "off moves x %d", x);
    }
    check(rs64_widescreen_x_scale(rs64_widescreen_aspect(RS64_WIDE_OFF, 2400, 1080)) == 1.0f, "off x scale is exactly 1");
}
