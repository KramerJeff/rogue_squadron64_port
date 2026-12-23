#ifndef RS64_BOTTOM_MEDAL_STATE_H
#define RS64_BOTTOM_MEDAL_STATE_H

#include "PR/ultratypes.h"

#define RS64_MEDAL_COUNT 3

enum { RS64_MEASURE_TIME, RS64_MEASURE_KILLS, RS64_MEASURE_ACCURACY, RS64_MEASURE_SAVED, RS64_MEASURE_BONUS, RS64_MEASURE_COUNT };

typedef enum { RS64_MEDALS_NONE, RS64_MEDALS_BY_TARGETS, RS64_MEDALS_BY_PLACE } Rs64MedalRule;

typedef enum { RS64_MEDAL_NO_TARGET, RS64_MEDAL_OPEN, RS64_MEDAL_MET, RS64_MEDAL_LOST } Rs64MedalState;

typedef struct {
    Rs64MedalState state;
    struct {
        u32 target;
        Rs64MedalState state;
    } measure[RS64_MEASURE_COUNT];
} Rs64Medal;

typedef struct {
    Rs64MedalRule rule;
    u32 now[RS64_MEASURE_COUNT];
    u8 place;
    u8 earned;
    u8 best_left;
    Rs64Medal medal[RS64_MEDAL_COUNT];
} Rs64Medals;

#endif
