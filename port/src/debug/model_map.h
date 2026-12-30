#ifndef RS64_DEBUG_MODEL_MAP_H
#define RS64_DEBUG_MODEL_MAP_H

#include <PR/ultratypes.h>

#include "../gfx/static_model.h"

#define RS64_VIEW_DETAILS 3

typedef struct {
    float turn, tilt, away;
    float middle[3];
    int detail;
} Rs64ModelLook;

typedef struct {
    int width, height;
    float *depth;
    u8 *part;
} Rs64ModelMap;

int rs64_model_look_read(const char *line, Rs64ModelLook *look);
int rs64_model_look_place(const Rs64ModelLook *look, const float object[4][3], float camera[4][3]);
void rs64_model_map_clear(Rs64ModelMap *map);
void rs64_model_map_draw(Rs64ModelMap *map, const float place[3][4], const Rs64ModelVertex *vertices, const u16 *indices,
                         u32 count, u8 part);

#endif
