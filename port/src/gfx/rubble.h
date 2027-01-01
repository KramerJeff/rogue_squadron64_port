#ifndef RS64_RUBBLE_H
#define RS64_RUBBLE_H

#include "static_model.h"

#define RS64_RUBBLE_SHIFT 24
#define RS64_RUBBLE_BITS 0x07000000u
#define RS64_RUBBLE_KINDS 4
#define RS64_RUBBLE_TANK 4
#define RS64_RUBBLE_VERTICES 6000

typedef struct {
    Rs64ModelVertex vertices[RS64_RUBBLE_VERTICES];
    u16 indices[RS64_RUBBLE_VERTICES * 2];
    u32 vertex_count, index_count, heap_indices;
    float unit;
} Rs64Rubble;

u32 rs64_rubble_kind(const char *name);
const float *rs64_rubble_box(u32 kind);
void rs64_rubble_pictures(u32 heap, u32 walls);
void rs64_rubble_make(u32 kind, const float size[3], Rs64Rubble *out);
u32 rs64_rubble_fit(u32 kind, const float stretch[3], float fit[3]);
const char *rs64_rubble_name(u32 model);

#endif
