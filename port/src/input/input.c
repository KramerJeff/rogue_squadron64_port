#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "input.h"
#include "../bottom/page.h"
#include "../controls.h"
#include "../look_toggle.h"
#include "../panel.h"

#ifndef __ANDROID__
#include "script.h"
#endif

#ifdef RS64_HAVE_SDL2
#include <SDL.h>
#endif

#undef errno

#define STICK_MAX 80
#define HALF 16384

static int key_axis(u32 keys, u32 minus, u32 plus) {
    int v = 0;
    if (keys & minus) {
        v -= STICK_MAX;
    }
    if (keys & plus) {
        v += STICK_MAX;
    }
    return v;
}

void rs64_input_map(const RS64InputState *in, OSContPad *out) {
    u16 b = 0;
    u32 p = in->buttons;
    u32 k = in->keys;
    int swallowing;
    int n;

    rs64_panel_input(in);
    swallowing = rs64_panel_swallowing();
    rs64_bottom_page_input(rs64_controls_source_held(in, rs64_controls_binding(RS64_N64_PAGE)) || (k & RS64_KEY_TAB),
                           rs64_controls_source_held(in, rs64_controls_binding(RS64_N64_PAGE_BACK)),
                           swallowing || (k & RS64_KEY_ALT));
    rs64_look_toggle_input(rs64_controls_source_held(in, rs64_controls_binding(RS64_N64_LOOK)), swallowing);
    if (swallowing) {
        out->button = 0;
        out->stick_x = 0;
        out->stick_y = 0;
        out->errno = 0;
        return;
    }

    for (n = 0; n < RS64_N64_COUNT; n++) {
        if (rs64_controls_source_held(in, rs64_controls_binding((Rs64N64Button)n))) {
            b |= rs64_controls_n64_bit((Rs64N64Button)n);
        }
    }
    if ((p & RS64_PAD_DPAD_UP) && rs64_controls_bound_to(RS64_SRC_DPAD_UP) == RS64_N64_COUNT) b |= U_JPAD;
    if ((p & RS64_PAD_DPAD_DOWN) && rs64_controls_bound_to(RS64_SRC_DPAD_DOWN) == RS64_N64_COUNT) b |= D_JPAD;
    if ((p & RS64_PAD_DPAD_LEFT) && rs64_controls_bound_to(RS64_SRC_DPAD_LEFT) == RS64_N64_COUNT) b |= L_JPAD;
    if ((p & RS64_PAD_DPAD_RIGHT) && rs64_controls_bound_to(RS64_SRC_DPAD_RIGHT) == RS64_N64_COUNT) b |= R_JPAD;
    if (k & RS64_KEY_X) b |= A_BUTTON;
    if (k & RS64_KEY_C) b |= B_BUTTON;
    if (k & RS64_KEY_A) b |= Z_TRIG;
    if (k & RS64_KEY_S) b |= R_TRIG;
    if (k & RS64_KEY_I) b |= U_CBUTTONS;
    if (k & RS64_KEY_J) b |= L_CBUTTONS;
    if (k & RS64_KEY_K) b |= D_CBUTTONS;
    if (k & RS64_KEY_L) b |= R_CBUTTONS;
    if (k & RS64_KEY_ENTER) b |= START_BUTTON;

    out->button = b;
    out->stick_x = rs64_controls_stick(in->lx);
    out->stick_y = rs64_controls_stick(-(int)in->ly);
    if (rs64_controls_invert_y()) {
        out->stick_y = (s8)-out->stick_y;
    }
    if (k & (RS64_KEY_LEFT | RS64_KEY_RIGHT)) {
        out->stick_x = (s8)key_axis(k, RS64_KEY_LEFT, RS64_KEY_RIGHT);
    }
    if (k & (RS64_KEY_UP | RS64_KEY_DOWN)) {
        out->stick_y = (s8)key_axis(k, RS64_KEY_DOWN, RS64_KEY_UP);
    }
    out->errno = 0;
}

int (*rs64_input_internal_pads)(Rs64PadId *out, int max);

int rs64_input_pick_port0(const int *is_builtin, int count) {
    int i;
    for (i = 0; i < count; i++) {
        if (is_builtin[i]) {
            return i;
        }
    }
    return count > 0 ? 0 : -1;
}

int rs64_input_is_builtin(const Rs64PadId *pad, const Rs64PadId *internal, int count) {
    int i;
    for (i = 0; i < count; i++) {
        if ((pad->vendor != 0 || pad->product != 0) && pad->vendor == internal[i].vendor &&
            pad->product == internal[i].product) {
            return 1;
        }
        if (pad->name[0] != '\0' && strcmp(pad->name, internal[i].name) == 0) {
            return 1;
        }
    }
    return 0;
}

int rs64_input_is_own_pad(const char *name, int external) {
    return !external || strcmp(name, "Odin Controller") == 0;
}

#ifdef RS64_HAVE_SDL2
#define MAX_PADS 16

static pthread_mutex_t pad_lock = PTHREAD_MUTEX_INITIALIZER;
static SDL_GameController *controller;
static int sdl_started;
static SDL_JoystickID seen[MAX_PADS];
static int seen_count = -1;

static int pads_changed(void) {
    SDL_JoystickID now[MAX_PADS];
    int n = SDL_NumJoysticks();
    int i;

    if (n < 0) {
        n = 0;
    }
    if (n > MAX_PADS) {
        n = MAX_PADS;
    }
    for (i = 0; i < n; i++) {
        now[i] = SDL_JoystickGetDeviceInstanceID(i);
    }
    if (n == seen_count && memcmp(now, seen, sizeof(now[0]) * n) == 0) {
        return 0;
    }
    memcpy(seen, now, sizeof(now[0]) * n);
    seen_count = n;
    return 1;
}

static void find_controller(void) {
    Rs64PadId internal[MAX_PADS];
    int index[MAX_PADS];
    int builtin[MAX_PADS];
    int internal_count = 0;
    int count = 0;
    int pick;
    int i;

    if (!pads_changed() && (controller == NULL || SDL_GameControllerGetAttached(controller))) {
        return;
    }
    if (rs64_input_internal_pads != NULL) {
        internal_count = rs64_input_internal_pads(internal, MAX_PADS);
    }
    for (i = 0; i < SDL_NumJoysticks() && count < MAX_PADS; i++) {
        Rs64PadId id;
        const char *name;
        if (!SDL_IsGameController(i)) {
            continue;
        }
        memset(&id, 0, sizeof(id));
        name = SDL_JoystickNameForIndex(i);
        snprintf(id.name, sizeof(id.name), "%s", name != NULL ? name : "");
        id.vendor = SDL_JoystickGetDeviceVendor(i);
        id.product = SDL_JoystickGetDeviceProduct(i);
        index[count] = i;
        builtin[count] = rs64_input_is_builtin(&id, internal, internal_count);
        count++;
    }
    pick = rs64_input_pick_port0(builtin, count);
    if (controller != NULL && SDL_GameControllerGetAttached(controller) && pick >= 0 &&
        SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) ==
            SDL_JoystickGetDeviceInstanceID(index[pick])) {
        return;
    }
    if (controller != NULL) {
        SDL_GameControllerClose(controller);
        controller = NULL;
    }
    if (pick < 0) {
        return;
    }
    controller = SDL_GameControllerOpen(index[pick]);
    if (controller != NULL) {
        const char *mapping = SDL_GameControllerMapping(controller);
        fprintf(stderr, "rs64: port 0 is %s (%s, %d pads), mapping %s\n", SDL_GameControllerName(controller),
                builtin[pick] ? "built-in" : "external", count, mapping != NULL ? mapping : "none");
        SDL_free((void *)mapping);
    }
}

int rs64_input_rumble(int on) {
    int r = -1;
    Uint16 strength = on ? 0xFFFF : 0;

    pthread_mutex_lock(&pad_lock);
    if (sdl_started && controller != NULL) {
        r = SDL_GameControllerRumble(controller, strength, strength, on ? 0xFFFF : 0);
    }
    pthread_mutex_unlock(&pad_lock);
    return r;
}

static void read_controller(RS64InputState *s) {
    static const struct {
        SDL_GameControllerButton sdl;
        u32 bit;
    } buttons[] = {
        {SDL_CONTROLLER_BUTTON_A, RS64_PAD_A},
        {SDL_CONTROLLER_BUTTON_B, RS64_PAD_B},
        {SDL_CONTROLLER_BUTTON_X, RS64_PAD_X},
        {SDL_CONTROLLER_BUTTON_Y, RS64_PAD_Y},
        {SDL_CONTROLLER_BUTTON_START, RS64_PAD_START},
        {SDL_CONTROLLER_BUTTON_BACK, RS64_PAD_BACK},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, RS64_PAD_LB},
        {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, RS64_PAD_RB},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, RS64_PAD_DPAD_UP},
        {SDL_CONTROLLER_BUTTON_DPAD_DOWN, RS64_PAD_DPAD_DOWN},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, RS64_PAD_DPAD_LEFT},
        {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, RS64_PAD_DPAD_RIGHT},
    };
    size_t i;
    int lt;
    int rt;

    find_controller();
    if (controller == NULL) {
        return;
    }
    for (i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++) {
        if (SDL_GameControllerGetButton(controller, buttons[i].sdl)) {
            s->buttons |= buttons[i].bit;
        }
    }
    s->lx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
    s->ly = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
    s->rx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTX);
    s->ry = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTY);
    lt = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    rt = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    s->lt = (u16)(lt < 0 ? 0 : lt);
    s->rt = (u16)(rt < 0 ? 0 : rt);
}

static void read_keyboard(RS64InputState *s) {
    static const struct {
        SDL_Scancode sdl;
        u32 bit;
    } keys[] = {
        {SDL_SCANCODE_UP, RS64_KEY_UP},
        {SDL_SCANCODE_DOWN, RS64_KEY_DOWN},
        {SDL_SCANCODE_LEFT, RS64_KEY_LEFT},
        {SDL_SCANCODE_RIGHT, RS64_KEY_RIGHT},
        {SDL_SCANCODE_X, RS64_KEY_X},
        {SDL_SCANCODE_C, RS64_KEY_C},
        {SDL_SCANCODE_A, RS64_KEY_A},
        {SDL_SCANCODE_S, RS64_KEY_S},
        {SDL_SCANCODE_I, RS64_KEY_I},
        {SDL_SCANCODE_J, RS64_KEY_J},
        {SDL_SCANCODE_K, RS64_KEY_K},
        {SDL_SCANCODE_L, RS64_KEY_L},
        {SDL_SCANCODE_RETURN, RS64_KEY_ENTER},
        {SDL_SCANCODE_KP_ENTER, RS64_KEY_ENTER},
        {SDL_SCANCODE_F3, RS64_KEY_F3},
        {SDL_SCANCODE_TAB, RS64_KEY_TAB},
        {SDL_SCANCODE_LALT, RS64_KEY_ALT},
        {SDL_SCANCODE_RALT, RS64_KEY_ALT},
    };
    const Uint8 *state;
    size_t i;

    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        return;
    }
    state = SDL_GetKeyboardState(NULL);
    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (state[keys[i].sdl]) {
            s->keys |= keys[i].bit;
        }
    }
}
#endif

void rs64_input_start(void) {
#ifdef RS64_HAVE_SDL2
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    sdl_started = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
#endif
}

void rs64_input_state(RS64InputState *s) {
    memset(s, 0, sizeof(*s));
#ifdef RS64_HAVE_SDL2
    if (sdl_started) {
        pthread_mutex_lock(&pad_lock);
        read_controller(s);
        pthread_mutex_unlock(&pad_lock);
        read_keyboard(s);
    }
#endif
}

static pthread_mutex_t read_lock = PTHREAD_MUTEX_INITIALIZER;

void rs64_input_poll(OSContPad *out) {
    RS64InputState s;
    pthread_mutex_lock(&read_lock);
    rs64_input_state(&s);
    rs64_input_map(&s, out);
    pthread_mutex_unlock(&read_lock);
}

void rs64_input_panel(void) {
    RS64InputState s;
    pthread_mutex_lock(&read_lock);
    rs64_input_state(&s);
    rs64_panel_input(&s);
    pthread_mutex_unlock(&read_lock);
}

#ifndef RS64_HAVE_SDL2
int rs64_input_rumble(int on) {
    return -1;
}
#endif

void rs64_input_read(OSContPad *out) {
#ifndef __ANDROID__
    if (rs64_script_poll(out)) {
        return;
    }
#endif
    rs64_input_poll(out);
}
