#include <math.h>
#include <stdio.h>

#include "../src/frame_stats.h"

#define MS 1000000LL
#define SECOND 1000000000LL

#include "rs64_test.h"

static int near(double a, double b, double tolerance) {
    return fabs(a - b) <= tolerance;
}

TEST(test_steady_second) {
    Rs64FrameStats s = {-1, -1, -1, -1};
    long long t = 10 * SECOND;
    int i;

    check(rs64_frame_stats_take(t, &s) == 0, "the first take starts the second");
    for (i = 0; i < 60; i++) {
        rs64_frame_stats_add(16700000LL, 5 * MS);
    }
    check(rs64_frame_stats_take(t + SECOND / 2, &s) == 0, "no numbers before a second has passed");
    check(rs64_frame_stats_take(t + SECOND, &s) == 1, "numbers once a second has passed");
    check(s.fps == 60, "60 frames give 60 fps");
    check(near(s.avg_ms, 16.7, 0.1), "average 16.7 ms");
    check(near(s.worst_ms, 16.7, 0.01), "worst 16.7 ms");
    check(near(s.render_ms, 5.0, 0.01), "render 5.0 ms");
}

TEST(test_one_slow_frame_sets_worst) {
    Rs64FrameStats s;
    long long t = 12 * SECOND;
    int i;

    for (i = 0; i < 59; i++) {
        rs64_frame_stats_add(16700000LL, 5 * MS);
    }
    rs64_frame_stats_add(50 * MS, 5 * MS);
    check(rs64_frame_stats_take(t, &s) == 1, "the next second gives numbers");
    check(s.fps == 60, "still 60 frames");
    check(near(s.worst_ms, 50.0, 0.01), "the 50 ms frame is the worst");
    check(s.avg_ms > 16.7 && s.avg_ms < 17.4, "the average moves a little");
}

TEST(test_empty_second) {
    Rs64FrameStats s = {-1, -1, -1, -1};
    long long t = 13 * SECOND;

    check(rs64_frame_stats_take(t, &s) == 1, "a second with no frames still reports");
    check(s.fps == 0 && s.avg_ms == 0 && s.worst_ms == 0 && s.render_ms == 0, "no frames give zeros");
}

TEST(test_long_second_scales_fps) {
    Rs64FrameStats s;
    long long t = 13 * SECOND;
    int i;

    for (i = 0; i < 60; i++) {
        rs64_frame_stats_add(33 * MS, 10 * MS);
    }
    check(rs64_frame_stats_take(t + 2 * SECOND, &s) == 1, "a late take reports");
    check(s.fps == 30, "60 frames in 2 s give 30 fps");
    check(near(s.render_ms, 10.0, 0.01), "render 10.0 ms");
}
