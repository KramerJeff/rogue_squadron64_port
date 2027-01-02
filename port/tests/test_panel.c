#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/bottom/page.h"
#include "../src/controls.h"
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
static int stub_quiet;

void rs64_game_request_pause(int pause) {
    stub_requested = pause != 0;
    stub_quiet = 0;
    pause_calls++;
    pause_last = pause;
    if (pause) {
        pause_ones++;
    } else {
        pause_zeros++;
    }
}

void rs64_game_request_preview(void) {
    stub_requested = 0;
    stub_quiet = 1;
}

static unsigned fake_frame;

static unsigned fake_frames(void) {
    return fake_frame;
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
        tap(RS64_PAD_BACK, 0);
    }
    feed(0, 0);
    rs64_settings_set_path(NULL);
    rs64_settings_reset();
    stub_paused = 0;
    stub_requested = 0;
    stub_quiet = 0;
    rs64_panel_frames = NULL;
    clear_calls();
}

static Rs64PanelView view;

static const Rs64PanelView *see(void) {
    rs64_panel_view(&view);
    return &view;
}

static void open_panel(void) {
    int i;
    tap(RS64_PAD_BACK, 0);
    for (i = 0; i < RS64_PANEL_PAGES; i++) {
        tap(RS64_PAD_LB, 0);
    }
}

static void open_page(int page) {
    open_panel();
    while (rs64_panel_page() < page) {
        tap(RS64_PAD_RB, 0);
    }
}

static void go(const char *label) {
    int i;
    for (i = 0; i < RS64_PANEL_ROWS + 1; i++) {
        see();
        if (view.selected >= 0 && strcmp(view.rows[view.selected].label, label) == 0) {
            return;
        }
        tap(RS64_PAD_DPAD_DOWN, 0);
    }
    checkf(0, "there is a row %s", label);
}

static void go_ctl(int row) {
    int i;
    for (i = 0; i < RS64_PANEL_ROWS + 1 && see()->selected != row; i++) {
        tap(RS64_PAD_DPAD_DOWN, 0);
    }
}

static void open_controls(void) {
    open_page(RS64_PANEL_CONTROLS);
}

static int shows(const char *label, const char *value) {
    int i;
    see();
    for (i = 0; i < view.count; i++) {
        if (strcmp(view.rows[i].label, label) == 0) {
            return strcmp(view.rows[i].value, value) == 0;
        }
    }
    return 0;
}

static int profile_is(const char *name) {
    return strcmp(see()->profile, name) == 0;
}

static void temp_path(char dir[512], char path[600]) {
    const char *base = getenv("TMPDIR");
    snprintf(dir, 512, "%s/rs64_panel_XXXXXX", base != NULL ? base : "/tmp");
    if (mkdtemp(dir) == NULL) {
        fprintf(stderr, "cannot make a temp dir\n");
        exit(1);
    }
    snprintf(path, 600, "%s/settings.ini", dir);
}

static int exists(const char *path) {
    return access(path, F_OK) == 0;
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

TEST(opens_on_the_profile_row) {
    start();
    open_panel();
    go("Widescreen");
    tap(RS64_PAD_B, 0);
    tap(RS64_PAD_BACK, 0);
    see();
    check(view.selected == RS64_PANEL_PROFILE_ROW && view.mode == RS64_PANEL_LIST, "the profile row is selected");
    check(strcmp(view.profile, "N64") == 0, "a new player is on N64");
    check(strcmp(view.help, "Built in. Changing a setting makes a copy for you.") == 0, "the help says it is built in");
}

TEST(left_and_right_switch_profile_at_once) {
    start();
    open_panel();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(profile_is("Remaster") && rs64_settings_get(RS64_SET_ANTI_ALIASING) == RS64_AA_4X, "right loads Remaster");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(profile_is("N64") && rs64_settings_get(RS64_SET_ANTI_ALIASING) == RS64_AA_OFF, "left goes back");
    tap(RS64_PAD_A, 0);
    check(profile_is("Remaster"), "A steps too");
}

TEST(rows_of_every_page) {
    static const char *const names[] = {"Picture", "Performance", "Look", "Controls", "Second screen"};
    static const char *const picture[] = {"Resolution", "Widescreen", "Anti-aliasing", "Supersampling",
                                          "Distant textures", "HD textures", "Menu art"};
    int i;
    start();
    open_panel();
    see();
    check(view.count == 7, "seven rows on Picture");
    for (i = 0; i < 7; i++) {
        checkf(strcmp(view.rows[i].label, picture[i]) == 0, "row %d is %s", i, picture[i]);
    }
    for (i = 0; i < RS64_PANEL_PAGES; i++) {
        checkf(rs64_panel_page() == i && strcmp(rs64_panel_page_name(i), names[i]) == 0, "page %d is %s", i, names[i]);
        tap(RS64_PAD_RB, 0);
    }
    check(rs64_panel_page() == RS64_PANEL_PAGES - 1, "RB stops at the last page");
    check(shows("Performance page", "On") && shows("Medal page", "On") && shows("Bottom logo", "On") && view.count == 6,
          "the second screen page");
    open_page(RS64_PANEL_PERFORMANCE);
}

TEST(performance_page) {
    start();
    open_page(RS64_PANEL_PERFORMANCE);
    check(shows("Frame rate", "30") && shows("Draw distance", "N64") && shows("Ship detail", "High") && shows("Frame times", "Off") &&
              shows("Performance log", "Off") && view.count == 5,
          "its five rows");
}

TEST(down_and_up_wrap_over_the_profile_row) {
    start();
    open_page(RS64_PANEL_SECOND_SCREEN);
    tap(RS64_PAD_DPAD_UP, 0);
    check(see()->selected == 5, "up from the profile row is the last row");
    tap(0, RS64_KEY_DOWN);
    check(see()->selected == RS64_PANEL_PROFILE_ROW, "down from the last row is the profile row");
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(see()->selected == 0, "then the first row");
    tap(RS64_PAD_LB, 0);
    check(see()->selected == RS64_PANEL_PROFILE_ROW, "a new page starts on the profile row");
}

TEST(right_and_a_step_value_left_steps_back) {
    start();
    open_page(RS64_PANEL_PERFORMANCE);
    go("Draw distance");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(shows("Draw distance", "Far"), "right");
    tap(RS64_PAD_A, 0);
    check(shows("Draw distance", "Max"), "A");
    tap(0, RS64_KEY_RIGHT);
    check(shows("Draw distance", "N64"), "the key wraps");
    tap(RS64_PAD_DPAD_LEFT, 0);
    check(shows("Draw distance", "Max") && rs64_settings_get(RS64_SET_DRAW_DISTANCE) == RS64_DIST_MAX, "left wraps back");
}

TEST(changing_a_built_in_says_where_the_change_went) {
    start();
    open_panel();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    go("Anti-aliasing");
    tap(RS64_PAD_DPAD_LEFT, 0);
    see();
    check(strcmp(view.profile, "Profile 1") == 0 && shows("Anti-aliasing", "2x"), "a copy holds the change");
    check(strcmp(view.help, "Remaster stays as it is. Your change is in Profile 1.") == 0, "and it says so");
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(strstr(see()->help, "Draws larger") != NULL, "the next press brings the help back");
    tap(RS64_PAD_LB, 0);
    tap(RS64_PAD_DPAD_UP, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_DPAD_LEFT, 0);
}

TEST(shared_rows_leave_a_built_in_alone) {
    start();
    open_page(RS64_PANEL_PERFORMANCE);
    go("Frame times");
    tap(RS64_PAD_A, 0);
    check(profile_is("N64") && rs64_settings_get(RS64_SET_FRAME_TIMES) == 1, "Frame times makes no copy");
    tap(RS64_PAD_RB, 0);
    tap(RS64_PAD_RB, 0);
    go("Invert Y");
    tap(RS64_PAD_A, 0);
    check(profile_is("N64") && rs64_controls_invert_y() == 1, "nor do the controls");
}

TEST(a_full_list_refuses) {
    int i;
    start();
    for (i = 0; i < RS64_PROFILES_OWN_MAX; i++) {
        rs64_profile_copy();
    }
    rs64_profile_select(RS64_PROFILE_N64);
    open_panel();
    go("Resolution");
    tap(RS64_PAD_A, 0);
    check(profile_is("N64") && shows("Resolution", "Full"), "nothing changed");
    check(strcmp(view.help, "All 6 of your profiles are in use. Delete one first.") == 0, "and it says why");
}

TEST(profile_menu_of_a_built_in) {
    start();
    open_panel();
    tap(RS64_PAD_X, 0);
    see();
    check(view.mode == RS64_PANEL_MENU && view.count == 1 && strcmp(view.rows[0].label, "Copy to a new profile") == 0,
          "it can only be copied");
    check(strcmp(view.help, "N64 is built in, so it cannot be renamed or deleted.") == 0, "and it says why");
    tap(RS64_PAD_B, 0);
    check(rs64_panel_open() && see()->mode == RS64_PANEL_LIST, "B goes back to the list");
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_A, 0);
    check(profile_is("Profile 1") && view.mode == RS64_PANEL_LIST && strcmp(view.help, "Made Profile 1.") == 0, "copied");
}

TEST(rename_with_the_pad) {
    int i;
    start();
    rs64_profile_copy();
    open_panel();
    tap(RS64_PAD_X, 0);
    check(see()->count == 3, "copy, rename and delete");
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_A, 0);
    see();
    check(view.mode == RS64_PANEL_RENAME && strcmp(view.name, "Profile 1    ") == 0 && view.cursor == 0, "the name to edit");
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(see()->name[0] == 'Q', "down is the next letter");
    tap(RS64_PAD_DPAD_UP, 0);
    tap(RS64_PAD_DPAD_UP, 0);
    check(see()->name[0] == 'O', "up the one before");
    for (i = 0; i < 20; i++) {
        tap(RS64_PAD_DPAD_RIGHT, 0);
    }
    check(see()->cursor == RS64_PROFILE_NAME_MAX - 1, "right stops at the last letter");
    tap(RS64_PAD_DPAD_UP, 0);
    check(see()->name[12] == '9', "up from a space is 9");
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_A, 0);
    check(profile_is("Orofile 1") && view.mode == RS64_PANEL_LIST, "A saves it");
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_B, 0);
    check(profile_is("Orofile 1") && rs64_panel_open(), "B leaves it as it was");
}

static void start_rename(void) {
    start();
    rs64_profile_copy();
    open_panel();
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(!rs64_panel_typing(), "no typing in the profile menu");
    tap(RS64_PAD_A, 0);
    check(rs64_panel_typing(), "a rename takes typing");
}

TEST(typing_replaces_the_name) {
    start_rename();
    rs64_panel_type("M");
    check(strcmp(see()->name, "M            ") == 0 && view.cursor == 1, "the first letter starts a new name");
    rs64_panel_type("y TV-\xC3\xA9 2");
    check(strcmp(see()->name, "My TV 2      ") == 0 && view.cursor == 7, "letters, digits and spaces go in");
    rs64_panel_type_key(RS64_PANEL_KEY_ERASE);
    check(strcmp(see()->name, "My TV        ") == 0 && view.cursor == 6, "Backspace takes the last one out");
    rs64_panel_type_key(RS64_PANEL_KEY_SAVE);
    check(profile_is("My TV") && see()->mode == RS64_PANEL_LIST, "Enter saves it with its capitals");
    check(!rs64_panel_typing(), "and typing ends");
    rs64_panel_type("x");
    rs64_panel_type_key(RS64_PANEL_KEY_ERASE);
    check(profile_is("My TV"), "typing outside a rename does nothing");
}

TEST(backspace_first_edits_the_end_of_the_name) {
    start_rename();
    rs64_panel_type_key(RS64_PANEL_KEY_ERASE);
    rs64_panel_type("7");
    rs64_panel_type_key(RS64_PANEL_KEY_SAVE);
    check(profile_is("Profile 7"), "only the last letter changed");
}

TEST(typing_goes_in_at_the_cursor) {
    start_rename();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    rs64_panel_type("x");
    check(strcmp(see()->name, "Pxrofile 1   ") == 0 && view.cursor == 2, "typed between two letters");
    rs64_panel_type_key(RS64_PANEL_KEY_CANCEL);
    check(profile_is("Profile 1") && see()->mode == RS64_PANEL_LIST && rs64_panel_open(), "Escape leaves the name");
}

TEST(a_full_name_takes_no_more_letters) {
    start_rename();
    rs64_panel_type("abcdefghijklmnop");
    check(strcmp(see()->name, "abcdefghijklm") == 0 && view.cursor == 12, "thirteen letters fit");
    rs64_panel_type_key(RS64_PANEL_KEY_ERASE);
    check(strcmp(see()->name, "abcdefghijkl ") == 0 && view.cursor == 12, "Backspace takes the thirteenth out");
    rs64_panel_type_key(RS64_PANEL_KEY_SAVE);
    check(profile_is("Abcdefghijkl"), "a name starts with a capital");
}

TEST(an_empty_name_is_not_saved) {
    int i;
    start_rename();
    for (i = 0; i < 20; i++) {
        rs64_panel_type_key(RS64_PANEL_KEY_ERASE);
    }
    check(strcmp(see()->name, "             ") == 0 && view.cursor == 0, "all of it erased");
    rs64_panel_type_key(RS64_PANEL_KEY_SAVE);
    check(profile_is("Profile 1") && see()->mode == RS64_PANEL_LIST, "the old name stays");
}

TEST(typed_keys_are_not_buttons) {
    start_rename();
    feed(0, RS64_KEY_X);
    feed(0, 0);
    feed(0, RS64_KEY_C);
    feed(0, 0);
    feed(0, RS64_KEY_A | RS64_KEY_S);
    feed(0, 0);
    check(see()->mode == RS64_PANEL_RENAME, "X, C, A and S are only letters here");
    tap(0, RS64_KEY_RIGHT);
    check(see()->cursor == 1, "the arrows still move");
    rs64_panel_type_key(RS64_PANEL_KEY_SAVE);
    feed(0, RS64_KEY_ENTER);
    check(see()->mode == RS64_PANEL_LIST, "the Enter that saved does not open the profile menu");
    feed(0, 0);
    tap(0, RS64_KEY_ENTER);
    check(see()->mode == RS64_PANEL_MENU, "the next one does");
}

TEST(the_key_that_chose_rename_is_not_typed) {
    start();
    rs64_profile_copy();
    open_panel();
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    feed(0, RS64_KEY_X);
    rs64_panel_type("x");
    feed(0, RS64_KEY_X);
    rs64_panel_type("x");
    check(strcmp(see()->name, "Profile 1    ") == 0, "the held X types nothing");
    feed(0, 0);
    rs64_panel_type("x");
    check(see()->name[0] == 'x' && view.name[1] == ' ', "after it is let go X is a letter");
}

TEST(holding_down_runs_through_the_letters) {
    start();
    rs64_profile_copy();
    open_panel();
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_A, 0);
    feed(RS64_PAD_DPAD_DOWN, 0);
    fake_ms += 399;
    feed(RS64_PAD_DPAD_DOWN, 0);
    check(see()->name[0] == 'Q', "one step before 400 ms");
    fake_ms += 1;
    feed(RS64_PAD_DPAD_DOWN, 0);
    check(see()->name[0] == 'R', "a second at 400 ms");
    fake_ms += 80;
    feed(RS64_PAD_DPAD_DOWN, 0);
    check(see()->name[0] == 'S', "then every 80 ms");
    feed(0, 0);
    fake_ms += 1000;
    feed(0, 0);
    check(see()->name[0] == 'S', "letting go stops it");
}

TEST(delete_asks_first) {
    start();
    rs64_profile_copy();
    open_panel();
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_DPAD_UP, 0);
    tap(RS64_PAD_A, 0);
    see();
    check(view.mode == RS64_PANEL_DELETE && view.selected == 0 && strcmp(view.rows[0].label, "Keep it") == 0 &&
              strcmp(view.rows[1].label, "Delete Profile 1") == 0,
          "Keep it comes first");
    tap(RS64_PAD_A, 0);
    check(profile_is("Profile 1"), "it is kept");
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_DPAD_UP, 0);
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_A, 0);
    check(profile_is("Remaster") && rs64_profile_count() == 2 && strcmp(view.help, "Deleted Profile 1.") == 0, "deleted");
}

TEST(select_closes_from_any_step) {
    start();
    open_panel();
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_BACK, 0);
    check(!rs64_panel_open(), "closed from the profile menu");
    tap(RS64_PAD_BACK, 0);
    check(see()->mode == RS64_PANEL_LIST, "and it opens on the list");
}

TEST(the_game_can_open_it) {
    start();
    rs64_panel_request_open();
    check(rs64_panel_open() && pause_ones == 1 && rs64_panel_swallowing(), "open, paused and taking the input");
    feed(RS64_PAD_A, 0);
    check(profile_is("N64"), "the press that opened it does nothing");
    feed(0, 0);
    tap(RS64_PAD_A, 0);
    check(profile_is("Remaster"), "the next one does");
    rs64_panel_request_open();
    check(pause_ones == 1, "asking again changes nothing");
    tap(RS64_PAD_B, 0);
    check(!rs64_panel_open() && pause_zeros == 1, "B closes it and the game goes on");
}

TEST(opening_ends_a_look_comparison) {
    start();
    rs64_profile_select(RS64_PROFILE_REMASTER);
    rs64_look_toggle();
    open_page(RS64_PANEL_LOOK);
    check(shows("Sky", "Real"), "the rows show the profile");
}

TEST(hd_textures_note) {
    start();
    open_panel();
    go("HD textures");
    check(see()->note[0] == '\0', "no note while nothing changed");
    tap(RS64_PAD_A, 0);
    check(strcmp(see()->note, "HD textures change after a restart") == 0, "a note on the row");
    go("Menu art");
    check(see()->note[0] == '\0', "not on another row");
    tap(RS64_PAD_LB, 0);
    tap(RS64_PAD_DPAD_DOWN, 0);
    check(strcmp(see()->note, "HD textures change after a restart") == 0, "and on the profile row");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(profile_is("N64") && view.note[0] == '\0', "a profile without them clears it");
    go("Supersampling");
    check(strcmp(see()->note, "Uses a lot more battery") == 0, "the battery note");
}

TEST(the_second_screen_page_places_the_hud) {
    static const char *const order[6] = {"Radar", "Shields and lives", "Weapon", "Performance page", "Medal page",
                                         "Bottom logo"};
    int i;

    start();
    open_page(RS64_PANEL_SECOND_SCREEN);
    see();
    check(view.count == 6, "six rows");
    for (i = 0; i < 6; i++) {
        checkf(strcmp(view.rows[i].label, order[i]) == 0, "row %d is %s", i, order[i]);
    }
    for (i = 0; i < 3; i++) {
        go(order[i]);
        checkf(shows(order[i], "Bottom"), "%s starts at the bottom", order[i]);
        tap(RS64_PAD_DPAD_RIGHT, 0);
        checkf(shows(order[i], "Top"), "%s: then top", order[i]);
        tap(RS64_PAD_DPAD_RIGHT, 0);
        checkf(shows(order[i], "Both"), "%s: then both", order[i]);
        tap(RS64_PAD_DPAD_RIGHT, 0);
        checkf(shows(order[i], "Bottom"), "%s: and round", order[i]);
    }
}

TEST(medal_page_off_puts_the_bottom_back) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    rs64_bottom_page_allow(1, 1);
    rs64_bottom_page_press();
    open_page(RS64_PANEL_SECOND_SCREEN);
    go("Medal page");
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(shows("Medal page", "Off") && rs64_bottom_page() == RS64_PAGE_FLIGHT, "back on the flight page");
    rs64_bottom_page_allow(0, 0);
}

TEST(close_saves_only_when_changed) {
    char dir[512];
    char path[600];
    temp_path(dir, path);
    start();
    rs64_settings_set_path(path);
    open_panel();
    tap(RS64_PAD_B, 0);
    check(!exists(path), "no file after closing without a change");
    open_panel();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    tap(RS64_PAD_B, 0);
    check(exists(path), "a file after switching profile");
    rs64_settings_reset();
    rs64_settings_load(path);
    check(profile_is("Remaster"), "that remembers it");
    remove(path);
    rmdir(dir);
    rs64_settings_set_path(NULL);
}

TEST(hidden_option_is_skipped) {
    start();
    rs64_panel_set_hidden(RS64_SET_WIDESCREEN, 1);
    open_panel();
    check(see()->count == 6 && strcmp(view.rows[1].label, "Anti-aliasing") == 0, "the row is gone");
    rs64_panel_set_hidden(RS64_SET_WIDESCREEN, 0);
}

static const char *fake_action(u16 bit) {
    return bit == rs64_controls_n64_bit(RS64_N64_A) ? "FIRE" : NULL;
}

TEST(controls_rows) {
    start();
    open_controls();
    see();
    check(view.count == 17, "seventeen rows");
    check(shows("Z", "LT") && shows("C right", "R-RIGHT") && shows("Bottom page", "RB") &&
              shows("Page back", "LB") && shows("L", "X") && shows("Look toggle", "Y"),
          "the buttons");
    check(shows("Stick dead zone", "24%") && shows("Stick response", "Linear") && shows("Invert Y", "Off") &&
              shows("Reset controls", ""),
          "and the sticks");
    rs64_controls_action_fn = fake_action;
    check(shows("A: fire", "A"), "a button says what it does");
    rs64_controls_action_fn = NULL;
}

TEST(capture_shows_prompt) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    check(shows("Z", "Press...") && view.capturing, "the row prompts");
    tap(RS64_PAD_B, 0);
    check(rs64_panel_open() == 1, "B is a source during capture, not close");
}

TEST(page_button_captures_and_swaps) {
    start();
    open_controls();
    go_ctl(RS64_N64_PAGE);
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_LB, 0);
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_LB && rs64_controls_binding(RS64_N64_PAGE_BACK) == RS64_SRC_RB,
          "the two swap");
    check(rs64_panel_page() == RS64_PANEL_CONTROLS, "the capture press does not step the page");
}

TEST(capture_binds_fresh_press) {
    start();
    open_controls();
    go_ctl(RS64_N64_Z);
    tap(RS64_PAD_A, 0);
    check(rs64_panel_capturing() == 1, "A starts a capture");
    tap(RS64_PAD_DPAD_UP, 0);
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_DPAD_UP, "Z is bound to D-UP");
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
    go_ctl(RS64_PANEL_ROWS - 1);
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

static void open_preview(void) {
    start();
    rs64_panel_frames = fake_frames;
    open_panel();
    clear_calls();
}

TEST(a_change_lets_the_game_draw_a_few_frames) {
    open_preview();
    feed(RS64_PAD_DPAD_RIGHT, 0);
    check(stub_requested == 0 && stub_quiet == 1, "the game runs without sound");
    check(rs64_panel_open() && rs64_panel_swallowing(), "the drawer stays open and keeps the input");
    fake_frame += 3;
    feed(0, 0);
    check(stub_requested == 0, "three frames are not enough");
    fake_frame += 1;
    feed(0, 0);
    check(stub_requested == 1, "it stops at the fourth");
    tap(RS64_PAD_BACK, 0);
    check(stub_requested == 0 && stub_quiet == 0, "closing brings the sound back");
}

TEST(a_preview_with_no_frames_ends) {
    open_preview();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    fake_ms += 499;
    feed(0, 0);
    check(stub_requested == 0, "still waiting");
    fake_ms += 1;
    feed(0, 0);
    check(stub_requested == 1, "it stops after half a second");
}

TEST(another_change_starts_the_preview_again) {
    open_preview();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    fake_frame += 3;
    tap(RS64_PAD_DPAD_RIGHT, 0);
    fake_frame += 3;
    feed(0, 0);
    check(stub_requested == 0, "counted from the last change");
    fake_frame += 1;
    feed(0, 0);
    check(stub_requested == 1, "then it stops");
}

TEST(closing_during_a_preview_leaves_the_game_running) {
    open_preview();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    tap(RS64_PAD_B, 0);
    fake_frame += 10;
    feed(0, 0);
    check(stub_requested == 0 && stub_quiet == 0, "it runs with sound");
}

TEST(no_preview_when_nothing_on_screen_changes) {
    open_preview();
    tap(RS64_PAD_DPAD_DOWN, 0);
    tap(RS64_PAD_RB, 0);
    go("Frame times");
    tap(RS64_PAD_A, 0);
    tap(RS64_PAD_X, 0);
    tap(RS64_PAD_A, 0);
    check(pause_calls == 0 && !stub_quiet, "moving, shared rows and copying leave the game stopped");
}

TEST(no_preview_when_something_else_paused_the_game) {
    start();
    rs64_panel_frames = fake_frames;
    stub_requested = 1;
    open_panel();
    clear_calls();
    tap(RS64_PAD_DPAD_RIGHT, 0);
    check(pause_zeros == 0 && !stub_quiet, "the game stays stopped");
    tap(RS64_PAD_BACK, 0);
}
