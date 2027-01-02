#include <math.h>
#include <stdio.h>
#include <string.h>

#include "controls.h"

#define AXIS_MAX 32767
#define STICK_MAX 80
#define HALF 16384

static const int dead_zone_values[RS64_DEAD_ZONE_STEPS] = {1638, 3277, 4915, 8000, 11469};
static const char *const dead_zone_labels[RS64_DEAD_ZONE_STEPS] = {"5%", "10%", "15%", "24%", "35%"};

#define DEFAULT_BINDINGS_INIT                                                                              \
    {                                                                                                      \
        RS64_SRC_A, RS64_SRC_B, RS64_SRC_LT, RS64_SRC_X, RS64_SRC_RT, RS64_SRC_START, RS64_SRC_RS_UP,      \
            RS64_SRC_RS_DOWN, RS64_SRC_RS_LEFT, RS64_SRC_RS_RIGHT, RS64_SRC_RB, RS64_SRC_LB, RS64_SRC_Y,   \
    }

static const Rs64Source default_bindings[RS64_N64_COUNT] = DEFAULT_BINDINGS_INIT;

static const char *const button_names[RS64_N64_COUNT] = {
    "A", "B", "Z", "L", "R", "START", "C-UP", "C-DOWN", "C-LEFT", "C-RIGHT", "BOTTOM PAGE", "PAGE BACK",
    "LOOK TOGGLE",
};

static const char *const source_names[RS64_SRC_COUNT] = {
    "A",      "B",      "X",      "Y",      "LB",     "RB",     "LT",     "RT",     "START",
    "D-UP",   "D-DOWN", "D-LEFT", "D-RIGHT", "R-UP",  "R-DOWN", "R-LEFT", "R-RIGHT",
};

static const char *const source_keys[RS64_SRC_COUNT] = {
    "pad_a",   "pad_b",     "pad_x",     "pad_y",      "pad_lb",  "pad_rb",  "pad_lt",   "pad_rt",    "pad_start",
    "dpad_up", "dpad_down", "dpad_left", "dpad_right", "rs_up",   "rs_down", "rs_left",  "rs_right",
};

static const u16 n64_bits[RS64_N64_COUNT] = {
    A_BUTTON, B_BUTTON, Z_TRIG, L_TRIG, R_TRIG, START_BUTTON, U_CBUTTONS, D_CBUTTONS, L_CBUTTONS, R_CBUTTONS, 0, 0, 0,
};

static const u32 source_pad_bits[RS64_SRC_COUNT] = {
    RS64_PAD_A,       RS64_PAD_B,         RS64_PAD_X,         RS64_PAD_Y,          RS64_PAD_LB,
    RS64_PAD_RB,      0,                  0,                  RS64_PAD_START,      RS64_PAD_DPAD_UP,
    RS64_PAD_DPAD_DOWN, RS64_PAD_DPAD_LEFT, RS64_PAD_DPAD_RIGHT, 0,                0,
    0,                0,
};

static int bindings[RS64_N64_COUNT] = DEFAULT_BINDINGS_INIT;
static int dead_zone_step = RS64_DEAD_ZONE_DEFAULT;
static int response = RS64_RESPONSE_LINEAR;
static int invert_y;
static unsigned generation;
static int page_back_loaded;

const char *(*rs64_controls_action_fn)(u16 n64_bit) = NULL;

static int load(const int *p) {
    return __atomic_load_n(p, __ATOMIC_RELAXED);
}

static void store(int *p, int v) {
    __atomic_store_n(p, v, __ATOMIC_RELAXED);
}

static void set_binding(int button, int source) {
    if (load(&bindings[button]) != source) {
        store(&bindings[button], source);
        __atomic_fetch_add(&generation, 1, __ATOMIC_RELEASE);
    }
}

void rs64_controls_reset(void) {
    int i;
    for (i = 0; i < RS64_N64_COUNT; i++) {
        set_binding(i, default_bindings[i]);
    }
    page_back_loaded = 0;
    store(&dead_zone_step, RS64_DEAD_ZONE_DEFAULT);
    store(&response, RS64_RESPONSE_LINEAR);
    store(&invert_y, 0);
}

Rs64Source rs64_controls_binding(Rs64N64Button b) {
    if (b < 0 || b >= RS64_N64_COUNT) {
        return RS64_SRC_NONE;
    }
    return (Rs64Source)load(&bindings[b]);
}

Rs64N64Button rs64_controls_bound_to(Rs64Source src) {
    int i;
    if (src < 0 || src >= RS64_SRC_COUNT) {
        return RS64_N64_COUNT;
    }
    for (i = 0; i < RS64_N64_COUNT; i++) {
        if (load(&bindings[i]) == (int)src) {
            return (Rs64N64Button)i;
        }
    }
    return RS64_N64_COUNT;
}

void rs64_controls_bind(Rs64N64Button b, Rs64Source src) {
    Rs64N64Button other;
    int old;
    if (b < 0 || b >= RS64_N64_COUNT || src < 0 || src >= RS64_SRC_COUNT) {
        return;
    }
    old = load(&bindings[b]);
    other = rs64_controls_bound_to(src);
    if (other == b) {
        return;
    }
    if (other != RS64_N64_COUNT) {
        set_binding(other, old);
    }
    set_binding(b, (int)src);
}

u16 rs64_controls_n64_bit(Rs64N64Button b) {
    if (b < 0 || b >= RS64_N64_COUNT) {
        return 0;
    }
    return n64_bits[b];
}

int rs64_controls_source_held(const RS64InputState *in, Rs64Source src) {
    switch (src) {
    case RS64_SRC_LT:
        return in->lt >= HALF;
    case RS64_SRC_RT:
        return in->rt >= HALF;
    case RS64_SRC_RS_UP:
        return in->ry <= -HALF;
    case RS64_SRC_RS_DOWN:
        return in->ry >= HALF;
    case RS64_SRC_RS_LEFT:
        return in->rx <= -HALF;
    case RS64_SRC_RS_RIGHT:
        return in->rx >= HALF;
    default:
        break;
    }
    if (src < 0 || src >= RS64_SRC_COUNT) {
        return 0;
    }
    return (in->buttons & source_pad_bits[src]) != 0;
}

Rs64Source rs64_controls_first_new(const RS64InputState *now, const RS64InputState *before) {
    int s;
    for (s = 0; s < RS64_SRC_COUNT; s++) {
        if (rs64_controls_source_held(now, (Rs64Source)s) && !rs64_controls_source_held(before, (Rs64Source)s)) {
            return (Rs64Source)s;
        }
    }
    return RS64_SRC_NONE;
}

const char *rs64_controls_button_name(Rs64N64Button b) {
    if (b < 0 || b >= RS64_N64_COUNT) {
        return "";
    }
    return button_names[b];
}

const char *rs64_controls_source_name(Rs64Source src) {
    if (src < 0 || src >= RS64_SRC_COUNT) {
        return "--";
    }
    return source_names[src];
}

const char *rs64_controls_source_key(Rs64Source src) {
    if (src < 0 || src >= RS64_SRC_COUNT) {
        return "none";
    }
    return source_keys[src];
}

int rs64_controls_dead_zone_step(void) {
    return load(&dead_zone_step);
}

void rs64_controls_set_dead_zone_step(int step) {
    if (step < 0 || step >= RS64_DEAD_ZONE_STEPS) {
        return;
    }
    store(&dead_zone_step, step);
}

int rs64_controls_dead_zone(void) {
    return dead_zone_values[load(&dead_zone_step)];
}

const char *rs64_controls_dead_zone_label(int step) {
    if (step < 0 || step >= RS64_DEAD_ZONE_STEPS) {
        return "";
    }
    return dead_zone_labels[step];
}

int rs64_controls_response(void) {
    return load(&response);
}

void rs64_controls_set_response(int r) {
    if (r != RS64_RESPONSE_LINEAR && r != RS64_RESPONSE_SMOOTH) {
        return;
    }
    store(&response, r);
}

int rs64_controls_invert_y(void) {
    return load(&invert_y);
}

void rs64_controls_set_invert_y(int on) {
    store(&invert_y, on ? 1 : 0);
}

s8 rs64_controls_stick(int v) {
    int dz = rs64_controls_dead_zone();
    int mag = v < 0 ? -v : v;
    int out;

    if (mag <= dz) {
        return 0;
    }
    if (mag > AXIS_MAX) {
        mag = AXIS_MAX;
    }
    if (load(&response) == RS64_RESPONSE_SMOOTH) {
        double t = (double)(mag - dz) / (double)(AXIS_MAX - dz);
        out = (int)floor(STICK_MAX * (0.4 * t + 0.6 * t * t * t) + 0.5);
    } else {
        out = ((mag - dz) * STICK_MAX + (AXIS_MAX - dz) / 2) / (AXIS_MAX - dz);
    }
    return (s8)(v < 0 ? -out : out);
}

static const char *const bind_keys[RS64_N64_COUNT] = {
    "bind_a", "bind_b", "bind_z", "bind_l", "bind_r", "bind_start", "bind_c_up", "bind_c_down", "bind_c_left", "bind_c_right",
    "bind_page", "bind_page_back", "bind_look",
};

int rs64_controls_parse(const char *key, const char *value) {
    int i;
    if (strncmp(key, "bind_", 5) == 0) {
        for (i = 0; i < RS64_N64_COUNT; i++) {
            if (strcmp(key, bind_keys[i]) == 0) {
                int s;
                page_back_loaded |= i == RS64_N64_PAGE_BACK;
                for (s = 0; s < RS64_SRC_COUNT; s++) {
                    if (strcmp(value, source_keys[s]) == 0) {
                        rs64_controls_bind((Rs64N64Button)i, (Rs64Source)s);
                        break;
                    }
                }
                return 1;
            }
        }
        return 0;
    }
    if (strcmp(key, "stick_dead_zone") == 0) {
        if (value[0] >= '0' && value[0] < '0' + RS64_DEAD_ZONE_STEPS && value[1] == 0) {
            rs64_controls_set_dead_zone_step(value[0] - '0');
        }
        return 1;
    }
    if (strcmp(key, "stick_response") == 0) {
        if (strcmp(value, "linear") == 0) {
            rs64_controls_set_response(RS64_RESPONSE_LINEAR);
        } else if (strcmp(value, "smooth") == 0) {
            rs64_controls_set_response(RS64_RESPONSE_SMOOTH);
        }
        return 1;
    }
    if (strcmp(key, "invert_y") == 0) {
        if (strcmp(value, "off") == 0) {
            rs64_controls_set_invert_y(0);
        } else if (strcmp(value, "on") == 0) {
            rs64_controls_set_invert_y(1);
        }
        return 1;
    }
    return 0;
}

int rs64_controls_write(FILE *f) {
    int i;
    int ok = 1;
    for (i = 0; i < RS64_N64_COUNT; i++) {
        if (fprintf(f, "%s=%s\n", bind_keys[i], rs64_controls_source_key(rs64_controls_binding((Rs64N64Button)i))) < 0) {
            ok = 0;
        }
    }
    if (fprintf(f, "stick_dead_zone=%d\n", rs64_controls_dead_zone_step()) < 0) {
        ok = 0;
    }
    if (fprintf(f, "stick_response=%s\n", rs64_controls_response() == RS64_RESPONSE_SMOOTH ? "smooth" : "linear") < 0) {
        ok = 0;
    }
    if (fprintf(f, "invert_y=%s\n", rs64_controls_invert_y() ? "on" : "off") < 0) {
        ok = 0;
    }
    return ok;
}

void rs64_controls_loaded(void) {
    if (!page_back_loaded && rs64_controls_binding(RS64_N64_L) == RS64_SRC_LB &&
        rs64_controls_binding(RS64_N64_PAGE_BACK) == RS64_SRC_X) {
        rs64_controls_bind(RS64_N64_PAGE_BACK, RS64_SRC_LB);
    }
}

unsigned rs64_controls_generation(void) {
    return __atomic_load_n(&generation, __ATOMIC_ACQUIRE);
}
