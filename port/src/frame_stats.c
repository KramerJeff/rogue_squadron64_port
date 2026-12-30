#include <stdlib.h>
#include <string.h>

#include "frame_stats.h"
#include "perf.h"

#define SECOND_NS 1000000000LL
#define BAR_NS (SECOND_NS / 2)
#define HISTORY_NS (BAR_NS * RS64_FRAME_BARS)
#define HISTORY 4096

static long long window_start;
static int started;
static int frames;
static long long frame_total;
static long long frame_worst;
static long long render_total;
static int fps_shown = -1;

static int history[HISTORY];
static int history_first;
static int history_count;
static long long history_ns;
static long long history_target;
static float bars[RS64_FRAME_BARS];
static int bar_count;
static long long bar_ns;
static long long bar_worst;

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
    fps_shown = out->fps;
    window_start = now_ns;
    frames = 0;
    frame_total = 0;
    frame_worst = 0;
    render_total = 0;
    return 1;
}

static void history_clear(void) {
    history_first = 0;
    history_count = 0;
    history_ns = 0;
    bar_count = 0;
    bar_ns = 0;
    bar_worst = 0;
}

static void bar_add(long long frame_ns) {
    bar_worst = frame_ns > bar_worst ? frame_ns : bar_worst;
    bar_ns += frame_ns;
    if (bar_ns < BAR_NS) {
        return;
    }
    if (bar_count == RS64_FRAME_BARS) {
        memmove(bars, bars + 1, (RS64_FRAME_BARS - 1) * sizeof(bars[0]));
        bar_count--;
    }
    bars[bar_count++] = (float)bar_worst / 1e6f;
    bar_ns -= BAR_NS;
    bar_worst = 0;
}

void rs64_frame_stats_flight(long long frame_ns, long long target_ns) {
    if (target_ns != history_target) {
        history_target = target_ns;
        history_clear();
    }
    if (frame_ns <= 0 || frame_ns >= SECOND_NS) {
        return;
    }
    while (history_count > 0 && (history_count == HISTORY || history_ns + frame_ns > HISTORY_NS)) {
        history_ns -= history[history_first];
        history_first = (history_first + 1) % HISTORY;
        history_count--;
    }
    history[(history_first + history_count++) % HISTORY] = (int)frame_ns;
    history_ns += frame_ns;
    bar_add(frame_ns);
}

static int slowest_first(const void *a, const void *b) {
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x < y) - (x > y);
}

void rs64_frame_stats_history(Rs64FrameHistory *out) {
    static int sorted[HISTORY];
    long long slow_ns = 0;
    int slow;
    int late = 0;
    int i;

    memset(out, 0, sizeof(*out));
    out->fps = fps_shown;
    out->bars = bar_count;
    memcpy(out->bar_ms, bars, (size_t)bar_count * sizeof(bars[0]));
    out->frames = history_count;
    if (history_count == 0) {
        return;
    }
    for (i = 0; i < history_count; i++) {
        sorted[i] = history[(history_first + i) % HISTORY];
        late += (long long)sorted[i] * 4 > history_target * 5;
    }
    qsort(sorted, (size_t)history_count, sizeof(sorted[0]), slowest_first);
    slow = (history_count + 99) / 100;
    for (i = 0; i < slow; i++) {
        slow_ns += sorted[i];
    }
    out->average_ms = (float)((double)history_ns / history_count / 1e6);
    out->on_pace = (history_count - late) * 100 / history_count;
    out->low_fps = (int)((slow * SECOND_NS + slow_ns / 2) / slow_ns);
}
