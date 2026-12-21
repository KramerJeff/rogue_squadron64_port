#include "PR/ultratypes.h"
#include <stdio.h>
#include <string.h>

#include "../src/controls_actions.h"

#include "rs64_test.h"

enum {
    FIELD_FIRE = 13,
    FIELD_ROLL = 16,
    FIELD_BRAKES1 = 9,
    FIELD_BRAKES3 = 11,
    FIELD_COUNT = 18
};

TEST(brake_counts_once) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_BRAKES1] = 0x2000;
    layout[FIELD_BRAKES3] = 0x2000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x2000) != NULL &&
              strcmp(rs64_controls_action_for(layout, FIELD_COUNT, 0x2000), "BRAKE") == 0,
          "Z in two brake fields reads BRAKE");
}

TEST(two_actions_gives_null) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_FIRE] = 0x8000;
    layout[FIELD_ROLL] = 0x8000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x8000) == NULL, "A in fire and roll reads nothing");
}

TEST(no_action_gives_null) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_FIRE] = 0x8000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x4000) == NULL, "unused button reads nothing");
    check(rs64_controls_action_for(NULL, 0, 0x4000) == NULL, "no layout reads nothing");
}

TEST(fire_on_a) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_FIRE] = 0x8000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x8000) != NULL &&
              strcmp(rs64_controls_action_for(layout, FIELD_COUNT, 0x8000), "FIRE") == 0,
          "A in fire_blasters reads FIRE");
}
