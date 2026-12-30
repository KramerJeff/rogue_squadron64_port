#include "PR/ultratypes.h"
#include <PR/os_time.h>
#include <PR/os_vi.h>
#include <pthread.h>
#include <time.h>

#include "../src/os/host_clock.h"
#include "../src/os/os_internal.h"

#include "rs64_test.h"

#define MS 1000000LL

static long long raw_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

TEST(normal_speed_is_the_monotonic_clock) {
    long long before = raw_ns();
    long long now = rs64_host_now_ns();
    CHECK(now >= before);
    CHECK(now <= raw_ns());
}

TEST(bad_speeds_are_refused) {
    CHECK(!rs64_host_clock_set_speed(""));
    CHECK(!rs64_host_clock_set_speed("0"));
    CHECK(!rs64_host_clock_set_speed("-2"));
    CHECK(!rs64_host_clock_set_speed("17"));
    CHECK(!rs64_host_clock_set_speed("8x"));
    CHECK(rs64_host_clock_speed() == 1);
}

TEST(speed_1_changes_nothing) {
    long long before = raw_ns();
    CHECK(rs64_host_clock_set_speed("1"));
    CHECK(rs64_host_now_ns() >= before);
    CHECK(rs64_host_now_ns() <= raw_ns());
}

TEST(fast_clock_multiplies_elapsed_time) {
    long long raw_before;
    long long fast_before;
    long long fast_after;
    long long raw_after;
    long long at = rs64_host_now_ns();
    CHECK(rs64_host_clock_set_speed("8"));
    CHECK(rs64_host_clock_speed() == 8);
    CHECK(rs64_host_now_ns() >= at);
    raw_before = raw_ns();
    fast_before = rs64_host_now_ns();
    rs64_host_sleep_until_ns(fast_before + 400 * MS);
    fast_after = rs64_host_now_ns();
    raw_after = raw_ns();
    CHECK(fast_after - fast_before >= 400 * MS);
    CHECK(fast_after - fast_before <= (raw_after - raw_before) * 8);
    CHECK(raw_after - raw_before >= 50 * MS);
}

TEST(sleep_into_the_past_returns) {
    rs64_host_sleep_until_ns(rs64_host_now_ns() - 1000 * MS);
    CHECK(1);
}

TEST(game_time_follows_the_fast_clock) {
    long long raw = raw_ns();
    long long ns = rs64_clock_now_ns();
    OSTime t = osGetTime();
    rs64_host_sleep_until_ns(rs64_host_now_ns() + 400 * MS);
    CHECK(rs64_clock_now_ns() - ns >= 400 * MS);
    CHECK(osGetTime() - t >= (OSTime)(400 * MS * 3 / 64) - 1);
    CHECK(rs64_clock_now_ns() - ns <= (raw_ns() - raw) * 8);
}

TEST(the_clock_slows_without_a_jump) {
    long long before = rs64_host_now_ns();
    long long raw;
    long long start;

    rs64_host_clock_slow(4);
    start = rs64_host_now_ns();
    CHECK(start >= before && start - before < 200 * MS);
    raw = raw_ns();
    rs64_host_sleep_until_ns(start + 20 * MS);
    CHECK(rs64_host_now_ns() - start >= 20 * MS);
    CHECK(raw_ns() - raw >= 79 * MS);
    CHECK(rs64_host_clock_speed() == 1);
    CHECK(rs64_host_clock_set_speed("8"));
    CHECK(rs64_host_now_ns() >= start + 20 * MS);
}

static long long let_go_ns;

static void *let_go_later(void *unused) {
    struct timespec t = {0, 60 * MS};

    (void)unused;
    nanosleep(&t, NULL);
    let_go_ns = raw_ns();
    rs64_host_clock_hold(0);
    return NULL;
}

TEST(a_held_clock_stands_still_and_sleepers_wait) {
    pthread_t thread;
    long long at;
    int speed = rs64_host_clock_speed();

    rs64_host_clock_hold(1);
    at = rs64_host_now_ns();
    CHECK(pthread_create(&thread, NULL, let_go_later, NULL) == 0);
    rs64_host_sleep_until_ns(at + 8 * MS);
    pthread_join(thread, NULL);
    CHECK(raw_ns() >= let_go_ns);
    CHECK(rs64_host_now_ns() >= at + 8 * MS);
    CHECK(rs64_host_now_ns() - at <= (raw_ns() - let_go_ns + 5 * MS) * speed);
    CHECK(rs64_host_clock_speed() == speed);
}

static long long retraces_ms(int count) {
    unsigned long ticks = rs64_vi_ticks();
    long long start = rs64_host_now_ns();
    while (rs64_vi_ticks() - ticks < (unsigned long)count) {
        rs64_host_sleep_until_ns(rs64_host_now_ns() + 8 * MS);
    }
    return (rs64_host_now_ns() - start) / MS;
}

TEST(retraces_follow_the_fast_clock) {
    long long best = 0;
    int i;
    osCreateViManager(OS_PRIORITY_VIMGR);
    for (i = 0; i < 5; i++) {
        long long ms = retraces_ms(60);
        if (i == 0 || ms < best) {
            best = ms;
        }
    }
    checkf(best < 4000, "60 retraces took %lld ms of fast time, want about 1000", best);
}
