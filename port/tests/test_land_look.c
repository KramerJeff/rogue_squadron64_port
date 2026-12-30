#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/debug/land_look_file.h"
#include "../src/land_look.h"
#include "rs64_test.h"

static const char whole[] =
    "{\"level\":4,\"RELIEF\":0.5,\"STEEP\":1.5,\"HOLLOW\":0.25,\"BUMPS\":0.75,\"GRAIN\":0.125,\"GRAIN_SIZE\":2,"
    "\"MOTTLE\":0.375,\"BRIGHTNESS\":1.25,\"CONTRAST\":1.125,\"SATURATION\":0.875,\"TINT\":[1,0.5,0.25],"
    "\"BROAD\":0.5,\"ROCK\":0.75,\"RIPPLES\":0.25,\"SHINE\":1.5,\"SPARKLE\":0.125,\"HEAT\":2,\"ROUND\":0.625,\"CLIFFS\":0.875}";

TEST(every_level_starts_from_the_same_relief_and_a_neutral_colour) {
    int level;

    for (level = 0; level <= 20; level++) {
        const Rs64LandLook *l = rs64_land_look(level);
        checkf(l->steep > 0 && l->grain_size > 0, "level %d has numbers", level);
    }
    check(rs64_land_look(19)->relief == 0.88f && rs64_land_look(19)->bumps == 0.7f, "the usual look");
    check(rs64_land_look(99) == rs64_land_look(19), "an unknown level gets the usual look");
}

TEST(nonnah_keeps_the_look_it_had) {
    const Rs64LandLook *l = rs64_land_look(2);

    check(l->relief == 0.88f && l->grain == 0.335f && l->bumps == 0.35f, "the usual relief and half the grain");
    check(l->round == 0 && l->cliffs == 0 && l->rock == 0 && l->broad == 0, "none of the new effects");
}

TEST(every_other_level_has_its_own_look) {
    int level;

    for (level = 0; level <= 20; level++) {
        if (level != 2 && level != 10 && level != 19) {
            checkf(rs64_land_look(level) != rs64_land_look(19), "level %d has its own", level);
        }
    }
}

TEST(a_whole_settings_text_is_read) {
    Rs64LandLook l;

    check(rs64_land_look_read(whole, &l), "it is read");
    check(l.relief == 0.5f && l.steep == 1.5f && l.hollow == 0.25f && l.bumps == 0.75f, "shape");
    check(l.grain == 0.125f && l.grain_size == 2 && l.mottle == 0.375f, "grain");
    check(l.brightness == 1.25f && l.contrast == 1.125f && l.saturation == 0.875f, "colour");
    check(l.tint[0] == 1 && l.tint[1] == 0.5f && l.tint[2] == 0.25f, "tint");
    check(l.broad == 0.5f && l.rock == 0.75f && l.ripples == 0.25f && l.shine == 1.5f, "effects");
    check(l.sparkle == 0.125f && l.heat == 2 && l.round == 0.625f && l.cliffs == 0.875f, "more effects and the hills");
}

TEST(a_missing_or_broken_setting_is_refused) {
    Rs64LandLook l;
    char text[sizeof(whole)];

    memcpy(text, whole, sizeof(whole));
    strstr(text, "0.5,0.25]")[0] = 'x';
    check(!rs64_land_look_read(text, &l), "a colour that is not a number");
    memcpy(text, whole, sizeof(whole));
    strstr(text, "CONTRAST")[0] = 'x';
    check(!rs64_land_look_read(text, &l), "a missing setting");
    check(!rs64_land_look_read("", &l), "no text");
    check(!rs64_land_look_load("/nowhere/land.json", &l), "no file");
}

TEST(a_given_look_is_used_on_every_level) {
    Rs64LandLook l;

    check(rs64_land_look_read(whole, &l), "it is read");
    rs64_land_look_override = &l;
    check(rs64_land_look(0) == &l && rs64_land_look(18) == &l, "every level has it");
    rs64_land_look_override = NULL;
}

TEST(the_game_has_the_settings_the_owner_tuned) {
    DIR *folder = opendir(LAND_SETTINGS);
    struct dirent *e;

    while (folder != NULL && (e = readdir(folder)) != NULL) {
        char path[1024];
        Rs64LandLook file;
        const float *a = (const float *)&file;
        const float *b = (const float *)rs64_land_look(atoi(e->d_name));
        unsigned i;

        if (strstr(e->d_name, ".json") == NULL) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", LAND_SETTINGS, e->d_name);
        if (!rs64_land_look_load(path, &file)) {
            checkf(0, "%s is not read", path);
            continue;
        }
        for (i = 0; i < sizeof(file) / sizeof(float); i++) {
            checkf(a[i] == b[i], "%s: number %u is %g in the file and %g in the game", e->d_name, i, (double)a[i], (double)b[i]);
        }
    }
    if (folder != NULL) {
        closedir(folder);
    }
}
