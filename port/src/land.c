#include "land.h"
#include "land_look.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define TILE_BYTES 30
#define TILE_HEIGHTS 5
#define TILE_NUMBER 0x1FFF
#define HOLLOW 3
#define TILE_SIZE 2.0f

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static float *heights;
static int columns, rows;
static float left, top;
static float height_scale, height_base;
static int loaded = -1;
static u32 generation;

static int smaller(int a, int b) {
    return a < b ? a : b;
}

static int kept(int at, int count) {
    return at < 0 ? 0 : at >= count ? count - 1 : at;
}

void rs64_land_load(int level, const u16 *map, const void *tiles, int width, int height, float scale, float base, float x,
                    float z) {
    int across = width * 4 + 1;
    int down = height * 4 + 1;
    float *made = width > 0 && height > 0 ? malloc((size_t)across * (size_t)down * sizeof(*made)) : NULL;
    int i;
    int j;

    for (j = 0; made != NULL && j < down; j++) {
        for (i = 0; i < across; i++) {
            int tx = smaller(i / 4, width - 1);
            int tz = smaller(j / 4, height - 1);
            const s8 *tile = (const s8 *)tiles + (map[tx + tz * width] & TILE_NUMBER) * TILE_BYTES + TILE_HEIGHTS;
            made[j * across + i] = -(tile[(j - tz * 4) * 5 + i - tx * 4] * scale / 256.0f + base);
        }
    }
    pthread_mutex_lock(&lock);
    free(heights);
    heights = made;
    columns = across;
    rows = down;
    left = x;
    top = z;
    height_scale = scale;
    height_base = base;
    __atomic_store_n(&loaded, level, __ATOMIC_RELAXED);
    __atomic_store_n(&generation, generation + 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&lock);
}

u32 rs64_land_generation(void) {
    return __atomic_load_n(&generation, __ATOMIC_ACQUIRE);
}

int rs64_land_level(void) {
    return __atomic_load_n(&loaded, __ATOMIC_RELAXED);
}

float *rs64_land_heights(int *across, int *down, float *x, float *z, u32 *made) {
    float *copy;

    pthread_mutex_lock(&lock);
    copy = heights != NULL ? malloc((size_t)columns * (size_t)rows * sizeof(*copy)) : NULL;
    if (copy != NULL) {
        memcpy(copy, heights, (size_t)columns * (size_t)rows * sizeof(*copy));
        *across = columns;
        *down = rows;
        *x = left;
        *z = top;
        *made = generation;
    }
    pthread_mutex_unlock(&lock);
    return copy;
}

static void blur_line(const float *in, float *out, int count, int stride) {
    float sum = 0.0f;
    int held = 0;
    int i;

    for (i = -HOLLOW; i < count; i++) {
        if (i + HOLLOW < count) {
            sum += in[(i + HOLLOW) * stride];
            held++;
        }
        if (i - HOLLOW - 1 >= 0) {
            sum -= in[(i - HOLLOW - 1) * stride];
            held--;
        }
        if (i >= 0) {
            out[i * stride] = sum / (float)held;
        }
    }
}

static void blur(float *values, float *spare) {
    int pass;
    int i;

    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < rows; i++) {
            blur_line(values + i * columns, spare + i * columns, columns, 1);
        }
        for (i = 0; i < columns; i++) {
            blur_line(spare + i, values + i, rows, columns);
        }
    }
}

static void spline_line(const float *in, float *out, int count, int in_step, int out_step, int slope) {
    static const float value[2][4] = {{1 / 6.0f, 4 / 6.0f, 1 / 6.0f, 0}, {0.125f / 6, 2.875f / 6, 2.875f / 6, 0.125f / 6}};
    static const float change[2][4] = {{-1, 0, 1, 0}, {-0.25f, -1.25f, 1.25f, 0.25f}};
    int i;
    int k;

    for (i = 0; i < count * 2 - 1; i++) {
        const float *w = slope ? change[i & 1] : value[i & 1];
        float sum = 0.0f;
        for (k = 0; k < 4; k++) {
            sum += in[kept(i / 2 + k - 1, count) * in_step] * w[k];
        }
        out[i * out_step] = sum;
    }
}

static void slopes(float *texels, int wide, float *spare, int down) {
    int i;

    for (i = 0; i < rows; i++) {
        spline_line(heights + i * columns, spare + i * wide, columns, 1, 1, !down);
    }
    for (i = 0; i < wide; i++) {
        spline_line(spare + i, texels + i * 4 + down, rows, wide, wide * 4, down);
    }
}

static void hollows(float *texels, int wide, int tall, const float *smooth) {
    int i;
    int j;

    for (j = 0; j < tall; j++) {
        for (i = 0; i < wide; i++) {
            float sum = 0.0f;
            int k;
            for (k = 0; k < 4; k++) {
                int at = kept((j + (k >> 1)) / 2, rows) * columns + kept((i + (k & 1)) / 2, columns);
                sum += smooth[at] - heights[at];
            }
            texels[(j * wide + i) * 4 + 2] = sum / 4.0f;
        }
    }
}

static void describe(Rs64LandMap *out) {
    out->generation = generation;
    out->width = columns * 2 - 1;
    out->height = rows * 2 - 1;
    out->x = left;
    out->z = top;
    out->level = loaded;
    out->texels = calloc((size_t)out->width * (size_t)out->height * 4, sizeof(float));
}

int rs64_land_map(Rs64LandMap *out) {
    float *smooth;
    float *spare;
    size_t cells;

    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&lock);
    if (heights == NULL) {
        pthread_mutex_unlock(&lock);
        return 0;
    }
    describe(out);
    cells = (size_t)columns * (size_t)rows;
    smooth = malloc(cells * sizeof(*smooth));
    spare = malloc(cells * 2 * sizeof(*spare));
    if (out->texels != NULL && smooth != NULL && spare != NULL) {
        slopes(out->texels, out->width, spare, 0);
        slopes(out->texels, out->width, spare, 1);
        memcpy(smooth, heights, cells * sizeof(*smooth));
        blur(smooth, spare);
        hollows(out->texels, out->width, out->height, smooth);
    } else {
        free(out->texels);
        out->texels = NULL;
    }
    pthread_mutex_unlock(&lock);
    free(smooth);
    free(spare);
    return out->texels != NULL;
}

#define TRENCH_RUN 17
#define KILE_II 7
#define KILE_II_SHADE 0.25f
#define SHADE_STEP 0.25f
#define SHADE_FLOOR 1.0f
#define SHADE_SOFT 0.06f
#define SHADE_SHARPEST 0.1f
#define SHADE_SOFTEST 1.5f

static void shade_from(const float *ground, const float *near_sun, int from, int stride, int lines, float line, float drop,
                       float step, float *texel, float own) {
    int first = (int)floorf(line);
    float part = line - (float)first;
    float top = 0.0f;
    float away = 0.0f;
    int k;

    for (k = 0; k < 2; k++) {
        int at = from + kept(first + k, lines) * stride;
        float weight = k ? part : 1.0f - part;
        int shaded = near_sun[at * 4 + 1] > ground[at];

        top += weight * (shaded ? near_sun[at * 4 + 1] : ground[at]);
        away += weight * (shaded ? near_sun[at * 4 + 2] : 0.0f);
    }
    texel[1] = fmaxf(top - drop, own - SHADE_FLOOR);
    texel[2] = away + step;
}

static float faces(const float *ground, int wide, int tall, int at, const float towards[3]) {
    int i = at % wide;
    int j = at / wide;
    float x = (ground[at + (i + 1 < wide)] - ground[at - (i > 0)]) / (2.0f * SHADE_STEP);
    float z = (ground[at + (j + 1 < tall) * wide] - ground[at - (j > 0) * wide]) / (2.0f * SHADE_STEP);

    return (-x * towards[0] - towards[1] - z * towards[2]) / sqrtf(x * x + z * z + 1.0f);
}

static void shades(const float *ground, float *texels, int wide, int tall, const float towards[3]) {
    int across = fabsf(towards[0]) >= fabsf(towards[2]);
    float lead = across ? towards[0] : towards[2];
    float side = lead != 0.0f ? (across ? towards[2] : towards[0]) / fabsf(lead) : 0.0f;
    float step = SHADE_STEP * hypotf(1.0f, side);
    float flat = hypotf(towards[0], towards[2]);
    float drop = flat > 0.001f ? step * -towards[1] / flat : 1000.0f;
    int count = across ? wide : tall;
    int lines = across ? tall : wide;
    int along = across ? 1 : wide;
    int stride = across ? wide : 1;
    int back = lead > 0.0f;
    int n;
    int j;

    for (n = 0; n < count; n++) {
        int i = back ? count - 1 - n : n;
        for (j = 0; j < lines; j++) {
            int at = i * along + j * stride;
            float *texel = &texels[at * 4];

            if (n == 0) {
                texel[1] = ground[at] - SHADE_FLOOR;
                continue;
            }
            shade_from(ground, texels, (back ? i + 1 : i - 1) * along, stride, lines, (float)j + side, drop, step, texel, ground[at]);
        }
    }
    for (n = 0; n < wide * tall; n++) {
        float *texel = &texels[n * 4];

        texel[0] = texel[1] - ground[n];
        texel[1] = -texel[1];
        texel[2] = fminf(fmaxf(texel[2] * SHADE_SOFT, SHADE_SHARPEST), SHADE_SOFTEST);
        texel[3] = faces(ground, wide, tall, n, towards);
    }
}

int rs64_land_shade(const float towards[3], Rs64LandMap *out) {
    float *ground;
    float *spare;
    int i;

    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&lock);
    if (heights == NULL || loaded == TRENCH_RUN) {
        pthread_mutex_unlock(&lock);
        return 0;
    }
    describe(out);
    ground = malloc((size_t)out->width * (size_t)out->height * sizeof(*ground));
    spare = malloc((size_t)out->width * (size_t)rows * sizeof(*spare));
    if (out->texels != NULL && ground != NULL && spare != NULL) {
        for (i = 0; i < rows; i++) {
            spline_line(heights + i * columns, spare + i * out->width, columns, 1, 1, 0);
        }
        for (i = 0; i < out->width; i++) {
            spline_line(spare + i, ground + i, rows, out->width, out->width, 0);
        }
        shades(ground, out->texels, out->width, out->height, towards);
        out->strength = loaded == KILE_II ? KILE_II_SHADE : 1.0f;
    } else {
        free(out->texels);
        out->texels = NULL;
    }
    pthread_mutex_unlock(&lock);
    free(ground);
    free(spare);
    return out->texels != NULL;
}

static int segments(int column, int row, float eye_x, float eye_z) {
    float x = (left + ((float)column + 0.5f) * TILE_SIZE - eye_x) / TILE_SIZE;
    float z = (top + ((float)row + 0.5f) * TILE_SIZE - eye_z) / TILE_SIZE;
    float away = x * x + z * z;

    return away < 2.5f * 2.5f ? RS64_GROUND_SEGMENTS : away < 7.0f * 7.0f ? 8 : away < 20.0f * 20.0f ? 4 : 2;
}

int rs64_land_tile(float x, float z, float eye_x, float eye_z, Rs64GfxGround *out) {
    static const s8 beside[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    int found = 0;
    int column;
    int row;
    int i;

    pthread_mutex_lock(&lock);
    x = (x - left) / TILE_SIZE;
    z = (z - top) / TILE_SIZE;
    column = (int)lroundf(x);
    row = (int)lroundf(z);
    out->round = rs64_land_look(loaded)->round;
    if (heights != NULL && out->round > 0.0f && height_scale != 0.0f && fabsf(x - (float)column) < 0.05f &&
        fabsf(z - (float)row) < 0.05f && column >= 0 && row >= 0 && column < columns / 4 && row < rows / 4) {
        found = 1;
        for (i = 0; i < 49; i++) {
            int at = kept(row * 4 + i / 7 - 1, rows) * columns + kept(column * 4 + i % 7 - 1, columns);
            out->around[i / 7][i % 7] = roundf((-heights[at] - height_base) * 256.0f / height_scale);
        }
        out->segments = segments(column, row, eye_x, eye_z);
        for (i = 0; i < 4; i++) {
            out->edge[i] = smaller(out->segments, segments(column + beside[i][0], row + beside[i][1], eye_x, eye_z));
        }
    }
    pthread_mutex_unlock(&lock);
    return found;
}
