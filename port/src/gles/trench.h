#ifndef RS64_GLES_TRENCH_H
#define RS64_GLES_TRENCH_H

#include "sun.h"

#define RS64_GLES_TRENCH_UNIT 11
#define RS64_GLES_TRENCH_SUN_UNIT 12
#define RS64_GLES_TRENCH_LAMPS_UNIT 13

int rs64_gles_trench_picture(float aniso);
int rs64_gles_trench_begin(const Rs64GfxFrame *f, float aniso);
void rs64_gles_trench_constants(Rs64SunConstants *k);
void rs64_gles_trench_source(char *out, size_t size, int sun, int model);
void rs64_gles_trench_units(unsigned int program);
int rs64_gles_trench_program(int sun);
void rs64_gles_trench_draw(int alone);
void rs64_gles_trench_unbind(void);
void rs64_gles_trench_forget(void);

#endif
