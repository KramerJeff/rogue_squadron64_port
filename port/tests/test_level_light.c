#include <math.h>
#include <string.h>

#include "../src/level_light.h"

#include "rs64_test.h"

typedef struct {
    const char *name;
    float base[3], sun[3], level[3], location[3];
    float ship[9];
    float towards[3];
    int casts;
} Level;

static const Level levels[] = {
    {"Mos Eisley", {117, 96, 74}, {203, 190, 163}, {255, 255, 255}, {0.374f, 0.624f, 0.686f},
     {0.805924f, 0.754713f, 0.686788f, 0.511583f, 0.486341f, 0.446969f, 1, 1, 1}, {-0.374f, -0.624f, -0.686f}, 1},
    {"Jade Moon", {4, 4, 4}, {52, 80, 114}, {136, 136, 136}, {0.7071f, 0.7071f, 0},
     {0.660707f, 0.733507f, 0.951905f, 0.532945f, 0.595365f, 0.782625f, 0.86f, 0.86f, 0.86f}, {-0.7071f, -0.7071f, 0}, 1},
    {"Construction Yard", {25, 25, 25}, {190, 113, 66}, {78, 84, 90}, {0, -0.832f, 0.555f},
     {0.874709f, 0.708103f, 0.606409f, 0.663730f, 0.518614f, 0.430036f, 0.791765f, 0.798824f, 0.805882f}, {0, -0.342f, -0.94f}, 0},
    {"Sullust", {26, 26, 26}, {40, 8, 8}, {97, 89, 88}, {0.57735f, 0.57735f, 0.57735f},
     {0.923111f, 0.718354f, 0.718354f, 0.560131f, 0.361194f, 0.361194f, 0.814118f, 0.804706f, 0.803529f},
     {-0.57735f, -0.57735f, -0.57735f}, 1},
    {"Calamari", {145, 146, 183}, {240, 235, 210}, {255, 255, 255}, {0.995f, 0.01f, -0.099f},
     {0.764802f, 0.762160f, 0.791219f, 0.477778f, 0.474601f, 0.473240f, 1, 1, 1}, {-0.9354f, -0.342f, 0.0931f}, 0},
};
#define LEVELS ((int)(sizeof(levels) / sizeof(levels[0])))

static float ahead[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
static const float white[3] = {1, 1, 1};
static float ship[9];

static int near(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

static float mean(const float *rgb) {
    return 0.30f * rgb[0] + 0.59f * rgb[1] + 0.11f * rgb[2];
}

static Rs64LevelLight lit(int scene, const float *base, const float *sun, const float *level) {
    static const float up[3] = {0, 1, 0};
    u32 words[RS64_LIGHT_WORDS];
    Rs64LevelLight l;

    rs64_light_words(scene, ahead, up, base, sun, level, words);
    memcpy(&l, words, sizeof(l));
    return l;
}

static void light_ships(const float *base, const float *sun, const float *level) {
    Rs64LevelLight l = lit(1, base, sun, level);

    rs64_light_on(RS64_LIT_SHIP, &l, ship, &ship[3], &ship[6]);
}

TEST(five_levels_keep_the_light_they_had) {
    int i;
    int k;

    for (i = 0; i < LEVELS; i++) {
        const Level *v = &levels[i];
        float level[3];
        float towards[3];

        for (k = 0; k < 3; k++) {
            level[k] = v->level[k] / 255.0f;
        }
        light_ships(v->base, v->sun, level);
        for (k = 0; k < 9; k++) {
            checkf(near(ship[k], v->ship[k]), "%s: ship light %d is %f, was %f", v->name, k, ship[k], v->ship[k]);
        }
        checkf(rs64_light_towards(v->location, towards) == v->casts, "%s: shadows", v->name);
        for (k = 0; k < 3; k++) {
            checkf(near(towards[k], v->towards[k]), "%s: direction %d is %f, was %f", v->name, k, towards[k], v->towards[k]);
        }
    }
}

TEST(a_place_without_a_sun_has_a_direction_but_no_shadows) {
    static const float below[3] = {0, -1, 0};
    float out[3];

    CHECK(!rs64_light_towards(NULL, out) && out[1] < 0.0f);
    CHECK(!rs64_light_towards(below, out) && out[1] < 0.0f);
}

TEST(the_light_is_seen_from_the_camera) {
    static float camera[4][3] = {{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}, {5, 6, 7}};
    static const float light[3] = {3.0f, 4.0f, 0.0f};
    u32 words[RS64_LIGHT_WORDS];
    Rs64LevelLight l;

    rs64_light_words(1, camera, light, white, white, white, words);
    memcpy(&l, words, sizeof(l));
    checkf(near(l.towards[0], 0) && near(l.towards[1], -0.8f) && near(l.towards[2], 0.6f), "%f %f %f", l.towards[0], l.towards[1],
           l.towards[2]);
    rs64_light_words(0, ahead, NULL, white, NULL, white, words);
    memcpy(&l, words, sizeof(l));
    CHECK(near(l.towards[1], -0.8f));
}

TEST(models_and_hills_are_lit_from_the_same_side) {
    int i;
    int k;

    for (i = 0; i < LEVELS; i++) {
        u32 words[RS64_LIGHT_WORDS];
        Rs64LevelLight l;

        rs64_light_words(1, ahead, levels[i].location, white, white, white, words);
        memcpy(&l, words, sizeof(l));
        for (k = 0; k < 3; k++) {
            checkf(near(l.towards[k], levels[i].towards[k]), "%s: direction %d is %f, the hills have %f", levels[i].name, k, l.towards[k],
                   levels[i].towards[k]);
        }
    }
}

TEST(colours_stay_in_range) {
    static const float base[3] = {117, 96, 74};
    static const float sun[3] = {203, 300, -20};
    Rs64LevelLight l = lit(1, base, sun, white);

    CHECK(l.base[0] == 117 && l.sun[0] == 203 && l.sun[1] == 255 && l.sun[2] == 0);
}

TEST(ships_take_the_light_of_the_level) {
    static const float grey[3] = {120, 120, 120};
    static const float night[3] = {4, 4, 4};
    static const float blue[3] = {52, 80, 114};
    static const float dim[3] = {0.53f, 0.53f, 0.53f};
    static const float lamp[3] = {180, 180, 180};
    float even;
    float day_sun;

    light_ships(grey, lamp, white);
    CHECK(near(ship[0], ship[2]) && near(ship[3], ship[5]) && ship[6] == 1.0f);
    even = mean(ship) + mean(&ship[3]) / 4;
    day_sun = mean(&ship[3]);
    checkf(fabsf(even - 0.885f) < 0.005f, "as bright all round as the paint was made for: %f", even);
    light_ships(night, blue, dim);
    checkf(ship[5] > ship[3] * 1.2f, "a blue sun: %f %f", ship[3], ship[5]);
    checkf(mean(&ship[3]) > day_sun, "deep shadows, a stronger sun: %f", mean(&ship[3]));
    checkf(ship[6] > 0.7f && ship[6] < 0.9f, "a dark level dims a ship a little: %f", ship[6]);
    even = mean(ship) + mean(&ship[3]) / 4;
    checkf(fabsf(even - 0.885f) < 0.01f, "the colour does not change the brightness: %f", even);
    checkf(mean(ship) > 0.7f, "the shaded side stays easy to see: %f", mean(ship));
    checkf(ship[2] > ship[0] * 1.2f, "the light all round is blue too: %f %f", ship[0], ship[2]);
}

TEST(a_strong_colour_of_the_sun_stays_gentle_on_ships) {
    static const float grey[3] = {26, 26, 26};
    static const float red[3] = {40, 8, 8};

    light_ships(grey, red, white);
    checkf(ship[3] < 2.2f * ship[4], "%f %f", ship[3], ship[4]);
}

TEST(green_never_leads_in_the_light_on_ships) {
    static const float lights[3][2][3] = {{{4, 4, 4}, {52, 80, 114}}, {{107, 156, 156}, {207, 211, 194}}, {{4, 4, 4}, {86, 170, 36}}};
    int i;
    int k;

    for (i = 0; i < 3; i++) {
        light_ships(lights[i][0], lights[i][1], white);
        for (k = 0; k < 6; k += 3) {
            const float *l = &ship[k];
            float most = l[2] > l[0] ? l[0] + (l[2] - l[0]) * 0.26f : l[0] * 1.001f;

            checkf(l[1] <= most, "light %d: %f %f %f", i, l[0], l[1], l[2]);
        }
    }
}

TEST(outside_a_level_ships_keep_the_white_light) {
    static const float some[3] = {52, 80, 114};
    static const float dim[3] = {0.5f, 0.5f, 0.5f};
    Rs64LevelLight away[2];
    float ambient[3];
    float sun[3];
    float most[3];
    int i;

    away[0] = lit(0, some, some, dim);
    away[1] = lit(1, some, NULL, dim);
    for (i = 0; i < 2; i++) {
        CHECK(!rs64_light_known(&away[i]));
        rs64_light_on(RS64_LIT_SHIP, &away[i], ambient, sun, most);
        CHECK(ambient[0] == 0.80f && ambient[2] == 0.80f && sun[1] == 0.34f && most[1] == 1.0f);
    }
}

TEST(buildings_keep_their_own_light) {
    static const float some[3] = {52, 80, 114};
    static const float dim[3] = {0.5f, 0.5f, 0.5f};
    Rs64LevelLight l = lit(1, some, some, dim);
    float ambient[3];
    float sun[3];
    float most[3];

    rs64_light_on(RS64_LIT_PLAIN, &l, ambient, sun, most);
    CHECK(ambient[0] == 0.56f && ambient[2] == 0.50f && sun[0] == 0.66f && sun[2] == 0.46f && most[0] == 1.0f);
    rs64_light_on(RS64_LIT_PAINTED, &l, ambient, sun, most);
    CHECK(ambient[0] == 0.64f && sun[2] == 0.74f && most[2] == 1.0f);
}
