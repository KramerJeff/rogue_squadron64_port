#include "bunker.h"

#include <math.h>
#include <string.h>

#define SAME 0.5f
#define BRIGHTEST 1.2f

static const float approved[3] = {118.0f, 112.0f, 104.0f};

static Rs64BunkerShape shapes[RS64_BUNKER_SHAPES];
static u32 shape_count;
static float sizes[RS64_BUNKER_KINDS][3];
static u32 next_kind;

void rs64_bunker_shapes(const Rs64BunkerShape *made, u32 count) {
    count = count < RS64_BUNKER_SHAPES ? count : RS64_BUNKER_SHAPES;
    memcpy(shapes, made, count * sizeof(*made));
    __atomic_store_n(&shape_count, count, __ATOMIC_RELEASE);
}

u32 rs64_bunker_kind(const float size[3]) {
    u32 i;

    if (!(size[0] > 0.0f && size[1] > 0.0f && size[2] > 0.0f)) {
        return 0;
    }
    for (i = 0; i < RS64_BUNKER_KINDS; i++) {
        if (fabsf(sizes[i][0] - size[0]) < SAME && fabsf(sizes[i][1] - size[1]) < SAME && fabsf(sizes[i][2] - size[2]) < SAME) {
            return RS64_BUNKER_KIND + i;
        }
    }
    i = next_kind;
    next_kind = (next_kind + 1) % RS64_BUNKER_KINDS;
    memcpy(sizes[i], size, sizeof(sizes[i]));
    return RS64_BUNKER_KIND + i;
}

u32 rs64_bunker_fit(u32 kind, const float stretch[3], float fit[3]) {
    u32 count = __atomic_load_n(&shape_count, __ATOMIC_ACQUIRE);
    float nearest = INFINITY;
    const float *size;
    u32 model = 0;
    float wide;
    float deep;
    u32 i;
    int k;

    if (kind < RS64_BUNKER_KIND || kind >= RS64_BUNKER_KIND + RS64_BUNKER_KINDS || !(stretch[0] > 0.0f && stretch[1] > 0.0f && stretch[2] > 0.0f)) {
        return 0;
    }
    size = sizes[kind - RS64_BUNKER_KIND];
    wide = size[0] * stretch[0] / (size[1] * stretch[1]);
    deep = size[2] * stretch[2] / (size[1] * stretch[1]);
    for (i = 0; i < count; i++) {
        const float *own = shapes[i].size;
        float away = fabsf(logf(wide * own[1] / own[0])) + fabsf(logf(deep * own[1] / own[2]));

        if (away < nearest) {
            nearest = away;
            model = shapes[i].model;
            for (k = 0; k < 3; k++) {
                fit[k] = size[k] / own[k];
            }
        }
    }
    return model;
}

u32 rs64_bunker_tint(u32 brightest) {
    u8 colour[4];
    int i;

    memcpy(colour, &brightest, sizeof(colour));
    for (i = 0; i < 3; i++) {
        colour[i] = (u8)(fminf(colour[i] / approved[i], BRIGHTEST) * RS64_BUNKER_EVEN + 0.5f);
    }
    memcpy(&brightest, colour, sizeof(colour));
    return brightest;
}
