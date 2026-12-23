#include <pthread.h>

#include "host_clock.h"
#include "os_internal.h"
#include <PR/os_time.h>

u64 osClockRate = 46875000;

static pthread_mutex_t clock_lock = PTHREAD_MUTEX_INITIALIZER;
static long long start_ns;
static long long paused_total;
static long long paused_since;

static long long paused_ns_locked(long long now) {
    return paused_total + (paused_since != 0 ? now - paused_since : 0);
}

void rs64_clock_pause(void) {
    pthread_mutex_lock(&clock_lock);
    if (paused_since == 0) {
        paused_since = rs64_host_now_ns();
    }
    pthread_mutex_unlock(&clock_lock);
}

void rs64_clock_resume(void) {
    pthread_mutex_lock(&clock_lock);
    if (paused_since != 0) {
        paused_total += rs64_host_now_ns() - paused_since;
        paused_since = 0;
    }
    pthread_mutex_unlock(&clock_lock);
}

long long rs64_clock_paused_ns(void) {
    long long ns;
    pthread_mutex_lock(&clock_lock);
    ns = paused_ns_locked(rs64_host_now_ns());
    pthread_mutex_unlock(&clock_lock);
    return ns;
}

long long rs64_clock_now_ns(void) {
    long long now;
    pthread_mutex_lock(&clock_lock);
    now = rs64_host_now_ns();
    now -= paused_ns_locked(now);
    pthread_mutex_unlock(&clock_lock);
    return now;
}

OSTime osGetTime(void) {
    long long now;
    rs64_os_mark_progress();
    pthread_mutex_lock(&clock_lock);
    now = rs64_host_now_ns();
    now -= paused_ns_locked(now);
    if (start_ns == 0) {
        start_ns = now;
    }
    now -= start_ns;
    pthread_mutex_unlock(&clock_lock);
    return (OSTime)now * 3 / 64;
}

int osSetTimer(OSTimer *timer, OSTime countdown, OSTime interval, OSMesgQueue *mq, OSMesg msg) {
    rs64_unimplemented("osSetTimer");
    return -1;
}
