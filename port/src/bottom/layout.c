#include "layout.h"
#include "placement.h"

static const Rs64Box boxes[2][RS64_HUD_ITEMS] = {
    [RS64_BOTTOM_WITH_RADAR] = {
        [RS64_HUD_RADAR] = {40, 140, 800, 800},
        [RS64_HUD_SHIELDS] = {888, 692, 112, 112},
        [RS64_HUD_LIVES] = {1020, 744, 180, 60},
        [RS64_HUD_WEAPON] = {888, 828, 312, 112},
        [RS64_HUD_OBJECTIVES] = {888, 140, 312, 540},
    },
    [RS64_BOTTOM_NO_RADAR] = {
        [RS64_HUD_SHIELDS] = {888, 692 - RS64_LAYOUT_RAISE, 112, 112},
        [RS64_HUD_LIVES] = {1020, 744 - RS64_LAYOUT_RAISE, 180, 60},
        [RS64_HUD_WEAPON] = {888, 828 - RS64_LAYOUT_RAISE, 312, 112},
        [RS64_HUD_OBJECTIVES] = {40, 140, 800, 800},
    },
};

Rs64Box rs64_bottom_box(int layout, int item) {
    Rs64Box none = {0, 0, 0, 0};

    if (item < 0 || item >= RS64_HUD_ITEMS) {
        return none;
    }
    return boxes[layout == RS64_BOTTOM_NO_RADAR][item];
}
