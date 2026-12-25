#include "land_look.h"

#include <stddef.h>

#include "levels.h"

#define RELIEF .relief = 0.88f, .steep = 1.02f, .hollow = 0.15f, .grain_size = 1.21f
#define NEUTRAL .brightness = 1.0f, .contrast = 1.0f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f}

static const Rs64LandLook mos_eisley = {
    .relief = 0.95f, .steep = 1.3f, .hollow = 0.2f, .bumps = 0.35f, .grain = 0.3f, .grain_size = 0.8f, .mottle = 0.4f,
    .brightness = 0.95f, .contrast = 1.05f, .saturation = 1.0f, .tint = {1.0f, 0.95f, 0.92f},
};
static const Rs64LandLook usual = {RELIEF, NEUTRAL, .bumps = 0.7f, .grain = 0.67f, .mottle = 0.86f};
static const Rs64LandLook dark = {RELIEF, NEUTRAL, .bumps = 0.35f, .grain = 0.335f, .mottle = 0.43f};
static const Rs64LandLook snow = {RELIEF, NEUTRAL, .bumps = 0.175f, .grain = 0.1675f, .mottle = 0.215f};

const Rs64LandLook *rs64_land_look_override;

const Rs64LandLook *rs64_land_look(int level) {
    if (rs64_land_look_override != NULL) {
        return rs64_land_look_override;
    }
    switch (level) {
        case LEVEL_MOSEISLEY:
            return &mos_eisley;
        case LEVEL_NONNAH:
        case LEVEL_KILEII:
        case LEVEL_TRENCH_RUN:
            return &dark;
        case LEVEL_FEST:
        case LEVEL_THYFERRA:
        case LEVEL_HOTH:
            return &snow;
        default:
            return &usual;
    }
}
