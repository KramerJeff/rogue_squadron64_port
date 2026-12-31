#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/fast_cores.h"

#include "rs64_test.h"

#define SECOND 1000000000LL
#define ALL 0xFFu
#define FAST 0xF8u

static const long thor[8] = {2016000, 2016000, 2016000, 2803200, 2803200, 2803200, 2803200, 3187200};
static int flying;
static int calls;
static int last_tid;
static unsigned last_cores;
static int refuse;
static long long now;

static int wanted(void) {
    return flying;
}

static int apply(int tid, unsigned cores) {
    calls++;
    last_tid = tid;
    last_cores = cores;
    if (refuse) {
        errno = EPERM;
        return -1;
    }
    return 0;
}

static void write_speeds(char *dir, size_t size, const long *khz, int n) {
    int i;

    snprintf(dir, size, "/tmp/rs64_fast_cores_XXXXXX");
    if (mkdtemp(dir) == NULL) {
        perror("mkdtemp");
        exit(1);
    }
    for (i = 0; i < n; i++) {
        char path[160];
        FILE *f;

        snprintf(path, sizeof(path), "%s/cpu%d", dir, i);
        mkdir(path, 0700);
        snprintf(path, sizeof(path), "%s/cpu%d/cpufreq", dir, i);
        mkdir(path, 0700);
        snprintf(path, sizeof(path), "%s/cpu%d/cpufreq/cpuinfo_max_freq", dir, i);
        f = fopen(path, "wb");
        fprintf(f, "%ld\n", khz[i]);
        fclose(f);
    }
}

static void frame(void) {
    now += SECOND / 60;
    rs64_fast_cores_frame(now);
}

static void start(void) {
    char dir[64];

    write_speeds(dir, sizeof(dir), thor, 8);
    flying = 0;
    refuse = 0;
    check(rs64_fast_cores_start(dir, wanted, apply) == 1, "the Thor has slow cores to stay off");
    calls = 0;
}

static void *in_thread(void *body) {
    rs64_fast_cores_join();
    if (body != NULL) {
        ((void (*)(void))body)();
    }
    return NULL;
}

static void run(void (*body)(void)) {
    pthread_t t;

    pthread_create(&t, NULL, in_thread, (void *)body);
    pthread_join(t, NULL);
}

TEST(nothing_happens_before_the_start) {
    calls = 0;
    flying = 1;
    rs64_fast_cores_join();
    frame();
    check(calls == 0, "the desktop never starts it, so it asks for nothing");
}

TEST(the_slow_group_is_left_out) {
    static const long same[4] = {3000000, 3000000, 3000000, 3000000};
    static const long close_ones[4] = {2600000, 2600000, 3000000, 3000000};
    static const long one_fast[4] = {1800000, 1800000, 1800000, 3000000};
    static const long unknown[4] = {1800000, 0, 3000000, 3000000};

    check(rs64_fast_cores_pick(thor, 8) == FAST, "the Thor's cores 3 to 7");
    check(rs64_fast_cores_pick(same, 4) == 0, "equal cores are left alone");
    check(rs64_fast_cores_pick(close_ones, 4) == 0, "so are cores that are nearly as fast");
    check(rs64_fast_cores_pick(one_fast, 4) == 0, "one fast core is too few for the game's threads");
    check(rs64_fast_cores_pick(unknown, 4) == 0, "a core with no speed means do nothing");
    check(rs64_fast_cores_pick(thor, 0) == 0, "no cores, nothing to pick");
}

TEST(a_device_with_equal_cores_does_not_start) {
    static const long same[4] = {3000000, 3000000, 3000000, 3000000};
    char dir[64];

    write_speeds(dir, sizeof(dir), same, 4);
    check(rs64_fast_cores_start(dir, wanted, apply) == 0, "nothing to choose");
    check(rs64_fast_cores_start("/tmp/rs64_no_such_dir", wanted, apply) == 0, "speeds that cannot be read");
}

static void flies_and_lands(void) {
    frame();
    check(calls == 0, "the menus keep Android's own choice");
    flying = 1;
    frame();
    check(calls == 1 && last_tid == gettid() && last_cores == FAST, "flying asks for the fast cores");
    frame();
    check(calls == 1, "once, not each frame");
    flying = 0;
    frame();
    check(calls == 2 && last_cores == ALL, "landing gives all of them back");
    frame();
    check(calls == 2, "once");
}

TEST(only_flying_uses_the_fast_cores) {
    start();
    run(flies_and_lands);
}

static void asks_again(void) {
    int i;

    flying = 1;
    frame();
    for (i = 0; i < 180; i++) {
        frame();
    }
    check(calls >= 3 && calls <= 5, "about once a second, as Android forgets it when the app goes away and returns");
    check(last_cores == FAST, "for the fast cores");
}

TEST(the_choice_is_asked_for_again_each_second) {
    start();
    run(asks_again);
}

TEST(a_thread_that_joins_in_flight_is_moved_at_once) {
    start();
    flying = 1;
    frame();
    run(NULL);
    check(calls == 1 && last_cores == FAST, "it does not wait for the next second");
}

TEST(a_thread_that_ended_is_forgotten) {
    start();
    run(NULL);
    flying = 1;
    frame();
    check(calls == 0, "its number may belong to another thread by now");
}

static void refused(void) {
    refuse = 1;
    flying = 1;
    frame();
    frame();
    flying = 0;
    frame();
    check(calls == 2, "a refusal changes nothing in the game");
}

TEST(a_refusal_is_survived) {
    start();
    run(refused);
}
