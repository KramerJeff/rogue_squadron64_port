#ifndef RS64_GLES_HILLS_H
#define RS64_GLES_HILLS_H

#include "sun.h"

#define RS64_GLES_HILLS_UNIT 10

int rs64_gles_hills_begin(const float towards[3]);
void rs64_gles_hills_constants(Rs64SunConstants *k);
void rs64_gles_hills_unbind(void);
void rs64_gles_hills_forget(void);

#endif
