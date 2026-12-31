#ifndef RS64_GLES_SUN_H
#define RS64_GLES_SUN_H

#include <PR/ultratypes.h>

#include "../gfx/gfx.h"

#define RS64_GLES_SUN_BLOCK 2
#define RS64_GLES_SUN_UNIT 2
#define RS64_GLES_SUN_DEPTH_UNIT 3
#define RS64_GLES_SUN_MAPS 2

enum {
    RS64_SUNLIT_NONE,
    RS64_SUNLIT_GROUND,
    RS64_SUNLIT_OBJECT,
    RS64_SUNLIT_SKY,
    RS64_SUNLIT_BODY,
    RS64_SUNLIT_KINDS = 8
};

#define RS64_LAMPLIT 32
#define RS64_FILMED 64

typedef struct {
    float world[16];
    float light[RS64_GLES_SUN_MAPS][16];
    float towards[4];
    float eye[4];
    float land[4];
    float land_look[5][4];
    float shadow[4];
    float beam[4];
    float dim[4];
    float lamps[RS64_LAMPS][8];
    float film_light[16];
    float film_look[3][4];
} Rs64SunConstants;

extern const char rs64_gles_sun_block[];
extern const char rs64_gles_sun_fragment[];
extern const char rs64_gles_lamp_fragment[];

int rs64_gles_sunlit(const Rs64GfxDraw *d);
void rs64_gles_sun_constants(const Rs64GfxSun *sun, Rs64SunConstants *k);
void rs64_gles_lamp_constants(const Rs64GfxFrame *f, Rs64SunConstants *k);
int rs64_gles_sun_begin(void);
void rs64_gles_sun_map(int map);
int rs64_gles_sun_warm_models(void);
int rs64_gles_sun_cut(int model, const float *tc, unsigned int texture, unsigned int sampler);
void rs64_gles_sun_end(void);
void rs64_gles_sun_unbind(void);
void rs64_gles_sun_forget(void);

#endif
