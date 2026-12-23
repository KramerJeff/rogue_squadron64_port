#include "PR/ultratypes.h"
#include <PR/os_thread.h>
#include <PR/os_vi.h>
#include <stdio.h>
#include <time.h>

#include "../src/os/os_internal.h"

#include "rs64_test.h"

#define SECOND 1000000000LL

static long long clock_ns = 1000 * SECOND;
static unsigned int seed = 12345;

static long long jitter(long long max) {
    if (max == 0) {
        return 0;
    }
    seed = seed * 1103515245u + 12345u;
    return (long long)((seed >> 8) % (unsigned int)(2 * max + 1)) - max;
}

static void fresh_display(void) {
    rs64_vi_display_pacing(1);
    rs64_vi_pause(1);
    rs64_vi_pause(0);
}

static int frames_at(double hz, int count, long long max_jitter, int *adjacent) {
    long long period = (long long)(SECOND / hz);
    int ticks = 0;
    int last = 0;
    int i;

    for (i = 0; i < count; i++) {
        int t;
        clock_ns += period;
        t = rs64_vi_display_frame(clock_ns + jitter(max_jitter));
        if (t && last && adjacent != NULL) {
            (*adjacent)++;
        }
        last = t;
        ticks += t;
    }
    return ticks;
}

static void rate_check(double hz, int seconds) {
    int warm;
    int ticks;

    fresh_display();
    warm = frames_at(hz, (int)(hz * 2), 1000000, NULL);
    ticks = frames_at(hz, (int)(hz * seconds), 1000000, NULL);
    checkf(warm > 0, "%.2f Hz: no retrace while warming up", hz);
    checkf(ticks >= 60 * seconds - 2 && ticks <= 60 * seconds + 2, "%.2f Hz: %d retraces in %d s, want %d", hz, ticks,
           seconds, 60 * seconds);
}

TEST(sixty_hz_display_retraces_every_frame) {
    int ticks;

    fresh_display();
    frames_at(60.0, 120, 1000000, NULL);
    ticks = frames_at(60.0, 600, 1000000, NULL);
    checkf(ticks == 600, "60 Hz display: %d retraces in 600 frames", ticks);
}

TEST(near_sixty_hz_displays_never_skip) {
    static const double rates[] = {59.94, 60.06, 59.5, 60.5};
    int i;

    for (i = 0; i < 4; i++) {
        int ticks;
        fresh_display();
        frames_at(rates[i], 120, 1000000, NULL);
        ticks = frames_at(rates[i], 20000, 1000000, NULL);
        checkf(ticks == 20000, "%.2f Hz display: %d retraces in 20000 frames", rates[i], ticks);
    }
}

TEST(fast_displays_retrace_at_sixty) {
    static const double rates[] = {75.0, 90.0, 120.0, 120.1, 144.0, 165.0, 240.0};
    int i;

    for (i = 0; i < 7; i++) {
        rate_check(rates[i], 30);
    }
}

TEST(one_twenty_hz_retraces_every_other_frame) {
    int adjacent = 0;
    int ticks;

    fresh_display();
    frames_at(120.0, 240, 1000000, NULL);
    ticks = frames_at(120.0, 1200, 1000000, &adjacent);
    checkf(ticks == 600, "120 Hz display: %d retraces in 1200 frames", ticks);
    checkf(adjacent == 0, "120 Hz display: %d retraces on adjacent frames", adjacent);
}

TEST(slow_display_retraces_every_frame) {
    int ticks;

    fresh_display();
    frames_at(50.0, 100, 1000000, NULL);
    ticks = frames_at(50.0, 500, 1000000, NULL);
    checkf(ticks == 500, "50 Hz display: %d retraces in 500 frames", ticks);
}

static void resume_check(double hz, int frames_while_paused) {
    long long period = (long long)(SECOND / hz);
    int first;
    int later;

    fresh_display();
    frames_at(hz, (int)hz, 0, NULL);
    rs64_vi_pause(1);
    if (frames_while_paused) {
        checkf(frames_at(hz, (int)(hz * 5), 0, NULL) == 0, "%.0f Hz: a retrace while paused", hz);
    } else {
        clock_ns += 5 * SECOND;
    }
    rs64_vi_pause(0);
    clock_ns += period;
    first = rs64_vi_display_frame(clock_ns);
    checkf(first <= 1, "%.0f Hz: %d retraces on the first frame after a 5 s pause", hz, first);
    later = frames_at(hz, (int)hz - 1, 0, NULL);
    checkf(first + later <= 61, "%.0f Hz, frames %s the pause: %d retraces in the 1 s after it, want at most 61", hz,
           frames_while_paused ? "during" : "stopped for", first + later);
    checkf(first + later >= 58, "%.0f Hz: only %d retraces in the 1 s after a 5 s pause", hz, first + later);
}

TEST(resume_after_5_s_pause_delivers_at_most_one_catch_up_retrace) {
    resume_check(60.0, 1);
    resume_check(60.0, 0);
    resume_check(120.0, 1);
    resume_check(120.0, 0);
    resume_check(144.0, 0);
}

TEST(display_stall_delivers_at_most_one_catch_up_retrace) {
    static const double rates[] = {60.0, 120.0, 144.0};
    int i;

    for (i = 0; i < 3; i++) {
        int ticks;
        fresh_display();
        frames_at(rates[i], (int)rates[i], 0, NULL);
        clock_ns += 5 * SECOND;
        ticks = frames_at(rates[i], (int)(rates[i] / 10), 0, NULL);
        checkf(ticks <= 7, "%.0f Hz: %d retraces in the 100 ms after a 5 s stall", rates[i], ticks);
    }
}

TEST(refresh_rate_change_is_followed) {
    int ticks;

    fresh_display();
    frames_at(120.0, 1200, 1000000, NULL);
    frames_at(60.0, 60, 1000000, NULL);
    ticks = frames_at(60.0, 600, 1000000, NULL);
    checkf(ticks == 600, "120 Hz then 60 Hz: %d retraces in 600 frames", ticks);
}

TEST(frames_ignored_without_display_pacing) {
    fresh_display();
    rs64_vi_display_pacing(0);
    checkf(frames_at(60.0, 60, 0, NULL) == 0, "display frames retraced while the timer paces");
}

static long long mono_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * SECOND + t.tv_nsec;
}

static void sleep_until(long long ns) {
    struct timespec t;
    t.tv_sec = ns / SECOND;
    t.tv_nsec = ns % SECOND;
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
}

TEST(silent_display_falls_back_to_the_timer) {
    unsigned long before;
    unsigned long ticks;
    long long start;
    long long elapsed;

    fresh_display();
    osCreateViManager(OS_PRIORITY_VIMGR);
    before = rs64_vi_ticks();
    start = mono_ns();
    sleep_until(start + SECOND / 2);
    elapsed = mono_ns() - start;
    ticks = rs64_vi_ticks() - before;
    checkf(ticks >= 10, "no display frames for %lld ms gave %lu retraces", elapsed / 1000000, ticks);
    checkf(ticks <= (unsigned long)(elapsed / (SECOND / 60)) + 2, "no display frames for %lld ms gave %lu retraces",
           elapsed / 1000000, ticks);
}

TEST(live_display_holds_the_timer_back) {
    unsigned long before;
    unsigned long ticks;
    long long start;
    long long elapsed;
    int fed = 0;
    int frames = 0;

    fresh_display();
    osCreateViManager(OS_PRIORITY_VIMGR);
    before = rs64_vi_ticks();
    start = mono_ns();
    while (mono_ns() - start < SECOND / 2) {
        sleep_until(start + (long long)(frames + 1) * (SECOND / 120));
        frames++;
        fed += rs64_vi_display_frame(mono_ns());
    }
    elapsed = mono_ns() - start;
    ticks = rs64_vi_ticks() - before;
    checkf(ticks <= (unsigned long)(elapsed / (SECOND / 60)) + 2,
           "a 120 Hz display and the timer gave %lu retraces in %lld ms", ticks, elapsed / 1000000);
    checkf(fed >= 10, "a 120 Hz display gave only %d of %lu retraces", fed, ticks);
}

static int resumes;

static void count_resume(void) {
    resumes++;
}

TEST(display_frames_wanted_only_while_running) {
    rs64_vi_pause(0);
    rs64_vi_resume_hook = count_resume;
    resumes = 0;
    check(!rs64_vi_paused(), "running reads as paused");
    rs64_vi_pause(1);
    check(rs64_vi_paused(), "paused reads as running");
    rs64_vi_pause(1);
    checkf(resumes == 0, "pausing called the resume hook %d times", resumes);
    rs64_vi_pause(0);
    check(!rs64_vi_paused(), "resumed reads as paused");
    rs64_vi_pause(0);
    checkf(resumes == 1, "one resume called the resume hook %d times", resumes);
    rs64_vi_resume_hook = NULL;
}

TEST(the_measured_refresh_period_can_be_read) {
    fresh_display();
    frames_at(120, 400, 0, NULL);
    checkf(rs64_vi_display_period() > 8300000 && rs64_vi_display_period() < 8366000, "120 Hz reads as %lld ns",
           rs64_vi_display_period());
    fresh_display();
    frames_at(60, 400, 0, NULL);
    checkf(rs64_vi_display_period() > 16600000 && rs64_vi_display_period() < 16733000, "60 Hz reads as %lld ns",
           rs64_vi_display_period());
}
