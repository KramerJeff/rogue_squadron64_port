#ifndef RS64_LAND_LOOK_H
#define RS64_LAND_LOOK_H

#include <PR/ultratypes.h>

typedef struct {
    float relief, steep, hollow, bumps;
    float grain, grain_size, mottle, brightness;
    float contrast, saturation;
    float tint[3];
    float broad, rock, ripples, shine, sparkle, heat;
    float round, cliffs;
} Rs64LandLook;

extern const Rs64LandLook *rs64_land_look_override;

const Rs64LandLook *rs64_land_look(int level);

#endif
