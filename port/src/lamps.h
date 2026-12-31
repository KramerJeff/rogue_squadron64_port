#ifndef RS64_LAMPS_H
#define RS64_LAMPS_H

#include <PR/ultratypes.h>

#define RS64_LAMP_MARK 0x00575700u
#define RS64_LAMPS 16
#define RS64_LAMP_WORDS 7

typedef struct {
    float place[3], range;
    float colour[3];
} Rs64Lamp;

void rs64_lamps_set(int on);
void rs64_lamps_clear(void);
void rs64_lamp_lit(const void *key, const float *grid_place, float grid_range, const float *rgb, const float *origin);
void rs64_lamp_out(const void *key);
int rs64_lamp_words(int scene, float (*camera)[3], u32 *out);

#endif
