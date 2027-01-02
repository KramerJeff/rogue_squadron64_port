#ifndef RS64_CONTROLS_H
#define RS64_CONTROLS_H

#include <stdio.h>

#include "input/input.h"

typedef enum {
    RS64_N64_A,
    RS64_N64_B,
    RS64_N64_Z,
    RS64_N64_L,
    RS64_N64_R,
    RS64_N64_START,
    RS64_N64_CU,
    RS64_N64_CD,
    RS64_N64_CL,
    RS64_N64_CR,
    RS64_N64_PAGE,
    RS64_N64_PAGE_BACK,
    RS64_N64_LOOK,
    RS64_N64_COUNT
} Rs64N64Button;

typedef enum {
    RS64_SRC_NONE = -1,
    RS64_SRC_A,
    RS64_SRC_B,
    RS64_SRC_X,
    RS64_SRC_Y,
    RS64_SRC_LB,
    RS64_SRC_RB,
    RS64_SRC_LT,
    RS64_SRC_RT,
    RS64_SRC_START,
    RS64_SRC_DPAD_UP,
    RS64_SRC_DPAD_DOWN,
    RS64_SRC_DPAD_LEFT,
    RS64_SRC_DPAD_RIGHT,
    RS64_SRC_RS_UP,
    RS64_SRC_RS_DOWN,
    RS64_SRC_RS_LEFT,
    RS64_SRC_RS_RIGHT,
    RS64_SRC_COUNT
} Rs64Source;

enum { RS64_DEAD_ZONE_STEPS = 5, RS64_DEAD_ZONE_DEFAULT = 3 };
enum { RS64_RESPONSE_LINEAR, RS64_RESPONSE_SMOOTH };

extern const char *(*rs64_controls_action_fn)(u16 n64_bit);

void rs64_controls_reset(void);
void rs64_controls_loaded(void);
unsigned rs64_controls_generation(void);
Rs64Source rs64_controls_binding(Rs64N64Button b);
void rs64_controls_bind(Rs64N64Button b, Rs64Source src);
Rs64N64Button rs64_controls_bound_to(Rs64Source src);
u16 rs64_controls_n64_bit(Rs64N64Button b);
int rs64_controls_source_held(const RS64InputState *in, Rs64Source src);
Rs64Source rs64_controls_first_new(const RS64InputState *now, const RS64InputState *before);
const char *rs64_controls_button_name(Rs64N64Button b);
const char *rs64_controls_source_name(Rs64Source src);
const char *rs64_controls_source_key(Rs64Source src);
int rs64_controls_dead_zone_step(void);
void rs64_controls_set_dead_zone_step(int step);
int rs64_controls_dead_zone(void);
const char *rs64_controls_dead_zone_label(int step);
int rs64_controls_response(void);
void rs64_controls_set_response(int r);
int rs64_controls_invert_y(void);
void rs64_controls_set_invert_y(int on);
s8 rs64_controls_stick(int v);
int rs64_controls_parse(const char *key, const char *value);
int rs64_controls_write(FILE *f);

#endif
