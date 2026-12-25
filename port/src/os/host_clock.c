#include <errno.h>
#include <stdlib.h>
#include <time.h>

#include "host_clock.h"

#define SECOND_NS 1000000000LL
#define FASTEST 16

static long long base_ns;
static int speed = 1;

static long long monotonic_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * SECOND_NS + t.tv_nsec;
}

long long rs64_host_now_ns(void) {
    return base_ns + (monotonic_ns() - base_ns) * speed;
}

void rs64_host_sleep_until_ns(long long until) {
    long long at = base_ns + (until - base_ns + speed - 1) / speed;
#ifdef _WIN32
    rs64_windows_sleep_until_ns(at);
#else
    struct timespec t;
    if (at <= 0) {
        return;
    }
    t.tv_sec = (time_t)(at / SECOND_NS);
    t.tv_nsec = (long)(at % SECOND_NS);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) == EINTR) {
    }
#endif
}

int rs64_host_clock_set_speed(const char *text) {
    char *end;
    long n = strtol(text, &end, 10);
    if (end == text || *end != '\0' || n < 1 || n > FASTEST) {
        return 0;
    }
    base_ns = monotonic_ns();
    speed = (int)n;
    return 1;
}

int rs64_host_clock_speed(void) {
    return speed;
}
