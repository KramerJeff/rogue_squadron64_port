#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/debug/sky_tool.h"
#include "rs64_test.h"

static char *whole(const char *path) {
    static char text[4096];
    FILE *in = fopen(path, "rb");

    if (in == NULL) {
        return NULL;
    }
    text[fread(text, 1, sizeof(text) - 1, in)] = 0;
    fclose(in);
    return text;
}

static void same_numbers(int level, const char *path) {
    Rs64SkyLook look;
    const Rs64SkyLook *game = rs64_sky_for((u8)(level + 1));
    const float *a = (const float *)&look;
    const float *b = (const float *)game;
    unsigned i;

    check(game != NULL, "the level has a sky");
    if (!rs64_sky_look_load(path, &look)) {
        checkf(0, "%s is not read", path);
        return;
    }
    for (i = 0; game != NULL && i < sizeof(look) / sizeof(float); i++) {
        checkf(a[i] == b[i], "number %u is %g in the file and %g in the game", i, (double)a[i], (double)b[i]);
    }
}

TEST(the_game_has_the_settings_the_owner_tuned) {
    same_numbers(0, SKY_SETTINGS "/00_mos_eisley.json");
    same_numbers(1, SKY_SETTINGS "/01_barkhesh.json");
    same_numbers(2, SKY_SETTINGS "/02_nonnah.json");
    same_numbers(8, SKY_SETTINGS "/08_kessel_rescue.json");
    same_numbers(9, SKY_SETTINGS "/09_kessel_prison.json");
}

TEST(a_file_with_a_missing_or_broken_setting_is_refused) {
    Rs64SkyLook look;
    char *text = whole(SKY_SETTINGS "/01_barkhesh.json");
    char *at;

    check(text != NULL && rs64_sky_look_read(text, &look), "the whole text is read");
    at = strstr(text, "\"SKY_TOP\":[");
    check(at != NULL, "the text has an upper sky");
    if (at != NULL) {
        at[11] = 'x';
        check(!rs64_sky_look_read(text, &look), "a colour that is not a number");
        at[1] = 'x';
        check(!rs64_sky_look_read(text, &look), "a missing colour");
    }
    check(!rs64_sky_look_read("", &look), "no text");
    check(!rs64_sky_look_load("/nowhere/sky.json", &look), "no file");
}
