#include <stddef.h>

#include "look_toggle.h"
#include "panel.h"
#include "settings.h"

#define LABEL_MS 1000

static int was_held;
static long long label_until;

void rs64_look_toggle_input(int held, int swallowed) {
    int pressed = held && !was_held && !swallowed;

    was_held = held;
    if (pressed) {
        rs64_look_toggle();
        __atomic_store_n(&label_until, rs64_panel_now_ms() + LABEL_MS, __ATOMIC_RELEASE);
    }
}

const char *rs64_look_toggle_label(void) {
    long long until = __atomic_load_n(&label_until, __ATOMIC_ACQUIRE);

    if (until == 0 || rs64_panel_now_ms() >= until) {
        return NULL;
    }
    return rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64 ? "N64" : "REMASTER";
}
