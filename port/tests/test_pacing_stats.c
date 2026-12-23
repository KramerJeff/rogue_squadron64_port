#include <stdio.h>
#include <string.h>

#include "../src/debug/pacing_stats.h"

#include "rs64_test.h"

#define SECOND 1000000000LL
#define START (1000 * SECOND)

static Rs64Pacing pacing;
static unsigned long long id;
static long long shown;
static int closed;
static int broken;
static int kind;

static long long period_of(double hz) {
    return (long long)(SECOND / hz);
}

static void begin(void) {
    memset(&pacing, 0, sizeof(pacing));
    id = 0;
    shown = START;
    closed = 0;
    broken = 0;
    kind = RS64_TIMES_DISPLAY;
}

static void show(long long hold, long long period, int late) {
    Rs64PacingFrame f = {0};

    shown += hold;
    f.id = ++id;
    f.shown_ns = shown;
    f.asked_ns = shown - 5000000;
    f.late = late;
    f.after_break = broken;
    f.times = kind;
    closed += rs64_pacing_frame(&pacing, &f, period);
}

static void steady(double hz, int refreshes, int frames) {
    int i;

    for (i = 0; i < frames; i++) {
        show(period_of(hz) * refreshes, period_of(hz), 0);
    }
}

TEST(a_hold_is_the_nearest_whole_number_of_refreshes) {
    check(rs64_pacing_refreshes(33333333, period_of(120)) == 4, "30 fps at 120 Hz holds 4");
    check(rs64_pacing_refreshes(33333333, period_of(60)) == 2, "30 fps at 60 Hz holds 2");
    check(rs64_pacing_refreshes(33366700, period_of(59.94)) == 2, "30 fps at 59.94 Hz holds 2");
    check(rs64_pacing_refreshes(16666667, period_of(120)) == 2, "60 fps at 120 Hz holds 2");
    check(rs64_pacing_refreshes(25000000 + 900000, period_of(120)) == 3, "a jitter of 0.9 ms does not change a hold of 3");
    check(rs64_pacing_refreshes(41666667 - 900000, period_of(120)) == 5, "a jitter of 0.9 ms does not change a hold of 5");
    check(rs64_pacing_refreshes(1000, period_of(120)) == 0, "two frames in one refresh hold 0");
    check(rs64_pacing_refreshes(-1000, period_of(120)) == 0, "time never runs backwards");
    check(rs64_pacing_refreshes(33333333, 0) == 2, "an unknown panel counts as 60 Hz");
}

TEST(steady_play_is_even_at_each_rate) {
    static const struct {
        double hz;
        int refreshes;
    } rates[] = {{120, 4}, {60, 2}, {59.94, 2}, {119.88, 4}, {60, 1}, {120, 2}};
    size_t i;

    for (i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        begin();
        steady(rates[i].hz, rates[i].refreshes, 301);
        checkf(pacing.total.frames == 300, "%.2f Hz: the first frame starts the count, the other 300 are held", rates[i].hz);
        checkf(pacing.total.rates[0].holds[rates[i].refreshes] == 300, "%.2f Hz: every frame holds %d", rates[i].hz, rates[i].refreshes);
        checkf(rs64_pacing_usual(&pacing.total.rates[0]) == rates[i].refreshes, "%.2f Hz: the usual hold", rates[i].hz);
        checkf(rs64_pacing_even_permille(&pacing.total) == 1000, "%.2f Hz: all even", rates[i].hz);
        checkf(pacing.total.worst_ns == period_of(rates[i].hz) * rates[i].refreshes, "%.2f Hz: worst interval", rates[i].hz);
        checkf(pacing.total.late == 0 && pacing.total.breaks == 0 && pacing.total.unseen == 0, "%.2f Hz: nothing else", rates[i].hz);
    }
}

TEST(three_five_judder_is_uneven) {
    int i;

    begin();
    steady(120, 4, 1);
    for (i = 0; i < 100; i++) {
        show(period_of(120) * 3, period_of(120), 0);
        show(period_of(120) * 5, period_of(120), 1);
    }
    check(pacing.total.rates[0].holds[3] == 100 && pacing.total.rates[0].holds[5] == 100 && pacing.total.rates[0].holds[4] == 0, "holds 3 and 5");
    check(rs64_pacing_even_permille(&pacing.total) == 500, "half the frames hold the usual count");
    check(pacing.total.late == 100, "every other frame was late");
    check(pacing.total.worst_ns == period_of(120) * 5, "the worst interval is 5 refreshes");
}

TEST(one_late_frame_in_a_minute_stays_above_the_goal) {
    begin();
    steady(120, 4, 900);
    show(period_of(120) * 6, period_of(120), 1);
    steady(120, 4, 900);
    check(pacing.total.frames == 1800, "1800 frames");
    check(pacing.total.rates[0].holds[6] == 1, "one frame holds 6");
    check(rs64_pacing_even_permille(&pacing.total) == 999, "the share is rounded down");
}

TEST(a_long_hold_lands_in_the_last_bucket) {
    begin();
    steady(120, 4, 1);
    show(2 * SECOND, period_of(120), 0);
    show(period_of(120) * 16, period_of(120), 0);
    show(period_of(120) * 15, period_of(120), 0);
    check(pacing.total.rates[0].holds[RS64_PACING_HOLDS - 1] == 2, "16 or more");
    check(pacing.total.rates[0].holds[15] == 1, "15 has its own place");
    check(pacing.total.worst_ns == 2 * SECOND, "and it is the worst interval");
}

TEST(a_frame_shown_again_is_still_one_frame) {
    Rs64PacingFrame again = {0};

    begin();
    steady(120, 4, 2);
    again.id = id;
    again.shown_ns = shown + period_of(120);
    rs64_pacing_frame(&pacing, &again, period_of(120));
    show(period_of(120) * 4, period_of(120), 0);
    check(pacing.total.frames == 2 && pacing.total.rates[0].holds[4] == 2, "a repeated id changes nothing");
}

TEST(a_frame_never_shown_is_counted_and_the_one_before_holds_longer) {
    Rs64PacingFrame lost = {0};

    begin();
    steady(120, 4, 2);
    lost.id = ++id;
    rs64_pacing_frame(&pacing, &lost, period_of(120));
    show(period_of(120) * 8, period_of(120), 0);
    check(pacing.total.unseen == 1, "one frame was never shown");
    check(pacing.total.rates[0].holds[8] == 1, "the frame before it stayed for 8");
}

TEST(a_break_is_not_a_hold) {
    Rs64PacingFrame f = {0};

    begin();
    steady(120, 4, 16);
    f.id = ++id;
    shown += 30 * SECOND;
    f.shown_ns = shown;
    f.after_break = 1;
    closed += rs64_pacing_frame(&pacing, &f, period_of(120));
    check(closed == 0, "a pause does not end a second");
    steady(120, 4, 15);
    check(pacing.total.breaks == 1 && pacing.total.frames == 30, "the pause is counted as a break");
    check(pacing.total.rates[0].holds[4] == 30, "and no hold comes from it");
    check(pacing.total.worst_ns == period_of(120) * 4, "nor the worst interval");
    check(closed == 1, "the second goes on after the pause");
}

TEST(seconds_close_by_the_display_and_the_last_minute_slides) {
    Rs64PacingStats minute;

    begin();
    steady(60, 2, 31);
    check(closed == 1, "30 frames of 1/30 s make a second");
    check(pacing.seconds[0].frames == 30 && pacing.now.frames == 0, "the second is kept and a new one starts");
    steady(60, 2, 30 * 9);
    check(closed == 10, "ten seconds");
    steady(60, 1, 60 * 60);
    check(closed == 70, "seventy seconds");
    minute = rs64_pacing_last_minute(&pacing);
    check(minute.frames == 3600 && minute.rates[0].holds[1] == 3600, "the last minute has only the faster frames");
    check(pacing.total.frames == 3900, "the total keeps everything");
}

TEST(the_delay_is_from_the_games_swap_to_the_screen) {
    begin();
    steady(120, 4, 11);
    check(pacing.total.delays == 11 && pacing.total.delay_ns == 11 * 5000000LL, "5 ms for each of 11 frames");
    check(pacing.total.worst_delay_ns == 5000000, "the worst is kept too");
}

TEST(the_line_reads_as_documented) {
    char line[512];
    int i;

    begin();
    steady(120, 4, 1);
    for (i = 0; i < 10; i++) {
        show(period_of(120) * 4, period_of(120), 0);
        show(period_of(120) * 3, period_of(120), 0);
        show(period_of(120) * 5, period_of(120), 1);
    }
    rs64_pacing_format(&pacing.total, "pacing", period_of(120), period_of(60), line, sizeof(line));
    check(strcmp(line, "pacing: 30 frames, panel 120.0 Hz, callbacks 60.0 Hz, refreshes per frame 3:10 4:10 5:10, even 33.3%, hold changes 29, "
                       "worst 41.7 ms, late 10, delay 5.0 ms worst 5.0 ms (display times)\n") == 0,
          line);
    pacing.total.times[RS64_TIMES_SWAP] = pacing.total.times[RS64_TIMES_DISPLAY];
    pacing.total.times[RS64_TIMES_DISPLAY] = 0;
    pacing.total.unseen = 2;
    pacing.total.breaks = 1;
    pacing.total.rates[0].holds[16] = 3;
    rs64_pacing_format(&pacing.total, "pacing", 0, 0, line, sizeof(line));
    check(strstr(line, "panel unknown, callbacks unknown, counted as 60 Hz,") != NULL, line);
    check(strstr(line, " 16+:3,") != NULL, line);
    check(strstr(line, "never shown 2, breaks 1 (swap times)\n") != NULL, line);
}

TEST(an_empty_second_prints_safely) {
    Rs64PacingStats none;
    char line[512];
    char tiny[8];

    memset(&none, 0, sizeof(none));
    check(rs64_pacing_even_permille(&none) == 0 && rs64_pacing_usual(&none.rates[0]) == 0, "no frames, no share");
    rs64_pacing_format(&none, "pacing", 0, 0, line, sizeof(line));
    check(strstr(line, "0 frames") != NULL, line);
    rs64_pacing_format(&none, "pacing", 0, 0, tiny, sizeof(tiny));
    check(strlen(tiny) == sizeof(tiny) - 1, "a short buffer is not overrun");
}

TEST(a_rate_change_does_not_make_even_motion_uneven) {
    char line[512];

    begin();
    steady(60, 2, 901);
    steady(120, 4, 900);
    check(pacing.total.frames == 1800 && pacing.total.rate_changes == 1, "one change of rate in 1800 frames");
    check(rs64_pacing_even_permille(&pacing.total) == 1000, "every frame stayed up as long as its neighbours");
    check(pacing.total.hold_changes == 0, "a new rate is not a change of hold");
    rs64_pacing_format(&pacing.total, "pacing", period_of(120), period_of(120), line, sizeof(line));
    check(strstr(line, "refreshes per frame at 60 Hz 2:900 at 120 Hz 4:900, even 100.0%, hold changes 0, worst 33.3 ms") != NULL, line);
    check(strstr(line, ", rate changes 1 (display times)\n") != NULL, line);
}

TEST(judder_at_one_of_two_rates_still_shows) {
    int i;

    begin();
    steady(60, 2, 101);
    for (i = 0; i < 50; i++) {
        show(period_of(120) * 3, period_of(120), 0);
        show(period_of(120) * 5, period_of(120), 0);
    }
    check(rs64_pacing_even_permille(&pacing.total) == 750, "100 even frames and half of the other 100");
}

TEST(the_minute_keeps_the_rate_changes_of_its_seconds) {
    Rs64PacingStats minute;
    int i;

    begin();
    for (i = 0; i < 3; i++) {
        steady(60, 2, 60);
        steady(120, 4, 60);
    }
    minute = rs64_pacing_last_minute(&pacing);
    check(minute.rate_changes == 5, "five changes between three stretches at each rate");
    check(rs64_pacing_even_permille(&minute) == 1000, "and still even");
}

TEST(a_measured_rate_that_wobbles_is_one_rate) {
    int i;

    begin();
    for (i = 0; i < 100; i++) {
        show(33333333, period_of(i % 2 ? 119.4 : 120.5), 0);
    }
    check(pacing.total.rate_changes == 0 && pacing.total.rates[0].holds[4] == 99, "119.4 and 120.5 Hz are the same panel");
}

TEST(more_rates_than_places_are_still_counted) {
    static const double hz[] = {30, 48, 60, 72, 90, 120, 144, 165};
    unsigned frames = 0;
    size_t i;

    begin();
    for (i = 0; i < sizeof(hz) / sizeof(hz[0]); i++) {
        steady(hz[i], 2, 10);
    }
    for (i = 0; i < RS64_PACING_RATES; i++) {
        frames += pacing.total.rates[i].frames;
    }
    check(frames == 79 && pacing.total.frames == 79, "no frame is lost");
}

TEST(a_repeating_pattern_shows_in_the_hold_changes) {
    int i;

    begin();
    steady(120, 4, 1);
    for (i = 0; i < 100; i++) {
        show(period_of(120) * (i < 50 ? 3 : 5), period_of(120), 0);
    }
    check(pacing.total.hold_changes == 1, "50 of one hold then 50 of the other change once");
    begin();
    steady(120, 4, 1);
    for (i = 0; i < 100; i++) {
        show(period_of(120) * (i % 2 ? 3 : 5), period_of(120), 0);
    }
    check(pacing.total.hold_changes == 99, "taking turns changes every frame");
}

TEST(a_break_on_a_frame_never_shown_is_kept_for_the_next) {
    Rs64PacingFrame lost = {0};

    begin();
    steady(120, 4, 5);
    lost.id = ++id;
    lost.after_break = 1;
    rs64_pacing_frame(&pacing, &lost, period_of(120));
    show(20 * SECOND, period_of(120), 0);
    steady(120, 4, 5);
    check(pacing.total.worst_ns == period_of(120) * 4, "the pause is not the worst interval");
    check(pacing.total.breaks == 1 && pacing.total.unseen == 1, "one break and one frame never shown");
}

TEST(a_hold_between_two_kinds_of_time_is_not_counted) {
    char line[512];

    begin();
    steady(120, 4, 5);
    kind = RS64_TIMES_SWAP;
    show(period_of(120), period_of(120), 0);
    kind = RS64_TIMES_DISPLAY;
    show(period_of(120) * 7, period_of(120), 0);
    steady(120, 4, 5);
    check(pacing.total.rates[0].holds[4] == 9 && pacing.total.frames == 9, "only like times are compared");
    rs64_pacing_format(&pacing.total, "pacing", period_of(120), 0, line, sizeof(line));
    check(strstr(line, "breaks 2 (11 display times, 1 swap times)\n") != NULL, line);
}
