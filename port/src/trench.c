#include "trench.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gfx/static_model.h"
#include "land.h"
#include "levels.h"

#define CELL 0.5f
#define MODULE 4
#define COARSE 8
#define FINE_REACH 14
#define PART_SIZE 12.0f
#define BEHIND 0.9f
#define RIM 0.3f
#define LAP 0.02f
#define PROUD 0.014f
#define INSET 0.06f
#define MOST_STUDS 12
#define SIDE 1024
#define WRAP(at) ((at) & (SIDE - 1))

typedef struct {
    float low[3], high[3];
    float tone[3];
    u32 seed;
    u8 hidden;
    u8 wall;
    u8 small;
} Box;

typedef struct {
    Box *boxes;
    u32 count, cap;
    int failed;
    u32 random;
} Yard;

typedef struct {
    const u8 *floor;
    int wide, tall;
    float left, top;
    float surface, bottom;
    Yard *yard;
} Ground;

typedef struct {
    Ground *g;
    int axis;
    int outward;
    float line, start;
} Wall;

static const float sun_way[3] = {-0.647f, -0.403f, -0.647f};
static int wanted;

void rs64_trench_set(int on) {
    __atomic_store_n(&wanted, on, __ATOMIC_RELAXED);
}

int rs64_trench_here(void) {
    return __atomic_load_n(&wanted, __ATOMIC_RELAXED) && rs64_land_level() == LEVEL_TRENCH_RUN;
}

int rs64_trench_sun(float out[3]) {
    if (!rs64_trench_here()) {
        return 0;
    }
    memcpy(out, sun_way, sizeof(sun_way));
    return 1;
}

static u32 next(u32 *state) {
    u32 x = *state;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *state = x;
}

static float some(u32 *state) {
    return (float)(next(state) >> 8) / 16777216.0f;
}

static float among(u32 *state, float low, float high) {
    return low + (high - low) * some(state);
}

static int chance(u32 *state, float part) {
    return some(state) < part;
}

static Box *add(Yard *y) {
    if (y->count == y->cap) {
        u32 cap = y->cap == 0 ? 4096 : y->cap * 2;
        Box *grown = realloc(y->boxes, cap * sizeof(*grown));

        if (grown == NULL) {
            y->failed = 1;
            return NULL;
        }
        y->boxes = grown;
        y->cap = cap;
    }
    return &y->boxes[y->count++];
}

static void paint(Yard *y, float tone[3]) {
    float grey = chance(&y->random, 0.16f) ? among(&y->random, 0.5f, 0.72f) : among(&y->random, 0.8f, 1.0f);
    float warm = among(&y->random, -0.015f, 0.015f);

    tone[0] = grey * (0.975f + warm);
    tone[1] = grey * 0.985f;
    tone[2] = grey * (1.025f - warm);
}

static void put(Yard *y, const float low[3], const float high[3], u8 hidden, u8 wall) {
    Box *b = add(y);

    if (b != NULL) {
        memcpy(b->low, low, sizeof(b->low));
        memcpy(b->high, high, sizeof(b->high));
        paint(y, b->tone);
        b->seed = next(&y->random);
        b->hidden = hidden;
        b->wall = wall;
        b->small = 0;
    }
}

static void wall_box(const Wall *w, float u, float v, float wide, float tall, float from, float to) {
    float low[3];
    float high[3];
    int along = 2 - w->axis;
    float a = w->line + (w->outward ? from : -to);
    float b = w->line + (w->outward ? to : -from);
    float top = w->g->surface + v + (w->axis ? PROUD : 0.0f);

    low[w->axis] = a;
    high[w->axis] = b;
    low[along] = w->start + u;
    high[along] = w->start + u + wide;
    low[1] = top;
    high[1] = top + tall;
    put(w->g->yard, low, high, (u8)(w->axis * 2 + w->outward), 1);
}

static void mark_small(Yard *y) {
    if (y->count != 0) {
        y->boxes[y->count - 1].small = 1;
    }
}

static void studs(const Wall *w, float u, float v, float wide, float tall, float recess) {
    u32 *r = &w->g->yard->random;
    int count = (int)(wide * tall * among(r, 0.3f, 2.4f));
    float room = fminf(recess - 0.09f, 0.14f);
    float placed[MOST_STUDS][4];
    int have = 0;
    int k;

    for (k = 0; k < count && have < MOST_STUDS && room > 0.03f; k++) {
        int flat = chance(r, 0.5f);
        float a = fminf(among(r, 0.08f, flat ? 0.7f : 0.24f), wide * 0.7f);
        float b = fminf(among(r, 0.07f, flat ? 0.2f : 0.55f), tall * 0.7f);
        float x = 0.02f + some(r) * (wide - a - 0.04f);
        float y = 0.02f + some(r) * (tall - b - 0.04f);
        float out = among(r, room * 0.4f, room);
        int i;

        for (i = 0; i < have; i++) {
            if (x < placed[i][2] && x + a > placed[i][0] && y < placed[i][3] && y + b > placed[i][1]) {
                break;
            }
        }
        if (i < have) {
            continue;
        }
        placed[have][0] = x;
        placed[have][1] = y;
        placed[have][2] = x + a;
        placed[have++][3] = y + b;
        wall_box(w, u + x, v + y, a, b, recess - out, recess + 0.02f);
        mark_small(w->g->yard);
    }
}

static void panel(const Wall *w, float u, float v, float wide, float tall, float recess) {
    u32 *r = &w->g->yard->random;
    int across = wide > tall * among(r, 0.7f, 1.4f);

    if ((wide > 1.7f || tall > 1.5f || chance(r, 0.35f)) && (across ? wide : tall) > 0.55f) {
        float part = among(r, 0.28f, 0.72f);
        float more = among(r, 0.0f, 0.13f);
        float other = among(r, 0.0f, 0.13f);

        if (across) {
            panel(w, u, v, wide * part, tall, recess + more);
            panel(w, u + wide * part, v, wide * (1.0f - part), tall, recess + other);
        } else {
            panel(w, u, v, wide, tall * part, recess + more);
            panel(w, u, v + tall * part, wide, tall * (1.0f - part), recess + other);
        }
        return;
    }
    if (chance(r, 0.07f)) {
        recess = 0.8f;
    }
    recess = fminf(recess, 0.8f);
    wall_box(w, u, v, wide, tall, recess, BEHIND);
    if (recess < 0.6f) {
        studs(w, u, v, wide, tall, recess);
    }
}

static void build_wall(const Wall *w, float length) {
    u32 *r = &w->g->yard->random;
    float deep = w->g->bottom - w->g->surface;
    float u = 0.0f;

    while (u < length - 0.001f) {
        float wide = among(r, 1.8f, 4.2f);
        float recess = among(r, 0.13f, 0.27f);
        float from = fmaxf(u - 0.02f, 0.0f);
        float v = 0.0f;

        if (length - u - wide < 1.4f) {
            wide = length - u;
        }
        wall_box(w, from, deep + among(r, -0.12f, 0.16f), u + wide * 0.5f - 0.02f - from, 0.7f, 0.041f, BEHIND);
        wall_box(w, u + wide * 0.5f - 0.02f, deep + among(r, -0.2f, 0.16f), wide * 0.5f, 0.7f, 0.041f, BEHIND);
        while (v < deep - 0.001f) {
            float tall = among(r, 1.1f, 3.4f);
            if (deep - v - tall < 0.9f) {
                tall = deep - v;
            }
            panel(w, u, v, wide, tall, recess + among(r, 0.0f, 0.14f));
            if (v > RIM && chance(r, 0.3f)) {
                wall_box(w, from + 0.035f, v - 0.02f, u + wide - 0.075f - from, among(r, 0.09f, 0.18f), 0.014f, BEHIND);
            }
            v += tall;
        }
        if (chance(r, 0.45f)) {
            float rib = among(r, 0.14f, 0.36f);
            wall_box(w, from + 0.055f, RIM + 0.01f, fminf(rib, wide - 0.1f), deep - RIM, 0.027f, BEHIND);
        }
        u += wide;
    }
}

static int is_floor(const Ground *g, int i, int j) {
    return i >= 0 && j >= 0 && i < g->wide && j < g->tall && g->floor[j * g->wide + i];
}

static int count_floor(const Ground *g, int i, int j, int size) {
    int count = 0;
    int k;

    for (k = 0; k < size * size; k++) {
        count += is_floor(g, i + k % size, j + k / size);
    }
    return count;
}

static void flat_box(const Ground *g, float x, float z, float wide, float tall, float top, float under) {
    float low[3] = {g->left + x * CELL, top, g->top + z * CELL};
    float high[3] = {g->left + (x + wide) * CELL, under, g->top + (z + tall) * CELL};

    put(g->yard, low, high, 3, 0);
}

static void tiles(const Ground *g, float x, float z, float wide, float tall, float top, float under, float rise, int lengthways) {
    u32 *r = &g->yard->random;
    float across = lengthways == 1 ? wide * 2.2f : wide;
    float along = lengthways == 2 ? tall * 2.2f : tall;
    float least = lengthways == 0 ? 4.5f : 2.2f;

    if (wide * tall > least && fmaxf(wide, tall) > 1.1f && (wide * tall > least * 4.0f || chance(r, 0.72f))) {
        float part = among(r, 0.3f, 0.7f);
        if (across > along) {
            tiles(g, x, z, wide * part, tall, top, under, rise, lengthways);
            tiles(g, x + wide * part, z, wide * (1.0f - part), tall, top, under, rise, lengthways);
        } else {
            tiles(g, x, z, wide, tall * part, top, under, rise, lengthways);
            tiles(g, x, z + tall * part, wide, tall * (1.0f - part), top, under, rise, lengthways);
        }
        return;
    }
    top -= rise * some(r) * some(r);
    flat_box(g, x, z, wide, tall, top, under);
    if (chance(r, 0.5f)) {
        float a = wide * among(r, 0.15f, 0.6f);
        float b = tall * among(r, 0.15f, 0.6f);
        flat_box(g, x + some(r) * (wide - a), z + some(r) * (tall - b), a, b, top - among(r, 0.05f, 0.12f + rise * 0.2f), top + 0.015f);
        mark_small(g->yard);
    }
}

static int nearest_edge(const Ground *g, int i, int j) {
    int k;

    for (k = 0; k <= FINE_REACH; k += 2) {
        if (is_floor(g, i + k, j) || is_floor(g, i - k, j) || is_floor(g, i, j + k) || is_floor(g, i, j - k) ||
            is_floor(g, i + k, j + k) || is_floor(g, i - k, j - k) || is_floor(g, i + k, j - k) || is_floor(g, i - k, j + k)) {
            return 1;
        }
    }
    return 0;
}

static int floor_run(const Ground *g, int i, int j, int dx, int dz) {
    int count = 0;

    while (count < 60 && is_floor(g, i + dx * count, j + dz * count)) {
        count++;
    }
    return count;
}

static void lay_floor(const Ground *g, int i, int j, float wide, float tall) {
    int across = floor_run(g, i, j, 1, 0) + floor_run(g, i, j, -1, 0);
    int along = floor_run(g, i, j, 0, 1) + floor_run(g, i, j, 0, -1);

    tiles(g, (float)i, (float)j, wide, tall, g->bottom + 0.22f, g->bottom + 0.8f, 0.2f, across < along ? 1 : 2);
}

static void lay_top(const Ground *g, int i, int j, float wide, float tall) {
    tiles(g, (float)i, (float)j, wide, tall, g->surface - PROUD, g->surface + 0.3f, 0.75f, 0);
}

static void lay_modules(const Ground *g) {
    int i;
    int j;
    int k;

    for (j = 0; j < g->tall; j += MODULE) {
        for (i = 0; i < g->wide; i += MODULE) {
            int held = count_floor(g, i, j, MODULE);

            if (held == MODULE * MODULE) {
                lay_floor(g, i, j, MODULE, MODULE);
            } else if (held != 0) {
                for (k = 0; k < MODULE * MODULE; k++) {
                    int x = i + k % MODULE;
                    int z = j + k / MODULE;
                    if (is_floor(g, x, z)) {
                        lay_floor(g, x, z, 1.0f, 1.0f);
                    } else {
                        lay_top(g, x, z, 1.0f, 1.0f);
                    }
                }
            } else if (nearest_edge(g, i + MODULE / 2, j + MODULE / 2)) {
                lay_top(g, i, j, MODULE, MODULE);
            } else if (i % COARSE == 0 && j % COARSE == 0 && count_floor(g, i, j, COARSE) == 0 &&
                       !nearest_edge(g, i + COARSE / 2, j + COARSE / 2)) {
                float up = g->surface - PROUD - 0.5f * some(&g->yard->random);
                flat_box(g, (float)i, (float)j, COARSE, COARSE, up, g->surface + 0.3f);
            } else {
                flat_box(g, (float)i, (float)j, MODULE, MODULE, g->surface - PROUD - 0.4f * some(&g->yard->random), g->surface + 0.3f);
            }
        }
    }
}

static void close_sides(const Ground *g) {
    float wide = (float)g->wide;
    float tall = (float)g->tall;
    float top = g->surface + 0.05f;
    float under = g->bottom + 0.75f;

    flat_box(g, 0.2f, 0.2f, 0.2f, tall - 0.4f, top, under);
    flat_box(g, wide - 0.4f, 0.2f, 0.2f, tall - 0.4f, top, under);
    flat_box(g, 0.45f, 0.2f, wide - 0.9f, 0.2f, top, under);
    flat_box(g, 0.45f, tall - 0.4f, wide - 0.9f, 0.2f, top, under);
}

static float end_gap(const Ground *g, int axis, int line, int at) {
    int x = axis == 0 ? line : at;
    int z = axis == 0 ? at : line;

    return x < 0 || z < 0 || x >= g->wide || z >= g->tall || is_floor(g, x, z) ? INSET : -0.03f;
}

static void raise_walls(Ground *g) {
    int axis;
    int side;
    int i;
    int j;

    for (axis = 0; axis <= 2; axis += 2) {
        int lines = axis == 0 ? g->wide : g->tall;
        int length = axis == 0 ? g->tall : g->wide;
        for (side = 0; side < 2; side++) {
            for (i = 0; i < lines; i++) {
                int run = 0;
                for (j = 0; j <= length; j++) {
                    int x = axis == 0 ? i : j;
                    int z = axis == 0 ? j : i;
                    int step = side ? 1 : -1;
                    int edge = j < length && is_floor(g, x, z) && !is_floor(g, x + (axis == 0 ? step : 0), z + (axis == 2 ? step : 0));
                    if (edge) {
                        run++;
                    } else if (run > 0) {
                        Wall w = {g, axis, side, 0, 0};
                        float before = end_gap(g, axis, i, j - run - 1);
                        float after = end_gap(g, axis, i, j);
                        w.line = (axis == 0 ? g->left : g->top) + (float)(i + side) * CELL;
                        w.start = (axis == 0 ? g->top : g->left) + (float)(j - run) * CELL + before;
                        build_wall(&w, (float)run * CELL - before - after);
                        run = 0;
                    }
                }
            }
        }
    }
}

static void close_corners(const Ground *g) {
    int i;
    int j;
    int k;

    for (j = 0; j < g->tall; j++) {
        for (i = 0; i < g->wide; i++) {
            for (k = 0; k < 4 && is_floor(g, i, j); k++) {
                int right = k & 1;
                int down = k >> 1;
                float x = g->left + (float)(i + right) * CELL;
                float z = g->top + (float)(j + down) * CELL;
                float low[3] = {right ? x - LAP : x - BEHIND, g->surface + 0.2f, down ? z - LAP : z - BEHIND};
                float high[3] = {right ? x + BEHIND : x + LAP, g->bottom + 0.7f, down ? z + BEHIND : z + LAP};

                if (!is_floor(g, i + right * 2 - 1, j) && !is_floor(g, i, j + down * 2 - 1)) {
                    put(g->yard, low, high, 3, 1);
                }
            }
        }
    }
}

static int part_of(const Ground *g, const Box *b) {
    int columns = (int)((float)g->wide * CELL / PART_SIZE) + 1;
    int x = (int)(((b->low[0] + b->high[0]) * 0.5f - g->left) / PART_SIZE);
    int z = (int)(((b->low[2] + b->high[2]) * 0.5f - g->top) / PART_SIZE);

    return z * columns + x;
}

static u8 openness(const Box *b, int axis, const float place[3]) {
    int out = b->hidden / 2;

    if (!b->wall) {
        return axis == 1 ? 255 : place[1] > b->low[1] + 0.001f ? 90 : 235;
    }
    return axis == out ? 255 : place[out] == (b->hidden & 1 ? b->low : b->high)[out] ? 235 : 70;
}

static void emit(Rs64TrenchShell *s, Rs64TrenchPart *part, const Box *b) {
    int back = b->hidden / 2;
    float ground = (b->hidden & 1 ? b->high : b->low)[back];
    int axis;
    int far;
    int k;

    for (axis = 0; axis < 3; axis++) {
        for (far = 0; far < 2; far++) {
            static const u8 order[6] = {0, 1, 2, 2, 1, 3};
            if (b->hidden == axis * 2 + far) {
                continue;
            }
            for (k = 0; k < 6; k++) {
                s->indices[s->index_count++] = s->corner_count + order[k];
            }
            for (k = 0; k < 4; k++) {
                Rs64TrenchCorner *c = &s->corners[s->corner_count++];
                int u = (axis + 1) % 3;
                int v = (axis + 2) % 3;
                int i;

                c->place[axis] = far ? b->high[axis] : b->low[axis];
                c->place[u] = (k & 1) ? b->high[u] : b->low[u];
                c->place[v] = (k & 2) ? b->high[v] : b->low[v];
                memset(c->sink, 0, sizeof(c->sink));
                if (b->small && c->place[back] != ground) {
                    c->sink[back] = (s8)lroundf((ground - c->place[back]) / RS64_TRENCH_SINK);
                }
                memset(c->normal, 0, sizeof(c->normal));
                c->normal[axis] = far ? 127 : -127;
                c->shift = (s8)(b->seed >> 24);
                for (i = 0; i < 3; i++) {
                    c->tone[i] = (u8)(fminf(b->tone[i], 1.0f) * 255.0f + 0.5f);
                    part->low[i] = fminf(part->low[i], c->place[i]);
                    part->high[i] = fmaxf(part->high[i], c->place[i]);
                }
                c->open = openness(b, axis, c->place);
            }
        }
    }
}

static int gather(const Ground *g, Rs64TrenchShell *out) {
    const Yard *y = g->yard;
    int columns = (int)((float)g->wide * CELL / PART_SIZE) + 1;
    int rows = (int)((float)g->tall * CELL / PART_SIZE) + 1;
    u32 cells = (u32)(columns * rows);
    u32 *start = calloc(cells + 1, sizeof(*start));
    u32 *order = malloc((size_t)y->count * sizeof(*order));
    u32 n;
    int small;
    u32 i;
    u32 k;

    out->corners = malloc((size_t)y->count * 20 * sizeof(*out->corners));
    out->indices = malloc((size_t)y->count * 30 * sizeof(*out->indices));
    out->parts = calloc(cells, sizeof(*out->parts));
    if (start == NULL || order == NULL || out->corners == NULL || out->indices == NULL || out->parts == NULL) {
        free(start);
        free(order);
        return 0;
    }
    for (i = 0; i < y->count; i++) {
        start[part_of(g, &y->boxes[i]) + 1]++;
    }
    for (i = 0; i < cells; i++) {
        start[i + 1] += start[i];
    }
    for (i = 0; i < y->count; i++) {
        order[start[part_of(g, &y->boxes[i])]++] = i;
    }
    for (i = 0, k = 0; i < cells; i++) {
        Rs64TrenchPart *p = &out->parts[out->part_count];

        if (start[i] == k) {
            continue;
        }
        p->first_index = out->index_count;
        p->low[0] = p->low[1] = p->low[2] = INFINITY;
        p->high[0] = p->high[1] = p->high[2] = -INFINITY;
        for (small = 0; small < 2; small++) {
            for (n = k; n < start[i]; n++) {
                if (y->boxes[order[n]].small == small) {
                    emit(out, p, &y->boxes[order[n]]);
                }
            }
            if (!small) {
                p->large_count = out->index_count - p->first_index;
            }
        }
        k = start[i];
        p->index_count = out->index_count - p->first_index;
        out->part_count++;
    }
    free(start);
    free(order);
    return 1;
}

static u8 *find_floor(const float *heights, int columns, int rows, Ground *g) {
    int points = columns * rows;
    float low = INFINITY;
    float high = -INFINITY;
    u8 *floor;
    int i;
    int k;

    for (i = 0; i < points; i++) {
        low = fminf(low, heights[i]);
        high = fmaxf(high, heights[i]);
    }
    g->surface = -high;
    g->bottom = -low;
    floor = high - low > 1.0f ? calloc((size_t)(g->wide * g->tall), 1) : NULL;
    for (i = 0; floor != NULL && i < g->wide * g->tall; i++) {
        int at = i / g->wide * columns + i % g->wide;
        int deep = 0;

        for (k = 0; k < 4; k++) {
            deep += heights[at + (k & 1) + (k >> 1) * columns] < (low + high) * 0.5f;
        }
        floor[i] = deep == 4;
    }
    return floor;
}

int rs64_trench_shell(Rs64TrenchShell *out) {
    Yard yard = {.random = 0x51F15E5u};
    Ground g = {.yard = &yard};
    int columns;
    int rows;
    float *heights;
    u8 *floor = NULL;
    int made = 0;

    memset(out, 0, sizeof(*out));
    heights = rs64_land_heights(&columns, &rows, &g.left, &g.top, &out->generation);
    if (heights == NULL) {
        return 0;
    }
    g.wide = columns - 1;
    g.tall = rows - 1;
    floor = find_floor(heights, columns, rows, &g);
    if (floor != NULL) {
        g.floor = floor;
        raise_walls(&g);
        close_corners(&g);
        close_sides(&g);
        lay_modules(&g);
        made = !yard.failed && gather(&g, out);
    }
    free(yard.boxes);
    free(floor);
    free(heights);
    if (!made) {
        rs64_trench_free(out);
    }
    return made;
}

void rs64_trench_free(Rs64TrenchShell *shell) {
    free(shell->corners);
    free(shell->indices);
    free(shell->parts);
    memset(shell, 0, sizeof(*shell));
}

typedef struct {
    const char *name;
    float half[2], tall;
    float size[3];
} Block;

typedef struct {
    Rs64ModelVertex vertices[16384];
    u16 indices[24576];
    u32 vertex_count, index_count;
} Carving;

static const Block blocks[] = {
    {"i_mod5", {15, 5}, 10, {12, 4, 4}},
    {"i_mod6", {15, 5}, 10, {12, 4, 4}},
    {"i_bld2", {4, 6}, 31, {4, 4, 4}},
};
static u32 made[sizeof(blocks) / sizeof(blocks[0])];

static void carve(Carving *c, const Block *b, const float low[3], const float high[3], const float tone[3]) {
    int axis;
    int k;

    for (axis = 0; axis < 6; axis++) {
        int a = axis / 2;
        if (c->vertex_count + 4 > 16384) {
            return;
        }
        for (k = 0; k < 6; k++) {
            static const u8 order[6] = {0, 1, 2, 2, 1, 3};
            c->indices[c->index_count++] = (u16)(c->vertex_count + order[k]);
        }
        for (k = 0; k < 4; k++) {
            Rs64ModelVertex *v = &c->vertices[c->vertex_count++];
            float at[3];

            at[a] = axis & 1 ? high[a] : low[a];
            at[(a + 1) % 3] = k & 1 ? high[(a + 1) % 3] : low[(a + 1) % 3];
            at[(a + 2) % 3] = k & 2 ? high[(a + 2) % 3] : low[(a + 2) % 3];
            v->x = at[0] * b->size[0] * 256.0f;
            v->y = at[1] * b->size[1] * 256.0f;
            v->z = at[2] * b->size[2] * 256.0f;
            v->nx = a == 0 ? (axis & 1 ? 1.0f : -1.0f) : 0.0f;
            v->ny = a == 1 ? (axis & 1 ? 1.0f : -1.0f) : 0.0f;
            v->nz = a == 2 ? (axis & 1 ? 1.0f : -1.0f) : 0.0f;
            v->s = v->t = 0.0f;
            v->r = (u8)(fminf(tone[0], 1.0f) * 255.0f);
            v->g = (u8)(fminf(tone[1], 1.0f) * 255.0f);
            v->b = (u8)(fminf(tone[2], 1.0f) * 255.0f);
            v->a = 255;
        }
    }
}

static void plates(Carving *c, const Block *b, Yard *y, const float low[3], const float high[3], int face, float u0, float v0, float u1,
                   float v1) {
    u32 *r = &y->random;
    int a = face / 2;
    int u = (a + 1) % 3;
    int v = (a + 2) % 3;
    float wide = u1 - u0;
    float tall = v1 - v0;
    float from[3];
    float to[3];
    float tone[3];
    float out;

    if (wide * tall > 1.4f || (wide * tall > 0.35f && chance(r, 0.62f))) {
        float part = among(r, 0.3f, 0.7f);
        if (wide > tall) {
            plates(c, b, y, low, high, face, u0, v0, u0 + wide * part, v1);
            plates(c, b, y, low, high, face, u0 + wide * part, v0, u1, v1);
        } else {
            plates(c, b, y, low, high, face, u0, v0, u1, v0 + tall * part);
            plates(c, b, y, low, high, face, u0, v0 + tall * part, u1, v1);
        }
        return;
    }
    out = among(r, 0.02f, 0.12f);
    from[u] = u0;
    to[u] = u1;
    from[v] = v0;
    to[v] = v1;
    from[a] = face & 1 ? high[a] - 0.02f : low[a] - out;
    to[a] = face & 1 ? high[a] + out : low[a] + 0.02f;
    paint(y, tone);
    carve(c, b, from, to, tone);
}

u32 rs64_trench_block(const char *name) {
    Rs64ModelGroup group = {0};
    Rs64ModelShape shape;
    Yard y = {0};
    Carving *c;
    float low[3];
    float high[3];
    float tone[3] = {0.55f, 0.56f, 0.58f};
    u32 n;
    int face;

    for (n = 0; n < sizeof(blocks) / sizeof(blocks[0]) && strncmp(blocks[n].name, name, 16) != 0; n++) {
    }
    if (n == sizeof(blocks) / sizeof(blocks[0])) {
        return 0;
    }
    if (made[n] != 0) {
        return made[n];
    }
    c = calloc(1, sizeof(*c));
    if (c == NULL) {
        return 0;
    }
    y.random = 0x9E3779B9u + n * 7919u;
    low[0] = -blocks[n].half[0] / blocks[n].size[0] + 0.12f;
    high[0] = -low[0];
    low[1] = -blocks[n].tall / blocks[n].size[1] + 0.12f;
    high[1] = 0.0f;
    low[2] = -blocks[n].half[1] / blocks[n].size[2] + 0.12f;
    high[2] = -low[2];
    carve(c, &blocks[n], low, high, tone);
    for (face = 0; face < 6; face++) {
        int a = face / 2;
        plates(c, &blocks[n], &y, low, high, face, low[(a + 1) % 3], low[(a + 2) % 3], high[(a + 1) % 3], high[(a + 2) % 3]);
    }
    group.index_count = c->index_count;
    group.painted = 1;
    group.film = 1;
    shape = (Rs64ModelShape){c->vertices, c->vertex_count, c->indices, c->index_count, &group, 1};
    made[n] = rs64_model_add(&shape);
    free(c);
    return made[n];
}

typedef struct {
    float *height;
    float *paint;
    u8 *light;
    u32 random;
} Sheet;

static void stamp(Sheet *s, int x, int y, int wide, int tall, float up, float tone, int add_on) {
    int i;
    int j;

    for (j = y; j < y + tall; j++) {
        for (i = x; i < x + wide; i++) {
            int at = WRAP(j) * SIDE + WRAP(i);
            s->height[at] = add_on ? s->height[at] + up : up;
            s->paint[at] *= tone;
        }
    }
}

static void slats(Sheet *s, int x, int y, int wide, int tall) {
    int step = 5 + (int)(next(&s->random) % 5);
    int upright = chance(&s->random, 0.5f);
    int i;

    stamp(s, x, y, wide, tall, -4.0f, 0.8f, 1);
    for (i = 2; i + 3 < (upright ? wide : tall); i += step) {
        if (upright) {
            stamp(s, x + i, y + 2, step - 2, tall - 4, 6.0f, 1.0f, 1);
        } else {
            stamp(s, x + 2, y + i, wide - 4, step - 2, 6.0f, 1.0f, 1);
        }
    }
}

static void pipe(Sheet *s, int x, int y, int length, int thick, int upright) {
    int i;

    for (i = 0; i < thick; i++) {
        float across = ((float)i + 0.5f) / (float)thick * 2.0f - 1.0f;
        float up = sqrtf(1.0f - across * across) * (float)thick * 0.6f;
        if (upright) {
            stamp(s, x + i, y, 1, length, up, 1.0f, 1);
        } else {
            stamp(s, x, y + i, length, 1, up, 1.0f, 1);
        }
    }
}

static void greebles(Sheet *s, int x, int y, int wide, int tall) {
    u32 *r = &s->random;
    int count = 2 + (int)(next(r) % 9);
    int i;

    for (i = 0; i < count; i++) {
        int kind = (int)(next(r) % 10);
        int a = 6 + (int)(some(r) * some(r) * (float)wide * 0.6f);
        int b = 5 + (int)(some(r) * some(r) * (float)tall * 0.6f);
        int px = x + 3 + (int)(some(r) * (float)(wide - a - 6 > 1 ? wide - a - 6 : 1));
        int py = y + 3 + (int)(some(r) * (float)(tall - b - 6 > 1 ? tall - b - 6 : 1));

        if (px + a > x + wide - 2 || py + b > y + tall - 2) {
            continue;
        }
        if (kind < 6) {
            stamp(s, px, py, a, b, among(r, 2.0f, 11.0f), among(r, 0.82f, 1.06f), 1);
        } else if (kind == 6 && a > 14 && b > 14) {
            slats(s, px, py, a, b);
        } else if (kind == 7) {
            pipe(s, px, py, a > b ? a : b, 4 + (int)(next(r) % 5), b >= a);
        } else if (kind == 8) {
            stamp(s, px, py, a, b, -6.0f, 0.6f, 1);
        } else {
            stamp(s, px, py, a, 2, -2.0f, 0.7f, 1);
            stamp(s, px, py, 2, b, -2.0f, 0.7f, 1);
        }
    }
    if (chance(r, 0.16f)) {
        int px = x + 6 + (int)(some(r) * (float)(wide - 14 > 1 ? wide - 14 : 1));
        int py = y + 6 + (int)(some(r) * (float)(tall - 14 > 1 ? tall - 14 : 1));
        int row = 1 + (int)(next(r) % 3);
        for (i = 0; i < row; i++) {
            int at;
            for (at = 0; at < 6; at++) {
                s->light[WRAP(py + at / 3) * SIDE + WRAP(px + i * 9 + at % 3)] = 1;
            }
        }
    }
}

static void sheet_panel(Sheet *s, int x, int y, int wide, int tall) {
    u32 *r = &s->random;
    int longest = wide > tall ? wide : tall;

    if (longest > 200 || (longest > 60 && chance(r, 0.66f))) {
        int part = (int)((float)longest * among(r, 0.3f, 0.7f));
        if (wide > tall) {
            sheet_panel(s, x, y, part, tall);
            sheet_panel(s, x + part, y, wide - part, tall);
        } else {
            sheet_panel(s, x, y, wide, part);
            sheet_panel(s, x, y + part, wide, tall - part);
        }
        return;
    }
    stamp(s, x, y, wide, tall, among(r, 0.0f, 5.0f), chance(r, 0.12f) ? among(r, 0.62f, 0.8f) : among(r, 0.88f, 1.0f), 0);
    stamp(s, x, y, wide, 1, -3.0f, 0.62f, 1);
    stamp(s, x, y, 1, tall, -3.0f, 0.62f, 1);
    greebles(s, x, y, wide, tall);
}

static void blur(const float *in, float *out, int reach, int stride, int step) {
    int line;
    int i;

    for (line = 0; line < SIDE; line++) {
        const float *from = in + line * step;
        float *to = out + line * step;
        float sum = 0.0f;
        for (i = -reach; i <= reach; i++) {
            sum += from[WRAP(i) * stride];
        }
        for (i = 0; i < SIDE; i++) {
            to[i * stride] = sum / (float)(2 * reach + 1);
            sum += from[WRAP(i + reach + 1) * stride] - from[WRAP(i - reach) * stride];
        }
    }
}

static void light_sheet(const Sheet *s, float along, float down, float out, u8 *rgba, float *reach) {
    float flat = fmaxf(fabsf(along), fabsf(down));
    float drop = out / flat;
    int across = fabsf(along) >= fabsf(down);
    float lead = across ? along : down;
    float side = (across ? down : along) / fabsf(lead);
    int back = lead > 0.0f ? 1 : -1;
    int n;
    int j;

    for (j = 0; j < SIDE * SIDE; j++) {
        reach[j] = -1000.0f;
    }
    for (n = 0; n < SIDE + 160; n++) {
        int i = WRAP(back > 0 ? -n : n);
        for (j = 0; j < SIDE; j++) {
            float line = (float)j + side;
            int first = (int)floorf(line);
            float part = line - (float)first;
            int from = WRAP(i + back);
            int a = across ? WRAP(first) * SIDE + from : from * SIDE + WRAP(first);
            int b = across ? WRAP(first + 1) * SIDE + from : from * SIDE + WRAP(first + 1);
            int at = across ? j * SIDE + i : i * SIDE + j;

            reach[at] = fmaxf(reach[a], s->height[a]) * (1.0f - part) + fmaxf(reach[b], s->height[b]) * part - drop;
        }
    }
    for (j = 0; j < SIDE; j++) {
        for (n = 0; n < SIDE; n++) {
            int at = j * SIDE + n;
            float slope_x = (s->height[j * SIDE + WRAP(n + 1)] - s->height[j * SIDE + WRAP(n - 1)]) * 0.5f;
            float slope_y = (s->height[WRAP(j + 1) * SIDE + n] - s->height[WRAP(j - 1) * SIDE + n]) * 0.5f;
            float open = 1.0f - fminf(fmaxf((reach[at] - s->height[at]) / 1.2f, 0.0f), 1.0f);
            float faces = (out - slope_x * along - slope_y * down) / sqrtf(1.0f + slope_x * slope_x + slope_y * slope_y) / out;
            float lit = fminf(fmaxf(faces, 0.0f), 1.5f) * open * s->paint[at];

            rgba[at * 4] = (u8)(fminf(lit / RS64_TRENCH_LIT_SCALE, 1.0f) * 255.0f + 0.5f);
        }
    }
}

int rs64_trench_picture(u8 *rgba) {
    size_t texels = (size_t)SIDE * SIDE;
    Sheet s = {malloc(texels * sizeof(float)), malloc(texels * sizeof(float)), calloc(texels, 1), 0x2545F491u};
    float *soft = malloc(texels * sizeof(float));
    float *spare = malloc(texels * sizeof(float));
    int ready = s.height != NULL && s.paint != NULL && s.light != NULL && soft != NULL && spare != NULL;
    size_t i;

    for (i = 0; ready && i < texels; i++) {
        s.height[i] = 0.0f;
        s.paint[i] = 1.0f;
    }
    if (ready) {
        sheet_panel(&s, 0, 0, SIDE, SIDE);
        light_sheet(&s, sun_way[0], sun_way[2], -sun_way[1], rgba, spare);
        light_sheet(&s, sun_way[2], sun_way[1], fabsf(sun_way[0]), rgba + 1, spare);
        light_sheet(&s, sun_way[0], sun_way[1], fabsf(sun_way[2]), rgba + 2, spare);
        blur(s.height, spare, 7, 1, SIDE);
        blur(spare, soft, 7, SIDE, 1);
    }
    for (i = 0; ready && i < texels; i++) {
        float open = 1.0f + fminf(fmaxf((s.height[i] - soft[i]) * 0.055f, -0.62f), 0.12f);

        rgba[i * 4 + 3] = s.light[i] ? 255 : (u8)(fminf(open * s.paint[i], 1.1f) * 190.0f + 0.5f);
    }
    free(s.height);
    free(s.paint);
    free(s.light);
    free(soft);
    free(spare);
    return ready;
}
