#ifndef RS64_STATIC_MODELS_H
#define RS64_STATIC_MODELS_H

struct meshdef1;
struct Rs64CoverNode;

unsigned int rs64_static_model_build(const struct meshdef1 *mesh, const struct Rs64CoverNode *faces);
void rs64_static_models_install(void);

#endif
