#ifndef RS64_GLES_DOME_H
#define RS64_GLES_DOME_H

#include <PR/ultratypes.h>

#include "../gfx/gfx.h"

#define RS64_GLES_DOME_BLOCK 5
#define RS64_GLES_DOME_BANDS 4

typedef struct {
    float inverse[16];
    float eye[4];
    float how[4];
    float band[RS64_GLES_DOME_BANDS][4];
    float hit[RS64_DOME_HITS][4];
    float tone[RS64_DOME_HITS][4];
} Rs64DomeConstants;

extern const char rs64_gles_dome_block[];
extern const char rs64_gles_dome_vertex[];
extern const char rs64_gles_dome_fragment[];

void rs64_gles_dome_constants(const Rs64GfxDomeView *v, Rs64DomeConstants *k);

#endif
