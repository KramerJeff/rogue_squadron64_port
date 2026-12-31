#include "level_light.h"

#include <math.h>
#include <string.h>

#define LOWEST_SUN 0.15f
#define COLOUR_SHARE 0.5f
#define MOST_GREEN 0.25f
#define LEVEL_SHARE 0.3f
#define DEEPER_SUN 0.28f
#define SUN_ALL_ROUND 0.25f
#define USUAL_SUN_HEIGHT 0.6f

typedef struct {
    float ambient[3], sun[3];
} Light;

_Static_assert(sizeof(Rs64LevelLight) == RS64_LIGHT_WORDS * sizeof(u32), "the words hold the whole light");

static const float usual_way[3] = {-0.4f, -0.8f, -0.45f};
static const Light own_light[] = {
    [RS64_LIT_PLAIN] = {{0.56f, 0.54f, 0.50f}, {0.66f, 0.58f, 0.46f}},
    [RS64_LIT_PAINTED] = {{0.64f, 0.64f, 0.64f}, {0.74f, 0.74f, 0.74f}},
    [RS64_LIT_SHIP] = {{0.80f, 0.80f, 0.80f}, {0.34f, 0.34f, 0.34f}},
};

static float length_of(const float *v) {
    return v == NULL ? 0.0f : sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

int (*rs64_light_film)(float out[3]);

int rs64_light_towards(const float *location, float out[3]) {
    float length = length_of(location);
    float flat;
    int i;

    if (rs64_light_film != NULL && rs64_light_film(out)) {
        return 1;
    }
    if (length > 0.0f && location[1] / length >= LOWEST_SUN) {
        for (i = 0; i < 3; i++) {
            out[i] = -location[i] / length;
        }
        return 1;
    }
    flat = location == NULL ? 0.0f : sqrtf(location[0] * location[0] + location[2] * location[2]);
    out[0] = flat > 0.0f ? -location[0] / flat * 0.94f : 0.55f;
    out[1] = flat > 0.0f ? -0.342f : -0.64f;
    out[2] = flat > 0.0f ? -location[2] / flat * 0.94f : 0.54f;
    return 0;
}

static void in_range(float out[3], const float *rgb) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = rgb[i] < 0.0f ? 0.0f : rgb[i] > 255.0f ? 255.0f : rgb[i];
    }
}

void rs64_light_words(int scene, float (*camera)[3], const float *location, const float *base, const float *sun,
                      const float *level, u32 *out) {
    Rs64LevelLight l = {0};
    float way[3];
    int i;

    if (length_of(location) > 0.0f) {
        rs64_light_towards(location, way);
    } else {
        memcpy(way, usual_way, sizeof(way));
    }
    for (i = 0; i < 3; i++) {
        l.towards[i] = camera[i][0] * way[0] + camera[i][1] * way[1] + camera[i][2] * way[2];
    }
    if (scene && sun != NULL) {
        in_range(l.base, base);
        in_range(l.sun, sun);
        memcpy(l.level, level, sizeof(l.level));
    }
    memcpy(out, &l, sizeof(l));
}

static float brightness(const float *rgb) {
    return 0.30f * rgb[0] + 0.59f * rgb[1] + 0.11f * rgb[2];
}

int rs64_light_known(const Rs64LevelLight *l) {
    return brightness(l->base) + brightness(l->sun) > 0.0f;
}

static void coloured(float *out, const float *rgb, float strength) {
    float all = brightness(rgb);
    float most;
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = all > 0.0f ? 1.0f + (rgb[i] / all - 1.0f) * COLOUR_SHARE : 1.0f;
    }
    most = out[0] + fmaxf(out[2] - out[0], 0.0f) * MOST_GREEN;
    out[1] = fminf(out[1], most);
    all = strength / brightness(out);
    for (i = 0; i < 3; i++) {
        out[i] *= all;
    }
}

static void light_ship(const Rs64LevelLight *l, float ambient[3], float sun[3], float most[3]) {
    float ground[3];
    float mixed[3];
    float deep;
    int i;

    for (i = 0; i < 3; i++) {
        ground[i] = l->base[i] + l->sun[i] * USUAL_SUN_HEIGHT;
        mixed[i] = ground[i] + l->sun[i];
        most[i] = 1.0f - (1.0f - l->level[i]) * LEVEL_SHARE;
    }
    deep = 1.0f - brightness(l->base) / brightness(ground);
    coloured(ambient, ground, ambient[0] - DEEPER_SUN * SUN_ALL_ROUND * deep);
    coloured(sun, mixed, sun[0] + DEEPER_SUN * deep);
}

void rs64_light_on(int kind, const Rs64LevelLight *l, float ambient[3], float sun[3], float most[3]) {
    memcpy(ambient, own_light[kind].ambient, sizeof(own_light[kind].ambient));
    memcpy(sun, own_light[kind].sun, sizeof(own_light[kind].sun));
    most[0] = most[1] = most[2] = 1.0f;
    if (kind == RS64_LIT_SHIP && rs64_light_known(l)) {
        light_ship(l, ambient, sun, most);
    }
}
