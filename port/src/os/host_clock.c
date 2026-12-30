#include <errno.h>
#include <stdlib.h>
#include <time.h>

#include "host_clock.h"

#define SECOND_NS 1000000000LL
#define FASTEST 16
#define RATES 64
#define HELD_WAIT_NS 1000000LL

typedef struct {
    long long real_ns;
    long long game_ns;
    int speed;
    int slow;
    int held;
} Rate;

static Rate rates[RATES] = {{0, 0, 1, 1, 0}};
static int using;

static long long monotonic_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * SECOND_NS + t.tv_nsec;
}

static const Rate *rate(void) {
    return &rates[__atomic_load_n(&using, __ATOMIC_ACQUIRE)];
}

static void change_rate(int speed, int slow, int held) {
    int next = (using + 1) % RATES;

    rates[next].game_ns = rs64_host_now_ns();
    rates[next].real_ns = monotonic_ns();
    rates[next].speed = speed;
    rates[next].slow = slow;
    rates[next].held = held;
    __atomic_store_n(&using, next, __ATOMIC_RELEASE);
}

long long rs64_host_now_ns(void) {
    const Rate *r = rate();

    return r->held ? r->game_ns : r->game_ns + (monotonic_ns() - r->real_ns) * r->speed / r->slow;
}

static void sleep_until_real_ns(long long at) {
#ifdef _WIN32
    rs64_windows_sleep_until_ns(at);
#else
    struct timespec t;

    t.tv_sec = (time_t)(at / SECOND_NS);
    t.tv_nsec = (long)(at % SECOND_NS);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) == EINTR) {
    }
#endif
}

void rs64_host_sleep_until_ns(long long until) {
    while (rs64_host_now_ns() < until) {
        const Rate *r = rate();

        sleep_until_real_ns(r->held ? monotonic_ns() + HELD_WAIT_NS
                                    : r->real_ns + ((until - r->game_ns) * r->slow + r->speed - 1) / r->speed);
    }
}

int rs64_host_clock_set_speed(const char *text) {
    char *end;
    long n = strtol(text, &end, 10);
    if (end == text || *end != '\0' || n < 1 || n > FASTEST) {
        return 0;
    }
    change_rate((int)n, 1, 0);
    return 1;
}

int rs64_host_clock_speed(void) {
    return rate()->speed;
}

void rs64_host_clock_slow(int times) {
    change_rate(1, times, 0);
}

void rs64_host_clock_hold(int held) {
    const Rate *r = rate();

    change_rate(r->speed, r->slow, held);
}
