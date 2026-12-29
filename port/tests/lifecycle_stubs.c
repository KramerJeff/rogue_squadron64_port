#include "../src/lifecycle.h"

static int stub_paused;

void rs64_game_request_pause(int pause) {
    stub_paused = pause != 0;
}

int rs64_game_paused(void) {
    return stub_paused;
}

int rs64_game_pause_requested(void) {
    return stub_paused;
}

void rs64_game_request_preview(void) {
    stub_paused = 0;
}
