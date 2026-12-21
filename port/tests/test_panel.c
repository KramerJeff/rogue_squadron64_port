#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/controls.h"
#include "../src/font.h"
#include "../src/input/input.h"
#include "../src/panel.h"
#include "../src/settings.h"

#undef errno

static int failures;
static int pause_calls;
static int pause_last;
static int pause_ones;
static int pause_zeros;
static int stub_paused;
static int stub_requested;

void rs64_game_request_pause(int pause) {
    stub_requested = pause != 0;
    pause_calls++;
    pause_last = pause;
    if (pause) {
        pause_ones++;
    } else {
        pause_zeros++;
    }
}

int rs64_game_paused(void) {
    return stub_paused;
}

int rs64_game_pause_requested(void) {
    return stub_requested;
}

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static void feed_state(u32 buttons, u32 keys, s16 lx) {
    RS64InputState s;
    memset(&s, 0, sizeof(s));
    s.buttons = buttons;
    s.keys = keys;
    s.lx = lx;
    rs64_panel_input(&s);
}

static void feed(u32 buttons, u32 keys) {
    feed_state(buttons, keys, 0);
}

static void tap(u32 buttons, u32 keys) {
    feed(buttons, keys);
    feed(0, 0);
}

static void clear_calls(void) {
    pause_calls = 0;
    pause_ones = 0;
    pause_zeros = 0;
    pause_last = -1;
}

static long long fake_ms;

static long long fake_now(void) {
    return fake_ms;
}

static void start(void) {
    rs64_panel_now_ms = fake_now;
    fake_ms = 1000;
    feed(0, 0);
    if (rs64_panel_capturing()) {
        tap(RS64_PAD_BACK, 0);
    }
    if (rs64_panel_open()) {
        tap(RS64_PAD_B, 0);
    }
    feed(0, 0);
    rs64_settings_set_path(NULL);
    rs64_settings_reset();
    stub_paused = 0;
    stub_requested = 0;
    clear_calls();
}

static void open_panel(void) {
    tap(RS64_PAD_BACK, 0);
    tap(RS64_PAD_LB, 0);
}

static void go_to(Rs64Setting s) {
    int i;
    for (i = 0; i < RS64_SET_COUNT && rs64_panel_selected() != (int)s; i++) {
        tap(RS64_PAD_DPAD_DOWN, 0);
    }
}

static void go_ctl(int row) {
    int i;
    for (i = 0; i < RS64_PANEL_CONTROL_ROWS && rs64_panel_selected() != row; i++) {
        tap(RS64_PAD_DPAD_DOWN, 0);
    }
}

static void open_controls(void) {
    open_panel();
    tap(RS64_PAD_RB, 0);
}

static void select_opens_and_pauses(void) {
    start();
    feed(RS64_PAD_BACK, 0);
    feed(0, 0);
    check(rs64_panel_open() == 1, "Select opens the panel");
    check(pause_calls == 1 && pause_last == 1, "opening asks for one pause");
}

static void select_again_closes_and_resumes(void) {
    start();
    open_panel();
    clear_calls();
    tap(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "Select again closes the panel");
    check(pause_calls == 1 && pause_last == 0, "closing resumes the game");
}

static void b_closes(void) {
    start();
    open_panel();
    tap(RS64_PAD_B, 0);
    check(rs64_panel_open() == 0, "B closes the panel");
    open_panel();
    tap(0, RS64_KEY_C);
    check(rs64_panel_open() == 0, "key C closes the panel");
    tap(0, RS64_KEY_F3);
    check(rs64_panel_open() == 1, "F3 opens the panel");
    tap(0, RS64_KEY_F3);
    check(rs64_panel_open() == 0, "F3 closes the panel");
}

static void panel_close_keeps_game_paused_if_it_was(void) {
    start();
    stub_paused = 1;
    stub_requested = 1;
    open_panel();
    check(rs64_panel_open() == 1, "opens while the game is paused");
    clear_calls();
    tap(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "closes while the game is paused");
    check(pause_zeros == 0, "closing leaves an already paused game paused");
}

static void lagging_pause_still_resumes_on_close(void) {
    start();
    stub_paused = 1;
    open_panel();
    check(rs64_panel_open() == 1, "opens while a resume is still on its way");
    clear_calls();
    tap(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "closes");
    check(pause_zeros == 1, "the panel resumes the pause it asked for even if the game had not resumed yet");
}

static void held_select_does_not_reopen(void) {
    start();
    feed(RS64_PAD_BACK, 0);
    feed(0, 0);
    check(rs64_panel_open() == 1, "first press opens");
    feed(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "second press closes");
    feed(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "holding Select does not reopen");
    check(pause_ones == 1 && pause_zeros == 1, "one pause and one resume");
}

static void down_wraps(void) {
    start();
    open_panel();
    go_to(RS64_SET_FRAME_TIMES);
    check(rs64_panel_selected() == 6, "reached row 6");
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(rs64_panel_selected() == 0, "down from row 6 wraps to row 0");
    tap(0, RS64_KEY_UP);
    check(rs64_panel_selected() == 6, "up from row 0 wraps to row 6");
    tap(0, RS64_KEY_DOWN);
    check(rs64_panel_selected() == 0, "key down moves the selection");
}

static void right_and_a_step_value_left_steps_back(void) {
    start();
    open_panel();
    go_to(RS64_SET_DRAW_DISTANCE);
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == 1, "right steps to 1");
    tap(RS64_PAD_A, 0);
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == 2, "A steps to 2");
    tap(0, RS64_KEY_RIGHT);
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == 0, "key right wraps to 0");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == 2, "left wraps back to 2");
    tap(0, RS64_KEY_X);
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == 0, "key X steps up");
    tap(0, RS64_KEY_LEFT);
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == 2, "key left steps down");
}

static void input_swallowed_until_release_after_close(void) {
    start();
    check(rs64_panel_swallowing() == 0, "closed and released: nothing swallowed");
    feed(RS64_PAD_BACK, 0);
    check(rs64_panel_swallowing() == 1, "swallowing while open");
    feed(0, 0);
    feed(RS64_PAD_B, 0);
    check(rs64_panel_open() == 0, "B closes");
    check(rs64_panel_swallowing() == 1, "still swallowing while B is held");
    feed(0, RS64_KEY_UP);
    check(rs64_panel_swallowing() == 1, "still swallowing while a key is held");
    feed_state(0, 0, 20000);
    check(rs64_panel_swallowing() == 1, "still swallowing while the stick is pushed");
    feed_state(0, 0, 3000);
    check(rs64_panel_swallowing() == 0, "released: input reaches the game again");
}

static void lines_show_values(void) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    size_t n;
    start();
    open_panel();
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_B, 0);
    rs64_settings_set(RS64_SET_WIDESCREEN, RS64_WIDE_16_9);
    rs64_panel_lines(lines);
    n = strlen(lines[3]);
    check(strcmp(lines[0], "LB [GRAPHICS] CONTROLS RB") == 0, "row 0 is the header");
    check(strstr(lines[3], "WIDESCREEN") != NULL, "line 3 names widescreen");
    check(n == RS64_PANEL_COLUMNS && strcmp(lines[3] + n - 4, "16:9") == 0, "line 3 ends 16:9");
    check(strcmp(lines[RS64_SET_COUNT + 2], "SELECT OR B TO CLOSE") == 0, "last row is the hint");
    check(strncmp(lines[1], "> ", 2) == 0 && strncmp(lines[2], "  ", 2) == 0, "the selected row has the marker");
}

static void restart_note_for_hd(void) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    rs64_panel_lines(lines);
    check(strstr(lines[6], "RESTART") == NULL, "no restart note while HD matches startup");
    rs64_settings_set(RS64_SET_HD_TEXTURES, 1);
    rs64_panel_lines(lines);
    check(strstr(lines[6], "HD TEXTURES") != NULL, "line 6 is HD textures");
    check(strstr(lines[6], "RESTART") != NULL, "line 6 notes the restart");
}

static void close_saves_only_when_changed(void) {
    char dir[512];
    char path[600];
    const char *base = getenv("TMPDIR");
    FILE *f;
    if (base == NULL) {
        base = "/tmp";
    }
    snprintf(dir, sizeof(dir), "%s/rs64_panel_XXXXXX", base);
    if (mkdtemp(dir) == NULL) {
        fprintf(stderr, "cannot make a temp dir\n");
        exit(1);
    }
    snprintf(path, sizeof(path), "%s/settings.ini", dir);
    start();
    rs64_settings_set_path(path);
    open_panel();
    tap(RS64_PAD_B, 0);
    f = fopen(path, "rb");
    check(f == NULL, "no file after closing without a change");
    if (f != NULL) {
        fclose(f);
    }
    open_panel();
    go_to(RS64_SET_FRAME_TIMES);
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_B, 0);
    f = fopen(path, "rb");
    check(f != NULL, "a file after closing with a change");
    if (f != NULL) {
        fclose(f);
    }
    remove(path);
    rmdir(dir);
    rs64_settings_set_path(NULL);
}

static void place_case(int w, int h) {
    int x;
    int y;
    int pw;
    int ph;
    rs64_panel_place(w, h, &x, &y, &pw, &ph);
    check(x >= 0 && y >= 0 && x + pw <= w && y + ph <= h, "the box is inside the surface");
    check(pw >= RS64_PANEL_W && ph >= rs64_panel_height(), "the scale is at least 1");
    check(pw % RS64_PANEL_W == 0 && ph % rs64_panel_height() == 0 && pw / RS64_PANEL_W == ph / rs64_panel_height(),
          "the scale is a whole number");
    check(abs((x + pw / 2) - w / 2) <= 1 && abs((y + ph / 2) - h / 2) <= 1, "the box is centred");
}

static void panel_place_follows_size(void) {
    int x;
    int y;
    int pw;
    int big;
    int ph;
    start();
    place_case(2400, 1080);
    place_case(320, 240);
    rs64_panel_place(2400, 1080, &x, &y, &pw, &ph);
    big = pw;
    rs64_panel_place(320, 240, &x, &y, &pw, &ph);
    check(big > pw, "a bigger surface gets a bigger box");
}

static void font_has_every_label_char(void) {
    unsigned char rows[7];
    const char *extra = "LB [GRAPHICS] CONTROLS RB SELECT OR B TO CLOSE RESTART > 0123456789.:-%PRESS... TO CANCEL";
    int i;
    int v;
    const char *p;
    for (p = extra; *p; p++) {
        check(rs64_font_glyph(*p, rows), "fixed text has glyphs");
    }
    for (i = 0; i < RS64_SET_COUNT; i++) {
        for (p = rs64_settings_label((Rs64Setting)i); *p; p++) {
            check(rs64_font_glyph(*p, rows), "label has glyphs");
        }
        for (v = 0; v < rs64_settings_values((Rs64Setting)i); v++) {
            for (p = rs64_settings_value_label((Rs64Setting)i, v); *p; p++) {
                check(rs64_font_glyph(*p, rows), "value has glyphs");
            }
        }
    }
    check(!rs64_font_glyph('a', rows), "lower case has no glyph");
}

static void hidden_option_is_skipped(void) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int x;
    int y;
    int pw;
    int ph;
    int full_ph;
    start();
    rs64_panel_place(320, 240, &x, &y, &pw, &full_ph);
    rs64_panel_set_hidden(RS64_SET_ANTI_ALIASING, 1);
    open_panel();
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(rs64_panel_selected() == RS64_SET_WIDESCREEN, "the hidden option is skipped");
    rs64_panel_lines(lines);
    check(strstr(lines[2], "WIDESCREEN") != NULL, "the hidden option is left out of the lines");
    check(strcmp(lines[RS64_SET_COUNT + 1], "SELECT OR B TO CLOSE") == 0, "the hint moves up a row");
    rs64_panel_place(320, 240, &x, &y, &pw, &ph);
    check(ph < full_ph, "the box shrinks");
    rs64_panel_set_hidden(RS64_SET_ANTI_ALIASING, 0);
    tap(RS64_PAD_B, 0);
}

static void pages_switch_with_lb_rb(void) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    open_panel();
    check(rs64_panel_page() == RS64_PANEL_PAGE_GRAPHICS, "opens on graphics");
    go_to(RS64_SET_FRAME_TIMES);
    tap(RS64_PAD_RB, 0);
    check(rs64_panel_page() == RS64_PANEL_PAGE_CONTROLS, "RB shows controls");
    rs64_panel_lines(lines);
    check(strcmp(lines[0], "LB GRAPHICS [CONTROLS] RB") == 0, "controls header");
    go_ctl(4);
    tap(RS64_PAD_LB, 0);
    check(rs64_panel_page() == RS64_PANEL_PAGE_GRAPHICS, "LB shows graphics");
    check(rs64_panel_selected() == RS64_SET_FRAME_TIMES, "graphics selection kept");
    tap(RS64_PAD_RB, 0);
    check(rs64_panel_selected() == 4, "controls selection kept");
}

static void controls_rows_render(void) {
    static unsigned char rgba[RS64_PANEL_W * RS64_PANEL_H * 4];
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    unsigned char rows[7];
    size_t n;
    int i;
    const char *p;
    start();
    open_controls();
    rs64_panel_lines(lines);
    n = strlen(lines[3]);
    check(n >= 2 && strcmp(lines[3] + n - 2, "LT") == 0, "the Z row ends in LT");
    n = strlen(lines[10]);
    check(n >= 7 && strcmp(lines[10] + n - 7, "R-RIGHT") == 0, "the C-RIGHT row ends in R-RIGHT");
    n = strlen(lines[11]);
    check(strstr(lines[11], "STICK DEAD ZONE") != NULL && strcmp(lines[11] + n - 3, "24%") == 0,
          "the dead zone row ends in 24%");
    check(strstr(lines[12], "LINEAR") != NULL, "response row");
    check(strstr(lines[13], "OFF") != NULL, "invert row");
    check(strstr(lines[14], "RESET CONTROLS") != NULL, "reset row");
    for (i = 0; i < RS64_PANEL_LINES; i++) {
        check(strlen(lines[i]) <= RS64_PANEL_COLUMNS, "no line is longer than the box");
        for (p = lines[i]; *p; p++) {
            check(rs64_font_glyph(*p, rows), "controls text has glyphs");
        }
    }
    check(rs64_panel_height() > 0, "the controls box has a height");
    rs64_panel_render(rgba);
}

static void capture_binds_fresh_press(void) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    check(rs64_panel_capturing() == 1, "A starts a capture");
    tap(RS64_PAD_X, 0);
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_X, "Z is bound to X");
    check(rs64_panel_capturing() == 0, "the capture ends");
    check(rs64_controls_bound_to(RS64_SRC_LT) == RS64_N64_COUNT, "LT is freed");
}

static void capture_ignores_the_press_that_started_it(void) {
    int i;
    start();
    open_controls();
    go_ctl(RS64_N64_A);
    feed(RS64_PAD_A, 0);
    for (i = 0; i < 3; i++) {
        feed(RS64_PAD_A, 0);
    }
    check(rs64_panel_capturing() == 1, "still capturing while A is held");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_A, "A stays on A");
}

static void capture_two_at_once_picks_lowest(void) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    feed(RS64_PAD_Y | RS64_PAD_LB, 0);
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_Y, "the lowest source wins");
    check(rs64_panel_capturing() == 0, "the capture ends");
}

static void capture_cancel_select(void) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_BACK, 0);
    check(rs64_panel_capturing() == 0, "Select cancels");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "binding unchanged");
    check(rs64_panel_open() == 1, "the panel stays open");
    tap(RS64_PAD_A, 0);
    check(rs64_panel_capturing() == 1, "capture starts again");
    tap(0, RS64_KEY_F3);
    check(rs64_panel_capturing() == 0 && rs64_panel_open() == 1, "F3 cancels too");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "binding still unchanged");
}

static void capture_timeout(void) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    fake_ms += 4999;
    feed(0, 0);
    check(rs64_panel_capturing() == 1, "still capturing before 5 seconds");
    fake_ms += 1;
    feed(0, 0);
    check(rs64_panel_capturing() == 0, "times out at 5 seconds");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "binding unchanged");
}

static void capture_shows_prompt(void) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    rs64_panel_lines(lines);
    check(strstr(lines[3], "PRESS...") != NULL, "the row prompts");
    check(strstr(lines[RS64_PANEL_LINES - 1], "SELECT TO CANCEL") != NULL, "the footer says how to cancel");
    tap(RS64_PAD_B, 0);
    check(rs64_panel_open() == 1, "B is a source during capture, not close");
}

static void reset_row(void) {
    char dir[512];
    char path[600];
    const char *base = getenv("TMPDIR");
    FILE *f;
    if (base == NULL) {
        base = "/tmp";
    }
    snprintf(dir, sizeof(dir), "%s/rs64_panel_XXXXXX", base);
    if (mkdtemp(dir) == NULL) {
        fprintf(stderr, "cannot make a temp dir\n");
        exit(1);
    }
    snprintf(path, sizeof(path), "%s/settings.ini", dir);
    start();
    rs64_controls_bind(RS64_N64_Z, RS64_SRC_X);
    rs64_settings_set_path(path);
    open_controls();
    go_ctl(RS64_PANEL_CONTROL_ROWS - 1);
    tap(RS64_PAD_A, 0);
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "Z is back on LT");
    tap(RS64_PAD_B, 0);
    f = fopen(path, "rb");
    check(f != NULL, "closing saves");
    if (f != NULL) {
        fclose(f);
    }
    remove(path);
    rmdir(dir);
    rs64_settings_set_path(NULL);
}

static void navigation_survives_any_layout(void) {
    start();
    rs64_controls_bind(RS64_N64_START, RS64_SRC_Y);
    rs64_controls_bind(RS64_N64_B, RS64_SRC_X);
    open_panel();
    check(rs64_panel_open() == 1, "opens");
    tap(RS64_PAD_B, 0);
    check(rs64_panel_open() == 0, "B closes by its fixed role");
    open_panel();
    check(rs64_panel_open() == 1, "Select still opens");
}

static void value_rows_step(void) {
    start();
    open_controls();
    go_ctl(RS64_N64_COUNT + 1);
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_controls_response() == RS64_RESPONSE_SMOOTH, "right gives SMOOTH");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_controls_response() == RS64_RESPONSE_LINEAR, "right again gives LINEAR");
    go_ctl(RS64_N64_COUNT);
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(rs64_controls_dead_zone_step() == 2, "left lowers the dead zone");
    go_ctl(RS64_N64_COUNT + 2);
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_controls_invert_y() == 1, "right turns invert on");
}

int main(void) {
    select_opens_and_pauses();
    select_again_closes_and_resumes();
    b_closes();
    panel_close_keeps_game_paused_if_it_was();
    lagging_pause_still_resumes_on_close();
    held_select_does_not_reopen();
    down_wraps();
    right_and_a_step_value_left_steps_back();
    input_swallowed_until_release_after_close();
    lines_show_values();
    restart_note_for_hd();
    close_saves_only_when_changed();
    panel_place_follows_size();
    font_has_every_label_char();
    hidden_option_is_skipped();
    pages_switch_with_lb_rb();
    controls_rows_render();
    capture_binds_fresh_press();
    capture_ignores_the_press_that_started_it();
    capture_two_at_once_picks_lowest();
    capture_cancel_select();
    capture_timeout();
    capture_shows_prompt();
    reset_row();
    navigation_survives_any_layout();
    value_rows_step();
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("test_panel: ok\n");
    return 0;
}
