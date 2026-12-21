#include "frame_stats.h"
#include "perf.h"

#define SECOND_NS 1000000000LL

static long long window_start;
static int started;
static int frames;
static long long frame_total;
static long long frame_worst;
static long long render_total;

void rs64_frame_stats_add(long long frame_ns, long long render_ns) {
    rs64_perf_frame_end();
    frames++;
    frame_total += frame_ns;
    render_total += render_ns;
    if (frame_ns > frame_worst) {
        frame_worst = frame_ns;
    }
}

int rs64_frame_stats_take(long long now_ns, Rs64FrameStats *out) {
    long long elapsed;

    if (!started) {
        started = 1;
        window_start = now_ns;
        return 0;
    }
    elapsed = now_ns - window_start;
    if (elapsed < SECOND_NS) {
        return 0;
    }
    out->fps = (int)(((long long)frames * SECOND_NS + elapsed / 2) / elapsed);
    out->avg_ms = frames > 0 ? (double)frame_total / frames / 1e6 : 0;
    out->worst_ms = (double)frame_worst / 1e6;
    out->render_ms = frames > 0 ? (double)render_total / frames / 1e6 : 0;
    window_start = now_ns;
    frames = 0;
    frame_total = 0;
    frame_worst = 0;
    render_total = 0;
    return 1;
}
