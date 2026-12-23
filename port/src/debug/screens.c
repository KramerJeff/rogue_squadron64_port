#include <stddef.h>
#include <string.h>

#include "../mission_hooks.h"
#include "debug.h"

#define STEP (1.0f / 30.0f)
#define HELD_STEP 1e-12f

void rs64_milestone(const char *name);

static const struct {
    const char *name;
    int frame;
    Rs64Screen screen;
} screens[] = {
    {"logo", 20, {.cutscene = 1, .level = 19, .type = 2}},
    {"logo_end", 1020, {.cutscene = 1, .level = 19, .type = 2}},
    {"legal", 60, {.screen = 9}},
    {"title", 90, {.screen = 2}},
    {"menu", 0, {.screen = 2}},
    {"bridge", 150, {.screen = 1}},
    {"hangar", 150, {.screen = 0}},
    {"crawl", 300, {.screen = 6}},
    {"cutscene", 180, {.cutscene = 1, .level = 1}},
    {"results", 120, {.screen = 3}},
    {"credits", 120, {.screen = 8}},
    {"concert", 150, {.screen = 10}},
    {"ending", 180, {.cutscene = 1, .level = 3, .type = 2}},
};

static int chosen = -1;
static int frame;

static const Rs64Screen *boot(void) {
    return &screens[chosen].screen;
}

static float step(float dt) {
    (void)dt;
    if (screens[chosen].frame == 0) {
        return STEP;
    }
    if (frame >= screens[chosen].frame) {
        return HELD_STEP;
    }
    if (++frame == screens[chosen].frame) {
        rs64_milestone("screen_shown");
        return HELD_STEP;
    }
    return STEP;
}

int rs64_screen_parse(const char *name) {
    int i;

    for (i = 0; name != NULL && i < (int)(sizeof(screens) / sizeof(screens[0])); i++) {
        if (strcmp(screens[i].name, name) == 0) {
            chosen = i;
            frame = 0;
            rs64_screen_boot_hook = boot;
            rs64_screen_step_hook = step;
            return 1;
        }
    }
    return 0;
}
