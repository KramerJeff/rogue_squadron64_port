#include "PR/ultratypes.h"
#include <stdio.h>
#include <string.h>

#include "../src/controls_actions.h"

static int failures;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

enum {
    FIELD_FIRE = 13,
    FIELD_ROLL = 16,
    FIELD_BRAKES1 = 9,
    FIELD_BRAKES3 = 11,
    FIELD_COUNT = 18
};

static void brake_counts_once(void) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_BRAKES1] = 0x2000;
    layout[FIELD_BRAKES3] = 0x2000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x2000) != NULL &&
              strcmp(rs64_controls_action_for(layout, FIELD_COUNT, 0x2000), "BRAKE") == 0,
          "Z in two brake fields reads BRAKE");
}

static void two_actions_gives_null(void) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_FIRE] = 0x8000;
    layout[FIELD_ROLL] = 0x8000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x8000) == NULL, "A in fire and roll reads nothing");
}

static void no_action_gives_null(void) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_FIRE] = 0x8000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x4000) == NULL, "unused button reads nothing");
    check(rs64_controls_action_for(NULL, 0, 0x4000) == NULL, "no layout reads nothing");
}

static void fire_on_a(void) {
    u16 layout[FIELD_COUNT];
    memset(layout, 0, sizeof(layout));
    layout[FIELD_FIRE] = 0x8000;
    check(rs64_controls_action_for(layout, FIELD_COUNT, 0x8000) != NULL &&
              strcmp(rs64_controls_action_for(layout, FIELD_COUNT, 0x8000), "FIRE") == 0,
          "A in fire_blasters reads FIRE");
}

int main(void) {
    brake_counts_once();
    two_actions_gives_null();
    no_action_gives_null();
    fire_on_a();
    return failures != 0;
}
