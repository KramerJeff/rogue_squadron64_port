#ifndef RS64_PERFORMANCE_H
#define RS64_PERFORMANCE_H

#include "device_stats.h"
#include "frame_stats.h"
#include "profiles.h"

typedef struct {
    Rs64FrameHistory frames;
    Rs64DeviceStats device;
    float target_ms;
    int target_fps;
    int run_seconds;
    char gpu[40];
    char profile[RS64_PROFILE_NAME_MAX + 1];
} Rs64Performance;

void rs64_performance_gpu_name(const char *name);
long long rs64_performance_target_ns(void);
void rs64_performance_age(Rs64DeviceStats *s, long long now_ns);
void rs64_performance_read(Rs64Performance *out);

#endif
