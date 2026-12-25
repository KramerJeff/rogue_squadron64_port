#ifndef RS64_GLES_LAND_H
#define RS64_GLES_LAND_H

#include "sun.h"

#define RS64_GLES_LAND_UNIT 8
#define RS64_GLES_LAND_GRAIN_UNIT 9

enum { RS64_LAND_NONE, RS64_LAND_DRY, RS64_LAND_WET };

extern const char rs64_gles_land_names[];
extern const char rs64_gles_land_paint[];
extern const char rs64_gles_land_fragment[];
extern const char *rs64_gles_land_probe;

int rs64_gles_land_begin(void);
void rs64_gles_land_constants(Rs64SunConstants *k);
void rs64_gles_land_unbind(void);
void rs64_gles_land_forget(void);

#endif
