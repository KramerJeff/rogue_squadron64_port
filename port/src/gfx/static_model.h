#ifndef RS64_STATIC_MODEL_H
#define RS64_STATIC_MODEL_H

#include <PR/ultratypes.h>

#include "rs64_native.h"

#define RS64_MODEL_LIGHT_MARK 0x00575600u
#define RS64_MODELS 1024
#define RS64_MODEL_GROUPS 256
#define RS64_MODEL_VERTICES 65536
#define RS64_MODEL_LIGHTS 8
#define RS64_MODEL_PICTURES 255

typedef struct {
    float x, y, z;
    float nx, ny, nz;
    float s, t;
    u8 r, g, b, a;
} Rs64ModelVertex;

typedef struct {
    u32 first_index, index_count;
    u8 level, picture, glows, painted, tinted, soft, film, closed, late;
} Rs64ModelGroup;

typedef struct {
    u16 width, height;
    u32 levels;
    const u8 *data;
    u32 size;
} Rs64ModelPicture;

typedef struct {
    const Rs64ModelVertex *vertices;
    u32 vertex_count;
    const u16 *indices;
    u32 index_count;
    const Rs64ModelGroup *groups;
    u32 group_count;
} Rs64ModelShape;

typedef struct {
    float place[3], point;
    float colour[3], range;
} Rs64ModelLight;

typedef struct {
    u32 lit;
    float ambient_part, diffuse_part, specular_part, shininess;
    float ambient[3];
    Rs64ModelLight light[RS64_MODEL_LIGHTS];
} Rs64ModelLighting;

#define RS64_MODEL_LIGHT_WORDS (sizeof(Rs64ModelLighting) / 4)

static inline u32 rs64_model_light_words(const Rs64ModelLighting *l) {
    return l->lit == 0 ? 0 : (u32)((sizeof(*l) - sizeof(l->light)) + (l->lit - 1) * sizeof(l->light[0])) / 4;
}

void rs64_models_set(int on);
int rs64_models_on(void);
u32 rs64_model_add(const Rs64ModelShape *shape);
void rs64_model_remove(u32 model);
int rs64_model_removed(u32 model);
void rs64_model_finish(u32 model);
u32 rs64_model_mark(u32 model, u32 group);
int rs64_model_find(u32 mark, u32 *model, Rs64ModelGroup *group);
const Rs64ModelShape *rs64_model_lock(u32 model);
void rs64_model_unlock(void);
u32 rs64_models_found(void);
u32 rs64_model_picture_add(const Rs64ModelPicture *picture);
const Rs64ModelPicture *rs64_model_picture(u32 number);

#endif
