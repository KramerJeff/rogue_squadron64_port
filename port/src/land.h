#ifndef RS64_LAND_H
#define RS64_LAND_H

#include <PR/ultratypes.h>

typedef struct {
    u32 generation;
    int width, height;
    float x, z;
    float grain;
    float *texels;
} Rs64LandMap;

void rs64_land_load(int level, const u16 *map, const void *tiles, int width, int height, float scale, float base, float x,
                    float z);
u32 rs64_land_generation(void);
int rs64_land_map(Rs64LandMap *out);

#endif
