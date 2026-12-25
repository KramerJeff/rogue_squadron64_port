#ifndef RS64_LAND_GRAIN_H
#define RS64_LAND_GRAIN_H

#include <PR/ultratypes.h>

#define RS64_LAND_GRAIN_SIZE 1024
#define RS64_LAND_GRAIN_CELLS 120
#define RS64_LAND_GRAIN_LEVELS 4
#define RS64_LAND_GRAIN_SLOPE 2.6

void rs64_land_grain(int level, s8 *texels);

#endif
