#include <pthread.h>
#include <time.h>

#include "host_clock.h"
#include "os_internal.h"
#include <PR/os_ai.h>
#include <PR/rcp.h>

typedef struct {
    const u8 *bytes;
    u32 size;
} AiBuffer;

static pthread_mutex_t ai_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ai_changed = PTHREAD_COND_INITIALIZER;
static int started;
static u32 rate;
static AiBuffer queued[2];
static int count;
static int idle = 1;
static struct timespec play_start;
static struct timespec play_end;
static void (*ai_sink)(const u8 *bytes, u32 size, u32 rate);

static double seconds(const struct timespec *t) {
    return (double)t->tv_sec + (double)t->tv_nsec / 1e9;
}

static void add_seconds(struct timespec *t, double s) {
    long long ns = (long long)(s * 1e9);
    t->tv_sec += (time_t)(ns / 1000000000LL);
    t->tv_nsec += (long)(ns % 1000000000LL);
    if (t->tv_nsec >= 1000000000L) {
        t->tv_nsec -= 1000000000L;
        t->tv_sec++;
    }
}

static void real_now(struct timespec *t) {
    long long ns = rs64_host_now_ns();
    t->tv_sec = (time_t)(ns / 1000000000LL);
    t->tv_nsec = (long)(ns % 1000000000LL);
}

static void real_sleep_until(const struct timespec *t) {
    rs64_host_sleep_until_ns((long long)t->tv_sec * 1000000000LL + t->tv_nsec);
}

static void (*ai_now)(struct timespec *t) = real_now;
static void (*ai_sleep_until)(const struct timespec *t) = real_sleep_until;

void rs64_ai_set_clock(void (*now)(struct timespec *t), void (*sleep_until)(const struct timespec *t)) {
    pthread_mutex_lock(&ai_lock);
    ai_now = now != NULL ? now : real_now;
    ai_sleep_until = sleep_until != NULL ? sleep_until : real_sleep_until;
    pthread_mutex_unlock(&ai_lock);
}

static void *ai_main(void *unused) {
    for (;;) {
        AiBuffer b;
        u32 r;
        void (*sink)(const u8 *, u32, u32);
        void (*sleep_until)(const struct timespec *);
        struct timespec now;
        struct timespec end;

        pthread_mutex_lock(&ai_lock);
        while (count == 0) {
            pthread_cond_wait(&ai_changed, &ai_lock);
        }
        b = queued[0];
        r = rate != 0 ? rate : 1;
        sink = ai_sink;
        sleep_until = ai_sleep_until;
        ai_now(&now);
        play_start = idle ? now : play_end;
        idle = 0;
        play_end = play_start;
        add_seconds(&play_end, (double)(b.size / 4) / (double)r);
        end = play_end;
        pthread_mutex_unlock(&ai_lock);

        if (sink != NULL) {
            sink(b.bytes, b.size, r);
        }
        rs64_os_post_event(OS_EVENT_AI);
        sleep_until(&end);

        pthread_mutex_lock(&ai_lock);
        queued[0] = queued[1];
        count--;
        idle = count == 0;
        pthread_mutex_unlock(&ai_lock);
    }
    return NULL;
}

void rs64_ai_set_sink(void (*sink)(const u8 *bytes, u32 size, u32 rate)) {
    pthread_mutex_lock(&ai_lock);
    ai_sink = sink;
    pthread_mutex_unlock(&ai_lock);
}

s32 osAiSetFrequency(u32 frequency) {
    pthread_mutex_lock(&ai_lock);
    rate = frequency;
    if (!started) {
        pthread_t t;
        started = 1;
        pthread_create(&t, NULL, ai_main, NULL);
        pthread_detach(t);
    }
    pthread_mutex_unlock(&ai_lock);
    return (s32)frequency;
}

s32 osAiSetNextBuffer(void *buf, u32 size) {
    pthread_mutex_lock(&ai_lock);
    if (count == 2) {
        pthread_mutex_unlock(&ai_lock);
        return -1;
    }
    queued[count].bytes = buf;
    queued[count].size = size;
    count++;
    pthread_cond_signal(&ai_changed);
    pthread_mutex_unlock(&ai_lock);
    return 0;
}

u32 osAiGetLength(void) {
    struct timespec now;
    double left;
    u32 bytes;
    pthread_mutex_lock(&ai_lock);
    if (count == 0 || rate == 0) {
        pthread_mutex_unlock(&ai_lock);
        return 0;
    }
    ai_now(&now);
    left = seconds(&play_end) - (seconds(&now) > seconds(&play_start) ? seconds(&now) : seconds(&play_start));
    bytes = left > 0 ? (u32)(left * rate) * 4 : 0;
    if (bytes > queued[0].size) {
        bytes = queued[0].size;
    }
    pthread_mutex_unlock(&ai_lock);
    return bytes;
}

u32 osAiGetStatus(void) {
    u32 status = 0;
    pthread_mutex_lock(&ai_lock);
    if (count == 2) {
        status |= AI_STATUS_FIFO_FULL;
    }
    if (count > 0) {
        status |= AI_STATUS_DMA_BUSY;
    }
    pthread_mutex_unlock(&ai_lock);
    return status;
}
