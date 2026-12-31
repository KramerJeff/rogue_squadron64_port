#include "sun.h"
#include "level_light.h"

#include <math.h>
#include <string.h>

#define ENTRIES 0x200
#define LEFT_OUT 256
#define FLAT_REACH (RS64_SUN_REACH - 2.0f)

static int wanted;
static int mode;
static int sky_wanted;
static int sky;
static float sky_time;
static int camera_wanted;
static int camera_on;
static int in_view;
static int placed;
static float centre[3];
static const void *player_node;
static const void *left_out[LEFT_OUT];
static u8 shines[LEFT_OUT];
static u8 casting;
static u8 casts[2][ENTRIES];

void rs64_sun_set(int new_mode) {
    __atomic_store_n(&wanted, new_mode, __ATOMIC_RELAXED);
}

void rs64_sky_set(int on) {
    __atomic_store_n(&sky_wanted, on != 0, __ATOMIC_RELAXED);
}

void rs64_sky_tick(float dt) {
    sky_time += dt;
}

int rs64_sky_word(u32 *time) {
    memcpy(time, &sky_time, sizeof(*time));
    return sky;
}

void rs64_sun_camera_set(int on) {
    __atomic_store_n(&camera_wanted, on != 0, __ATOMIC_RELAXED);
}

void rs64_sun_latch(void) {
    sky = __atomic_load_n(&sky_wanted, __ATOMIC_RELAXED);
    camera_on = __atomic_load_n(&camera_wanted, __ATOMIC_RELAXED);
    mode = __atomic_load_n(&wanted, __ATOMIC_RELAXED);
    placed = 0;
    in_view = in_view && mode != RS64_SUN_OFF;
}

int rs64_sun_words(int scene, float (*camera)[3], const float *light, u32 *out) {
    float f[RS64_SUN_WORDS - 1];
    float middle[3];
    int lit;
    int i;
    int j;

    if (mode == RS64_SUN_OFF && !sky && !camera_on) {
        return 0;
    }
    out[0] = 0;
    if (!scene) {
        return 1;
    }
    lit = rs64_light_towards(light, &f[12]);
    if (!placed) {
        in_view = lit && mode != RS64_SUN_OFF;
    }
    if (!lit && !sky && !camera_on) {
        return 1;
    }
    for (i = 0; i < 3; i++) {
        middle[i] = camera[2][i] * RS64_SUN_AHEAD;
        for (j = 0; j < 3; j++) {
            f[i * 3 + j] = camera[j][i];
            middle[i] -= camera[j][i] * camera[3][j];
        }
        f[9 + i] = camera[3][i];
    }
    if (!placed) {
        memcpy(centre, middle, sizeof(centre));
        placed = 1;
    }
    memcpy(out, f, sizeof(f));
    out[RS64_SUN_WORDS - 1] = lit ? RS64_SUN_FULL : RS64_SUN_CAMERA_ONLY;
    return RS64_SUN_WORDS;
}

int rs64_sun_hides_flat(int player, const float *pos) {
    float x = pos[0] - centre[0];
    float y = pos[1] - centre[1];
    float z = pos[2] - centre[2];

    return in_view && (player || mode == RS64_SUN_ALL) && x * x + y * y + z * z < FLAT_REACH * FLAT_REACH;
}

static int named(const char *name, const char *const *names, unsigned count) {
    unsigned i;

    for (i = 0; name != NULL && i < count; i++) {
        if (strstr(name, names[i]) != NULL) {
            return 1;
        }
    }
    return 0;
}

static int never_casts(const char *name) {
    static const char *const names[] = {"v_rtr", "wake", "shock_", "wtrspray"};

    return named(name, names, sizeof(names) / sizeof(names[0]));
}

static int is_a_bolt(const char *name) {
    static const char *const names[] = {"_laser", "engybeam"};

    return named(name, names, sizeof(names) / sizeof(names[0]));
}

void rs64_sun_submit(const void *node, int player, const char *name) {
    int free_slot = -1;
    int i;

    if (player) {
        player_node = node;
    } else if (player_node == node) {
        player_node = NULL;
    }
    for (i = 0; i < LEFT_OUT; i++) {
        if (left_out[i] == node) {
            left_out[i] = NULL;
        }
        free_slot = left_out[i] == NULL ? i : free_slot;
    }
    if (free_slot >= 0 && (never_casts(name) || is_a_bolt(name))) {
        left_out[free_slot] = node;
        shines[free_slot] = is_a_bolt(name);
    }
}

void rs64_sun_object(const void *node) {
    int i;

    casting = mode == RS64_SUN_ALL || (mode == RS64_SUN_CRAFT && node == player_node);
    for (i = 0; i < LEFT_OUT; i++) {
        if (left_out[i] == node) {
            casting = shines[i] && (mode != RS64_SUN_OFF || camera_on) ? RS64_SHINES : RS64_NO_CAST;
        }
    }
}

void rs64_sun_drawn(int first, int last, int first_sorted, int last_sorted) {
    int i;

    for (i = first < 0 ? 0 : first; i < last && i < ENTRIES; i++) {
        casts[0][i] = casting;
    }
    for (i = first_sorted < 0 ? 0 : first_sorted; i < last_sorted && i < ENTRIES; i++) {
        casts[1][i] = casting;
    }
}

int rs64_sun_casts(int sorted, int index) {
    return index >= 0 && index < ENTRIES ? casts[sorted][index] : RS64_NO_CAST;
}
