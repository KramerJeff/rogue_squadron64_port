#include "PR/ultratypes.h"
#include <PR/os_cont.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/page.h"
#include "../src/controls.h"
#include "../src/input/input.h"
#include "../src/overlay.h"
#include "../src/panel.h"
#include "../src/os/os_internal.h"
#include "../src/os/si.h"

#undef errno

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static OSContPad map(const RS64InputState *in) {
    OSContPad out;
    memset(&out, 0x55, sizeof(out));
    rs64_input_map(in, &out);
    return out;
}

TEST(neutral_gives_nothing) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    out = map(&in);
    check(out.button == 0, "neutral: no buttons");
    check(out.stick_x == 0 && out.stick_y == 0, "neutral: stick centred");
}

static void pad_button(u32 bit, u16 expect, const char *what) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.buttons = bit;
    out = map(&in);
    checkf(out.button == expect, "pad %s gives 0x%04x, want 0x%04x", what, out.button, expect);
    check(out.stick_x == 0 && out.stick_y == 0, "pad button leaves the stick centred");
}

static void key(u32 bit, u16 expect, s8 x, s8 y, const char *what) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.keys = bit;
    out = map(&in);
    checkf(out.button == expect && out.stick_x == x && out.stick_y == y,
           "key %s gives 0x%04x %d,%d, want 0x%04x %d,%d", what, out.button, out.stick_x, out.stick_y, expect, x, y);
}

TEST(pad_buttons) {
    pad_button(RS64_PAD_A, A_BUTTON, "A");
    pad_button(RS64_PAD_B, B_BUTTON, "B");
    pad_button(RS64_PAD_START, START_BUTTON, "START");
}

TEST(test_dpad_maps_to_n64_dpad) {
    pad_button(RS64_PAD_DPAD_UP, U_JPAD, "dpad up");
    pad_button(RS64_PAD_DPAD_DOWN, D_JPAD, "dpad down");
    pad_button(RS64_PAD_DPAD_LEFT, L_JPAD, "dpad left");
    pad_button(RS64_PAD_DPAD_RIGHT, R_JPAD, "dpad right");
}

TEST(test_x_maps_to_l) {
    pad_button(RS64_PAD_X, L_TRIG, "X");
}

TEST(test_unmapped_buttons_do_nothing) {
    pad_button(RS64_PAD_LB | RS64_PAD_Y | RS64_PAD_RB, 0, "LB, Y and RB");
}

static void step(u32 buttons, u32 keys, int expect_open, const char *what) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.buttons = buttons;
    in.keys = keys;
    out = map(&in);
    check(out.button == 0 && out.stick_x == 0 && out.stick_y == 0, "the panel keys reach the game as nothing");
    check(rs64_panel_open() == expect_open, what);
}

TEST(select_opens_panel_and_zeroes_pad) {
    int before = rs64_overlay_on();
    step(0, 0, 0, "released and closed first");
    step(RS64_PAD_BACK, 0, 1, "pressing Select opens the panel");
    step(RS64_PAD_BACK, 0, 1, "holding Select keeps it open");
    step(0, 0, 1, "releasing Select keeps it open");
    step(RS64_PAD_A | RS64_PAD_START, RS64_KEY_X, 1, "buttons while open go to the panel");
    step(0, 0, 1, "release");
    step(RS64_PAD_B, 0, 0, "B closes the panel");
    step(RS64_PAD_B, 0, 0, "B held after closing still reaches the game as nothing");
    step(0, 0, 0, "release");
    step(0, RS64_KEY_F3, 1, "pressing F3 opens the panel");
    step(0, 0, 1, "release");
    step(0, RS64_KEY_F3, 0, "pressing F3 again closes it");
    step(0, 0, 0, "release");
    check(rs64_overlay_on() == before, "Select no longer toggles the readout");
}

TEST(triggers) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.lt = 32767;
    out = map(&in);
    check(out.button == Z_TRIG, "left trigger gives Z");
    in.lt = 0;
    in.rt = 32767;
    out = map(&in);
    check(out.button == R_TRIG, "right trigger gives R");
    in.rt = 16000;
    out = map(&in);
    check(out.button == 0, "right trigger under half travel gives nothing");
    in.rt = 0;
    in.lt = 17000;
    out = map(&in);
    check(out.button == Z_TRIG, "left trigger past half travel gives Z");
}

TEST(right_stick) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.ry = -32768;
    out = map(&in);
    check(out.button == U_CBUTTONS, "right stick up gives C up");
    in.ry = 32767;
    out = map(&in);
    check(out.button == D_CBUTTONS, "right stick down gives C down");
    in.ry = 0;
    in.rx = -32768;
    out = map(&in);
    check(out.button == L_CBUTTONS, "right stick left gives C left");
    in.rx = 32767;
    out = map(&in);
    check(out.button == R_CBUTTONS, "right stick right gives C right");
    in.rx = 15000;
    out = map(&in);
    check(out.button == 0, "right stick under half deflection gives nothing");
    check(out.stick_x == 0 && out.stick_y == 0, "right stick leaves the N64 stick centred");
}

TEST(left_stick) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.lx = 32767;
    out = map(&in);
    check(out.stick_x == 80 && out.stick_y == 0, "full right gives stick_x 80");
    in.lx = -32768;
    out = map(&in);
    check(out.stick_x == -80, "full left gives stick_x -80");
    in.lx = 0;
    in.ly = -32768;
    out = map(&in);
    check(out.stick_y == 80 && out.stick_x == 0, "full up gives stick_y 80");
    in.ly = 32767;
    out = map(&in);
    check(out.stick_y == -80, "full down gives stick_y -80");
    in.lx = -32768;
    in.ly = -32768;
    out = map(&in);
    check(out.stick_x >= -80 && out.stick_x <= 80 && out.stick_y >= -80 && out.stick_y <= 80,
          "full square diagonal stays within 80");
    check(out.stick_x < 0 && out.stick_y > 0, "up-left diagonal points up and left");
    in.lx = 23170;
    in.ly = 23170;
    out = map(&in);
    check(out.stick_x > 0 && out.stick_x <= 80 && out.stick_y < 0 && out.stick_y >= -80,
          "round-gate diagonal stays within 80");
    check(out.button == 0, "left stick gives no buttons");
}

TEST(dead_zone) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.lx = 8000;
    in.ly = -8000;
    out = map(&in);
    check(out.stick_x == 0 && out.stick_y == 0, "stick at the dead zone edge gives 0");
    in.lx = -7999;
    in.ly = 3000;
    out = map(&in);
    check(out.stick_x == 0 && out.stick_y == 0, "stick inside the dead zone gives 0");
    in.lx = 9000;
    in.ly = 0;
    out = map(&in);
    check(out.stick_x > 0 && out.stick_x < 10, "stick just past the dead zone gives a small value");
}

TEST(keys) {
    key(RS64_KEY_X, A_BUTTON, 0, 0, "X");
    key(RS64_KEY_C, B_BUTTON, 0, 0, "C");
    key(RS64_KEY_A, Z_TRIG, 0, 0, "A");
    key(RS64_KEY_S, R_TRIG, 0, 0, "S");
    key(RS64_KEY_I, U_CBUTTONS, 0, 0, "I");
    key(RS64_KEY_J, L_CBUTTONS, 0, 0, "J");
    key(RS64_KEY_K, D_CBUTTONS, 0, 0, "K");
    key(RS64_KEY_L, R_CBUTTONS, 0, 0, "L");
    key(RS64_KEY_ENTER, START_BUTTON, 0, 0, "Enter");
    key(RS64_KEY_UP, 0, 0, 80, "up");
    key(RS64_KEY_DOWN, 0, 0, -80, "down");
    key(RS64_KEY_LEFT, 0, -80, 0, "left");
    key(RS64_KEY_RIGHT, 0, 80, 0, "right");
    key(RS64_KEY_LEFT | RS64_KEY_RIGHT, 0, 0, 0, "left and right");
    key(RS64_KEY_UP | RS64_KEY_RIGHT, 0, 80, 80, "up and right");
}

TEST(keys_and_pad_combine) {
    RS64InputState in;
    OSContPad out;
    memset(&in, 0, sizeof(in));
    in.buttons = RS64_PAD_A;
    in.keys = RS64_KEY_C | RS64_KEY_UP;
    in.lx = 32767;
    out = map(&in);
    check(out.button == (A_BUTTON | B_BUTTON), "keyboard buttons are added to the pad's");
    check(out.stick_x == 80 && out.stick_y == 80, "arrows set their axis, the pad keeps the other");
}

TEST(poll_without_device_is_connected_and_neutral) {
    OSContPad out;
    memset(&out, 0x55, sizeof(out));
    rs64_input_poll(&out);
    check(out.button == 0 && out.stick_x == 0 && out.stick_y == 0, "poll with no device is neutral");
    check(out.errno == 0, "poll with no device keeps the pad connected");
}

static void pressing_a(OSContPad *out) {
    out->button = A_BUTTON;
    out->stick_x = 12;
    out->stick_y = -34;
    out->errno = CONT_NO_RESPONSE_ERROR;
}

TEST(read_data_fills_port_0_from_the_hook) {
    OSContPad pads[MAXCONTROLLERS];
    int i;
    rs64_cont_read_hook = pressing_a;
    memset(pads, 0x55, sizeof(pads));
    osContGetReadData(pads);
    check(pads[0].button == A_BUTTON && pads[0].stick_x == 12 && pads[0].stick_y == -34, "port 0 comes from the hook");
    check(pads[0].errno == 0, "port 0 stays connected whatever the hook says");
    for (i = 1; i < MAXCONTROLLERS; i++) {
        check(pads[i].errno == CONT_NO_RESPONSE_ERROR && pads[i].button == 0, "ports 1-3 do not respond");
    }
    rs64_cont_read_hook = NULL;
    memset(pads, 0x55, sizeof(pads));
    osContGetReadData(pads);
    check(pads[0].errno == 0 && pads[0].button == 0 && pads[0].stick_x == 0, "no hook: port 0 connected and neutral");
}

TEST(start_moved_to_y) {
    RS64InputState in;
    OSContPad out;
    rs64_controls_reset();
    rs64_controls_bind(RS64_N64_START, RS64_SRC_Y);
    memset(&in, 0, sizeof(in));
    in.buttons = RS64_PAD_START;
    out = map(&in);
    check((out.button & START_BUTTON) == 0, "start moved: pad START does nothing");
    in.buttons = RS64_PAD_Y;
    out = map(&in);
    check((out.button & START_BUTTON) != 0, "start moved: pad Y gives START");
    in.buttons = 0;
    map(&in);
    in.buttons = RS64_PAD_BACK;
    map(&in);
    check(rs64_panel_open() == 1, "start moved: Select still opens the panel");
    in.buttons = 0;
    map(&in);
    in.buttons = RS64_PAD_BACK;
    map(&in);
    check(rs64_panel_open() == 0, "start moved: Select closes the panel");
    in.buttons = 0;
    map(&in);
    rs64_controls_reset();
}

TEST(lb_y_and_rb_give_the_game_nothing) {
    rs64_controls_reset();
    pad_button(RS64_PAD_LB, 0, "LB");
    pad_button(RS64_PAD_Y, 0, "Y");
    pad_button(RS64_PAD_RB, 0, "RB");
}

TEST(dpad_override) {
    rs64_controls_reset();
    rs64_controls_bind(RS64_N64_A, RS64_SRC_DPAD_UP);
    pad_button(RS64_PAD_DPAD_UP, A_BUTTON, "dpad up bound to A");
    pad_button(RS64_PAD_DPAD_DOWN, D_JPAD, "dpad down");
    rs64_controls_reset();
}

TEST(invert_y) {
    RS64InputState in;
    OSContPad out;
    rs64_controls_reset();
    memset(&in, 0, sizeof(in));
    in.ly = -32768;
    rs64_controls_set_invert_y(1);
    out = map(&in);
    check(out.stick_y == -80, "invert on: stick up gives -80");
    rs64_controls_set_invert_y(0);
    out = map(&in);
    check(out.stick_y == 80, "invert off: stick up gives 80");
    rs64_controls_set_invert_y(1);
    in.ly = 0;
    in.keys = RS64_KEY_UP;
    out = map(&in);
    check(out.stick_y == 80, "invert on: the up arrow still gives 80");
    rs64_controls_reset();
}

TEST(smooth_response_applies) {
    RS64InputState in;
    OSContPad out;
    int linear;
    rs64_controls_reset();
    memset(&in, 0, sizeof(in));
    in.lx = 16000;
    linear = rs64_controls_stick(16000);
    rs64_controls_set_response(RS64_RESPONSE_SMOOTH);
    out = map(&in);
    check(out.stick_x == rs64_controls_stick(16000), "smooth: stick_x follows the controls module");
    check(out.stick_x < linear, "smooth: less than linear at 16000");
    rs64_controls_reset();
}

static int tap_page(u32 buttons, u32 keys) {
    RS64InputState in;
    int before = rs64_bottom_page();
    memset(&in, 0, sizeof(in));
    map(&in);
    in.buttons = buttons;
    in.keys = keys;
    map(&in);
    map(&in);
    memset(&in, 0, sizeof(in));
    map(&in);
    return rs64_bottom_page() != before;
}

TEST(page_button_switches_the_bottom_page) {
    rs64_controls_reset();
    rs64_bottom_page_allow(1, 1);
    check(tap_page(RS64_PAD_RB, 0), "RB switches the page once");
    check(tap_page(0, RS64_KEY_TAB), "Tab switches it back");
    check(!tap_page(0, RS64_KEY_TAB | RS64_KEY_ALT), "Alt+Tab leaves the page alone");
    check(tap_page(RS64_PAD_LB, 0), "LB switches it too");
    pad_button(RS64_PAD_LB, 0, "LB presses no N64 button");
    check(!tap_page(RS64_PAD_X | RS64_PAD_Y, 0), "other buttons do not");
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_X);
    check(!tap_page(RS64_PAD_RB, 0), "rebound: RB no longer switches");
    check(tap_page(RS64_PAD_X, 0), "rebound: X does");
    pad_button(RS64_PAD_X, 0, "X bound to the page");
    pad_button(RS64_PAD_RB, L_TRIG, "RB after the swap");
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_DPAD_UP);
    pad_button(RS64_PAD_DPAD_UP, 0, "a D-pad direction bound to the page");
    key(RS64_KEY_TAB, 0, 0, 0, "Tab");
    rs64_controls_reset();
}

TEST(letting_go_of_alt_first_does_not_switch) {
    RS64InputState in;
    int before;
    rs64_controls_reset();
    rs64_bottom_page_allow(1, 1);
    memset(&in, 0, sizeof(in));
    map(&in);
    before = rs64_bottom_page();
    in.keys = RS64_KEY_TAB | RS64_KEY_ALT;
    map(&in);
    in.keys = RS64_KEY_TAB;
    map(&in);
    check(rs64_bottom_page() == before, "Tab was not pressed on its own");
    in.keys = 0;
    map(&in);
}

TEST(page_button_is_swallowed_by_the_panel) {
    RS64InputState in;
    int before;
    rs64_controls_reset();
    rs64_bottom_page_allow(1, 1);
    memset(&in, 0, sizeof(in));
    map(&in);
    before = rs64_bottom_page();
    in.buttons = RS64_PAD_BACK;
    map(&in);
    check(rs64_panel_open(), "the panel is open");
    check(!tap_page(RS64_PAD_RB, 0) && !tap_page(0, RS64_KEY_TAB), "neither RB nor Tab switches while it is open");
    in.buttons = RS64_PAD_BACK;
    map(&in);
    check(!rs64_panel_open(), "the panel is closed");
    in.buttons = RS64_PAD_RB;
    map(&in);
    map(&in);
    check(rs64_bottom_page() == before, "still swallowed until everything is let go");
    in.buttons = 0;
    map(&in);
    check(tap_page(RS64_PAD_RB, 0), "then RB works again");
}

int main(void) {
    rs64_controls_reset();
    return rs64_test_run();
}

static int tap_look(u32 buttons) {
    RS64InputState in;
    int before = rs64_settings_get(RS64_SET_LOOK);

    memset(&in, 0, sizeof(in));
    map(&in);
    in.buttons = buttons;
    map(&in);
    map(&in);
    memset(&in, 0, sizeof(in));
    map(&in);
    return rs64_settings_get(RS64_SET_LOOK) != before;
}

TEST(look_button_swaps_the_look) {
    rs64_settings_reset();
    check(tap_look(RS64_PAD_Y), "Y swaps the look once");
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "to REMASTER");
    check(tap_look(RS64_PAD_Y), "Y swaps it back");
    check(!tap_look(RS64_PAD_X | RS64_PAD_A), "other buttons do not");
    pad_button(RS64_PAD_Y, 0, "Y sends no N64 button");
    rs64_settings_reset();
    rs64_controls_bind(RS64_N64_LOOK, RS64_SRC_X);
    check(!tap_look(RS64_PAD_Y), "moved to X: Y does nothing");
    check(tap_look(RS64_PAD_X), "moved to X: X swaps");
    rs64_settings_reset();
}

TEST(look_button_is_swallowed_by_the_panel) {
    RS64InputState in;

    rs64_settings_reset();
    memset(&in, 0, sizeof(in));
    map(&in);
    in.buttons = RS64_PAD_BACK;
    map(&in);
    check(rs64_panel_open(), "the panel is open");
    check(!tap_look(RS64_PAD_Y), "Y does nothing with the panel open");
    while (rs64_panel_page() != RS64_PANEL_CONTROLS) {
        tap_look(RS64_PAD_RB);
    }
    tap_look(RS64_PAD_DPAD_DOWN);
    tap_look(RS64_PAD_A);
    check(rs64_panel_capturing(), "the first row waits for a button");
    check(!tap_look(RS64_PAD_Y), "Y is only the new binding");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_Y, "and is bound");
    memset(&in, 0, sizeof(in));
    in.buttons = RS64_PAD_BACK;
    map(&in);
    memset(&in, 0, sizeof(in));
    map(&in);
    check(!rs64_panel_open(), "the panel is closed");
    rs64_settings_reset();
}
