#include <math.h>
#include <pthread.h>
#include <stdio.h>

#include "../src/present.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

#include "rs64_test.h"
#include "fixtures.h"

static void hud(int x, float aspect, int want, const char *what) {
    int got = rs64_widescreen_hud_x(x, aspect);

    checkf(got == want, "%s: x %d at %f gives %d, want %d", what, x, aspect, got, want);
}

TEST(test_aspect_values) {
    check(near(rs64_widescreen_aspect(RS64_WIDE_OFF, 2400, 1080), 4.0f / 3.0f, 1e-5f), "off is 4:3");
    check(near(rs64_widescreen_aspect(RS64_WIDE_16_9, 2400, 1080), 16.0f / 9.0f, 1e-5f), "16:9 is 16:9");
    check(near(rs64_widescreen_aspect(RS64_WIDE_FILL, 2400, 1080), 2400.0f / 1080.0f, 1e-5f), "fill follows the screen");
}

TEST(test_x_scale_values) {
    check(near(rs64_widescreen_x_scale(4.0f / 3.0f), 1.0f, 1e-5f), "4:3 x scale is 1");
    check(near(rs64_widescreen_x_scale(16.0f / 9.0f), 0.75f, 1e-5f), "16:9 x scale is 0.75");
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

TEST(test_stretch_register_query_clear) {
    static int keys[8];
    int i;

    check(!rs64_widescreen_stretched(&keys[0]), "nothing is stretched at the start");
    rs64_widescreen_stretch_set(&keys[0], 1);
    rs64_widescreen_stretch_set(&keys[0], 1);
    check(rs64_widescreen_stretched(&keys[0]), "a registered element is stretched");
    check(!rs64_widescreen_stretched(&keys[1]), "another element is not");
    check(!rs64_widescreen_stretched(NULL), "no element is not");
    rs64_widescreen_stretch_set(&keys[0], 0);
    check(!rs64_widescreen_stretched(&keys[0]), "one call takes a twice registered element off");
    for (i = 0; i < 8; i++) {
        rs64_widescreen_stretch_set(&keys[i], 1);
        check(rs64_widescreen_stretched(&keys[i]), "a freed place is used again");
        rs64_widescreen_stretch_set(&keys[i], 0);
    }
    rs64_widescreen_stretch_set(&keys[2], 1);
    rs64_widescreen_shift_set(&keys[3], 5);
    rs64_widescreen_shift_clear();
    check(!rs64_widescreen_stretched(&keys[2]), "the clear forgets the stretched elements");
    check(rs64_widescreen_shift_for(&keys[3]) == 0, "the clear forgets the shifts");
}

TEST(test_stretch_table_full) {
    static int keys[5];
    int i;

    for (i = 0; i < 5; i++) {
        rs64_widescreen_stretch_set(&keys[i], 1);
    }
    for (i = 0; i < 4; i++) {
        check(rs64_widescreen_stretched(&keys[i]), "a full table keeps its elements");
    }
    check(!rs64_widescreen_stretched(&keys[4]), "one more element is left out");
    rs64_widescreen_shift_clear();
}

static float visible_columns(float w, float h, float lines) {
    float across = 320.0f * (w / h) / (4.0f / 3.0f);

    return across * lines / 240.0f;
}

static void check_flight(float w, float h, float lines, int screen_width, const char *what) {
    float want = visible_columns(w, h, lines);
    int shift = (int)lroundf((want - 320.0f) / 2.0f) * screen_width / 320;
    int right = screen_width - 20 * screen_width / 320;
    int left = 20 * screen_width / 320;
    float got;

    rs64_widescreen_set_current(w / h);
    rs64_widescreen_set_flight_lines(lines);
    got = 320.0f * rs64_widescreen_wide_scale();
    checkf(near(got, want, 0.01f), "%s: culling covers %f columns, want %f", what, got, want);
    checkf(rs64_widescreen_hud_shift(right, screen_width) == shift, "%s: a right item moves %d, want %d", what,
           rs64_widescreen_hud_shift(right, screen_width), shift);
    checkf(rs64_widescreen_hud_shift(left, screen_width) == -shift, "%s: a left item moves %d, want %d", what,
           rs64_widescreen_hud_shift(left, screen_width), -shift);
    check(rs64_widescreen_hud_shift(screen_width / 2, screen_width) == 0, "a centre item stays");
    rs64_widescreen_set_flight_lines(0.0f);
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(flight_follows_the_zoom) {
    check_flight(1920, 1080, 221.0f, 320, "low resolution at 16:9");
    check_flight(2400, 1080, 221.0f, 320, "low resolution at 2.22");
    check_flight(1920, 1080, 229.0f, 512, "high resolution at 16:9");
    check_flight(2400, 1080, 229.0f, 512, "high resolution at 2.22");
}

TEST(no_flight_zoom_keeps_the_whole_display) {
    check_flight(1920, 1080, 240.0f, 320, "nothing to zoom");
    rs64_widescreen_set_flight_lines(0.0f);
    rs64_widescreen_set_current(16.0f / 9.0f);
    check(near(rs64_widescreen_wide_scale(), 4.0f / 3.0f, 1e-5f), "no flight lines: the scale is the display's");
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(original_art_counts_only_on_a_wide_display) {
    rs64_widescreen_set_current(16.0f / 9.0f);
    check(!rs64_widescreen_original_art(), "wide art is the default");
    rs64_widescreen_set_original_art(1);
    check(rs64_widescreen_original_art(), "original art on a wide display");
    rs64_widescreen_set_current(4.0f / 3.0f);
    check(!rs64_widescreen_original_art(), "nothing to choose at 4:3");
    rs64_widescreen_set_original_art(0);
}

TEST(flight_at_off_is_untouched) {
    int x;

    rs64_widescreen_set_current(4.0f / 3.0f);
    rs64_widescreen_set_flight_lines(221.0f);
    check(rs64_widescreen_wide_scale() == 1.0f, "off: the scale is exactly 1");
    for (x = 0; x < 320; x++) {
        checkf(rs64_widescreen_hud_shift(x, 320) == 0, "off moves x %d", x);
    }
    rs64_widescreen_set_flight_lines(0.0f);
}

TEST(a_trimmed_picture_still_counts_as_wide) {
    rs64_widescreen_set_current(1.4f);
    rs64_widescreen_set_flight_lines(221.0f);
    checkf(rs64_widescreen_wide_scale() > 1.0f && rs64_widescreen_wide_scale() < 1.01f,
           "just over 4:3: the scale is %f, want a little over 1", rs64_widescreen_wide_scale());
    check(rs64_widescreen_hud_shift(300, 320) == 0 && rs64_widescreen_hud_shift(20, 320) == 0,
          "just over 4:3: the HUD stays");
    rs64_widescreen_set_flight_lines(0.0f);
    rs64_widescreen_set_current(4.0f / 3.0f);
}

static void *read_wide_scale(void *worst) {
    int i;

    for (i = 0; i < 20000; i++) {
        float scale = rs64_widescreen_wide_scale();

        if (!near(scale, 4.0f / 3.0f, 1e-4f) && !near(scale, 221.0f / 180.0f, 1e-4f)) {
            *(float *)worst = scale;
        }
    }
    return NULL;
}

TEST(the_graphics_thread_reads_flight_lines_while_the_game_sets_them) {
    float worst = 0.0f;
    pthread_t reader;
    int i;

    rs64_widescreen_set_current(16.0f / 9.0f);
    if (!check(pthread_create(&reader, NULL, read_wide_scale, &worst) == 0, "the reader starts")) {
        return;
    }
    for (i = 0; i < 20000; i++) {
        rs64_widescreen_set_flight_lines(i & 1 ? 221.0f : 0.0f);
    }
    pthread_join(reader, NULL);
    checkf(worst == 0.0f, "the reader saw the scale %f", worst);
    rs64_widescreen_set_flight_lines(0.0f);
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(shown_lines_of_each_mode) {
    check(rs64_shown_lines(16, 0) == 221.0f, "a low resolution mission shows 221 lines");
    check(rs64_shown_lines(16, 1) == 229.0f, "a high resolution mission shows 229 lines");
}
