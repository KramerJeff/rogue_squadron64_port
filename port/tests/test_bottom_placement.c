#include <stdio.h>

#include "../src/bottom/placement.h"
#include "../src/settings.h"

#include "rs64_test.h"

static const struct {
    int item;
    Rs64Setting setting;
} moved[] = {
    {RS64_HUD_RADAR, RS64_SET_HUD_RADAR},
    {RS64_HUD_SHIELDS, RS64_SET_HUD_SHIELDS},
    {RS64_HUD_LIVES, RS64_SET_HUD_SHIELDS},
    {RS64_HUD_WEAPON, RS64_SET_HUD_WEAPON},
};

enum { MOVED = sizeof(moved) / sizeof(moved[0]) };

static void reset(void) {
    rs64_settings_reset();
    rs64_placement_bottom_available(0);
}

TEST(defaults_move_four_items_to_the_bottom) {
    int i;

    reset();
    rs64_placement_bottom_available(1);
    check(rs64_placement_has_bottom(), "a bottom screen");
    for (i = 0; i < RS64_HUD_ITEMS; i++) {
        check(rs64_hud_on_top(i) == 0, "default item is off the top");
        check(rs64_hud_on_bottom(i) == 1, "default item is on the bottom");
    }
}

TEST(each_setting_places_its_items) {
    int i;

    for (i = 0; i < MOVED; i++) {
        reset();
        rs64_placement_bottom_available(1);
        rs64_settings_set(moved[i].setting, RS64_HUD_AT_TOP);
        checkf(rs64_hud_on_top(moved[i].item) && !rs64_hud_on_bottom(moved[i].item), "item %d: top only", moved[i].item);
        rs64_settings_set(moved[i].setting, RS64_HUD_AT_BOTH);
        checkf(rs64_hud_on_top(moved[i].item) && rs64_hud_on_bottom(moved[i].item), "item %d: both", moved[i].item);
        rs64_settings_set(moved[i].setting, RS64_HUD_AT_BOTTOM);
        checkf(!rs64_hud_on_top(moved[i].item) && rs64_hud_on_bottom(moved[i].item), "item %d: bottom only", moved[i].item);
    }
}

TEST(a_setting_leaves_the_other_items) {
    reset();
    rs64_placement_bottom_available(1);
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
    check(!rs64_hud_on_top(RS64_HUD_SHIELDS) && !rs64_hud_on_top(RS64_HUD_LIVES) && !rs64_hud_on_top(RS64_HUD_WEAPON),
          "only the radar moves");
    check(!rs64_hud_on_top(RS64_HUD_OBJECTIVES) && rs64_hud_on_bottom(RS64_HUD_OBJECTIVES), "objectives stay");
}

TEST(no_bottom_puts_them_on_top_for_every_setting) {
    int place, i;

    for (place = RS64_HUD_AT_BOTTOM; place <= RS64_HUD_AT_BOTH; place++) {
        reset();
        check(!rs64_placement_has_bottom(), "no bottom screen");
        for (i = 0; i < MOVED; i++) {
            rs64_settings_set(moved[i].setting, place);
        }
        for (i = 0; i < MOVED; i++) {
            checkf(rs64_hud_on_top(moved[i].item) && !rs64_hud_on_bottom(moved[i].item), "place %d: item %d on top", place,
                   moved[i].item);
        }
        check(!rs64_hud_on_top(RS64_HUD_OBJECTIVES), "objectives never on top");
        check(!rs64_hud_on_bottom(RS64_HUD_OBJECTIVES), "objectives not on bottom");
    }
}

TEST(wanting_the_bottom_does_not_need_one) {
    int available;

    for (available = 0; available < 2; available++) {
        reset();
        rs64_placement_bottom_available(available);
        check(rs64_hud_wants_bottom(RS64_HUD_RADAR) == 1, "at the bottom");
        rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
        check(rs64_hud_wants_bottom(RS64_HUD_RADAR) == 0, "at the top");
        rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_BOTH);
        check(rs64_hud_wants_bottom(RS64_HUD_RADAR) == 1, "both");
        check(rs64_hud_wants_bottom(RS64_HUD_OBJECTIVES) == 1, "objectives always");
    }
}

TEST(bottom_lost_mid_mission_returns_the_same_frame) {
    reset();
    rs64_placement_bottom_available(1);
    check(rs64_hud_on_top(RS64_HUD_LIVES) == 0, "bottom present: lives off the top");
    rs64_placement_bottom_available(0);
    check(rs64_hud_on_top(RS64_HUD_LIVES) == 1, "bottom lost: lives back on top");
    check(rs64_hud_on_bottom(RS64_HUD_LIVES) == 0, "bottom lost: lives not on bottom");
    rs64_placement_bottom_available(1);
    check(rs64_hud_on_top(RS64_HUD_LIVES) == 0, "bottom back: lives off the top");
}

TEST(out_of_range_items_are_ignored) {
    reset();
    rs64_placement_bottom_available(1);
    check(rs64_hud_on_top(-1) == 0 && rs64_hud_on_top(RS64_HUD_ITEMS) == 0, "unknown item not on top");
    check(rs64_hud_on_bottom(-1) == 0 && rs64_hud_on_bottom(RS64_HUD_ITEMS) == 0, "unknown item not on bottom");
    check(rs64_hud_wants_bottom(-1) == 0 && rs64_hud_wants_bottom(RS64_HUD_ITEMS) == 0, "unknown item wants nothing");
}
