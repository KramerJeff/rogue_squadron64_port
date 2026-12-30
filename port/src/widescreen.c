#include <math.h>
#include <stdio.h>
#include <string.h>

#include "widescreen.h"

#define N64_WIDTH 320
#define N64_HEIGHT 240
#define SHIFT_SLOTS 16
#define STRETCH_SLOTS 4
#define STILL_WIDE 1.001f

typedef struct {
    const void *key;
    int dx;
} Shift;

static unsigned current_bits;
static float flight_lines;
static int original_art;
static int scene_marks_wanted;
static int scene_marks;
static int scene_end_asked;
static Shift shifts[SHIFT_SLOTS];
static const void *stretched[STRETCH_SLOTS];

float rs64_widescreen_x_scale(float aspect) {
    if (!(aspect > 0.0f)) {
        return 1.0f;
    }
    return (4.0f / 3.0f) / aspect;
}

int rs64_widescreen_hud_x(int n64_x, float aspect) {
    int shift = (int)lroundf((N64_HEIGHT * aspect - N64_WIDTH) / 2.0f);

    if (shift <= 0) {
        return n64_x;
    }
    if (n64_x * 3 < N64_WIDTH) {
        return n64_x - shift;
    }
    if (n64_x * 3 >= 2 * N64_WIDTH) {
        return n64_x + shift;
    }
    return n64_x;
}

void rs64_widescreen_set_current(float aspect) {
    unsigned bits;

    if (!(aspect > 4.0f / 3.0f)) {
        aspect = 4.0f / 3.0f;
    }
    memcpy(&bits, &aspect, sizeof(bits));
    __atomic_store_n(&current_bits, bits, __ATOMIC_RELAXED);
}

float rs64_widescreen_current(void) {
    unsigned bits = __atomic_load_n(&current_bits, __ATOMIC_RELAXED);
    float aspect;

    if (bits == 0) {
        return 4.0f / 3.0f;
    }
    memcpy(&aspect, &bits, sizeof(aspect));
    return aspect;
}

void rs64_widescreen_set_original_art(int on) {
    __atomic_store_n(&original_art, on, __ATOMIC_RELAXED);
}

void rs64_widescreen_set_flight_lines(float lines) {
    __atomic_store(&flight_lines, &lines, __ATOMIC_RELAXED);
}

static int display_is_wide(void) {
    return rs64_widescreen_current() > 4.0f / 3.0f + 1e-4f;
}

int rs64_widescreen_original_art(void) {
    return display_is_wide() && __atomic_load_n(&original_art, __ATOMIC_RELAXED);
}

int rs64_widescreen_wide_art(void) {
    return display_is_wide() && !__atomic_load_n(&original_art, __ATOMIC_RELAXED);
}

static float visible_scale(void) {
    float lines;
    float scale;

    if (!display_is_wide()) {
        return 1.0f;
    }
    scale = 1.0f / rs64_widescreen_x_scale(rs64_widescreen_current());
    __atomic_load(&flight_lines, &lines, __ATOMIC_RELAXED);
    return lines > 0.0f ? scale / rs64_area_zoom(lines, scale, RS64_AREA_WIDE | RS64_AREA_ZOOM) : scale;
}

float rs64_widescreen_wide_scale(void) {
    float scale = visible_scale();

    return display_is_wide() && scale < STILL_WIDE ? STILL_WIDE : scale;
}

int rs64_widescreen_hud_shift(int x, int screen_width) {
    int x320;

    if (screen_width <= 0) {
        return 0;
    }
    x320 = x * N64_WIDTH / screen_width;
    return (rs64_widescreen_hud_x(x320, visible_scale() * (4.0f / 3.0f)) - x320) * screen_width / N64_WIDTH;
}

void rs64_widescreen_shift_set(const void *key, int dx) {
    int i;
    Shift *free_slot = NULL;

    for (i = 0; i < SHIFT_SLOTS; i++) {
        if (shifts[i].key == key) {
            shifts[i].dx = dx;
            return;
        }
        if (shifts[i].key == NULL && free_slot == NULL) {
            free_slot = &shifts[i];
        }
    }
    if (free_slot != NULL) {
        free_slot->key = key;
        free_slot->dx = dx;
    }
}

int rs64_widescreen_shift_for(const void *key) {
    int i;

    if (key == NULL) {
        return 0;
    }
    for (i = 0; i < SHIFT_SLOTS; i++) {
        if (shifts[i].key == key) {
            return shifts[i].dx;
        }
    }
    return 0;
}

void rs64_widescreen_stretch_set(const void *key, int on) {
    int i;

    if (key == NULL || on == rs64_widescreen_stretched(key)) {
        return;
    }
    for (i = 0; i < STRETCH_SLOTS; i++) {
        if (stretched[i] == (on ? NULL : key)) {
            stretched[i] = on ? key : NULL;
            return;
        }
    }
    fprintf(stderr, "rs64: no room for another full-width element\n");
}

int rs64_widescreen_stretched(const void *key) {
    int i;

    if (key == NULL) {
        return 0;
    }
    for (i = 0; i < STRETCH_SLOTS; i++) {
        if (stretched[i] == key) {
            return 1;
        }
    }
    return 0;
}

void rs64_widescreen_shift_clear(void) {
    memset(shifts, 0, sizeof(shifts));
    memset(stretched, 0, sizeof(stretched));
}

void rs64_scene_marks_set(int on) {
    __atomic_store_n(&scene_marks_wanted, on != 0, __ATOMIC_RELAXED);
}

void rs64_scene_marks_latch(void) {
    scene_marks = __atomic_load_n(&scene_marks_wanted, __ATOMIC_RELAXED);
}

int rs64_scene_marks(void) {
    return scene_marks;
}

void rs64_scene_end_next(void) {
    scene_end_asked = 1;
}

int rs64_scene_end_take(void) {
    int asked = scene_end_asked;

    scene_end_asked = 0;
    return asked && rs64_scene_marks();
}
