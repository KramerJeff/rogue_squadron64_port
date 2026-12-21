#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "../src/perf.h"

static int failures;
static long long fake_now;
static unsigned long clock_reads;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static long long fake_clock(void) {
    clock_reads++;
    return fake_now;
}

static void at(long long ns) {
    fake_now = ns;
}

static void test_starts_disabled_without_env(void) {
    check(!rs64_perf_enabled(), "perf is off when RS64_PERF is unset");
}

static void test_pairs_add_up(void) {
    const struct Rs64PerfFrame *f;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    at(1000);
    rs64_perf_begin(RS64_PERF_GAME);
    at(1500);
    rs64_perf_end(RS64_PERF_GAME);
    at(2000);
    rs64_perf_begin(RS64_PERF_GAME);
    at(2300);
    rs64_perf_end(RS64_PERF_GAME);
    at(3000);
    rs64_perf_begin(RS64_PERF_GL_SUBMIT);
    at(3100);
    rs64_perf_begin(RS64_PERF_TEXTURE);
    at(3140);
    rs64_perf_end(RS64_PERF_TEXTURE);
    at(3400);
    rs64_perf_end(RS64_PERF_GL_SUBMIT);
    at(5000);
    rs64_perf_end(RS64_PERF_SWAP);
    rs64_perf_frame_end();
    f = rs64_perf_last();
    check(f->stage_ns[RS64_PERF_GAME] == 800, "two GAME pairs add to 800 ns");
    check(f->stage_ns[RS64_PERF_GL_SUBMIT] == 400, "GL_SUBMIT covers its nested stage");
    check(f->stage_ns[RS64_PERF_TEXTURE] == 40, "the nested TEXTURE pair counts on its own");
    check(f->stage_ns[RS64_PERF_SWAP] == 0, "an end without a begin adds nothing");
    check(f->stage_ns[RS64_PERF_AUDIO] == 0, "untouched stages stay at zero");
}

static void *pair_thread(void *p) {
    (void)p;
    rs64_perf_begin(RS64_PERF_INTERPRET);
    rs64_perf_end(RS64_PERF_INTERPRET);
    return NULL;
}

static void test_pairs_on_other_threads_add_up(void) {
    pthread_t t;
    const struct Rs64PerfFrame *f;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    at(10000);
    rs64_perf_begin(RS64_PERF_INTERPRET);
    pthread_create(&t, NULL, pair_thread, NULL);
    pthread_join(t, NULL);
    at(10250);
    rs64_perf_end(RS64_PERF_INTERPRET);
    rs64_perf_frame_end();
    f = rs64_perf_last();
    check(f->stage_ns[RS64_PERF_INTERPRET] == 250, "another thread's pair does not disturb this thread's start");
}

static void test_counters_reset_per_frame(void) {
    const struct Rs64PerfFrame *f;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_perf_count(RS64_PERF_DRAWS, 3);
    rs64_perf_count(RS64_PERF_DRAWS, 4);
    rs64_perf_count(RS64_PERF_GL_CALLS, 90);
    rs64_perf_count(RS64_PERF_BOTTOM_REBUILDS, 1);
    at(20000);
    rs64_perf_begin(RS64_PERF_AUDIO);
    at(20070);
    rs64_perf_end(RS64_PERF_AUDIO);
    rs64_perf_frame_end();
    f = rs64_perf_last();
    check(f->counter[RS64_PERF_DRAWS] == 7, "DRAWS adds up within a frame");
    check(f->counter[RS64_PERF_GL_CALLS] == 90, "GL_CALLS adds up within a frame");
    check(f->counter[RS64_PERF_BOTTOM_REBUILDS] == 1, "BOTTOM_REBUILDS counts");
    check(f->stage_ns[RS64_PERF_AUDIO] == 70, "AUDIO time is in the frame");
    rs64_perf_count(RS64_PERF_DRAWS, 1);
    rs64_perf_frame_end();
    f = rs64_perf_last();
    check(f->counter[RS64_PERF_DRAWS] == 1, "DRAWS starts again from zero");
    check(f->counter[RS64_PERF_GL_CALLS] == 0, "GL_CALLS resets");
    check(f->counter[RS64_PERF_BOTTOM_REBUILDS] == 0, "BOTTOM_REBUILDS resets");
    check(f->stage_ns[RS64_PERF_AUDIO] == 0, "stage time resets");
}

static void *count_thread(void *p) {
    int i;
    (void)p;
    for (i = 0; i < 100000; i++) {
        rs64_perf_count(RS64_PERF_VERTICES, 3);
    }
    return NULL;
}

static void test_counts_from_many_threads(void) {
    pthread_t t[4];
    int i;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    for (i = 0; i < 4; i++) {
        pthread_create(&t[i], NULL, count_thread, NULL);
    }
    for (i = 0; i < 4; i++) {
        pthread_join(t[i], NULL);
    }
    rs64_perf_frame_end();
    check(rs64_perf_last()->counter[RS64_PERF_VERTICES] == 1200000, "no count is lost across threads");
}

static void test_gpu_time(void) {
    const struct Rs64PerfFrame *f;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_perf_frame_end();
    check(!rs64_perf_last()->gpu_valid, "no GPU sample means no GPU time");
    rs64_perf_gpu(1200);
    rs64_perf_gpu(800);
    rs64_perf_frame_end();
    f = rs64_perf_last();
    check(f->gpu_valid && f->gpu_ns == 2000, "GPU samples add up within a frame");
}

static void test_disabled_costs_no_lock(void) {
    unsigned long locks;
    unsigned long reads;
    int i;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_perf_enable(0);
    locks = rs64_perf_lock_count();
    reads = clock_reads;
    for (i = 0; i < 1000; i++) {
        rs64_perf_begin(RS64_PERF_GAME);
        rs64_perf_count(RS64_PERF_DRAWS, 1);
        rs64_perf_gpu(5);
        at(30000 + i);
        rs64_perf_end(RS64_PERF_GAME);
        rs64_perf_frame_end();
    }
    check(rs64_perf_lock_count() == locks, "disabled perf takes no lock");
    check(clock_reads == reads, "disabled perf reads no clock");
    check(!rs64_perf_enabled(), "perf stays off");
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    check(rs64_perf_last()->counter[RS64_PERF_DRAWS] == 0, "counts made while disabled are dropped");
    check(rs64_perf_last()->stage_ns[RS64_PERF_GAME] == 0, "stage time made while disabled is dropped");
    check(!rs64_perf_last()->gpu_valid, "GPU time made while disabled is dropped");
    check(rs64_perf_lock_count() > locks, "enabled frame ends do take the lock");
}

#define FORMAT_HEAD                                                                                                    \
    "perf: frames=60 game=3.250 interpret=0.000 texture=0.000 gl_submit=0.000 audio=0.000 bottom=0.000 "              \
    "present_wait=0.000 swap=0.001 gpu=- draws=412.0 "

static void test_format(void) {
    struct Rs64PerfSum s;
    char line[1024];

    memset(&s, 0, sizeof(s));
    s.frames = 60;
    s.stage_ns[RS64_PERF_GAME] = 60LL * 3250000;
    s.stage_ns[RS64_PERF_SWAP] = 60LL * 500;
    s.counter[RS64_PERF_DRAWS] = 60 * 412;
    s.counter[RS64_PERF_THREAD_SWITCHES] = 90;
    rs64_perf_format(line, sizeof(line), "perf", &s);
    check(strncmp(line, FORMAT_HEAD, strlen(FORMAT_HEAD)) == 0, "stages print as ms per frame and counters per frame");
    check(strstr(line, " thread_switches=1.5 ") != NULL, "counters keep one decimal");
    check(strstr(line, " bottom_rebuilds=0.0\n") != NULL, "the line ends with the last counter");
    s.gpu_ns = 2LL * 1500000;
    s.gpu_samples = 2;
    rs64_perf_format(line, sizeof(line), "perf-summary", &s);
    check(strncmp(line, "perf-summary: frames=60 ", 24) == 0, "the tag starts the line");
    check(strstr(line, " gpu=1.500 ") != NULL, "GPU time is the average over its samples");
}

static void test_names(void) {
    check(strcmp(rs64_perf_stage_name(RS64_PERF_PRESENT_WAIT), "present_wait") == 0, "stage names");
    check(strcmp(rs64_perf_counter_name(RS64_PERF_TMEM_HASHES), "tmem_hashes") == 0, "counter names");
    check(RS64_PERF_STAGES == 8, "eight stages");
    check(RS64_PERF_COUNTERS == 9, "nine counters");
}

int main(void) {
    test_starts_disabled_without_env();
    rs64_perf_set_clock(fake_clock);
    test_pairs_add_up();
    test_pairs_on_other_threads_add_up();
    test_counters_reset_per_frame();
    test_counts_from_many_threads();
    test_gpu_time();
    test_disabled_costs_no_lock();
    test_format();
    test_names();
    rs64_perf_enable(0);
    if (failures != 0) {
        return 1;
    }
    printf("test_perf: ok\n");
    return 0;
}
