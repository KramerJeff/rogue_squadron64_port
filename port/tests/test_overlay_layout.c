#include <stdio.h>
#include <string.h>

#include "../src/overlay.h"
#include "../src/settings.h"

#include "rs64_test.h"

static void place_target(int w, int h, int tw, int th, int *x, int *y, int *pw, int *ph) {
    *x = *y = *pw = *ph = -1;
    rs64_overlay_place(w, h, tw, th, x, y, pw, ph);
    printf("%dx%d: panel at %d,%d size %dx%d\n", w, h, *x, *y, *pw, *ph);
    check(*pw > 0 && *ph > 0, "the panel has a size");
    check(*pw % RS64_OVERLAY_W == 0 && *pw / RS64_OVERLAY_W == *ph / RS64_OVERLAY_H && *ph % RS64_OVERLAY_H == 0,
          "the panel is a whole multiple of the font panel");
    check(*x >= 0 && *y >= 0 && *x + *pw <= w && *y + *ph <= h, "the panel is inside the screen");
}

static void place(int w, int h, int *x, int *y, int *pw, int *ph) {
    place_target(w, h, 320, 240, x, y, pw, ph);
}

TEST(test_toggle) {
    check(!rs64_overlay_on(), "the display starts off");
    rs64_overlay_toggle();
    check(rs64_overlay_on(), "a toggle turns it on");
    rs64_overlay_toggle();
    check(!rs64_overlay_on(), "a second toggle turns it off");
    rs64_overlay_set(1);
    check(rs64_overlay_on(), "set turns it on");
    rs64_overlay_set(0);
}

TEST(test_thor_screen_uses_right_bar) {
    int x, y, pw, ph;
    place(2400, 1080, &x, &y, &pw, &ph);
    check(x >= 1920, "2400x1080: the panel is right of the picture (x >= 1920)");
}

TEST(test_1080p_uses_right_bar) {
    int x, y, pw, ph;
    place(1920, 1080, &x, &y, &pw, &ph);
    check(x >= 1680, "1920x1080: the panel is right of the picture (x >= 1680)");
}

TEST(test_square_screen_uses_top_right_corner) {
    int x, y, pw, ph;
    place(1080, 1080, &x, &y, &pw, &ph);
    check(x + pw >= 1080 - 64 && y <= 64, "1080x1080: the panel is in the top-right corner");
}

TEST(test_exact_4_3_uses_top_right_corner) {
    int x, y, pw, ph;
    place(960, 720, &x, &y, &pw, &ph);
    check(x + pw >= 960 - 64 && y <= 64, "960x720: the panel is in the top-right corner");
}

TEST(test_panel_follows_the_target_not_the_setting) {
    int x, y, pw, ph;
    rs64_settings_set(RS64_SET_WIDESCREEN, RS64_WIDE_16_9);
    place_target(2400, 1080, 1440, 1080, &x, &y, &pw, &ph);
    check(x >= 1920 && pw == RS64_OVERLAY_W * 5, "16:9 setting, 4:3 target: the panel uses the 4:3 picture's bar");
    place_target(2400, 1080, 1920, 1080, &x, &y, &pw, &ph);
    check(x >= 2160, "16:9 setting, 16:9 target: the panel is right of the 16:9 picture");
    rs64_settings_set(RS64_SET_WIDESCREEN, RS64_WIDE_OFF);
}

TEST(test_lines) {
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    char lines[RS64_OVERLAY_LINES][16];

    rs64_overlay_lines(&s, lines);
    check(strcmp(lines[0], "FPS 60") == 0, "line 1 is FPS 60");
    check(strcmp(lines[1], "AVG 16.7") == 0, "line 2 is AVG 16.7");
    check(strcmp(lines[2], "MAX 50.0") == 0, "line 3 is MAX 50.0");
    check(strcmp(lines[3], "DRAW 5.0") == 0, "line 4 is DRAW 5.0");
    s.worst_ms = 12345.6;
    s.fps = 1234;
    rs64_overlay_lines(&s, lines);
    check(strcmp(lines[2], "MAX 999.9") == 0, "a huge time is capped at 999.9");
    check(strcmp(lines[0], "FPS 999") == 0, "a huge rate is capped at 999");
}

TEST(test_every_character_has_a_glyph) {
    const char *chars = "0123456789.FPSAVGMXDRW";
    unsigned char rows[RS64_OVERLAY_GLYPH_H];
    size_t i;

    for (i = 0; i < strlen(chars); i++) {
        int lit = 0;
        int r;
        check(rs64_overlay_glyph(chars[i], rows), "a known character has a glyph");
        for (r = 0; r < RS64_OVERLAY_GLYPH_H; r++) {
            lit |= rows[r];
        }
        checkf(lit, "glyph '%c' is blank", chars[i]);
    }
    check(rs64_overlay_glyph(' ', rows) && (rows[0] | rows[3] | rows[6]) == 0, "space is blank");
    check(!rs64_overlay_glyph('~', rows), "an unknown character has no glyph");
}

TEST(test_render_draws_text_on_black) {
    static unsigned char rgba[RS64_OVERLAY_W * RS64_OVERLAY_H * 4];
    Rs64FrameStats s = {60, 16.7, 16.7, 5.0};
    int lit = 0;
    int edge_lit = 0;
    int opaque = 1;
    int i;

    memset(rgba, 0x55, sizeof(rgba));
    rs64_overlay_render(&s, rgba);
    for (i = 0; i < RS64_OVERLAY_W * RS64_OVERLAY_H; i++) {
        int x = i % RS64_OVERLAY_W;
        int y = i / RS64_OVERLAY_W;
        int on = rgba[i * 4] != 0 || rgba[i * 4 + 1] != 0 || rgba[i * 4 + 2] != 0;
        opaque &= rgba[i * 4 + 3] == 255;
        lit += on;
        if (on && (x == 0 || y == 0 || x == RS64_OVERLAY_W - 1 || y == RS64_OVERLAY_H - 1)) {
            edge_lit++;
        }
    }
    check(opaque, "every panel pixel is opaque");
    check(lit > 50, "the text lights pixels");
    check(edge_lit == 0, "the panel's edge stays black");
}
