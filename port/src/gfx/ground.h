#ifndef RS64_GFX_GROUND_H
#define RS64_GFX_GROUND_H

#include <PR/ultratypes.h>

#define RS64_GROUND_SEGMENTS 16

typedef struct {
    float around[7][7];
    float round;
    int segments;
    int edge[4];
} Rs64GfxGround;

extern int (*rs64_gfx_ground)(float x, float z, float eye_x, float eye_z, Rs64GfxGround *out);

void rs64_gfx_ground_shape(const float around[7][7], float round, int segments, const int edges[4], float *heights);
const float *rs64_gfx_ground_heights(const Rs64GfxGround *g);
u32 rs64_gfx_ground_shapes_made(void);

#endif
