#ifndef RS64_FRAME_STATS_H
#define RS64_FRAME_STATS_H

typedef struct {
    int fps;
    double avg_ms;
    double worst_ms;
    double render_ms;
} Rs64FrameStats;

#define RS64_FRAME_BARS 60

typedef struct {
    int fps;
    int frames;
    int bars;
    float bar_ms[RS64_FRAME_BARS];
    float average_ms;
    int on_pace;
    int low_fps;
} Rs64FrameHistory;

void rs64_frame_stats_add(long long frame_ns, long long render_ns);
int rs64_frame_stats_take(long long now_ns, Rs64FrameStats *out);
void rs64_frame_stats_flight(long long frame_ns, long long target_ns);
void rs64_frame_stats_history(Rs64FrameHistory *out);

#endif
