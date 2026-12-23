#include <stdatomic.h>

#include "placement.h"

static atomic_int places[RS64_HUD_ITEMS] = {
    RS64_PLACE_BOTTOM, RS64_PLACE_BOTTOM, RS64_PLACE_BOTTOM, RS64_PLACE_BOTTOM, RS64_PLACE_BOTTOM,
};
static atomic_int bottom_ok;

static int valid(int item) {
    return item >= 0 && item < RS64_HUD_ITEMS;
}

void rs64_placement_set(int item, int place) {
    if (valid(item)) {
        atomic_store(&places[item], place);
    }
}

void rs64_placement_bottom_available(int available) {
    atomic_store(&bottom_ok, available ? 1 : 0);
}

int rs64_placement_has_bottom(void) {
    return atomic_load(&bottom_ok);
}

int rs64_hud_on_top(int item) {
    if (!valid(item)) {
        return 0;
    }
    if (atomic_load(&places[item]) & RS64_PLACE_TOP) {
        return 1;
    }
    return !atomic_load(&bottom_ok) && item != RS64_HUD_OBJECTIVES;
}

int rs64_hud_on_bottom(int item) {
    if (!valid(item) || !atomic_load(&bottom_ok)) {
        return 0;
    }
    return (atomic_load(&places[item]) & RS64_PLACE_BOTTOM) != 0;
}
