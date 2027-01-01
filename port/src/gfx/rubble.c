#include "rubble.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WORLD_UNIT 256.0f
#define PICTURE 16.0f
#define PIXELS_ACROSS 64.0f
#define SHEET 1024.0f
#define USUAL_HIGH 2.84f
#define TALL_HIGH 4.0f
#define LOWEST_HIGH 0.5f
#define NATURAL 1.2637f
#define SAME 0.004f
#define FURTHEST 6.0f
#define KEPT 400
#define HEAP_CELLS 125
#define WALL_STEPS 66
#define BELOW -0.16f
#define PI 3.14159265f

typedef struct {
    float x, y, z;
} Spot;

typedef struct {
    Rs64Rubble *out;
    float half[3];
    float high;
    int round;
    u32 dice;
    float crop[2];
    int flip[2];
} Site;

typedef struct {
    u32 kind;
    float wide, deep;
    u32 model;
} Kept;

static const char *const names[RS64_RUBBLE_KINDS] = {"bld_a_dst", "bld_b_dst", "bld_c_dst", "fueltnk_dst"};
static const float boxes[RS64_RUBBLE_KINDS][3] = {{11.79f, 4.0f, 8.0f}, {4.0f, 2.809f, 4.0f}, {12.0f, 2.84f, 6.0f}, {6.914f, 1.996f, 6.914f}};
static Kept kept[KEPT];
static int kept_count;
static u32 pictures[2];

u32 rs64_rubble_kind(const char *name) {
    u32 i;

    for (i = 0; i < RS64_RUBBLE_KINDS; i++) {
        if (strncmp(names[i], name, 16) == 0) {
            return i + 1;
        }
    }
    return 0;
}

const float *rs64_rubble_box(u32 kind) {
    return boxes[kind - 1];
}

void rs64_rubble_pictures(u32 heap, u32 walls) {
    __atomic_store_n(&pictures[1], walls, __ATOMIC_RELAXED);
    __atomic_store_n(&pictures[0], heap, __ATOMIC_RELEASE);
}

static float roll(Site *s, float low, float high) {
    s->dice = s->dice * 1664525u + 1013904223u;
    return low + (high - low) * (float)(s->dice >> 8) / 16777216.0f;
}

static float speck(int x, int z, u32 seed) {
    u32 n = (u32)x * 374761393u + (u32)z * 668265263u + seed * 2246822519u;

    n = (n ^ (n >> 13)) * 1274126177u;
    return (float)((n ^ (n >> 16)) >> 8) / 16777216.0f;
}

static float smooth(float t) {
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

static float lumps(float x, float z, u32 seed) {
    int i = (int)floorf(x);
    int k = (int)floorf(z);
    float a = smooth(x - i);
    float b = smooth(z - k);
    float near = speck(i, k, seed) + (speck(i + 1, k, seed) - speck(i, k, seed)) * a;
    float far = speck(i, k + 1, seed) + (speck(i + 1, k + 1, seed) - speck(i, k + 1, seed)) * a;

    return near + (far - near) * b;
}

static float edge_distance(const Site *s, float x, float z) {
    if (s->round) {
        float r = sqrtf(x * x / (s->half[0] * s->half[0]) + z * z / (s->half[2] * s->half[2]));

        return (1.0f - r) * fminf(s->half[0], s->half[2]);
    }
    return fminf(s->half[0] - fabsf(x), s->half[2] - fabsf(z));
}

static float ground(const Site *s, float x, float z) {
    float room = fminf(s->half[0], s->half[2]);
    float top = fminf(s->high * (s->round && s->high > 1.5f ? 0.4f : 0.52f), room * 0.9f + 0.1f);
    float slope = fminf(fminf(1.3f, room * 0.8f), 0.2f + top * 1.1f);
    float lump = lumps(x * 0.55f + 40.0f, z * 0.55f + 40.0f, 7) * 0.65f + lumps(x * 1.4f + 40.0f, z * 1.4f + 40.0f, 8) * 0.35f;

    return BELOW * 0.5f + (top * (0.3f + 0.9f * lump) - BELOW * 0.5f) * smooth(edge_distance(s, x, z) / slope);
}

static u32 corner(Site *s, Spot p, float u, float v, float shade) {
    Rs64Rubble *o = s->out;
    u8 tone = (u8)(shade * 255.0f);

    o->vertices[o->vertex_count] = (Rs64ModelVertex){p.x, p.y, p.z, 0.0f, 0.0f, 0.0f, u, v, tone, tone, tone, 255};
    return o->vertex_count++;
}

static void face(Site *s, u32 a, u32 b, u32 c) {
    Rs64Rubble *o = s->out;
    Rs64ModelVertex *v = o->vertices;
    float p[3] = {v[b].x - v[a].x, v[b].y - v[a].y, v[b].z - v[a].z};
    float q[3] = {v[c].x - v[a].x, v[c].y - v[a].y, v[c].z - v[a].z};
    float way[3] = {p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0]};
    u32 at[3] = {a, b, c};
    int i;

    for (i = 0; i < 3; i++) {
        o->indices[o->index_count++] = (u16)at[i];
        v[at[i]].nx += way[0];
        v[at[i]].ny += way[1];
        v[at[i]].nz += way[2];
    }
}

static void patch(Site *s, const Spot p[4], const float uv[4][2], const float shade[4]) {
    u32 first = s->out->vertex_count;
    int i;

    if (first + 4 > RS64_RUBBLE_VERTICES) {
        return;
    }
    for (i = 0; i < 4; i++) {
        corner(s, p[i], uv[i][0], uv[i][1], shade[i]);
    }
    face(s, first, first + 1, first + 2);
    face(s, first, first + 2, first + 3);
}

static float cropped(const Site *s, int axis, float at, int tiles) {
    float size = s->half[axis * 2] * 2.0f;
    float t;
    int tile;

    if (tiles == 1) {
        t = s->crop[axis] + (at / size + 0.5f) * fminf(size / PICTURE, 1.0f);
        return 0.01f + 0.98f * (s->flip[axis] ? 1.0f - t : t);
    }
    t = (at / size + 0.5f) * tiles;
    tile = (int)floorf(t + 0.0001f);
    return 0.01f + 0.98f * ((tile & 1) ? 1.0f - (t - tile) : t - tile);
}

static float spread(const Site *s, int axis, int i, int cells, int tiles) {
    float rim = fminf(0.45f / s->half[axis], 2.0f / cells);

    if (cells < 5) {
        return 2.0f * i / cells - 1.0f;
    }
    if (tiles > 1) {
        return i == 1 ? rim - 1.0f : i == cells - 1 ? 1.0f - rim : 2.0f * i / cells - 1.0f;
    }
    return i == 0 ? -1.0f : i == cells ? 1.0f : (1.0f - rim) * (2.0f * (i - 1) / (cells - 2) - 1.0f);
}

static void heap(Site *s) {
    float wide = s->half[0] * 2.0f;
    float deep = s->half[2] * 2.0f;
    int tiles[2] = {(int)ceilf(wide / (PICTURE * 1.01f)), (int)ceilf(deep / (PICTURE * 1.01f))};
    float cell = fmaxf(sqrtf(wide * deep / HEAP_CELLS), 0.34f);
    int cells[2];
    u32 first = s->out->vertex_count;
    int i;
    int k;

    for (i = 0; i < 2; i++) {
        int each = (int)ceilf((i == 0 ? wide : deep) / cell / tiles[i]);

        cells[i] = tiles[i] * (each < 4 ? 4 : each > 40 ? 40 : each);
        s->crop[i] = roll(s, 0.0f, fmaxf(0.0f, 1.0f - s->half[i * 2] * 2.0f / PICTURE));
        s->flip[i] = roll(s, 0.0f, 1.0f) > 0.5f;
    }
    for (k = 0; k <= cells[1]; k++) {
        for (i = 0; i <= cells[0]; i++) {
            float u = spread(s, 0, i, cells[0], tiles[0]);
            float v = spread(s, 2, k, cells[1], tiles[1]);
            float x = s->half[0] * u * (s->round ? sqrtf(1.0f - v * v / 2.0f) : 1.0f);
            float z = s->half[2] * v * (s->round ? sqrtf(1.0f - u * u / 2.0f) : 1.0f);
            float y = ground(s, x, z);
            float shade = 0.66f + 0.34f * smooth(edge_distance(s, x, z) / 0.9f);

            corner(s, (Spot){x, y, z}, cropped(s, 0, x, tiles[0]), cropped(s, 1, z, tiles[1]), shade);
        }
    }
    for (k = 0; k < cells[1]; k++) {
        for (i = 0; i < cells[0]; i++) {
            u32 a = first + (u32)(k * (cells[0] + 1) + i);
            u32 b = a + 1;
            u32 c = a + (u32)cells[0] + 1;
            u32 d = c + 1;

            if (((i * 2 < cells[0]) == (k * 2 < cells[1]))) {
                face(s, a, c, b);
                face(s, b, c, d);
            } else {
                face(s, a, c, d);
                face(s, a, d, b);
            }
        }
    }
    s->out->heap_indices = s->out->index_count;
}

static float clamped(float v, float most) {
    return v < -most ? -most : v > most ? most : v;
}

static void held(const Site *s, Spot *p) {
    if (s->round) {
        float r = sqrtf(p->x * p->x / (s->half[0] * s->half[0]) + p->z * p->z / (s->half[2] * s->half[2]));

        if (r > 1.0f) {
            p->x /= r;
            p->z /= r;
        }
    }
    p->x = clamped(p->x, s->half[0]);
    p->z = clamped(p->z, s->half[2]);
    p->y = clamped(p->y - BELOW, s->high - BELOW) + BELOW;
    p->y = fmaxf(p->y, BELOW);
}

static void along(const Site *s, float at, float length, float in, Spot *p, Spot *out) {
    if (s->round) {
        float turn = at / length * 2.0f * PI;

        *out = (Spot){cosf(turn), 0.0f, sinf(turn)};
        *p = (Spot){(s->half[0] - in) * out->x, 0.0f, (s->half[2] - in) * out->z};
        return;
    }
    {
        float w = s->half[0] - in;
        float d = s->half[2] - in;
        float sides[4] = {2.0f * w, 2.0f * d, 2.0f * w, 2.0f * d};
        int side = 0;

        while (side < 3 && at > sides[side]) {
            at -= sides[side++];
        }
        at = fminf(at, sides[side]);
        *p = side == 0 ? (Spot){at - w, 0.0f, -d} : side == 1 ? (Spot){w, 0.0f, at - d} : side == 2 ? (Spot){w - at, 0.0f, d} : (Spot){-w, 0.0f, d - at};
        *out = side == 0 ? (Spot){0.0f, 0.0f, -1.0f} : side == 1 ? (Spot){1.0f, 0.0f, 0.0f} : side == 2 ? (Spot){0.0f, 0.0f, 1.0f} : (Spot){-1.0f, 0.0f, 0.0f};
    }
}

static float wall_top(const Site *s, int step, int steps, u32 seed) {
    float patch_at = (float)step / fmaxf(1.0f, roundf(steps / 7.0f)) * roundf(steps / 7.0f) / 7.0f;
    float rough = lumps(patch_at * 1.3f + 9.0f, 0.5f, seed);
    float top = (rough - 0.4f) / 0.5f;

    (void)s;
    return top <= 0.0f ? 0.0f : fminf(1.0f, 0.25f + 0.75f * top) * (0.6f + 0.4f * speck(step, 3, seed));
}

static void wall_piece(Site *s, const Spot p[2], const Spot out[2], float low, const float top[2], float thick, const float at[2], int ends) {
    float band = s->round ? 0.25f : 0.0f;
    float u[2] = {at[0], at[1]};
    Spot c[2][4];
    int i;
    int k;

    for (i = 0; i < 2; i++) {
        float lean = s->round ? 0.1f * sinf(atan2f(out[i].z, out[i].x) * 3.0f) * top[i] : 0.0f;
        const Spot foot = p[i];

        for (k = 0; k < 4; k++) {
            float off = (k < 2 ? 0.5f : -0.5f) * thick + ((k == 1 || k == 2) ? lean : 0.0f);

            c[i][k] = (Spot){foot.x + out[i].x * off, k == 0 || k == 3 ? low : k == 1 ? top[i] : top[i] * 0.93f, foot.z + out[i].z * off};
            held(s, &c[i][k]);
        }
    }
    for (k = 0; k < 3; k++) {
        Spot q[4] = {c[0][k], c[0][k + 1], c[1][k + 1], c[1][k]};
        float shade[4] = {k == 0 ? 0.68f : 1.0f, k == 2 ? 0.68f : 1.0f, k == 2 ? 0.68f : 1.0f, k == 0 ? 0.68f : 1.0f};
        float uv[4][2];
        int j;

        for (j = 0; j < 4; j++) {
            int second = j > 1;
            int upper = j == 1 || j == 2;
            float high = k == 1 ? 0.77f + (upper ? 1.0f : 0.0f) * thick * PIXELS_ACROSS / SHEET : band + 0.24f - fmaxf(0.0f, q[j].y) * 0.0625f * 0.94f;

            uv[j][0] = u[second];
            uv[j][1] = high;
        }
        patch(s, q, uv, shade);
    }
    for (i = 0; i < 2; i++) {
        if (ends & (1 << i)) {
            Spot q[4] = {c[i][0], c[i][1], c[i][2], c[i][3]};
            Spot r[4] = {c[i][3], c[i][2], c[i][1], c[i][0]};
            float tall = top[i] / PICTURE;
            float uv[4][2] = {{0.02f, 0.77f}, {0.02f + tall, 0.77f}, {0.02f + tall, 0.77f + thick / PICTURE}, {0.02f, 0.77f + thick / PICTURE}};
            float shade[4] = {0.7f, 1.0f, 1.0f, 0.7f};

            patch(s, i == 0 ? r : q, uv, shade);
        }
    }
}

static void walls(Site *s) {
    float thick = s->round ? 0.07f : fminf(0.32f, fminf(s->half[0], s->half[2]) * 0.22f);
    float in = s->round ? 0.18f : thick * 0.5f + 0.04f;
    float length = s->round ? PI * (s->half[0] + s->half[2] - 2.0f * in) : 4.0f * (s->half[0] + s->half[2] - 2.0f * in);
    int steps = (int)fmaxf(s->round ? 24.0f : 12.0f, fminf(length / 0.55f, WALL_STEPS * (length > 90.0f ? length / 90.0f : 1.0f)));
    float tops[1024];
    float most = 0.0f;
    u32 seed = s->dice;
    int i;

    steps = steps > 1000 ? 1000 : steps;
    for (i = 0; i < steps; i++) {
        tops[i] = wall_top(s, i, steps, seed);
        most = fmaxf(most, tops[i]);
    }
    if (most == 0.0f) {
        tops[0] = tops[1] = tops[2] = most = 1.0f;
    }
    for (i = 0; i < steps; i++) {
        tops[i] *= s->high / most;
    }
    for (i = 0; i < steps; i++) {
        int next = (i + 1) % steps;
        int before = (i + steps - 1) % steps;
        float ends[2] = {length * (i + 0.5f) / steps, length * (i + 1.5f) / steps};
        float at[2];
        float pair[2] = {tops[i], tops[next]};
        float base;
        Spot p[2];
        Spot out[2];
        int k;

        if (tops[i] == 0.0f || tops[next] == 0.0f) {
            continue;
        }
        for (k = 0; k < 2; k++) {
            along(s, ends[k] > length ? ends[k] - length : ends[k], length, in, &p[k], &out[k]);
        }
        if (!s->round && (out[0].x != out[1].x || out[0].z != out[1].z)) {
            Spot turn = {out[0].x != 0.0f ? p[0].x : p[1].x, 0.0f, out[0].z != 0.0f ? p[0].z : p[1].z};
            float middle = (pair[0] + pair[1]) * 0.5f;
            float first = hypotf(turn.x - p[0].x, turn.z - p[0].z);
            float second = hypotf(turn.x - p[1].x, turn.z - p[1].z);
            float over = thick * 0.5f;
            Spot a[2] = {p[0], {turn.x + out[1].x * over, 0.0f, turn.z + out[1].z * over}};
            Spot b[2] = {{turn.x + out[0].x * over, 0.0f, turn.z + out[0].z * over}, p[1]};
            Spot ao[2] = {out[0], out[0]};
            Spot bo[2] = {out[1], out[1]};
            float at_a[2] = {0.03f, 0.03f + first / PICTURE};
            float at_b[2] = {0.2f, 0.2f + second / PICTURE};
            float corner_top = first <= 0.02f ? pair[0] : second <= 0.02f ? pair[1] : middle;
            float top_a[2] = {pair[0], corner_top};
            float top_b[2] = {corner_top, pair[1]};

            if (first > 0.02f) {
                wall_piece(s, a, ao, BELOW, top_a, thick, at_a, 1 | 2);
            }
            if (second > 0.02f) {
                wall_piece(s, b, bo, BELOW, top_b, thick, at_b, 1 | 2);
            }
            continue;
        }
        base = ends[0] / PICTURE;
        base -= floorf(base);
        at[0] = base;
        at[1] = base + (ends[1] - ends[0]) / PICTURE;
        if (at[1] > 1.0f) {
            at[0] -= at[1] - 1.0f;
            at[1] = 1.0f;
        }
        wall_piece(s, p, out, BELOW, pair, thick, at, (tops[before] == 0.0f ? 1 : 0) | (tops[(next + 1) % steps] == 0.0f ? 2 : 0));
    }
}

static void block(Site *s, Spot at, const float half[3], const float turn[3], float rough, float shade, int steel) {
    static const u8 sides[6][4] = {{4, 7, 6, 5}, {0, 4, 5, 1}, {1, 5, 6, 2}, {2, 6, 7, 3}, {3, 7, 4, 0}, {0, 1, 2, 3}};
    int bare = half[1] * 3.0f < half[0];
    float cx = cosf(turn[0]), sx = sinf(turn[0]);
    float cy = cosf(turn[1]), sy = sinf(turn[1]);
    float cz = cosf(turn[2]), sz = sinf(turn[2]);
    Spot c[8];
    int i;
    int k;
    float u0 = (steel ? 0.5f : 0.0f) + 0.01f;
    float v0 = 0.51f;
    float slack_u = 0.48f - 2.0f * fmaxf(half[0], half[2]) / PICTURE;
    float slack_v = 0.23f - 2.0f * fmaxf(half[1], half[2]) / PICTURE;

    u0 += roll(s, 0.0f, fmaxf(slack_u, 0.0f));
    v0 += roll(s, 0.0f, fmaxf(slack_v, 0.0f));
    for (i = 0; i < 8; i++) {
        float x = ((i & 3) == 1 || (i & 3) == 2 ? 1.0f : -1.0f) * half[0] * (1.0f + roll(s, -rough, rough));
        float y = (i > 3 ? 1.0f : -1.0f) * half[1] * (1.0f + roll(s, -rough, rough) * 0.5f);
        float z = ((i & 3) > 1 ? 1.0f : -1.0f) * half[2] * (1.0f + roll(s, -rough, rough));
        float a = x * cz - y * sz;
        float b = x * sz + y * cz;
        float d = b * sx + z * cx;

        b = b * cx - z * sx;
        c[i] = (Spot){at.x + a * cy + d * sy, at.y + b, at.z - a * sy + d * cy};
    }
    for (k = 0; k < (bare ? 6 : 5); k++) {
        Spot q[4];
        float uv[4][2];
        float tone[4];
        float across = k == 0 || k == 5 ? half[0] : k == 1 || k == 3 ? half[0] : half[2];
        float up = k == 0 || k == 5 ? half[2] : half[1];

        for (i = 0; i < 4; i++) {
            int v = sides[k][i];

            q[i] = c[v];
            held(s, &q[i]);
            uv[i][0] = u0 + (k == 0 ? (i == 2 || i == 3 ? 1.0f : 0.0f) : (i > 1 ? 1.0f : 0.0f)) * 2.0f * across / PICTURE;
            uv[i][1] = v0 + (i == 1 || i == 2 ? 1.0f : 0.0f) * 2.0f * up / PICTURE;
            tone[i] = shade * (v > 3 ? 1.0f : 0.7f);
        }
        if (k == 0 || k == 5) {
            float from[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};

            for (i = 0; i < 4; i++) {
                uv[i][0] = u0 + from[i][0] * 2.0f * half[0] / PICTURE;
                uv[i][1] = v0 + from[i][1] * 2.0f * half[2] / PICTURE;
            }
        }
        patch(s, q, uv, tone);
    }
}

static Spot somewhere(Site *s, float reach) {
    Spot p;
    float w = fmaxf(0.0f, s->half[0] - reach);
    float d = fmaxf(0.0f, s->half[2] - reach);

    do {
        p = (Spot){roll(s, -1.0f, 1.0f), 0.0f, roll(s, -1.0f, 1.0f)};
    } while (s->round && p.x * p.x + p.z * p.z > 1.0f);
    p.x *= w;
    p.z *= d;
    p.y = ground(s, p.x, p.z);
    return p;
}

static int counted(float area, float each, int least, int most) {
    int n = (int)(area / each);

    return n < least ? least : n > most ? most : n;
}

static void pieces(Site *s) {
    float area = s->half[0] * s->half[2] * 4.0f;
    float narrow = fminf(s->half[0], s->half[2]);
    float big = fminf(1.0f, narrow * 0.45f) * fminf(1.0f, 0.55f + s->high * 0.2f);
    int slabs = counted(area, 13.0f, 2, 12);
    int stones = counted(area, 4.5f, 6, 34);
    int beams = counted(area, 30.0f, 1, 7);
    int i;

    if (s->round) {
        float long_half = narrow * 0.42f;
        float half[3] = {long_half, 0.05f, narrow * 0.13f};
        float turn[3] = {0.12f, roll(s, 0.0f, 2.0f * PI), asinf(fminf(0.7f, s->high * 0.42f / long_half))};

        block(s, (Spot){0.0f, s->high * 0.52f, 0.0f}, half, turn, 0.12f, 0.9f, 1);
    }
    for (i = 0; i < slabs; i++) {
        float half[3] = {big * roll(s, 0.75f, 1.5f), s->round ? 0.04f : 0.09f, big * roll(s, 0.55f, 1.0f)};
        float tilt = fminf(0.4f, s->high * 0.22f);
        float turn[3] = {roll(s, -tilt, tilt), roll(s, 0.0f, 2.0f * PI), roll(s, -tilt, tilt)};
        Spot at = somewhere(s, fmaxf(half[0], half[2]));

        at.y += 0.05f + half[0] * tilt * 0.45f;
        block(s, at, half, turn, 0.14f, roll(s, 0.85f, 1.0f), s->round);
    }
    for (i = 0; i < stones; i++) {
        float size = fminf(0.5f, narrow * 0.4f) * roll(s, 0.35f, 1.0f) * fminf(1.0f, 0.45f + s->high * 0.25f);
        float half[3] = {size * roll(s, 0.6f, 1.2f), size * roll(s, 0.4f, 0.75f), size * roll(s, 0.6f, 1.2f)};
        float turn[3] = {roll(s, -0.5f, 0.5f), roll(s, 0.0f, 2.0f * PI), roll(s, -0.5f, 0.5f)};
        Spot at = somewhere(s, size);

        at.y += half[1] * 0.35f;
        block(s, at, half, turn, 0.22f, roll(s, 0.75f, 1.0f), 0);
    }
    for (i = 0; i < beams; i++) {
        float half[3] = {fminf(1.7f, narrow * 0.7f) * roll(s, 0.6f, 1.0f), 0.075f, 0.075f};
        float rise = fminf(0.45f, s->high * 0.2f);
        float turn[3] = {0.0f, roll(s, 0.0f, 2.0f * PI), roll(s, 0.3f, 1.0f) * rise};
        Spot at = somewhere(s, half[0]);

        at.y += half[0] * rise * 0.6f + 0.06f;
        block(s, at, half, turn, 0.04f, 0.5f, 1);
    }
}

void rs64_rubble_make(u32 kind, const float size[3], Rs64Rubble *out) {
    Site s;
    float longest = fmaxf(size[0], size[2]) / size[1];
    float high = longest < 1.5f ? TALL_HIGH : fminf(USUAL_HIGH, fmaxf(LOWEST_HIGH, PICTURE / longest));
    u32 i;

    memset(&s, 0, sizeof(s));
    memset(out, 0, sizeof(*out));
    s.out = out;
    s.round = kind == RS64_RUBBLE_TANK;
    s.high = high;
    out->unit = size[1] / high;
    s.half[0] = size[0] / out->unit * 0.5f;
    s.half[1] = high;
    s.half[2] = size[2] / out->unit * 0.5f;
    s.dice = kind * 7919u + (u32)lroundf(logf(size[0] / size[1]) * 64.0f) * 104729u + (u32)lroundf(logf(size[2] / size[1]) * 64.0f) * 1299709u;
    heap(&s);
    walls(&s);
    pieces(&s);
    for (i = 0; i < out->vertex_count; i++) {
        Rs64ModelVertex *v = &out->vertices[i];
        float n = sqrtf(v->nx * v->nx + v->ny * v->ny + v->nz * v->nz);

        v->x *= out->unit;
        v->y *= out->unit;
        v->z *= out->unit;
        v->nx = n > 0.0f ? v->nx / n : 0.0f;
        v->ny = n > 0.0f ? v->ny / n : 1.0f;
        v->nz = n > 0.0f ? v->nz / n : 0.0f;
    }
}

static u32 made(u32 kind, const float size[3]) {
    Rs64Rubble *r = malloc(sizeof(*r));
    u32 heap_picture = __atomic_load_n(&pictures[0], __ATOMIC_ACQUIRE);
    u32 model;
    u32 i;

    if (r == NULL || heap_picture == 0) {
        free(r);
        return 0;
    }
    rs64_rubble_make(kind, size, r);
    for (i = 0; i < r->vertex_count; i++) {
        Rs64ModelVertex *v = &r->vertices[i];

        v->x *= -WORLD_UNIT;
        v->y *= -WORLD_UNIT;
        v->z *= WORLD_UNIT;
        v->nx = -v->nx;
        v->ny = -v->ny;
    }
    {
        const Rs64ModelGroup groups[2] = {
            {.first_index = 0, .index_count = r->heap_indices, .picture = (u8)heap_picture, .tinted = 1},
            {.first_index = r->heap_indices, .index_count = r->index_count - r->heap_indices, .picture = (u8)pictures[1], .tinted = 1}};
        const Rs64ModelShape shape = {r->vertices, r->vertex_count, r->indices, r->index_count, groups, 2};

        model = rs64_model_add(&shape);
    }
    free(r);
    return model;
}

u32 rs64_rubble_fit(u32 kind, const float stretch[3], float fit[3]) {
    const float *box;
    float ratio[2];
    float nearest = SAME;
    float most;
    float least;
    Kept wanted;
    float size[3];
    int i;

    if (kind == 0 || kind > RS64_RUBBLE_KINDS || !(stretch[0] > 0.0f && stretch[1] > 0.0f && stretch[2] > 0.0f)) {
        return 0;
    }
    most = fmaxf(stretch[0], fmaxf(stretch[1], stretch[2]));
    least = fminf(stretch[0], fminf(stretch[1], stretch[2]));
    if (most <= least * NATURAL) {
        return 0;
    }
    box = boxes[kind - 1];
    ratio[0] = logf(stretch[0] * box[0] / (stretch[1] * box[1]));
    ratio[1] = logf(stretch[2] * box[2] / (stretch[1] * box[1]));
    if (fabsf(ratio[0]) > FURTHEST || fabsf(ratio[1]) > FURTHEST) {
        return 0;
    }
    wanted = (Kept){kind, ratio[0], ratio[1], 0};
    for (i = 0; i < kept_count; i++) {
        float away = fmaxf(fabsf(kept[i].wide - ratio[0]), fabsf(kept[i].deep - ratio[1]));

        if (kept[i].kind == kind && away < nearest) {
            nearest = away;
            wanted = kept[i];
        }
    }
    if (wanted.model == 0 && kept_count == KEPT) {
        return 0;
    }
    size[0] = expf(wanted.wide) * box[1];
    size[1] = box[1];
    size[2] = expf(wanted.deep) * box[1];
    for (i = 0; i < 3; i++) {
        fit[i] = box[i] / size[i];
    }
    if (wanted.model == 0) {
        wanted.model = made(kind, size);
        if (wanted.model != 0) {
            kept[kept_count] = wanted;
            __atomic_store_n(&kept_count, kept_count + 1, __ATOMIC_RELEASE);
        }
    }
    return wanted.model;
}

const char *rs64_rubble_name(u32 model) {
    int i;

    for (i = 0; i < __atomic_load_n(&kept_count, __ATOMIC_ACQUIRE); i++) {
        if (kept[i].model == model && model != 0) {
            return names[kept[i].kind - 1];
        }
    }
    return NULL;
}
