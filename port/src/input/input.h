#ifndef RS64_INPUT_H
#define RS64_INPUT_H

#include "PR/ultratypes.h"
#pragma push_macro("errno")
#undef errno
#include <PR/os_cont.h>
#pragma pop_macro("errno")

#include "pads.h"

enum {
    RS64_PAD_A = 1 << 0,
    RS64_PAD_B = 1 << 1,
    RS64_PAD_X = 1 << 2,
    RS64_PAD_Y = 1 << 3,
    RS64_PAD_START = 1 << 4,
    RS64_PAD_BACK = 1 << 5,
    RS64_PAD_LB = 1 << 6,
    RS64_PAD_RB = 1 << 7,
    RS64_PAD_DPAD_UP = 1 << 8,
    RS64_PAD_DPAD_DOWN = 1 << 9,
    RS64_PAD_DPAD_LEFT = 1 << 10,
    RS64_PAD_DPAD_RIGHT = 1 << 11
};

enum {
    RS64_KEY_UP = 1 << 0,
    RS64_KEY_DOWN = 1 << 1,
    RS64_KEY_LEFT = 1 << 2,
    RS64_KEY_RIGHT = 1 << 3,
    RS64_KEY_X = 1 << 4,
    RS64_KEY_C = 1 << 5,
    RS64_KEY_A = 1 << 6,
    RS64_KEY_S = 1 << 7,
    RS64_KEY_I = 1 << 8,
    RS64_KEY_J = 1 << 9,
    RS64_KEY_K = 1 << 10,
    RS64_KEY_L = 1 << 11,
    RS64_KEY_ENTER = 1 << 12,
    RS64_KEY_F3 = 1 << 13,
    RS64_KEY_TAB = 1 << 14,
    RS64_KEY_ALT = 1 << 15
};

#define RS64_INPUT_DEAD_ZONE 8000

typedef struct RS64InputState {
    s16 lx, ly, rx, ry;
    u16 lt, rt;
    u32 buttons;
    u32 keys;
} RS64InputState;

void rs64_input_map(const RS64InputState *in, OSContPad *out);
void rs64_input_state(RS64InputState *s);
void rs64_input_poll(OSContPad *out);
void rs64_input_panel(void);
void rs64_input_start(void);
void rs64_input_read(OSContPad *out);

#endif
