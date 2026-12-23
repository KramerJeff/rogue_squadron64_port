#include <string.h>

#include "../src/look_toggle.h"
#include "../src/settings.h"

#include "rs64_test.h"

static long long fake_ms = 5000;

static long long fake_now(void) {
    return fake_ms;
}

long long (*rs64_panel_now_ms)(void) = fake_now;

static int look(void) {
    return rs64_settings_get(RS64_SET_LOOK);
}

static int label_is(const char *want) {
    const char *got = rs64_look_toggle_label();

    return got != NULL && strcmp(got, want) == 0;
}

static void start(void) {
    fake_ms += 10000;
    rs64_look_toggle_input(0, 0);
    rs64_settings_reset();
}

TEST(no_label_before_a_press) {
    check(rs64_look_toggle_label() == NULL, "nothing to show at the start");
}

TEST(one_press_swaps_once) {
    int i;

    start();
    for (i = 0; i < 10; i++) {
        rs64_look_toggle_input(1, 0);
        check(look() == RS64_LOOK_REMASTER, "holding swaps once");
    }
    rs64_look_toggle_input(0, 0);
    check(look() == RS64_LOOK_REMASTER, "letting go swaps nothing");
    rs64_look_toggle_input(1, 0);
    check(look() == RS64_LOOK_N64, "the next press swaps back");
}

TEST(a_swallowed_press_does_nothing) {
    start();
    rs64_look_toggle_input(1, 1);
    rs64_look_toggle_input(1, 0);
    check(look() == RS64_LOOK_N64, "a press the panel took does not act later");
    check(rs64_look_toggle_label() == NULL, "and shows no label");
}

TEST(label_shows_for_a_second) {
    start();
    rs64_look_toggle_input(1, 0);
    check(label_is("REMASTER"), "the label names the new look");
    fake_ms += 999;
    check(label_is("REMASTER"), "still there at 999 ms");
    fake_ms += 1;
    check(rs64_look_toggle_label() == NULL, "gone at 1000 ms");
    rs64_look_toggle_input(0, 0);
    rs64_look_toggle_input(1, 0);
    check(label_is("N64"), "swapping back says N64");
}

TEST(custom_is_called_remaster) {
    start();
    rs64_settings_set(RS64_SET_LOOK_GRADING, 1);
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_CUSTOM);
    rs64_look_toggle_input(1, 0);
    check(label_is("N64"), "CUSTOM swaps to N64");
    rs64_look_toggle_input(0, 0);
    rs64_look_toggle_input(1, 0);
    check(look() == RS64_LOOK_CUSTOM && label_is("REMASTER"), "and back to CUSTOM, shown as REMASTER");
}
