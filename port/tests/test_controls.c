#include "PR/ultratypes.h"
#include <stdio.h>
#include <string.h>

#include "../src/controls.h"

#include "rs64_test.h"

static int old_scale(int v) {
    int mag = v < 0 ? -v : v;
    int out;
    if (mag <= 8000) {
        return 0;
    }
    if (mag > 32767) {
        mag = 32767;
    }
    out = ((mag - 8000) * 80 + (32767 - 8000) / 2) / (32767 - 8000);
    return v < 0 ? -out : out;
}

TEST(startup_state_is_default) {
    static const Rs64Source expected[RS64_N64_COUNT] = {
        RS64_SRC_A,     RS64_SRC_B,     RS64_SRC_LT,      RS64_SRC_X,       RS64_SRC_RT,
        RS64_SRC_START, RS64_SRC_RS_UP, RS64_SRC_RS_DOWN, RS64_SRC_RS_LEFT, RS64_SRC_RS_RIGHT,
        RS64_SRC_RB,    RS64_SRC_LB,    RS64_SRC_Y,
    };
    int i;
    for (i = 0; i < RS64_N64_COUNT; i++) {
        check(rs64_controls_binding((Rs64N64Button)i) == expected[i], "startup binding");
    }
    check(rs64_controls_dead_zone_step() == 3, "startup dead zone step");
    check(rs64_controls_response() == RS64_RESPONSE_LINEAR, "startup response");
    check(rs64_controls_invert_y() == 0, "startup invert");
}

TEST(defaults_match_today) {
    rs64_controls_reset();
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_A, "default A");
    check(rs64_controls_binding(RS64_N64_B) == RS64_SRC_B, "default B");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "default Z");
    check(rs64_controls_binding(RS64_N64_L) == RS64_SRC_X, "default L");
    check(rs64_controls_binding(RS64_N64_R) == RS64_SRC_RT, "default R");
    check(rs64_controls_binding(RS64_N64_START) == RS64_SRC_START, "default START");
    check(rs64_controls_binding(RS64_N64_CU) == RS64_SRC_RS_UP, "default C-UP");
    check(rs64_controls_binding(RS64_N64_CD) == RS64_SRC_RS_DOWN, "default C-DOWN");
    check(rs64_controls_binding(RS64_N64_CL) == RS64_SRC_RS_LEFT, "default C-LEFT");
    check(rs64_controls_binding(RS64_N64_CR) == RS64_SRC_RS_RIGHT, "default C-RIGHT");
    check(rs64_controls_binding(RS64_N64_PAGE_BACK) == RS64_SRC_LB, "default page back");
    check(rs64_controls_binding(RS64_N64_LOOK) == RS64_SRC_Y, "default look toggle");
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_RB, "default bottom page");
    check(rs64_controls_dead_zone_step() == 3, "default step");
    check(rs64_controls_dead_zone() == 8000, "default dead zone");
    check(rs64_controls_response() == RS64_RESPONSE_LINEAR, "default response");
    check(rs64_controls_invert_y() == 0, "default invert");
}

TEST(bind_swaps) {
    rs64_controls_reset();
    rs64_controls_bind(RS64_N64_A, RS64_SRC_B);
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_B, "swap: A has B");
    check(rs64_controls_binding(RS64_N64_B) == RS64_SRC_A, "swap: B has A");
}

TEST(bind_from_unbound_unbinds_old) {
    rs64_controls_reset();
    rs64_controls_bind(RS64_N64_A, RS64_SRC_DPAD_UP);
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_DPAD_UP, "unbound: A has D-UP");
    check(rs64_controls_bound_to(RS64_SRC_A) == RS64_N64_COUNT, "unbound: old source free");
}

TEST(page_button_swaps_and_resets_like_the_others) {
    rs64_controls_reset();
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_LT);
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_LT, "page takes LT");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_RB, "Z gets RB in exchange");
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_DPAD_UP);
    check(rs64_controls_bound_to(RS64_SRC_LT) == RS64_N64_COUNT, "a free input is just taken");
    rs64_controls_reset();
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_RB && rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT,
          "reset gives RB and LT back");
}

TEST(every_button_bound_after_random_binds) {
    unsigned seed = 12345;
    int i;
    int b;
    int s;
    rs64_controls_reset();
    for (i = 0; i < 1000; i++) {
        seed = seed * 1103515245u + 12345u;
        b = (int)((seed >> 16) % RS64_N64_COUNT);
        seed = seed * 1103515245u + 12345u;
        s = (int)((seed >> 16) % RS64_SRC_COUNT);
        rs64_controls_bind((Rs64N64Button)b, (Rs64Source)s);
    }
    for (b = 0; b < RS64_N64_COUNT; b++) {
        check(rs64_controls_binding((Rs64N64Button)b) != RS64_SRC_NONE, "random: button bound");
    }
    for (s = 0; s < RS64_SRC_COUNT; s++) {
        int n = 0;
        for (b = 0; b < RS64_N64_COUNT; b++) {
            if (rs64_controls_binding((Rs64N64Button)b) == (Rs64Source)s) {
                n++;
            }
        }
        check(n <= 1, "random: source drives at most one button");
    }
}

TEST(stick_linear_matches_today) {
    int v;
    int bad = 0;
    rs64_controls_reset();
    for (v = -32768; v <= 32767; v++) {
        if (rs64_controls_stick(v) != old_scale(v)) {
            bad++;
        }
    }
    check(bad == 0, "linear stick equals old scale_axis everywhere");
}

TEST(stick_smooth_keeps_ends) {
    int linear16;
    int linear24;
    rs64_controls_reset();
    linear16 = rs64_controls_stick(16000);
    linear24 = rs64_controls_stick(24000);
    rs64_controls_set_response(RS64_RESPONSE_SMOOTH);
    check(rs64_controls_stick(8000) == 0, "smooth: zero at the edge");
    check(rs64_controls_stick(32767) == 80, "smooth: full at max");
    check(rs64_controls_stick(-32768) == -80, "smooth: full negative");
    check(rs64_controls_stick(16000) < linear16, "smooth below linear at 16000");
    check(rs64_controls_stick(24000) < linear24, "smooth below linear at 24000");
    rs64_controls_reset();
}

TEST(dead_zone_steps) {
    static const int expect[RS64_DEAD_ZONE_STEPS] = {1638, 3277, 4915, 8000, 11469};
    int i;
    rs64_controls_reset();
    for (i = 0; i < RS64_DEAD_ZONE_STEPS; i++) {
        rs64_controls_set_dead_zone_step(i);
        check(rs64_controls_dead_zone_step() == i, "step stored");
        check(rs64_controls_dead_zone() == expect[i], "step value");
    }
    rs64_controls_set_dead_zone_step(2);
    rs64_controls_set_dead_zone_step(9);
    check(rs64_controls_dead_zone_step() == 2, "step 9 ignored");
    rs64_controls_set_dead_zone_step(-1);
    check(rs64_controls_dead_zone_step() == 2, "step -1 ignored");
    check(strcmp(rs64_controls_dead_zone_label(0), "5%") == 0, "label 0");
    check(strcmp(rs64_controls_dead_zone_label(3), "24%") == 0, "label 3");
    check(strcmp(rs64_controls_dead_zone_label(4), "35%") == 0, "label 4");
    rs64_controls_reset();
}

TEST(first_new_and_held) {
    RS64InputState now;
    RS64InputState before;
    memset(&now, 0, sizeof(now));
    memset(&before, 0, sizeof(before));
    now.lt = 16383;
    check(!rs64_controls_source_held(&now, RS64_SRC_LT), "LT 16383 not held");
    now.lt = 16384;
    check(rs64_controls_source_held(&now, RS64_SRC_LT), "LT 16384 held");
    memset(&now, 0, sizeof(now));
    now.ry = -16384;
    check(rs64_controls_source_held(&now, RS64_SRC_RS_UP), "right stick up held");
    now.ry = -16383;
    check(!rs64_controls_source_held(&now, RS64_SRC_RS_UP), "right stick up not held");
    memset(&now, 0, sizeof(now));
    before.buttons = RS64_PAD_A;
    now.buttons = RS64_PAD_A | RS64_PAD_X;
    check(rs64_controls_first_new(&now, &before) == RS64_SRC_X, "first new is X");
    now.buttons = RS64_PAD_A;
    check(rs64_controls_first_new(&now, &before) == RS64_SRC_NONE, "nothing new");
    now.buttons = RS64_PAD_A | RS64_PAD_Y | RS64_PAD_X;
    check(rs64_controls_first_new(&now, &before) == RS64_SRC_X, "lowest new wins");
}

TEST(names) {
    check(strcmp(rs64_controls_button_name(RS64_N64_CU), "C-UP") == 0, "button name");
    check(strcmp(rs64_controls_source_name(RS64_SRC_NONE), "--") == 0, "none name");
    check(strcmp(rs64_controls_source_name(RS64_SRC_DPAD_DOWN), "D-DOWN") == 0, "source name");
    check(strcmp(rs64_controls_source_key(RS64_SRC_NONE), "none") == 0, "none key");
    check(strcmp(rs64_controls_source_key(RS64_SRC_RS_RIGHT), "rs_right") == 0, "source key");
    check(rs64_controls_n64_bit(RS64_N64_A) == A_BUTTON, "A bit");
    check(rs64_controls_n64_bit(RS64_N64_CR) == R_CBUTTONS, "C-RIGHT bit");
    check(rs64_controls_n64_bit(RS64_N64_PAGE) == 0, "the page button is no N64 button");
    check(strcmp(rs64_controls_button_name(RS64_N64_PAGE), "BOTTOM PAGE") == 0, "page button name");
    check(rs64_controls_n64_bit(RS64_N64_PAGE_BACK) == 0, "the page back button is no N64 button");
    check(strcmp(rs64_controls_button_name(RS64_N64_PAGE_BACK), "PAGE BACK") == 0, "page back button name");
    check(rs64_controls_n64_bit(RS64_N64_LOOK) == 0, "the look toggle is no N64 button");
    check(strcmp(rs64_controls_button_name(RS64_N64_LOOK), "LOOK TOGGLE") == 0, "look toggle name");
}
