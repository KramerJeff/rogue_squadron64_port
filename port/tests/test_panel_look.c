#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/controls.h"
#include "../src/font.h"
#include "../src/input/input.h"
#include "../src/panel.h"
#include "../src/settings.h"

#include "rs64_test.h"
#include "fixtures.h"

typedef char Lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];

static const Rs64Setting effects[] = {RS64_SET_LOOK_GLOW, RS64_SET_LOOK_HDR, RS64_SET_LOOK_GRADING, RS64_SET_LOOK_FOG,
                                     RS64_SET_LOOK_WATER, RS64_SET_LOOK_SHINE, RS64_SET_LOOK_SUN, RS64_SET_LOOK_SKY,
                                     RS64_SET_LOOK_LAND, RS64_SET_LOOK_BUILDINGS};
enum { EFFECTS = sizeof(effects) / sizeof(effects[0]) };

static void feed(u32 buttons) {
    RS64InputState s;
    memset(&s, 0, sizeof(s));
    s.buttons = buttons;
    rs64_panel_input(&s);
}

static void tap(u32 buttons) {
    feed(buttons);
    feed(0);
}

static void hide_effects(int hide) {
    int i;
    for (i = 0; i < EFFECTS; i++) {
        rs64_panel_set_hidden(effects[i], hide);
    }
}

static void open_look(int hide) {
    feed(0);
    if (rs64_panel_open()) {
        tap(RS64_PAD_B);
    }
    rs64_settings_set_path(NULL);
    rs64_settings_reset();
    hide_effects(hide);
    tap(RS64_PAD_BACK);
    tap(RS64_PAD_RB);
    tap(RS64_PAD_RB);
}

static void go_to(Rs64Setting s) {
    int i;
    for (i = 0; i < RS64_SET_COUNT && rs64_panel_selected() != (int)s; i++) {
        tap(RS64_PAD_DPAD_DOWN);
    }
}

static void expect_line(Lines lines, int i, const char *want) {
    checkf(strcmp(lines[i], want) == 0, "line %d is '%s', want '%s'", i, lines[i], want);
}

TEST(three_names_fit_the_title) {
    Lines lines;
    open_look(1);
    check(rs64_panel_page() == RS64_PANEL_PAGE_LOOK, "RB twice shows LOOK");
    rs64_panel_lines(lines);
    expect_line(lines, 0, "LB GRAPHICS CONTROLS [LOOK] RB");
    tap(RS64_PAD_LB);
    rs64_panel_lines(lines);
    expect_line(lines, 0, "LB GRAPHICS [CONTROLS] LOOK RB");
    tap(RS64_PAD_LB);
    rs64_panel_lines(lines);
    expect_line(lines, 0, "LB [GRAPHICS] CONTROLS LOOK RB");
}

TEST(preset_steps_and_saves) {
    char dir[512], path[600];
    Lines lines;
    make_temp_dir(dir, sizeof dir, "rs64_panel_look");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    open_look(1);
    rs64_settings_set_path(path);
    rs64_panel_lines(lines);
    expect_line(lines, 1, "> PRESET                   N64");
    tap(RS64_PAD_DPAD_RIGHT);
    rs64_panel_lines(lines);
    expect_line(lines, 1, "> PRESET              REMASTER");
    tap(RS64_PAD_DPAD_RIGHT);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "right again gives N64");
    tap(RS64_PAD_DPAD_LEFT);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "left gives REMASTER");
    tap(RS64_PAD_A);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "A steps too");
    tap(RS64_PAD_A);
    tap(RS64_PAD_B);
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1, "closing saved the file");
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "the preset is in the file");
    rs64_settings_set_path(NULL);
}

TEST(note_shows_while_effects_are_hidden) {
    Lines lines;
    int sel;
    open_look(1);
    check(rs64_panel_text(lines, &sel) == 6, "title, preset, note, logo, gap and hint");
    expect_line(lines, 2, "  NO REMASTER EFFECTS YET");
    expect_line(lines, 3, "  BOTTOM LOGO               ON");
    expect_line(lines, 4, "");
    expect_line(lines, 5, "SELECT OR B TO CLOSE");
    tap(RS64_PAD_DPAD_DOWN);
    check(rs64_panel_selected() == RS64_SET_BOTTOM_LOGO, "down passes the note");
    rs64_panel_text(lines, &sel);
    check(sel == 3, "the logo is the selected line");
    tap(RS64_PAD_DPAD_UP);
    check(rs64_panel_selected() == RS64_SET_LOOK, "up passes the note");
    rs64_panel_text(lines, &sel);
    check(sel == 1, "the preset is the selected line");
}

TEST(note_goes_when_an_effect_shows) {
    Lines lines;
    int sel;
    open_look(1);
    rs64_panel_set_hidden(RS64_SET_LOOK_GLOW, 0);
    check(rs64_panel_text(lines, &sel) == 7, "one more row");
    expect_line(lines, 2, "  GLOW                     OFF");
    expect_line(lines, 3, "  REMASTER USES MORE BATTERY");
    hide_effects(0);
    tap(RS64_PAD_DPAD_RIGHT);
    check(rs64_panel_text(lines, &sel) == 16, "every row");
    expect_line(lines, 1, "> PRESET              REMASTER");
    expect_line(lines, 2, "  GLOW                    SOFT");
    expect_line(lines, 3, "  HDR                       ON");
    expect_line(lines, 4, "  COLOUR GRADING            ON");
    expect_line(lines, 5, "  SMOOTH FOG                ON");
    expect_line(lines, 6, "  WATER                 SMOOTH");
    expect_line(lines, 7, "  WATER SHINE           MEDIUM");
    expect_line(lines, 8, "  SUN SHADOWS              ALL");
    expect_line(lines, 9, "  SKY                     REAL");
    expect_line(lines, 10, "  TERRAIN               DETAIL");
    expect_line(lines, 11, "  NEW BUILDINGS             ON");
    expect_line(lines, 12, "  REMASTER USES MORE BATTERY");
    expect_line(lines, 13, "  BOTTOM LOGO               ON");
    expect_line(lines, 14, "");
    expect_line(lines, 15, "SELECT OR B TO CLOSE");
}

TEST(grading_alone_has_its_row) {
    Lines lines;
    int sel;
    open_look(1);
    rs64_panel_set_hidden(RS64_SET_LOOK_GRADING, 0);
    tap(RS64_PAD_DPAD_RIGHT);
    check(rs64_panel_text(lines, &sel) == 7, "one effect row");
    expect_line(lines, 1, "> PRESET              REMASTER");
    expect_line(lines, 2, "  COLOUR GRADING            ON");
    expect_line(lines, 3, "  REMASTER USES MORE BATTERY");
}

TEST(effect_edit_shows_custom) {
    Lines lines;
    open_look(0);
    go_to(RS64_SET_LOOK);
    tap(RS64_PAD_DPAD_RIGHT);
    go_to(RS64_SET_LOOK_HDR);
    tap(RS64_PAD_A);
    rs64_panel_lines(lines);
    expect_line(lines, 1, "  PRESET                CUSTOM");
    expect_line(lines, 2, "  GLOW                    SOFT");
    expect_line(lines, 3, "> HDR                      OFF");
    expect_line(lines, 4, "  COLOUR GRADING            ON");
    tap(RS64_PAD_DPAD_LEFT);
    check(rs64_look_value(RS64_SET_LOOK_HDR) == 1, "left turns it on again");
    tap(RS64_PAD_LB);
    tap(RS64_PAD_RB);
    check(rs64_panel_selected() == RS64_SET_LOOK_HDR, "the page keeps its row");
    hide_effects(1);
    check(rs64_panel_selected() == RS64_SET_BOTTOM_LOGO, "hiding the selected row moves to the next one shown");
}

TEST(height_matches_the_lines) {
    Lines lines;
    int hide;
    int page;
    int sel;
    for (hide = 0; hide < 2; hide++) {
        open_look(hide);
        for (page = RS64_PANEL_PAGE_LOOK; page >= 0; page--) {
            int count = rs64_panel_text(lines, &sel);
            checkf(rs64_panel_height() == count * (RS64_FONT_H + 2) - 2 + 2 * RS64_PANEL_MARGIN,
                   "page %d is as high as its %d lines", page, count);
            check(lines[count - 1][0] != 0, "the last line is the hint");
            tap(RS64_PAD_LB);
        }
    }
}

TEST(every_character_has_a_glyph) {
    Lines lines;
    unsigned char rows[RS64_FONT_H];
    const char *p;
    int preset;
    int hide;
    int i;
    for (hide = 0; hide < 2; hide++) {
        open_look(hide);
        for (preset = 0; preset < 3; preset++) {
            rs64_settings_set(RS64_SET_LOOK, preset);
            rs64_panel_lines(lines);
            for (i = 0; i < RS64_PANEL_LINES; i++) {
                for (p = lines[i]; *p; p++) {
                    checkf(rs64_font_glyph(*p, rows), "'%c' has a glyph", *p);
                }
            }
        }
    }
}

TEST(hiding_a_row_turns_its_effect_off) {
    Lines lines;
    open_look(1);
    go_to(RS64_SET_LOOK);
    rs64_panel_set_hidden(RS64_SET_LOOK_GLOW, 0);
    tap(RS64_PAD_DPAD_RIGHT);
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == 1 && rs64_look_value(RS64_SET_LOOK_HDR) == 0,
          "at REMASTER only the effect with a row is on");
    go_to(RS64_SET_LOOK_GLOW);
    tap(RS64_PAD_DPAD_LEFT);
    go_to(RS64_SET_LOOK);
    tap(RS64_PAD_DPAD_RIGHT);
    tap(RS64_PAD_DPAD_RIGHT);
    tap(RS64_PAD_DPAD_RIGHT);
    rs64_panel_lines(lines);
    expect_line(lines, 1, "> PRESET                   N64");
    hide_effects(0);
    check(rs64_settings_get(RS64_SET_LOOK_HDR) == 0, "an effect that lands later was not turned on by the edit");
}

TEST(bottom_logo_row_changes_only_itself) {
    char dir[512], path[600];
    Lines lines;
    make_temp_dir(dir, sizeof dir, "rs64_panel_look");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    open_look(1);
    rs64_settings_set_path(path);
    go_to(RS64_SET_LOOK);
    tap(RS64_PAD_DPAD_RIGHT);
    go_to(RS64_SET_BOTTOM_LOGO);
    tap(RS64_PAD_DPAD_RIGHT);
    check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF, "right gives OFF at once");
    rs64_panel_lines(lines);
    expect_line(lines, 1, "  PRESET              REMASTER");
    expect_line(lines, 3, "> BOTTOM LOGO              OFF");
    tap(RS64_PAD_DPAD_LEFT);
    check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON, "left gives ON");
    tap(RS64_PAD_A);
    check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF, "A steps too");
    go_to(RS64_SET_LOOK);
    tap(RS64_PAD_DPAD_RIGHT);
    rs64_panel_lines(lines);
    expect_line(lines, 1, "> PRESET                   N64");
    expect_line(lines, 3, "  BOTTOM LOGO              OFF");
    tap(RS64_PAD_B);
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1 && rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF,
          "closing the panel saved it");
    rs64_settings_set_path(NULL);
    rs64_settings_reset();
}
