#ifndef RS64_LAND_H
#define RS64_LAND_H

#include <PR/ultratypes.h>

#include "gfx/ground.h"

typedef struct {
    u32 generation;
    int width, height;
    float x, z;
    int level;
    float strength;
    float *texels;
} Rs64LandMap;

void rs64_land_load(int level, const u16 *map, const void *tiles, int width, int height, float scale, float base, float x,
                    float z);
u32 rs64_land_generation(void);
int rs64_land_level(void);
float *rs64_land_heights(int *across, int *down, float *x, float *z, u32 *made);
int rs64_land_map(Rs64LandMap *out);
int rs64_land_shade(const float towards[3], Rs64LandMap *out);
int rs64_land_tile(float x, float z, float eye_x, float eye_z, Rs64GfxGround *out);

#endif
