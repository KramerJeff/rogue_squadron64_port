#ifndef RS64_DOME_H
#define RS64_DOME_H

#include <PR/ultratypes.h>

#include "rs64_native.h"

#define RS64_DOME_FLAG 0x40000000u
#define RS64_DOME_HITS 4

typedef struct {
    float way[3];
    float age;
    int green;
} Rs64DomeHit;

typedef struct {
    float clock, up;
    int hits;
    Rs64DomeHit hit[RS64_DOME_HITS];
} Rs64Dome;

void rs64_domes_set(int on);
void rs64_domes_latch(void);
void rs64_domes_view(int on, float later);
int rs64_dome_words(const void *mesh, int hide, u32 *out);
const Rs64Dome *rs64_dome_view(u32 word);

#endif
