#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../screen_boot.h"
#include "debug.h"

static int right_to_left;

static int direction(int picked) {
    fprintf(stderr, "menu wipe: %s, forced (the game picked %s)\n", right_to_left ? "right to left" : "left to right",
            picked ? "right to left" : "left to right");
    return right_to_left;
}

void rs64_wipe_direction_install(void) {
    const char *text = getenv("RS64_WIPE_DIRECTION");

    if (text == NULL) {
        return;
    }
    right_to_left = strcmp(text, "right_to_left") == 0;
    if (!right_to_left && strcmp(text, "left_to_right") != 0) {
        fprintf(stderr, "rs64: RS64_WIPE_DIRECTION is left_to_right or right_to_left\n");
        exit(1);
    }
    rs64_wipe_direction_hook = direction;
}
