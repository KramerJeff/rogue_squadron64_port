#include "lamps.h"

#include <math.h>
#include <string.h>

#define HELD 256
#define GRID_CELL 2.0f
#define REACH 110.0f
#define FADE 30.0f
#define CROWD_FADE 0.2f

typedef struct {
    const void *key;
    Rs64Lamp lamp;
} Held;

typedef struct {
    const Rs64Lamp *lamp;
    float distance;
} Near;

_Static_assert(sizeof(Rs64Lamp) == RS64_LAMP_WORDS * sizeof(u32), "the words hold the whole lamp");

static int wanted;
static Held held[HELD];
static int held_count;

void rs64_lamps_set(int on) {
    __atomic_store_n(&wanted, on, __ATOMIC_RELAXED);
}

void rs64_lamps_clear(void) {
    held_count = 0;
}

static int find(const void *key) {
    int i;

    for (i = 0; i < held_count && held[i].key != key; i++) {
    }
    return i;
}

void rs64_lamp_lit(const void *key, const float *grid_place, float grid_range, const float *rgb, const float *origin) {
    int at = find(key);
    Held *h = &held[at];
    int i;

    if (at == HELD) {
        return;
    }
    held_count += at == held_count;
    h->key = key;
    h->lamp.range = grid_range * GRID_CELL;
    for (i = 0; i < 3; i++) {
        h->lamp.place[i] = grid_place[i] * GRID_CELL + origin[i];
        h->lamp.colour[i] = fmaxf(rgb[i] / 255.0f, 0.0f);
    }
}

void rs64_lamp_out(const void *key) {
    int at = find(key);

    if (at < held_count) {
        held[at] = held[--held_count];
    }
}

static int insert(Near *list, int count, Near n) {
    int at = count < RS64_LAMPS + 1 ? count : RS64_LAMPS;

    if (at < count && list[at].distance <= n.distance) {
        return count;
    }
    for (; at > 0 && list[at - 1].distance > n.distance; at--) {
        list[at] = list[at - 1];
    }
    list[at] = n;
    return count < RS64_LAMPS + 1 ? count + 1 : count;
}

static float share(float distance, float limit, float fade) {
    return fmaxf(0.0f, fminf(1.0f, (limit - distance) / fade));
}

int rs64_lamp_words(int scene, float (*camera)[3], u32 *out) {
    Near list[RS64_LAMPS + 1];
    int count = 0;
    int i;
    int j;

    if (!scene || !__atomic_load_n(&wanted, __ATOMIC_RELAXED)) {
        return 0;
    }
    for (i = 0; i < held_count; i++) {
        const Rs64Lamp *l = &held[i].lamp;
        float at[3];
        float away;

        for (j = 0; j < 3; j++) {
            at[j] = camera[j][0] * l->place[0] + camera[j][1] * l->place[1] + camera[j][2] * l->place[2] + camera[3][j];
        }
        away = sqrtf(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
        if (fabsf(at[2]) > REACH || at[2] < -l->range || away >= REACH || l->range <= 0.0f ||
            l->colour[0] + l->colour[1] + l->colour[2] <= 0.0f) {
            continue;
        }
        count = insert(list, count, (Near){l, away});
    }
    for (i = 0; i < count && i < RS64_LAMPS; i++) {
        Rs64Lamp l = *list[i].lamp;
        float left = share(list[i].distance, REACH, FADE);

        if (count > RS64_LAMPS) {
            left *= share(list[i].distance, list[RS64_LAMPS].distance, list[RS64_LAMPS].distance * CROWD_FADE + 0.001f);
        }
        for (j = 0; j < 3; j++) {
            l.colour[j] *= left;
        }
        memcpy(out + i * RS64_LAMP_WORDS, &l, sizeof(l));
    }
    return count < RS64_LAMPS ? count : RS64_LAMPS;
}
