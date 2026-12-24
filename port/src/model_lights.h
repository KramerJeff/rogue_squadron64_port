#ifndef RS64_MODEL_LIGHTS_H
#define RS64_MODEL_LIGHTS_H

#include "gfx/static_model.h"
#include "lit_faces.h"

int rs64_model_lighting(const struct Rs64Light *around, const struct Rs64Light *own, const struct Rs64LitMaterial *material,
                        Rs64ModelLighting *out);

#endif
