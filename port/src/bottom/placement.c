#include <stdatomic.h>

#include "../settings.h"
#include "placement.h"

static atomic_int bottom_ok;

static int valid(int item) {
    return item >= 0 && item < RS64_HUD_ITEMS;
}

static int place_of(int item) {
    static const Rs64Setting settings[RS64_HUD_ITEMS] = {
        [RS64_HUD_RADAR] = RS64_SET_HUD_RADAR,
        [RS64_HUD_SHIELDS] = RS64_SET_HUD_SHIELDS,
        [RS64_HUD_LIVES] = RS64_SET_HUD_SHIELDS,
        [RS64_HUD_WEAPON] = RS64_SET_HUD_WEAPON,
    };

    return item == RS64_HUD_OBJECTIVES ? RS64_HUD_AT_BOTTOM : rs64_settings_get(settings[item]);
}

void rs64_placement_bottom_available(int available) {
    atomic_store(&bottom_ok, available ? 1 : 0);
}

int rs64_placement_has_bottom(void) {
    return atomic_load(&bottom_ok);
}

int rs64_hud_wants_bottom(int item) {
    return valid(item) && place_of(item) != RS64_HUD_AT_TOP;
}

int rs64_hud_on_top(int item) {
    if (!valid(item)) {
        return 0;
    }
    if (place_of(item) != RS64_HUD_AT_BOTTOM) {
        return 1;
    }
    return !atomic_load(&bottom_ok) && item != RS64_HUD_OBJECTIVES;
}

int rs64_hud_on_bottom(int item) {
    return atomic_load(&bottom_ok) && rs64_hud_wants_bottom(item);
}
