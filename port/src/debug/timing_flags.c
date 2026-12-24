#include <stddef.h>
#include <string.h>

#include "../mission_hooks.h"
#include "debug.h"

int rs64_timing_option(const char *name, const char *value) {
    if (strcmp(name, "--mission") == 0) {
        return value != NULL && rs64_mission_parse(value) ? 2 : -1;
    }
    if (strcmp(name, "--fixed-step") == 0) {
        rs64_fixed_step_set(1);
        return 1;
    }
    return 0;
}
