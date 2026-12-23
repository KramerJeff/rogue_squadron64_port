#include "PR/ultratypes.h"
#include <PR/os_ai.h>
#include <PR/os_message.h>
#include <PR/rcp.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/os/os_internal.h"
#include "fixtures.h"

#define NS_PER_S 1000000000LL
#define NS_PER_MS 1000000LL
#define HANG_S 60

static OSMesgQueue queue;
static OSMesg queue_buf[64];
static u8 buffers[4][0x300];
static u8 heard[0x300];
static u32 heard_size;
static u32 heard_rate;
static int heard_count;

static pthread_mutex_t fake_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t fake_changed = PTHREAD_COND_INITIALIZER;
static long long fake_ns = 1000 * NS_PER_S;
static long long deadlines[256];
static int sleeps;
static int released;

static void sleep_us(long us) {
    struct timespec t;
    t.tv_sec = us / 1000000;
    t.tv_nsec = (us % 1000000) * 1000L;
    nanosleep(&t, NULL);
}

static void fake_now(struct timespec *t) {
    pthread_mutex_lock(&fake_lock);
    t->tv_sec = (time_t)(fake_ns / NS_PER_S);
    t->tv_nsec = (long)(fake_ns % NS_PER_S);
    pthread_mutex_unlock(&fake_lock);
}

static void fake_sleep_until(const struct timespec *t) {
    int mine;
    pthread_mutex_lock(&fake_lock);
    deadlines[sleeps] = (long long)t->tv_sec * NS_PER_S + t->tv_nsec;
    mine = ++sleeps;
    pthread_cond_broadcast(&fake_changed);
    while (released < mine) {
        pthread_cond_wait(&fake_changed, &fake_lock);
    }
    pthread_mutex_unlock(&fake_lock);
}

static int sleeps_so_far(void) {
    int n;
    pthread_mutex_lock(&fake_lock);
    n = sleeps;
    pthread_mutex_unlock(&fake_lock);
    return n;
}

static long long real_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * NS_PER_S + t.tv_nsec;
}

static long long wait_for_sleep(int n) {
    long long d;
    pthread_mutex_lock(&fake_lock);
    while (sleeps < n) {
        pthread_cond_wait(&fake_changed, &fake_lock);
    }
    d = deadlines[n - 1];
    pthread_mutex_unlock(&fake_lock);
    return d;
}

static void set_fake_now(long long ns) {
    pthread_mutex_lock(&fake_lock);
    fake_ns = ns;
    pthread_mutex_unlock(&fake_lock);
}

static void wake_sleeper_at(long long ns) {
    pthread_mutex_lock(&fake_lock);
    fake_ns = ns;
    released++;
    pthread_cond_broadcast(&fake_changed);
    pthread_mutex_unlock(&fake_lock);
}

static void use_fake_clock(void) {
    rs64_ai_set_clock(fake_now, fake_sleep_until);
}

static void wait_until_ai_idle(void) {
    while (osAiGetStatus() & AI_STATUS_DMA_BUSY) {
        sleep_us(100);
    }
}

static long long buffer_ns(int buffers_played, u32 bytes, u32 frequency) {
    return (long long)((double)buffers_played * (bytes / 4) * NS_PER_S / frequency + 0.5);
}

static void listen(const u8 *bytes, u32 size, u32 rate) {
    memcpy(heard, bytes, size < sizeof(heard) ? size : sizeof(heard));
    heard_size = size;
    heard_rate = rate;
    heard_count++;
}

static void events_on(void) {
    osCreateMesgQueue(&queue, queue_buf, 64);
    osSetEventMesg(OS_EVENT_AI, &queue, (OSMesg)1);
}

static void case_deadlines_chain_despite_late_wakeups(void) {
    OSMesg m;
    long long start = fake_ns;
    int k;
    use_fake_clock();
    events_on();
    osAiSetFrequency(22050);
    osAiSetNextBuffer(buffers[0], 0x300);
    osAiSetNextBuffer(buffers[1], 0x300);
    for (k = 1; k <= 100; k++) {
        long long d;
        long long expect = start + buffer_ns(k, 0x300, 22050);
        osRecvMesg(&queue, &m, OS_MESG_BLOCK);
        if (k >= 2) {
            osAiSetNextBuffer(buffers[k & 3], 0x300);
        }
        d = wait_for_sleep(k);
        if (d < expect - 1000 || d > expect + 1000) {
            fprintf(stderr, "buffer %d ends %lld ns from start, expected %lld\n", k, d - start, expect - start);
            fail("deadlines chain");
        }
        wake_sleeper_at(d + 5 * NS_PER_MS);
    }
    exit(0);
}

static void case_underrun_restarts_from_now(void) {
    OSMesg m;
    long long first_end;
    long long later;
    long long d;
    use_fake_clock();
    events_on();
    osAiSetFrequency(22050);
    osAiSetNextBuffer(buffers[0], 0x300);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    first_end = wait_for_sleep(1);
    wake_sleeper_at(first_end + 5 * NS_PER_MS);
    wait_until_ai_idle();
    later = first_end + 20 * NS_PER_MS;
    set_fake_now(later);
    osAiSetNextBuffer(buffers[1], 0x300);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    d = wait_for_sleep(2);
    if (d < later + buffer_ns(1, 0x300, 22050) - 1000 || d > later + buffer_ns(1, 0x300, 22050) + 1000) {
        fprintf(stderr, "buffer after underrun ends %lld ns after it was queued\n", d - later);
        fail("underrun restarts from now");
    }
    exit(0);
}

static void case_every_buffer_waits_for_its_end(void) {
    OSMesg m;
    int queued = 2;
    int k;
    use_fake_clock();
    events_on();
    released = 6;
    osAiSetFrequency(22050);
    osAiSetNextBuffer(buffers[0], 0x300);
    osAiSetNextBuffer(buffers[1], 0x300);
    for (k = 1; k <= 6; k++) {
        osRecvMesg(&queue, &m, OS_MESG_BLOCK);
        if (sleeps_so_far() < k - 1) {
            fprintf(stderr, "buffer %d started after %d waits\n", k, sleeps_so_far());
            fail("a buffer starts only after the wait for the end of the last one");
        }
        if (k >= 2 && queued < 6) {
            osAiSetNextBuffer(buffers[queued & 3], 0x300);
            queued++;
        }
    }
    wait_until_ai_idle();
    if (sleeps_so_far() != 6) {
        fprintf(stderr, "6 buffers, %d waits\n", sleeps_so_far());
        fail("one wait for each buffer");
    }
    exit(0);
}

static void case_real_clock_gives_the_end_time(void) {
    long long before;
    long long end;
    long long after;
    rs64_ai_set_clock(NULL, fake_sleep_until);
    osAiSetFrequency(22050);
    before = real_ns();
    osAiSetNextBuffer(buffers[0], 0x300);
    end = wait_for_sleep(1) - buffer_ns(1, 0x300, 22050);
    after = real_ns();
    if (end < before - 1000 || end > after + 1000) {
        fprintf(stderr, "the buffer starts at %lld ns, not between %lld and %lld\n", end, before, after);
        fail("the real clock gives the end time");
    }
    exit(0);
}

static void case_real_clock_never_finishes_early(void) {
    static u8 big[2][0x1800];
    OSMesg m;
    int queued = 2;
    int events = 0;
    double expect = 6 * (0x1800 / 4) * 1000.0 / 22050;
    double start;
    double took;
    events_on();
    osAiSetFrequency(22050);
    start = now_ms();
    osAiSetNextBuffer(big[0], sizeof(big[0]));
    osAiSetNextBuffer(big[1], sizeof(big[1]));
    while (events < 6) {
        osRecvMesg(&queue, &m, OS_MESG_BLOCK);
        events++;
        if (events >= 2 && queued < 6) {
            osAiSetNextBuffer(big[queued & 1], sizeof(big[0]));
            queued++;
        }
    }
    wait_until_ai_idle();
    took = now_ms() - start;
    if (took < expect - 1.0) {
        fprintf(stderr, "6 buffers took %.1f ms, expected at least %.1f\n", took, expect);
        fail("the real clock never finishes early");
    }
    exit(0);
}

static void case_event_when_buffer_starts(void) {
    OSMesg m;
    use_fake_clock();
    events_on();
    osAiSetFrequency(22050);
    osAiSetNextBuffer(buffers[0], 0x300);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    if (osAiGetLength() == 0) {
        fail("first buffer still playing at its event");
    }
    if (osAiSetNextBuffer(buffers[1], 0x300) != 0) {
        fail("second buffer accepted");
    }
    if ((osAiGetStatus() & AI_STATUS_FIFO_FULL) == 0) {
        fail("fifo full while one plays and one waits");
    }
    exit(0);
}

static void case_rejects_third_buffer(void) {
    use_fake_clock();
    osAiSetFrequency(22050);
    if (osAiSetNextBuffer(buffers[0], 0x300) != 0 || osAiSetNextBuffer(buffers[1], 0x300) != 0) {
        fail("two buffers accepted");
    }
    if ((osAiGetStatus() & AI_STATUS_FIFO_FULL) == 0) {
        fail("status full");
    }
    if (osAiSetNextBuffer(buffers[2], 0x300) != -1) {
        fail("third buffer rejected");
    }
    exit(0);
}

static void case_length_counts_down(void) {
    static u8 big[0x300 * 20];
    long long start = fake_ns;
    u32 a;
    u32 b;
    u32 expect_a = sizeof(big) - 20 * 22050 / 1000 * 4;
    u32 expect_b = sizeof(big) - 70 * 22050 / 1000 * 4;
    use_fake_clock();
    osAiSetFrequency(22050);
    osAiSetNextBuffer(big, sizeof(big));
    wait_for_sleep(1);
    set_fake_now(start + 20 * NS_PER_MS);
    a = osAiGetLength();
    set_fake_now(start + 70 * NS_PER_MS);
    b = osAiGetLength();
    if (a + 8 < expect_a || a > expect_a + 8 || b + 8 < expect_b || b > expect_b + 8) {
        fprintf(stderr, "lengths %u then %u, expected %u then %u\n", a, b, expect_a, expect_b);
        fail("length counts down");
    }
    exit(0);
}

static void case_sink_hears_each_buffer(void) {
    OSMesg m;
    int i;
    for (i = 0; i < 0x300; i++) {
        buffers[0][i] = (u8)i;
    }
    rs64_ai_set_sink(listen);
    events_on();
    osAiSetFrequency(32000);
    osAiSetNextBuffer(buffers[0], 0x300);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    if (heard_count != 1 || heard_size != 0x300 || heard_rate != 32000 || memcmp(heard, buffers[0], 0x300) != 0) {
        fail("sink hears the buffer");
    }
    exit(0);
}

static const FxCase cases[] = {
    {"deadlines_chain_despite_late_wakeups", case_deadlines_chain_despite_late_wakeups},
    {"underrun_restarts_from_now", case_underrun_restarts_from_now},
    {"every_buffer_waits_for_its_end", case_every_buffer_waits_for_its_end},
    {"real_clock_gives_the_end_time", case_real_clock_gives_the_end_time},
    {"real_clock_never_finishes_early", case_real_clock_never_finishes_early},
    {"event_when_buffer_starts", case_event_when_buffer_starts},
    {"rejects_third_buffer", case_rejects_third_buffer},
    {"length_counts_down", case_length_counts_down},
    {"sink_hears_each_buffer", case_sink_hears_each_buffer},
};

static void run_patiently(void (*entry)(void)) {
    alarm(HANG_S);
    rs64_os_run(entry);
}

int main(int argc, char **argv) {
    int failures = fx_run_cases(cases, sizeof(cases) / sizeof(cases[0]), argc, argv, run_patiently);
    return failures != 0;
}
