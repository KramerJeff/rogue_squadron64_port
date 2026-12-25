#include "land_grain.h"

#include <stdlib.h>
#include <string.h>

#define FINE_CELLS (RS64_LAND_GRAIN_SIZE / 4)
#define FINE_STRENGTH 0.72f
#define STRENGTH 0.862f

typedef struct {
    int cell, next;
    float mix, change;
} Step;

static float point(int x, int y, u32 seed) {
    u32 n = ((u32)x * 1597334673u ^ (u32)y * 3812015801u ^ seed * 2798796415u) * 1597334673u;

    n ^= n >> 15;
    return (float)n / 4294967296.0f - 0.5f;
}

static float seen(float cells_a_texel) {
    float t = (cells_a_texel - 0.25f) / 0.35f;

    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

static void add_layer(float *out, int size, int cells, float strength, u32 seed) {
    Step *steps = malloc((size_t)size * sizeof(*steps));
    float *points = malloc((size_t)cells * (size_t)cells * sizeof(*points));
    int x;
    int y;

    if (steps == NULL || points == NULL) {
        free(steps);
        free(points);
        return;
    }
    for (x = 0; x < size; x++) {
        float place = (float)x * (float)cells / (float)size;
        int cell = (int)place;
        float f = place - (float)cell;
        steps[x] = (Step){cell, (cell + 1) % cells, f * f * (3.0f - 2.0f * f), 6.0f * f * (1.0f - f)};
    }
    for (y = 0; y < cells; y++) {
        for (x = 0; x < cells; x++) {
            points[y * cells + x] = point(x, y, seed) * strength;
        }
    }
    for (y = 0; y < size; y++) {
        Step down = steps[y];
        const float *upper = points + down.cell * cells;
        const float *lower = points + down.next * cells;
        for (x = 0; x < size; x++, out += 3) {
            Step s = steps[x];
            float a = upper[s.cell];
            float b = upper[s.next] - a;
            float c = lower[s.cell] - a;
            float d = lower[s.next] - lower[s.cell] - b;
            out[0] += s.change * (b + d * down.mix);
            out[1] += down.change * (c + d * s.mix);
            out[2] += a + b * s.mix + (c + d * s.mix) * down.mix;
        }
    }
    free(steps);
    free(points);
}

static s8 rounded(float v) {
    return (s8)(v * 127.0f + (v < 0.0f ? -0.5f : 0.5f));
}

void rs64_land_grain(int level, s8 *texels) {
    int size = RS64_LAND_GRAIN_SIZE >> level;
    size_t count = (size_t)size * (size_t)size;
    float *sums = calloc(count, 3 * sizeof(*sums));
    float fine = FINE_STRENGTH * seen((float)FINE_CELLS / (float)size);
    size_t i;

    memset(texels, 0, count * 4);
    if (sums == NULL) {
        return;
    }
    add_layer(sums, size, RS64_LAND_GRAIN_CELLS, STRENGTH, 5);
    if (fine > 0.0f) {
        add_layer(sums, size, FINE_CELLS, STRENGTH * fine, 9);
    }
    for (i = 0; i < count; i++) {
        texels[i * 4] = rounded(sums[i * 3] / (float)RS64_LAND_GRAIN_SLOPE);
        texels[i * 4 + 1] = rounded(sums[i * 3 + 1] / (float)RS64_LAND_GRAIN_SLOPE);
        texels[i * 4 + 2] = rounded(sums[i * 3 + 2]);
    }
    free(sums);
}
