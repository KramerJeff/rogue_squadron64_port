#ifndef RS64_GLES_SKY_H
#define RS64_GLES_SKY_H

#include <PR/ultratypes.h>

#include "../gfx/gfx.h"

#define RS64_GLES_SKY_BLOCK 4
#define RS64_GLES_SKY_UNIT 4
#define RS64_GLES_SKY_UNITS 4

typedef struct {
    float cloud_amount, cloud_size, cloud_height, cloud_softness;
    float cloud_detail, cloud_brightness, cloud_shading, wisps;
    float pattern, wind_speed, wind_angle, haze_height;
    float haze[3], horizon;
    float sky_low[3], sun;
    float sky_top[3], sun_brightness;
    float cloud_light[3], sun_size;
    float cloud_shade[3], sun_glow;
    float sun_colour[3], streaks;
    float wisp_colour[3], band_texture;
    float second_colour[3], second_amount;
    float breaks, third_colour[3];
    float separate, glow_colour[3];
    float horizon_glow, eye, overhead;
} Rs64SkyLook;

extern const char rs64_gles_sky_block[];
extern const char rs64_gles_sky_clouds[];
extern const char rs64_gles_sky_paint[];
extern const char rs64_gles_sky_fragment[];

extern const Rs64SkyLook *rs64_sky_override;

const Rs64SkyLook *rs64_sky_for(u8 scene_look);
int rs64_gles_sky_kind(const Rs64GfxDraw *d);
int rs64_gles_sky_warm(void);
int rs64_gles_sky_begin(const Rs64GfxFrame *f, int height);
void rs64_gles_sky_unbind(void);
void rs64_gles_sky_forget(void);

#endif
