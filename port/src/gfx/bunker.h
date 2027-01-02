#ifndef RS64_BUNKER_H
#define RS64_BUNKER_H

#include <PR/ultratypes.h>

#define RS64_BUNKER_KIND 5
#define RS64_BUNKER_KINDS 3
#define RS64_BUNKER_SHAPES 16
#define RS64_BUNKER_EVEN 128.0f

typedef struct {
    float size[3];
    u32 model;
} Rs64BunkerShape;

void rs64_bunker_shapes(const Rs64BunkerShape *made, u32 count);
u32 rs64_bunker_kind(const float size[3]);
u32 rs64_bunker_fit(u32 kind, const float stretch[3], float fit[3]);
u32 rs64_bunker_tint(u32 brightest);

#endif
