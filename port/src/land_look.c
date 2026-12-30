#include "land_look.h"

#include <stddef.h>

#include "levels.h"

#define RELIEF .relief = 0.88f, .steep = 1.02f, .hollow = 0.15f, .grain_size = 1.21f
#define NEUTRAL .brightness = 1.0f, .contrast = 1.0f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f}

static const Rs64LandLook usual = {RELIEF, NEUTRAL, .bumps = 0.7f, .grain = 0.67f, .mottle = 0.86f};
static const Rs64LandLook dark = {RELIEF, NEUTRAL, .bumps = 0.35f, .grain = 0.335f, .mottle = 0.43f};

static const Rs64LandLook tuned[] = {
    [LEVEL_MOSEISLEY] = {
        .relief = 0.95f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.3f, .grain = 0.22f, .grain_size = 0.7f, .mottle = 0.3f,
        .brightness = 0.97f, .contrast = 1.08f, .saturation = 1.0f, .tint = {1.0f, 0.955f, 0.92f},
        .broad = 0.25f, .ripples = 0.5f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_BARKHESH] = {
        .relief = 0.58f, .steep = 1.3f, .hollow = 0.15f, .bumps = 0.6f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.3f, .contrast = 0.97f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.45f, .rock = 0.6f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_CORELLIA] = {
        .relief = 0.95f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.4f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.1f, .contrast = 1.05f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.6f, .rock = 0.15f, .shine = 0.2f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_GERRARDV] = {
        .relief = 0.95f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.35f, .grain = 0.22f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.05f, .contrast = 1.07f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.3f, .rock = 0.3f, .ripples = 0.5f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_JADEMOON] = {
        .relief = 0.68f, .steep = 1.4f, .hollow = 0.25f, .bumps = 0.45f, .grain = 0.33f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.25f, .contrast = 1.0f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.4f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_CONST_YARD] = {
        .relief = 0.72f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.35f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.5f, .contrast = 0.95f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.45f, .rock = 0.7f, .shine = 0.2f, .round = 0.6f, .cliffs = 1.0f,
    },
    [LEVEL_KILEII] = {
        .relief = 0.8f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.35f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.35f, .contrast = 1.0f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.45f, .rock = 0.7f, .round = 0.6f, .cliffs = 1.0f,
    },
    [LEVEL_KESSEL_RESCUE] = {
        .relief = 0.85f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.5f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.05f, .contrast = 1.05f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.45f, .rock = 0.6f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_KESSEL_PRISON] = {
        .relief = 0.85f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.5f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.18f, .contrast = 1.03f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.4f, .rock = 0.7f, .round = 0.6f, .cliffs = 1.0f,
    },
    [LEVEL_FEST] = {
        .relief = 0.82f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.25f, .grain = 0.1f, .grain_size = 0.7f, .mottle = 0.12f,
        .brightness = 0.98f, .contrast = 1.05f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.12f, .rock = 0.2f, .shine = 0.25f, .sparkle = 1.0f, .round = 1.0f,
    },
    [LEVEL_CHANDRILA] = {
        .relief = 0.8f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.55f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.05f, .contrast = 1.03f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.65f, .rock = 0.15f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_SULLUST] = {
        .relief = 0.95f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.45f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.15f, .contrast = 1.05f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.3f, .rock = 0.4f, .shine = 0.4f, .heat = 0.8f, .round = 0.5f, .cliffs = 1.0f,
    },
    [LEVEL_THYFERRA] = {
        .relief = 0.78f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.25f, .grain = 0.18f, .grain_size = 0.7f, .mottle = 0.25f,
        .brightness = 0.9f, .contrast = 1.0f, .saturation = 1.0f, .tint = {0.95f, 1.0f, 0.95f},
        .broad = 0.4f, .rock = 0.6f, .round = 1.0f, .cliffs = 1.0f,
    },
    [LEVEL_CALAMARI] = {
        .relief = 0.4f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.4f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.07f, .contrast = 0.97f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.35f, .rock = 0.3f, .shine = 0.12f, .round = 1.0f,
    },
    [LEVEL_BEGGARS_CANYON] = {
        .relief = 0.95f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.3f, .grain = 0.22f, .grain_size = 0.7f, .mottle = 0.3f,
        .brightness = 0.96f, .contrast = 1.08f, .saturation = 1.0f, .tint = {1.0f, 0.96f, 0.93f},
        .broad = 0.25f, .rock = 0.35f, .round = 1.0f, .cliffs = 0.35f,
    },
    [LEVEL_TRENCH_RUN] = {
        .relief = 0.88f, .steep = 1.0f, .hollow = 0.2f, .bumps = 0.6f, .grain = 0.08f, .grain_size = 0.7f, .mottle = 0.12f,
        .brightness = 1.0f, .contrast = 1.1f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
    },
    [LEVEL_HOTH] = {
        .relief = 0.88f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.2f, .grain = 0.1f, .grain_size = 0.7f, .mottle = 0.1f,
        .brightness = 0.98f, .contrast = 1.04f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.1f, .rock = 0.2f, .shine = 0.25f, .sparkle = 1.0f, .round = 1.0f,
    },
    [LEVEL_ATST] = {
        .relief = 0.8f, .steep = 1.3f, .hollow = 0.25f, .bumps = 0.5f, .grain = 0.3f, .grain_size = 0.7f, .mottle = 0.35f,
        .brightness = 1.05f, .contrast = 1.05f, .saturation = 1.0f, .tint = {1.0f, 1.0f, 1.0f},
        .broad = 0.6f, .cliffs = 1.0f,
    },
};

const Rs64LandLook *rs64_land_look_override;

const Rs64LandLook *rs64_land_look(int level) {
    if (rs64_land_look_override != NULL) {
        return rs64_land_look_override;
    }
    if (level >= 0 && level < (int)(sizeof(tuned) / sizeof(tuned[0])) && tuned[level].steep > 0.0f) {
        return &tuned[level];
    }
    return level == LEVEL_NONNAH ? &dark : &usual;
}
