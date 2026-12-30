#ifndef RS64_SUN_H
#define RS64_SUN_H

#include <PR/ultratypes.h>

#include "settings.h"

#define RS64_CAST_MARK 0x00575404u
#define RS64_SUN_MARK 0x00575500u
#define RS64_SKY_MARK 0x00575406u
#define RS64_SUN_WORDS 16
#define RS64_SUN_FULL 1
#define RS64_SUN_CAMERA_ONLY 2
#define RS64_SHADE_MARK 0x00575520u
#define RS64_SHADE_WORDS 2
#define RS64_SUN_AHEAD 13.0f
#define RS64_SUN_REACH 16.0f

void rs64_sun_set(int mode);
void rs64_sky_set(int on);
void rs64_sky_tick(float dt);
int rs64_sky_word(u32 *time);
void rs64_sun_camera_set(int on);
void rs64_sun_latch(void);
int rs64_sun_words(int scene, float (*camera)[3], const float *light, u32 *out);
void rs64_sun_shade(const float *shadow, const float *beam, u32 *out);
int rs64_sun_hides_flat(int player, const float *pos);
void rs64_sun_submit(const void *node, int player, const char *name);
void rs64_sun_object(const void *node);
void rs64_sun_drawn(int first, int last, int first_sorted, int last_sorted);
int rs64_sun_casts(int sorted, int index);

#endif
