#ifndef RS64_GLES_MODEL_H
#define RS64_GLES_MODEL_H

#include <PR/ultratypes.h>

#include "../gfx/gfx.h"

#define RS64_GLES_MODEL_BLOCK 3

typedef struct {
    float place[16];
    float fog[4];
    float material[4];
    float ambient[4];
    float light[RS64_MODEL_LIGHTS][8];
} Rs64ModelConstants;

extern const char rs64_gles_model_block[];

void rs64_gles_models_ready(const Rs64GfxFrame *f);
unsigned int rs64_gles_model_vao(u32 model);
unsigned int rs64_gles_model_picture(u32 number);
void rs64_gles_model_constants(const Rs64GfxModelView *m, Rs64ModelConstants *k);
u32 rs64_gles_models_held(void);

#endif
