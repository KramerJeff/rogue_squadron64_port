#ifndef RS64_LEVEL_LIGHT_H
#define RS64_LEVEL_LIGHT_H

#include <PR/ultratypes.h>

#define RS64_LIGHT_MARK 0x00575420u
#define RS64_LIGHT_WORDS 12

typedef struct {
    float base[3], sun[3], level[3];
    float towards[3];
} Rs64LevelLight;

enum { RS64_LIT_PLAIN, RS64_LIT_PAINTED, RS64_LIT_SHIP };

extern int (*rs64_light_film)(float out[3]);

int rs64_light_towards(const float *location, float out[3]);
void rs64_light_words(int scene, float (*camera)[3], const float *location, const float *base, const float *sun,
                      const float *level, u32 *out);
int rs64_light_known(const Rs64LevelLight *l);
void rs64_light_on(int kind, const Rs64LevelLight *l, float ambient[3], float sun[3], float most[3]);

#endif
