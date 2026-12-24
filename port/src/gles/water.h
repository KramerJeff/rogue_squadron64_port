#ifndef RS64_GLES_WATER_H
#define RS64_GLES_WATER_H

#include <PR/ultratypes.h>

#include "../gfx/gfx.h"

#define RS64_GLES_WATER_BLOCK 1

typedef struct {
    float inverse[16];
    float eye[4];
    float place[4];
    float deep[4];
    float horizon[4];
    float zenith[4];
    float sun[4];
    float glint[4];
} Rs64WaterConstants;

extern const char rs64_gles_water_block[];
extern const char rs64_gles_water_vertex[];
extern const char rs64_gles_water_fragment[];

void rs64_gles_water_constants(const Rs64GfxWaterView *v, Rs64WaterConstants *k);

#endif
