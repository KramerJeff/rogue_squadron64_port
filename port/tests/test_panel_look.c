#include <stdio.h>
#include <string.h>

#include "../src/input/input.h"
#include "../src/panel.h"
#include "../src/panel_rows.h"
#include "../src/settings.h"

#include "rs64_test.h"

static Rs64PanelView view;

static void tap(u32 buttons) {
    RS64InputState s;
    memset(&s, 0, sizeof(s));
    s.buttons = buttons;
    rs64_panel_input(&s);
    s.buttons = 0;
    rs64_panel_input(&s);
}

static void open_look(void) {
    if (rs64_panel_open()) {
        tap(RS64_PAD_BACK);
    }
    rs64_settings_reset();
    rs64_panel_set_hidden(RS64_SET_LOOK_HDR, 1);
    rs64_panel_set_hidden(RS64_SET_LOOK_FOG, 1);
    tap(RS64_PAD_BACK);
    while (rs64_panel_page() < RS64_PANEL_LOOK) {
        tap(RS64_PAD_RB);
    }
}

static int row(const char *label) {
    int i;
    rs64_panel_view(&view);
    for (i = 0; i < view.count && strcmp(view.rows[i].label, label) != 0; i++) {
    }
    checkf(i < view.count, "there is a row %s", label);
    return i < view.count ? i : 0;
}

static int shows(const char *label, const char *value) {
    return strcmp(view.rows[row(label)].value, value) == 0;
}

static void go(const char *label) {
    int want = row(label);
    while (view.selected != want) {
        tap(RS64_PAD_DPAD_DOWN);
        rs64_panel_view(&view);
    }
}

TEST(twelve_rows_follow_the_profile) {
    static const char *const labels[] = {"Glow", "Colour grading", "Water", "Water shine", "Sun shadows", "Sky",
                                         "Terrain", "New buildings", "New ships", "Lamp light", "Hill shadows", "Film trench"};
    static const char *const n64[] = {"Off", "Off", "N64", "Medium", "Off", "N64", "N64", "Off", "Off", "Off", "Off", "Off"};
    static const char *const remaster[] = {"Soft", "On", "Real", "Medium", "All", "Real", "Detail", "On", "On", "On", "On", "On"};
    int i;
    open_look();
    rs64_panel_view(&view);
    check(view.count == 12, "twelve rows");
    for (i = 0; i < 12; i++) {
        checkf(row(labels[i]) == i && shows(labels[i], n64[i]), "%s at N64", labels[i]);
    }
    tap(RS64_PAD_DPAD_RIGHT);
    for (i = 0; i < 12; i++) {
        checkf(shows(labels[i], remaster[i]), "%s at Remaster", labels[i]);
    }
}

TEST(a_change_keeps_the_other_effects) {
    open_look();
    tap(RS64_PAD_DPAD_RIGHT);
    go("Glow");
    tap(RS64_PAD_DPAD_RIGHT);
    check(shows("Glow", "Strong") && shows("Water", "Real") && shows("Terrain", "Detail"), "only the glow changed");
    check(strcmp(view.profile, "Profile 1") == 0, "in a copy");
}

TEST(an_effect_can_be_turned_on_from_n64) {
    open_look();
    go("Sky");
    tap(RS64_PAD_A);
    check(shows("Sky", "Real") && shows("Terrain", "N64") && shows("Glow", "Off"), "only the sky");
    tap(RS64_PAD_A);
    check(shows("Sky", "N64") && strcmp(view.profile, "Profile 1") == 0, "and off again");
}

TEST(water_shine_steps_from_low_to_high) {
    open_look();
    go("Water shine");
    tap(RS64_PAD_DPAD_RIGHT);
    check(shows("Water shine", "High"), "right of Medium is High");
    tap(RS64_PAD_DPAD_RIGHT);
    check(shows("Water shine", "Low"), "then Low");
    tap(RS64_PAD_DPAD_RIGHT);
    check(shows("Water shine", "Medium"), "then Medium");
    tap(RS64_PAD_DPAD_LEFT);
    check(shows("Water shine", "Low"), "left is Low");
}

TEST(every_setting_has_one_row) {
    int s, i, v, n;
    for (s = 0; s < RS64_SET_COUNT; s++) {
        n = 0;
        for (i = 0; i < rs64_panel_setting_count; i++) {
            const Rs64PanelSetting *r = &rs64_panel_settings[i];
            if ((int)r->setting != s) {
                continue;
            }
            n++;
            for (v = 0; v < 3; v++) {
                checkf((r->values[v] != NULL) == (v < rs64_settings_values((Rs64Setting)s)), "%s value %d", r->label, v);
            }
            check(r->help[0] != '\0', "it has a help line");
        }
        checkf(n == (s != RS64_SET_LOOK), "setting %d has %d rows", s, n);
    }
}
