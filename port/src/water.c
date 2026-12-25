#include "water.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 2
#define TILE_BYTES 30
#define POINTS 25
#define STEP 0.7853982f
#define LIST_DELAY 0.06666667f
#define TEXTURE_NUMBER 0x3FFF

static Rs64WaterView views[SLOTS];
static int now;
static float clock_time;
static int wanted_mode;
static int wanted_shine;
static int wanted_mark;

void rs64_water_set(int mode, int shine) {
    __atomic_store_n(&wanted_mode, mode, __ATOMIC_RELAXED);
    __atomic_store_n(&wanted_shine, shine, __ATOMIC_RELAXED);
}

void rs64_water_mark_always(int on) {
    __atomic_store_n(&wanted_mark, on, __ATOMIC_RELAXED);
}

void rs64_water_reset(void) {
    int i;

    for (i = 0; i < SLOTS; i++) {
        u32 *waves = views[i].shore_waves;
        u32 cap = views[i].shore_cap;
        memset(&views[i], 0, sizeof(views[i]));
        views[i].shore_waves = waves;
        views[i].shore_cap = cap;
    }
    now = 0;
    clock_time = 0.0f;
}

static float wave(const Rs64WaterView *v, int tile, int column, int row) {
    return sinf(v->phase_x + ((tile & 1) * 4 + column) % 8 * STEP) *
           sinf(v->phase_z + ((tile >> 1) * 4 + row) % 8 * STEP) * v->amplitude;
}

int rs64_water_waves(int slot, const u8 *heights, s32 level, float amplitude, float phase_x, float phase_z, float dt) {
    Rs64WaterView *v = &views[slot];
    int tile;
    int i;

    now = slot;
    clock_time += dt;
    v->mode = __atomic_load_n(&wanted_mode, __ATOMIC_RELAXED);
    v->shine = __atomic_load_n(&wanted_shine, __ATOMIC_RELAXED);
    v->marked = v->mode != RS64_WATER_N64 || __atomic_load_n(&wanted_mark, __ATOMIC_RELAXED);
    v->time = clock_time;
    v->amplitude = amplitude;
    v->phase_x = phase_x;
    v->phase_z = phase_z;
    v->base = level > 0 ? level - 0.5f : level + 0.5f;
    v->tiles = heights;
    v->shore_count = 0;
    if (v->mode == RS64_WATER_N64) {
        return 0;
    }
    for (tile = 0; tile < 4; tile++) {
        for (i = 0; i < POINTS; i++) {
            v->heights[tile][i] = (s16)lroundf(16.0f * (v->base + wave(v, tile, i % 5, i / 5)));
        }
    }
    return 1;
}

void rs64_water_normals(int tile, const u16 *blocks, float (*normals)[3], float height_scale) {
    static const u8 place[POINTS] = {0,  20, 5,  21, 1, 10, 11, 12, 13, 14, 6, 22, 7,
                                     23, 8,  15, 16, 17, 18, 19, 2,  24, 9,  4, 3};
    const Rs64WaterView *v = &views[now];
    float up = 256.0f / height_scale;
    int i;

    for (i = 0; i < POINTS; i++) {
        int column = i % 5;
        int row = i / 5;
        float *n = normals[blocks[place[i] / 5] + place[i] % 5];
        float dx = wave(v, tile, column + 7, row) - wave(v, tile, column + 1, row);
        float dz = wave(v, tile, column, row + 7) - wave(v, tile, column, row + 1);
        float length = sqrtf(dx * dx + up * up + dz * dz);
        n[0] = dx / length;
        n[1] = up / length;
        n[2] = dz / length;
    }
}

void rs64_water_shore(u32 index, const u8 *blend, const s8 *land, int tile) {
    Rs64WaterView *v = &views[now];
    s32 level = (s32)(v->base > 0.0f ? v->base + 0.5f : v->base - 0.5f);
    u32 waves = 0;
    int i;

    if (v->mode == RS64_WATER_N64) {
        return;
    }
    if (index >= v->shore_cap) {
        u32 cap = (index + 1) * 2;
        u32 *grown = realloc(v->shore_waves, cap * sizeof(*grown));
        if (grown == NULL) {
            return;
        }
        v->shore_waves = grown;
        v->shore_cap = cap;
    }
    for (i = 0; i < POINTS; i++) {
        waves |= (u32)(land[i] >= level) << i;
    }
    v->shore = blend - index * POINTS;
    v->shore_waves[index] = waves | (u32)tile << POINTS;
    v->shore_count = index + 1;
}

void rs64_water_origin(float x, float z) {
    views[now].origin_x = x;
    views[now].origin_z = z;
}

void rs64_water_picture_list(u32 list, const u16 *map, u32 count, float at) {
    Rs64WaterPictures *p;
    u32 i;

    if (list >= 16) {
        return;
    }
    p = &views[now].pictures[list];
    p->count = count <= RS64_WATER_PICTURES ? count : 0;
    p->at = at - list * LIST_DELAY;
    for (i = 0; i < p->count; i++) {
        p->number[i] = map[i * 2] & TEXTURE_NUMBER;
    }
}

u32 rs64_water_mark(int level) {
    if (views[now].tiles == NULL || !views[now].marked) {
        return 0;
    }
    views[now].level = level;
    return (u32)now + 1;
}

const Rs64WaterView *rs64_water_view(u32 mark) {
    return mark >= 1 && mark <= SLOTS ? &views[mark - 1] : NULL;
}

int rs64_water_tile_heights(const s8 *heights, s16 out[25]) {
    uintptr_t p = (uintptr_t)heights;
    int slot;
    u32 i;

    for (slot = 0; slot < SLOTS; slot++) {
        const Rs64WaterView *v = &views[slot];
        uintptr_t at = p - (uintptr_t)v->tiles;
        if (v->tiles == NULL || v->mode == RS64_WATER_N64) {
            continue;
        }
        if (at < 4 * TILE_BYTES && at % TILE_BYTES == 0) {
            memcpy(out, v->heights[at / TILE_BYTES], sizeof(v->heights[0]));
            return 1;
        }
        at = p - (uintptr_t)v->shore;
        if (at < v->shore_count * POINTS && at % POINTS == 0) {
            u32 waves = v->shore_waves[at / POINTS];
            const s16 *wet = v->heights[waves >> POINTS];
            for (i = 0; i < POINTS; i++) {
                out[i] = waves >> i & 1 ? wet[i] : (s16)(heights[i] * 16);
            }
            return 1;
        }
    }
    return 0;
}

s32 rs64_water_height(const s8 *heights, u32 point) {
    s16 smooth[POINTS];

    return rs64_water_tile_heights(heights, smooth) ? smooth[point] : heights[point] * 16;
}

static int list_with(const Rs64WaterView *v, int number) {
    int list;
    u32 i;

    for (list = 0; list < 16; list++) {
        for (i = 0; i < v->pictures[list].count; i++) {
            if (v->pictures[list].number[i] == number) {
                return list;
            }
        }
    }
    return -1;
}

int rs64_water_fade(const Rs64WaterView *v, int number, int *from, int *to, float *mix) {
    int list = list_with(v, number);
    const Rs64WaterPictures *p;
    float at;
    u32 k;

    if (list < 0) {
        return 0;
    }
    p = &v->pictures[list];
    at = p->at > 0.0f ? p->at : 0.0f;
    k = (u32)at;
    *mix = at - (float)k;
    *from = p->number[k % p->count];
    *to = p->number[(k + 1) % p->count];
    return 1;
}
