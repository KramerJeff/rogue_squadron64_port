#include <stdio.h>
#include <string.h>

#include "rs64_native.h"
#include "mission_hooks.h"

static int complete_at;

int rs64_complete_mission_parse(const char *arg) {
    int n = 0;
    const char *p;
    if (arg[0] == '\0') {
        return 0;
    }
    for (p = arg; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
        n = n * 10 + (*p - '0');
        if (n > 1000000) {
            return 0;
        }
    }
    if (n < 1) {
        return 0;
    }
    complete_at = n;
    return 1;
}

int rs64_complete_mission_due(int frame) {
    if (complete_at == 0 || frame < complete_at) {
        return 0;
    }
    complete_at = 0;
    return 1;
}

static int fixed_step;

void rs64_fixed_step_set(int on) {
    fixed_step = on != 0;
}

int rs64_fixed_step(void) {
    return fixed_step;
}

static int parse_decimal(const char *arg, int max, int *out) {
    int n = 0;
    const char *p;
    if (arg[0] == '\0') {
        return 0;
    }
    for (p = arg; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
        n = n * 10 + (*p - '0');
        if (n > max) {
            return 0;
        }
    }
    *out = n;
    return 1;
}

static int mission_level = -1;

int rs64_mission_parse(const char *arg) {
    int n;
    if (!parse_decimal(arg, 20, &n) || n == 19) {
        return 0;
    }
    mission_level = n;
    return 1;
}

int rs64_mission_level(void) {
    return mission_level;
}

static int mission_craft = -1;

int rs64_craft_parse(const char *arg) {
    int n;
    if (!parse_decimal(arg, 8, &n)) {
        return 0;
    }
    mission_craft = n;
    return 1;
}

int rs64_mission_craft(int default_craft) {
    return mission_craft >= 0 ? mission_craft : default_craft;
}

static int cutscene;

void rs64_cutscene_set(int on) {
    cutscene = on != 0;
}

int rs64_cutscene(void) {
    return cutscene;
}

#define RS64_CHEAT_LEN 8
#define RS64_CHEAT_MAX 4

static char cheats[RS64_CHEAT_MAX][RS64_CHEAT_LEN + 1];
static int cheat_count;

int rs64_cheat_add(const char *code) {
    if (cheat_count >= RS64_CHEAT_MAX || strlen(code) != RS64_CHEAT_LEN) {
        return 0;
    }
    memcpy(cheats[cheat_count], code, RS64_CHEAT_LEN + 1);
    cheat_count++;
    return 1;
}

int rs64_cheat_count(void) {
    return cheat_count;
}

const char *rs64_cheat_code(int i) {
    return i >= 0 && i < cheat_count ? cheats[i] : NULL;
}

#define RS64_CRAFT_NABOO 8

int rs64_mission_craft_ready(int craft, unsigned int naboo_key) {
    if (craft != RS64_CRAFT_NABOO || naboo_key != 0) {
        return 1;
    }
#ifndef __ANDROID__
    fprintf(stderr, "rs64: --craft 8 needs the Naboo Starfighter cheat\n");
#endif
    return 0;
}

int rs64_cheat_note(const char *code, int accepted) {
    if (accepted) {
        return 1;
    }
#ifndef __ANDROID__
    fprintf(stderr, "rs64: cheat %s not recognised\n", code);
#endif
    return 0;
}

const Rs64Screen *(*rs64_screen_boot_hook)(void);
float (*rs64_screen_step_hook)(float dt);
int (*rs64_wipe_direction_hook)(int picked);

const Rs64Screen *rs64_screen_boot(void) {
    return rs64_screen_boot_hook != NULL ? rs64_screen_boot_hook() : NULL;
}

float rs64_screen_step(float dt) {
    return rs64_screen_step_hook != NULL ? rs64_screen_step_hook(dt) : dt;
}

void rs64_screen_end(void) {
    rs64_screen_step_hook = NULL;
}

int rs64_wipe_direction(int picked) {
    return rs64_wipe_direction_hook != NULL ? rs64_wipe_direction_hook(picked) : picked;
}

void (*rs64_scene_hook)(int stage);

void rs64_scene(int stage) {
    if (rs64_scene_hook != NULL) {
        rs64_scene_hook(stage);
    }
}

static int hidden;

void rs64_hide(int what) {
    hidden |= what;
}

int rs64_hidden(int what) {
    return (hidden & what) != 0;
}

void rs64_volumes(unsigned char *music, unsigned char *speech) {
    if (rs64_hidden(RS64_HIDE_MUSIC)) {
        *music = 0;
        *speech = 0;
    }
}
