#include <stdio.h>

#include "../src/bottom/placement.h"

#include "rs64_test.h"

static void reset(void) {
    int i;

    for (i = 0; i < RS64_HUD_ITEMS; i++) {
        rs64_placement_set(i, RS64_PLACE_BOTTOM);
    }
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

TEST(no_bottom_puts_them_back_on_top) {
    reset();
    rs64_placement_bottom_available(0);
    check(!rs64_placement_has_bottom(), "no bottom screen");
    check(rs64_hud_on_top(RS64_HUD_RADAR) == 1, "radar on top");
    check(rs64_hud_on_bottom(RS64_HUD_RADAR) == 0, "radar not on bottom");
    check(rs64_hud_on_top(RS64_HUD_SHIELDS) == 1, "shields on top");
    check(rs64_hud_on_top(RS64_HUD_LIVES) == 1, "lives on top");
    check(rs64_hud_on_top(RS64_HUD_WEAPON) == 1, "weapon on top");
    check(rs64_hud_on_top(RS64_HUD_OBJECTIVES) == 0, "objectives never on top");
    check(rs64_hud_on_bottom(RS64_HUD_OBJECTIVES) == 0, "objectives not on bottom");
}

TEST(both_draws_on_both) {
    reset();
    rs64_placement_set(RS64_HUD_RADAR, RS64_PLACE_BOTH);
    rs64_placement_bottom_available(1);
    check(rs64_hud_on_top(RS64_HUD_RADAR) == 1, "both: top");
    check(rs64_hud_on_bottom(RS64_HUD_RADAR) == 1, "both: bottom");
    rs64_placement_set(RS64_HUD_RADAR, RS64_PLACE_TOP);
    check(rs64_hud_on_top(RS64_HUD_RADAR) == 1, "top only: top");
    check(rs64_hud_on_bottom(RS64_HUD_RADAR) == 0, "top only: not bottom");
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
    check(rs64_hud_on_top(-1) == 0, "negative item not on top");
    check(rs64_hud_on_bottom(RS64_HUD_ITEMS) == 0, "past-the-end item not on bottom");
    rs64_placement_set(-1, RS64_PLACE_BOTH);
    rs64_placement_set(RS64_HUD_ITEMS, RS64_PLACE_BOTH);
}
