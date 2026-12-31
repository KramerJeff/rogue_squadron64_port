#include "ground.h"

#include <stddef.h>
#include <string.h>

#include "../hash.h"

#define POINTS ((RS64_GROUND_SEGMENTS + 1) * (RS64_GROUND_SEGMENTS + 1))
#define KEPT_SHAPES 2048u

int (*rs64_gfx_ground)(float x, float z, float eye_x, float eye_z, Rs64GfxGround *out);

typedef struct {
    Rs64GfxGround ground;
    float heights[POINTS];
} KeptShape;

static KeptShape kept[KEPT_SHAPES];
static u32 shapes_made;

static float slope(float before, float here, float after) {
    float a = here - before;
    float b = after - here;

    return a * b > 0.0f ? 2.0f * a * b / (a + b) : 0.0f;
}

static float bend(float from, float to, float from_slope, float to_slope, float t, float round) {
    float u = 1.0f - t;

    return t * u * (u * (from_slope - (to - from)) + t * ((to - from) - to_slope)) * round;
}

static float curve(float t, float round) {
    return t + (t * t * (3.0f - 2.0f * t) - t) * round;
}

static float mix(float a, float b, float t) {
    return a + (b - a) * t;
}

static float height(const float (*h)[7], float round, float x, float z) {
    int column = x >= 4.0f ? 3 : (int)x;
    int row = z >= 4.0f ? 3 : (int)z;
    float across[2];
    float down[2];
    const float *near;
    const float *far;
    float over;
    float along;
    int k;

    x -= (float)column;
    z -= (float)row;
    near = &h[row + 1][column + 1];
    far = near + 7;
    for (k = 0; k < 2; k++) {
        const float *r = k == 0 ? near : far;
        const float *c = near + k;
        across[k] = mix(r[0], r[1], x) + bend(r[0], r[1], slope(r[-1], r[0], r[1]), slope(r[0], r[1], r[2]), x, round);
        down[k] = mix(c[0], c[7], z) + bend(c[0], c[7], slope(c[-7], c[0], c[7]), slope(c[0], c[7], c[14]), z, round);
    }
    if (x == 0.0f || x == 1.0f) {
        return down[x == 1.0f];
    }
    if (z == 0.0f || z == 1.0f) {
        return across[z == 1.0f];
    }
    over = curve(x, round);
    along = curve(z, round);
    return mix(across[0], across[1], along) + mix(down[0], down[1], over) -
           mix(mix(near[0], near[1], over), mix(far[0], far[1], over), along);
}

static float edge_height(const float (*h)[7], float round, int at, int segments, int coarse, int side) {
    int step = segments / coarse;
    int from = at / step * step;
    float part = (float)(at - from) / (float)step;
    float scale = 4.0f / (float)segments;
    float ends[2];
    int k;

    for (k = 0; k < 2; k++) {
        float place = (float)(from + (part > 0.0f ? k * step : 0)) * scale;
        float still = side & 1 ? 4.0f : 0.0f;
        ends[k] = side < 2 ? height(h, round, still, place) : height(h, round, place, still);
    }
    return mix(ends[0], ends[1], part);
}

void rs64_gfx_ground_shape(const float around[7][7], float round, int segments, const int edges[4], float *heights) {
    float scale = 4.0f / (float)segments;
    int i;
    int j;

    for (j = 0; j <= segments; j++) {
        for (i = 0; i <= segments; i++) {
            int side = i == 0 ? 0 : i == segments ? 1 : j == 0 ? 2 : j == segments ? 3 : -1;
            *heights++ = side < 0 ? height(around, round, (float)i * scale, (float)j * scale)
                                  : edge_height(around, round, side < 2 ? j : i, segments, edges[side], side);
        }
    }
}

const float *rs64_gfx_ground_heights(const Rs64GfxGround *g) {
    KeptShape *k = &kept[rs64_hash_bytes(0, g, sizeof(*g)) & (KEPT_SHAPES - 1)];

    if (memcmp(&k->ground, g, sizeof(*g)) != 0) {
        shapes_made++;
        k->ground = *g;
        rs64_gfx_ground_shape(g->around, g->round, g->segments, g->edge, k->heights);
    }
    return k->heights;
}

u32 rs64_gfx_ground_shapes_made(void) {
    return shapes_made;
}
