#include "model_lights.h"

#include <string.h>

enum { AMBIENT, DIRECTION, POINT };

static int add_lights(const struct Rs64Light *l, Rs64ModelLighting *out, u32 *count) {
    int i;

    for (; l != NULL; l = l->next) {
        Rs64ModelLight *to = &out->light[*count];

        if (l->type == AMBIENT) {
            for (i = 0; i < 3; i++) {
                out->ambient[i] += l->color[i];
            }
            continue;
        }
        if (l->type != DIRECTION && l->type != POINT) {
            continue;
        }
        if (*count == RS64_MODEL_LIGHTS) {
            return 0;
        }
        to->point = l->type == POINT;
        memcpy(to->place, l->type == POINT ? l->viewPos : l->viewDir, sizeof(to->place));
        memcpy(to->colour, l->color, sizeof(to->colour));
        to->range = l->type == POINT && l->range != 0.0f ? l->viewRange : 0.0f;
        (*count)++;
    }
    return 1;
}

int rs64_model_lighting(const struct Rs64Light *around, const struct Rs64Light *own, const struct Rs64LitMaterial *material,
                        Rs64ModelLighting *out) {
    u32 count = 0;

    memset(out, 0, sizeof(*out));
    if (!add_lights(around, out, &count) || !add_lights(own, out, &count)) {
        return 0;
    }
    out->lit = 1 + count;
    out->ambient_part = material->ambient;
    out->diffuse_part = material->diffuse;
    out->specular_part = material->specular;
    out->shininess = (float)material->shininess;
    return 1;
}
