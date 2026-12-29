#include <stdio.h>
#include <string.h>
#include <time.h>

#include "performance.h"
#include "settings.h"

#define SECOND_NS 1000000000LL
#define FRESH_NS (3 * SECOND_NS)
#define TRADEMARK " (TM)"

static char gpu[40];
static long long started_ns;

static long long now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * SECOND_NS + t.tv_nsec;
}

__attribute__((constructor)) static void start(void) {
    started_ns = now();
}

void rs64_performance_gpu_name(const char *name) {
    const char *mark = name != NULL ? strstr(name, TRADEMARK) : NULL;

    if (mark != NULL) {
        snprintf(gpu, sizeof(gpu), "%.*s%s", (int)(mark - name), name, mark + strlen(TRADEMARK));
    } else {
        snprintf(gpu, sizeof(gpu), "%s", name != NULL ? name : "");
    }
}

static int target_fps(void) {
    return rs64_settings_get(RS64_SET_FRAME_RATE) == RS64_FPS_60 ? 60 : 30;
}

long long rs64_performance_target_ns(void) {
    return SECOND_NS / target_fps();
}

void rs64_performance_age(Rs64DeviceStats *s, long long now_ns) {
    if (now_ns - s->taken_ns > FRESH_NS) {
        rs64_device_stats_clear(s);
    }
}

void rs64_performance_read(Rs64Performance *out) {
    long long at = now();

    memset(out, 0, sizeof(*out));
    rs64_device_stats_ask(at);
    rs64_device_stats_latest(&out->device);
    rs64_performance_age(&out->device, at);
    rs64_frame_stats_history(&out->frames);
    out->target_fps = target_fps();
    out->target_ms = 1000.0f / (float)out->target_fps;
    out->run_seconds = (int)((at - started_ns) / SECOND_NS);
    snprintf(out->gpu, sizeof(out->gpu), "%s", gpu);
    rs64_profile_name(rs64_profile_current(), out->profile);
}
