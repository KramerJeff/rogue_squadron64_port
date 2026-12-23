#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>

#include "../src/debug/pacing_log.h"
#include "../src/present_events.h"

#include "rs64_test.h"

#define PERIOD 8333333LL

void (*rs64_present_show_hook)(int event);

static long long clock_ns;
static long long paused_ns;
static long long panel_ns;
static int retrace;
static int reading;
static int has_display_times;
static unsigned long long next_id;
static long long screen[4096];
static char last[1024];
static char minute[1024];
static int lines;
static int queries;

static long long now(void) {
    return clock_ns;
}

static long long paused(void) {
    return paused_ns;
}

static void periods(long long *panel, long long *callbacks) {
    *panel = panel_ns;
    *callbacks = PERIOD;
}

static int on_retrace(void) {
    return retrace;
}

static int frame_id(Rs64PacingId *id) {
    id->frame = next_id;
    id->surface = &screen;
    return has_display_times;
}

static int display_time(const Rs64PacingId *id, long long *ns) {
    queries++;
    *ns = screen[id->frame];
    return *ns == 0 ? 0 : *ns < 0 ? -1 : 1;
}

static void write_line(const char *line) {
    if (strstr(line, " s: ") != NULL) {
        snprintf(minute, sizeof(minute), "%s", line);
    } else {
        snprintf(last, sizeof(last), "%s", line);
    }
    lines++;
}

static const Rs64PacingSource source = {now, paused, periods, on_retrace, frame_id, display_time, write_line};

static void begin(int display_times) {
    memset(screen, 0, sizeof(screen));
    clock_ns = 1000000000000LL;
    paused_ns = 0;
    panel_ns = PERIOD;
    retrace = reading = 1;
    has_display_times = display_times;
    next_id = 1;
    last[0] = minute[0] = '\0';
    lines = queries = 0;
    rs64_pacing_log_start(&source);
    check(rs64_present_show_hook == rs64_pacing_log_event, "the log listens to the present thread");
}

static unsigned long long frame(long long swap_took) {
    unsigned long long id = next_id;

    rs64_pacing_log_event(RS64_SHOW_ASKED);
    rs64_pacing_log_event(RS64_SHOW_SWAP);
    clock_ns += swap_took;
    next_id++;
    rs64_pacing_log_event(RS64_SHOW_SWAPPED);
    if (reading) {
        rs64_pacing_log_drain();
    }
    return id;
}

static const char *total(void) {
    rs64_pacing_log_total();
    return last;
}

TEST(swap_times_stand_in_for_missing_display_times) {
    int i;

    begin(0);
    for (i = 0; i < 31; i++) {
        long long start = clock_ns;
        frame(2000000);
        clock_ns = start + 4 * PERIOD;
    }
    check(lines == 1, "one line for the second");
    check(strstr(last, "pacing: 30 frames, panel 120.0 Hz, callbacks 120.0 Hz, refreshes per frame 4:30, even 100.0%") == last, last);
    check(strstr(last, "late 0, delay 2.0 ms worst 2.0 ms (swap times)") != NULL, last);
}

TEST(display_times_arrive_later_and_are_used) {
    int i;

    begin(1);
    for (i = 0; i < 36; i++) {
        long long start = clock_ns;
        unsigned long long id = frame(i % 2 ? 1000000 : 7000000);
        if (id > 3) {
            screen[id - 3] = 1000000000000LL + (long long)(id - 3) * 4 * PERIOD + PERIOD;
        }
        clock_ns = start + 4 * PERIOD;
        if (id == 3) {
            check(lines == 0, "nothing is known yet");
        }
    }
    check(strstr(last, "refreshes per frame 4:30, even 100.0%") != NULL, last);
    check(strstr(last, "(display times)") != NULL, last);
}

TEST(a_frame_the_screen_never_showed_is_reported) {
    begin(1);
    screen[1] = clock_ns + PERIOD;
    screen[2] = -1;
    screen[3] = clock_ns + 9 * PERIOD;
    frame(0);
    frame(0);
    frame(0);
    frame(0);
    check(strstr(total(), "1 frames, ") != NULL, last);
    check(strstr(last, "refreshes per frame 8:1,") != NULL, last);
    check(strstr(last, "never shown 1") != NULL, last);
}

TEST(a_time_that_never_comes_does_not_stop_the_log) {
    int i;

    begin(1);
    for (i = 0; i < 100; i++) {
        screen[next_id] = i == 10 ? 0 : clock_ns + PERIOD;
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(strstr(total(), "never shown 1") != NULL, last);
    check(strstr(last, "98 frames, ") != NULL, last);
    check(strstr(last, "4:97 8:1,") != NULL, last);
}

TEST(a_swap_off_the_retrace_is_late) {
    int i;

    begin(0);
    for (i = 0; i < 10; i++) {
        retrace = i % 5 != 0;
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(strstr(total(), "late 2,") != NULL, last);
}

TEST(pauses_and_a_lost_surface_are_breaks) {
    begin(0);
    frame(0);
    clock_ns += 4 * PERIOD;
    frame(0);
    clock_ns += 500 * PERIOD;
    paused_ns += 490 * PERIOD;
    frame(0);
    clock_ns += 4 * PERIOD;
    frame(0);
    rs64_pacing_log_event(RS64_SHOW_ASKED);
    rs64_pacing_log_event(RS64_SHOW_LOST);
    clock_ns += 900 * PERIOD;
    frame(0);
    clock_ns += 4 * PERIOD;
    frame(0);
    check(strstr(total(), "refreshes per frame 4:3,") != NULL, last);
    check(strstr(last, "breaks 2") != NULL, last);
    check(strstr(last, "delay 0.0 ms worst 0.0 ms") != NULL, last);
}

TEST(frames_without_a_window_are_timed_when_drawn) {
    int i;

    begin(1);
    for (i = 0; i < 5; i++) {
        rs64_pacing_log_event(RS64_SHOW_ASKED);
        rs64_pacing_log_event(RS64_SHOW_NO_WINDOW);
        clock_ns += 2 * PERIOD;
    }
    check(strstr(total(), "refreshes per frame 2:4,") != NULL, last);
    check(strstr(last, "(draw times)") != NULL, last);
}

TEST(the_faster_of_the_two_rates_counts_the_refreshes) {
    begin(0);
    panel_ns = 2 * PERIOD;
    frame(0);
    clock_ns += 4 * PERIOD;
    frame(0);
    check(strstr(total(), "panel 60.0 Hz, callbacks 120.0 Hz, refreshes per frame 4:1,") != NULL, last);
}

TEST(a_minute_line_comes_every_ten_seconds) {
    int i;

    begin(0);
    for (i = 0; i < 30 * 10; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(minute[0] == '\0', "none before ten seconds");
    frame(0);
    check(strstr(minute, "pacing 10 s: 300 frames, ") == minute, minute);
}

TEST(swaps_nobody_asked_for_are_ignored) {
    begin(0);
    rs64_pacing_log_event(RS64_SHOW_SWAP);
    rs64_pacing_log_event(RS64_SHOW_SWAPPED);
    rs64_pacing_log_event(RS64_SHOW_NO_WINDOW);
    check(strstr(total(), "0 frames") != NULL, last);
}

TEST(a_minute_line_says_how_much_it_covers) {
    int i;

    begin(0);
    for (i = 0; i < 30 * 70 + 1; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(strstr(minute, "pacing 60 s: 1800 frames, ") == minute, minute);
}

TEST(the_present_side_only_stores) {
    int i;

    begin(1);
    reading = 0;
    for (i = 0; i < 40; i++) {
        screen[next_id] = clock_ns + PERIOD;
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(lines == 0 && queries == 0, "nothing is written or asked of the display");
    rs64_pacing_log_drain();
    check(lines == 1 && queries == 40, "the reader does both");
    check(strstr(last, "refreshes per frame 4:30, even 100.0%") != NULL, last);
}

static int entered;
static int let_go;

static void stuck_write(const char *line) {
    write_line(line);
    __atomic_store_n(&entered, 1, __ATOMIC_SEQ_CST);
    while (!__atomic_load_n(&let_go, __ATOMIC_SEQ_CST)) {
        sched_yield();
    }
}

static void *read_log(void *unused) {
    rs64_pacing_log_drain();
    return unused;
}

TEST(a_stuck_write_does_not_hold_up_the_present_side) {
    Rs64PacingSource stuck = source;
    pthread_t reader;
    int i;

    begin(0);
    stuck.write = stuck_write;
    rs64_pacing_log_start(&stuck);
    reading = 0;
    for (i = 0; i < 31; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    __atomic_store_n(&entered, 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&let_go, 0, __ATOMIC_SEQ_CST);
    pthread_create(&reader, NULL, read_log, NULL);
    while (!__atomic_load_n(&entered, __ATOMIC_SEQ_CST)) {
        sched_yield();
    }
    for (i = 0; i < 100; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(lines == 1, "100 more frames were stored while the first line was being written");
    __atomic_store_n(&let_go, 1, __ATOMIC_SEQ_CST);
    pthread_join(reader, NULL);
    rs64_pacing_log_drain();
    check(strstr(total(), "130 frames, ") != NULL && strstr(last, "4:130, even 100.0%") != NULL, last);
}

static void late_write(const char *line) {
    int i;

    write_line(line);
    for (i = 0; lines == 1 && i < 10; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
}

TEST(pictures_stored_after_a_loss_come_after_the_break) {
    Rs64PacingSource late = source;
    int i;

    begin(0);
    late.write = late_write;
    rs64_pacing_log_start(&late);
    reading = 0;
    for (i = 0; i < 3000; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    rs64_pacing_log_drain();
    check(strstr(total(), "even 100.0%") != NULL && strstr(last, "worst 33.3 ms") != NULL, last);
    check(strstr(last, "breaks 1 ") != NULL, last);
}

TEST(a_reader_far_behind_costs_a_break_and_nothing_else) {
    int i;

    begin(0);
    reading = 0;
    for (i = 0; i < 3000; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    rs64_pacing_log_drain();
    reading = 1;
    for (i = 0; i < 10; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    check(strstr(total(), "even 100.0%") != NULL, last);
    check(strstr(last, "breaks 1 ") != NULL, last);
}

TEST(a_loss_at_the_very_end_is_a_break) {
    int i;

    begin(0);
    reading = 0;
    for (i = 0; i < 3000; i++) {
        frame(0);
        clock_ns += 4 * PERIOD;
    }
    reading = 1;
    check(strstr(total(), "even 100.0%") != NULL, last);
    check(strstr(last, "breaks 1 ") != NULL, last);
    check(strstr(total(), "breaks 1 ") != NULL, "asking again does not count it twice");
}

static void *many_events(void *unused) {
    int i;

    for (i = 0; i < 400; i++) {
        rs64_pacing_log_event(RS64_SHOW_ASKED);
    }
    return unused;
}

TEST(two_threads_can_store_at_once) {
    pthread_t threads[2];
    int i;

    begin(0);
    pthread_create(&threads[0], NULL, many_events, NULL);
    pthread_create(&threads[1], NULL, many_events, NULL);
    pthread_join(threads[0], NULL);
    pthread_join(threads[1], NULL);
    check(rs64_pacing_log_drain() == 800, "every event of both threads is read once");
    for (i = 0; i < 3; i++) {
        check(rs64_pacing_log_drain() == 0, "and none twice");
    }
}
