#include <math.h>
#include <stdio.h>

#include "../src/frame_stats.h"

#define MS 1000000LL
#define SECOND 1000000000LL

#include "rs64_test.h"
#include "fixtures.h"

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

#define FAST 16666667LL
#define SLOW 33333333LL

static Rs64FrameHistory history(void) {
    Rs64FrameHistory h;
    rs64_frame_stats_history(&h);
    return h;
}

static void fly(int frames, long long frame_ns, long long target_ns) {
    int i;
    for (i = 0; i < frames; i++) {
        rs64_frame_stats_flight(frame_ns, target_ns);
    }
}

static void clear(void) {
    fly(1, 2 * SECOND, 1);
    fly(1, 2 * SECOND, 2);
}

TEST(test_no_flight_has_no_history) {
    clear();
    check(history().frames == 0 && history().bars == 0, "nothing flown, nothing shown");
}

TEST(test_steady_flight) {
    Rs64FrameHistory h;
    clear();
    fly(300, FAST, FAST);
    h = history();
    check(h.frames == 300 && h.bars == 10, "five seconds are ten bars");
    check(near(h.bar_ms[0], 16.7, 0.1) && near(h.bar_ms[9], 16.7, 0.1), "each as tall as its frames");
    check(near(h.average_ms, 16.7, 0.1) && h.on_pace == 100 && h.low_fps == 60, "all on pace");
}

TEST(test_a_bar_shows_its_slowest_frame) {
    Rs64FrameHistory h;
    clear();
    fly(30, FAST, FAST);
    fly(5, FAST, FAST);
    fly(1, 50 * MS, FAST);
    fly(30, FAST, FAST);
    h = history();
    check(h.bars == 2 && near(h.bar_ms[0], 16.7, 0.1) && near(h.bar_ms[1], 50.0, 0.1), "the second bar has the 50 ms frame");
}

TEST(test_pace_and_slowest_hundredth) {
    Rs64FrameHistory h;
    clear();
    fly(190, FAST, FAST);
    fly(8, 25 * MS, FAST);
    fly(2, 50 * MS, FAST);
    h = history();
    check(h.on_pace == 95, "ten late frames of 200");
    check(h.low_fps == 20, "the slowest two frames give 20 fps");
    clear();
    fly(10, 20 * MS, FAST);
    check(history().on_pace == 100, "20 ms still counts as on pace for 60");
}

TEST(test_only_the_last_30_seconds_count) {
    Rs64FrameHistory h;
    int i;
    clear();
    fly(60, 50 * MS, FAST);
    fly(3000, FAST, FAST);
    h = history();
    check(h.bars == RS64_FRAME_BARS && h.frames >= 1790 && h.frames <= 1801, "30 seconds");
    check(h.on_pace == 100, "the slow start is gone");
    for (i = 0; i < h.bars; i++) {
        check(near(h.bar_ms[i], 16.7, 0.1), "from the graph too");
    }
}

TEST(test_time_away_is_no_frame) {
    clear();
    fly(60, FAST, FAST);
    fly(1, SECOND, FAST);
    check(history().frames == 60 && history().on_pace == 100, "a pause of a second is not a slow frame");
}

TEST(test_another_target_starts_again) {
    clear();
    fly(60, SLOW, SLOW);
    check(history().on_pace == 100, "33 ms is on pace for 30");
    fly(30, FAST, FAST);
    check(history().frames == 30 && history().on_pace == 100, "the frames before the change are gone");
}

TEST(test_history_has_the_last_fps) {
    Rs64FrameStats s;
    rs64_frame_stats_take(100 * SECOND, &s);
    rs64_frame_stats_add(FAST, MS);
    rs64_frame_stats_take(101 * SECOND, &s);
    check(history().fps == s.fps, "the same number as the frame-time display");
}
