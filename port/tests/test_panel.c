#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/bottom/page.h"
#include "../src/controls.h"
#include "../src/font.h"
#include "../src/input/input.h"
#include "../src/panel.h"
#include "../src/settings.h"

#undef errno

#include "rs64_test.h"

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

TEST(select_opens_and_pauses) {
    start();
    feed(RS64_PAD_BACK, 0);
    feed(0, 0);
    check(rs64_panel_open() == 1, "Select opens the panel");
    check(pause_calls == 1 && pause_last == 1, "opening asks for one pause");
}

TEST(select_again_closes_and_resumes) {
    start();
    open_panel();
    clear_calls();
    tap(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "Select again closes the panel");
    check(pause_calls == 1 && pause_last == 0, "closing resumes the game");
}

TEST(b_closes) {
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

TEST(panel_close_keeps_game_paused_if_it_was) {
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

TEST(lagging_pause_still_resumes_on_close) {
    start();
    stub_paused = 1;
    open_panel();
    check(rs64_panel_open() == 1, "opens while a resume is still on its way");
    clear_calls();
    tap(RS64_PAD_BACK, 0);
    check(rs64_panel_open() == 0, "closes");
    check(pause_zeros == 1, "the panel resumes the pause it asked for even if the game had not resumed yet");
}

TEST(held_select_does_not_reopen) {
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

TEST(down_wraps) {
    start();
    open_panel();
    go_to(RS64_SET_MEDAL_PAGE);
    check(rs64_panel_selected() == 11, "reached row 11");
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(rs64_panel_selected() == 0, "down from row 11 wraps to row 0");
    tap(0, RS64_KEY_UP);
    check(rs64_panel_selected() == 11, "up from row 0 wraps to row 11");
    tap(0, RS64_KEY_DOWN);
    check(rs64_panel_selected() == 0, "key down moves the selection");
}

TEST(right_and_a_step_value_left_steps_back) {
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

TEST(input_swallowed_until_release_after_close) {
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

TEST(lines_show_values) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    size_t n;
    start();
    open_panel();
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_B, 0);
    rs64_settings_set(RS64_SET_WIDESCREEN, RS64_WIDE_16_9);
    rs64_panel_lines(lines);
    n = strlen(lines[4]);
    check(strcmp(lines[0], "LB [GRAPHICS] CONTROLS LOOK RB") == 0, "row 0 is the header");
    check(strstr(lines[4], "WIDESCREEN") != NULL, "line 4 names widescreen");
    check(n == RS64_PANEL_COLUMNS && strcmp(lines[4] + n - 4, "16:9") == 0, "line 4 ends 16:9");
    check(strcmp(lines[RS64_SET_LOOK + 2], "SELECT OR B TO CLOSE") == 0, "last row is the hint");
    check(strncmp(lines[1], "> ", 2) == 0 && strncmp(lines[2], "  ", 2) == 0, "the selected row has the marker");
}

TEST(restart_note_for_hd) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    rs64_panel_lines(lines);
    check(strstr(lines[7], "RESTART") == NULL, "no restart note while HD matches startup");
    rs64_settings_set(RS64_SET_HD_TEXTURES, 1);
    rs64_panel_lines(lines);
    check(strstr(lines[7], "HD TEXTURES") != NULL, "line 7 is HD textures");
    check(strstr(lines[7], "RESTART") != NULL, "line 7 notes the restart");
}

TEST(menu_art_row_applies_at_once) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int sel;
    start();
    open_panel();
    go_to(RS64_SET_MENU_ART);
    rs64_panel_text(lines, &sel);
    check(strcmp(lines[10], "> MENU ART                WIDE") == 0, "the row follows PERFORMANCE LOG and shows WIDE");
    check(sel == 10, "it can be selected");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_ORIGINAL, "right gives ORIGINAL at once");
    rs64_panel_lines(lines);
    check(strcmp(lines[10], "> MENU ART            ORIGINAL") == 0, "the row shows ORIGINAL, with no restart note");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_WIDE, "left gives WIDE back");
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_B, 0);
}

TEST(supersampling_row_applies_at_once) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int sel;
    start();
    open_panel();
    go_to(RS64_SET_SUPERSAMPLING);
    rs64_panel_text(lines, &sel);
    check(strcmp(lines[3], "> SUPERSAMPLING            OFF") == 0, "the row follows ANTI-ALIASING and shows OFF");
    check(sel == 3, "it can be selected");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_ON, "right gives ON at once");
    rs64_panel_lines(lines);
    check(strcmp(lines[3], "> SUPERSAMPLING             ON") == 0, "the row shows ON, with no restart note");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_OFF, "left gives OFF back");
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_B, 0);
}

TEST(performance_log_row_turns_on_at_once) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int sel;
    start();
    open_panel();
    go_to(RS64_SET_PERFORMANCE_LOG);
    rs64_panel_text(lines, &sel);
    check(strcmp(lines[9], "> PERFORMANCE LOG          OFF") == 0, "the row follows FRAME TIMES and shows OFF");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_settings_get(RS64_SET_PERFORMANCE_LOG) == 1, "right gives ON at once");
    rs64_panel_lines(lines);
    check(strcmp(lines[9], "> PERFORMANCE LOG           ON") == 0, "the row shows ON, with no restart note");
    tap(RS64_PAD_DPAD_LEFT, 0);
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_BACK, 0);
}

TEST(texture_filter_row_applies_at_once) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int sel;
    start();
    open_panel();
    go_to(RS64_SET_TEXTURE_FILTER);
    rs64_panel_text(lines, &sel);
    check(strcmp(lines[11], "> TEXTURE FILTER           N64") == 0, "the row follows MENU ART and shows N64");
    check(sel == 11, "it can be selected");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_SHARP, "right gives SHARP at once");
    rs64_panel_lines(lines);
    check(strcmp(lines[11], "> TEXTURE FILTER         SHARP") == 0, "the row shows SHARP, with no restart note");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_N64, "left gives N64 back");
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_B, 0);
}

TEST(medal_page_row_is_on_and_turns_off) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int sel;
    start();
    rs64_bottom_page_allow(1);
    rs64_bottom_page_press();
    open_panel();
    go_to(RS64_SET_MEDAL_PAGE);
    rs64_panel_text(lines, &sel);
    check(strcmp(lines[12], "> MEDAL PAGE                ON") == 0, "the row follows TEXTURE FILTER and shows ON");
    check(sel == 12, "it can be selected");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_OFF, "right gives OFF at once");
    rs64_panel_lines(lines);
    check(strcmp(lines[12], "> MEDAL PAGE               OFF") == 0, "the row shows OFF, with no restart note");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON, "left gives ON back");
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "and OFF put the bottom back on its first page");
    rs64_bottom_page_allow(0);
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_B, 0);
}

TEST(page_button_row_captures_and_swaps) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    open_controls();
    go_ctl(RS64_N64_PAGE);
    rs64_panel_lines(lines);
    check(strcmp(lines[11], "> BOTTOM PAGE               RB") == 0, "the row follows C-RIGHT and shows RB");
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_LB, 0);
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_LB, "the page button takes LB");
    check(rs64_controls_binding(RS64_N64_L) == RS64_SRC_RB, "L takes RB");
    check(rs64_panel_page() == RS64_PANEL_PAGE_CONTROLS, "the capture press does not step the panel page");
    tap(RS64_PAD_B, 0);
}

TEST(look_toggle_row_follows_the_page_button) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    open_controls();
    go_ctl(RS64_N64_LOOK);
    rs64_panel_lines(lines);
    check(strcmp(lines[12], "> LOOK TOGGLE                Y") == 0, "the row follows BOTTOM PAGE and shows Y");
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_X, 0);
    check(rs64_controls_binding(RS64_N64_LOOK) == RS64_SRC_X, "it can be moved to X");
    tap(RS64_PAD_B, 0);
}

TEST(close_saves_only_when_changed) {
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

TEST(panel_place_follows_size) {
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

TEST(panel_fits_320x240) {
    int x;
    int y;
    int pw;
    int ph;
    int i;
    start();
    open_panel();
    for (i = 0; i < 3; i++) {
        rs64_panel_place(320, 240, &x, &y, &pw, &ph);
        check(pw == 187, "the box is 187 wide at scale 1");
        check(x >= 0 && y >= 0 && x + pw <= 320 && y + ph <= 240, "every page fits 320x240");
        tap(RS64_PAD_RB, 0);
    }
}

TEST(thor_scale_is_still_4) {
    int x;
    int y;
    int pw;
    int ph;
    int i;
    start();
    open_panel();
    for (i = 0; i < 3; i++) {
        rs64_panel_place(2400, 1080, &x, &y, &pw, &ph);
        check(pw == 187 * 4 && ph == rs64_panel_height() * 4, "every page is drawn at scale 4 on the Thor");
        tap(RS64_PAD_RB, 0);
    }
}

TEST(font_has_every_label_char) {
    unsigned char rows[7];
    const char *extra = "LB [GRAPHICS] CONTROLS LOOK RB SELECT OR B TO CLOSE RESTART > 0123456789.:-%PRESS... TO CANCEL";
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

TEST(hidden_option_is_skipped) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int x;
    int y;
    int pw;
    int ph;
    int full_ph;
    start();
    open_panel();
    rs64_panel_place(320, 240, &x, &y, &pw, &full_ph);
    rs64_panel_set_hidden(RS64_SET_ANTI_ALIASING, 1);
    go_to(RS64_SET_RESOLUTION);
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(rs64_panel_selected() == RS64_SET_SUPERSAMPLING, "the hidden option is skipped");
    rs64_panel_lines(lines);
    check(strstr(lines[2], "SUPERSAMPLING") != NULL, "the hidden option is left out of the lines");
    check(strcmp(lines[RS64_SET_LOOK + 1], "SELECT OR B TO CLOSE") == 0, "the hint moves up a row");
    rs64_panel_place(320, 240, &x, &y, &pw, &ph);
    check(ph < full_ph, "the box shrinks");
    rs64_panel_set_hidden(RS64_SET_ANTI_ALIASING, 0);
    tap(RS64_PAD_B, 0);
}

TEST(graphics_page_has_no_look_rows) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int sel;
    int i;
    int s;
    start();
    open_panel();
    check(rs64_panel_text(lines, &sel) == RS64_SET_LOOK + 3, "title, the graphics rows, gap and hint");
    check(rs64_panel_height() == (RS64_SET_LOOK + 3) * 9 - 2 + 2 * RS64_PANEL_MARGIN, "the box has no room for more");
    for (i = 1; i < RS64_PANEL_LINES; i++) {
        for (s = RS64_SET_LOOK; s < RS64_SET_COUNT; s++) {
            check(strstr(lines[i], rs64_settings_label((Rs64Setting)s)) == NULL, "no look row on GRAPHICS");
        }
    }
    for (i = 0; i < RS64_SET_COUNT; i++) {
        tap(RS64_PAD_DPAD_DOWN, 0);
        check(rs64_panel_selected() < RS64_SET_LOOK, "no look row can be selected on GRAPHICS");
    }
}

TEST(pages_switch_with_lb_rb) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    start();
    open_panel();
    check(rs64_panel_page() == RS64_PANEL_PAGE_GRAPHICS, "opens on graphics");
    go_to(RS64_SET_FRAME_TIMES);
    tap(RS64_PAD_RB, 0);
    check(rs64_panel_page() == RS64_PANEL_PAGE_CONTROLS, "RB shows controls");
    rs64_panel_lines(lines);
    check(strcmp(lines[0], "LB GRAPHICS [CONTROLS] LOOK RB") == 0, "controls header");
    go_ctl(4);
    tap(RS64_PAD_LB, 0);
    check(rs64_panel_page() == RS64_PANEL_PAGE_GRAPHICS, "LB shows graphics");
    check(rs64_panel_selected() == RS64_SET_FRAME_TIMES, "graphics selection kept");
    tap(RS64_PAD_RB, 0);
    check(rs64_panel_selected() == 4, "controls selection kept");
}

TEST(page_step_stops_at_the_ends) {
    int i;
    start();
    open_panel();
    tap(RS64_PAD_LB, 0);
    check(rs64_panel_page() == 0, "LB on the first page stays there");
    for (i = 1; i < RS64_PANEL_PAGES; i++) {
        tap(RS64_PAD_RB, 0);
        check(rs64_panel_page() == i, "RB moves one page right");
    }
    tap(RS64_PAD_RB, 0);
    check(rs64_panel_page() == RS64_PANEL_PAGES - 1, "RB on the last page stays there");
    for (i = RS64_PANEL_PAGES - 2; i >= 0; i--) {
        tap(RS64_PAD_LB, 0);
        check(rs64_panel_page() == i, "LB moves one page left");
    }
}

TEST(controls_rows_render) {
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
    n = strlen(lines[13]);
    check(strstr(lines[13], "STICK DEAD ZONE") != NULL && strcmp(lines[13] + n - 3, "24%") == 0,
          "the dead zone row ends in 24%");
    check(strstr(lines[14], "LINEAR") != NULL, "response row");
    check(strstr(lines[15], "OFF") != NULL, "invert row");
    check(strstr(lines[16], "RESET CONTROLS") != NULL, "reset row");
    for (i = 0; i < RS64_PANEL_LINES; i++) {
        check(strlen(lines[i]) <= RS64_PANEL_COLUMNS, "no line is longer than the box");
        for (p = lines[i]; *p; p++) {
            check(rs64_font_glyph(*p, rows), "controls text has glyphs");
        }
    }
    check(rs64_panel_height() > 0, "the controls box has a height");
}

TEST(capture_binds_fresh_press) {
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

TEST(capture_ignores_the_press_that_started_it) {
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

TEST(capture_two_at_once_picks_lowest) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    feed(RS64_PAD_Y | RS64_PAD_LB, 0);
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_Y, "the lowest source wins");
    check(rs64_panel_capturing() == 0, "the capture ends");
}

TEST(capture_cancel_select) {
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

TEST(capture_timeout) {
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

TEST(capture_shows_prompt) {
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

TEST(reset_row) {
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

TEST(navigation_survives_any_layout) {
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

TEST(value_rows_step) {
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
