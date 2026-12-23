#include <stddef.h>

#include "frame_rate.h"
#include "mission_hooks.h"
#include "settings.h"

static volatile int in_flight;

static int flying_at_60(int flying) {
    return flying && rs64_settings_get(RS64_SET_FRAME_RATE) == RS64_FPS_60;
}

int rs64_frame_rate_min_retraces(int game_value, int flying) {
    return flying_at_60(flying) ? 1 : game_value;
}

void rs64_frame_rate_set_in_flight(int on) {
    in_flight = on != 0;
}

int rs64_frame_rate_in_flight(void) {
    return in_flight;
}

float rs64_frame_rate_fixed_step(void) {
    return flying_at_60(in_flight) ? 1.0f / 60.0f : 1.0f / 30.0f;
}

int rs64_frame_rate_fixed_retraces(void) {
    return (int)(rs64_frame_rate_fixed_step() * 60.0f + 0.5f);
}

static int half_frames;
void (*rs64_mission_step_hook)(int frame);

void rs64_frame_rate_mission_start(void) {
    half_frames = 0;
}

int rs64_frame_rate_mission_step(float dt, int *whole) {
    int halves;

    if (flying_at_60(in_flight)) {
        halves = (int)(dt * 60.0f + 0.5f);
        half_frames += halves < 1 ? 1 : halves;
    } else {
        half_frames = (half_frames + 3) & ~1;
    }
    *whole = half_frames % 2 == 0;
    if (rs64_mission_step_hook != NULL) {
        rs64_mission_step_hook(half_frames / 2);
    }
    return half_frames / 2;
}
