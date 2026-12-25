#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "perf.h"

#define WINDOW_FRAMES 60

int rs64_perf_on;
static int printing;
static int logging;
static unsigned session;

static const char *const stage_names[RS64_PERF_STAGES] = {
    "game", "interpret", "texture", "gl_submit", "audio", "bottom", "present_wait", "swap",
};

static const char *const counter_names[RS64_PERF_COUNTERS] = {
    "draws",       "vertices",        "tex_decodes",     "tex_uploads",     "tmem_hashes",
    "gl_calls",    "program_changes", "thread_switches", "tile_discards",
    "shader_links", "bottom_rebuilds",
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned long locks;
static __thread long long started[RS64_PERF_STAGES];
static __thread unsigned started_in[RS64_PERF_STAGES];
static int core_now[RS64_PERF_STAGES];
static long long stage_now[RS64_PERF_STAGES];
static unsigned long long counter_now[RS64_PERF_COUNTERS];
static long long gpu_now;
static unsigned long long gpu_samples_now;
static struct Rs64PerfFrame last;
static struct Rs64PerfSum window;
static struct Rs64PerfSum total;

static long long monotonic_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static long long (*now_ns)(void) = monotonic_ns;

static void take_lock(void) {
    pthread_mutex_lock(&lock);
    locks++;
}

static void print_summary(void) {
    char line[1024];

    take_lock();
    if (total.frames != 0) {
        rs64_perf_format(line, sizeof(line), "perf-summary", &total);
        fputs(line, stderr);
    }
    pthread_mutex_unlock(&lock);
}

static void follow(void) {
    int on = printing || logging;

    if (on && !rs64_perf_on) {
        __atomic_fetch_add(&session, 1, __ATOMIC_RELAXED);
    }
    rs64_perf_on = on;
}

__attribute__((constructor)) static void perf_from_env(void) {
    const char *v = getenv("RS64_PERF");
    if (v != NULL && v[0] == '1') {
        printing = 1;
        follow();
        atexit(print_summary);
    }
}

void rs64_perf_begin(enum Rs64PerfStage s) {
    if (!rs64_perf_on || (s == RS64_PERF_TEXTURE && !printing)) {
        return;
    }
    started_in[s] = __atomic_load_n(&session, __ATOMIC_RELAXED);
    started[s] = now_ns();
}

void rs64_perf_end(enum Rs64PerfStage s) {
    long long begun;

    if (!rs64_perf_on) {
        return;
    }
    begun = started[s];
    if (begun == 0) {
        return;
    }
    started[s] = 0;
    if (started_in[s] != __atomic_load_n(&session, __ATOMIC_RELAXED)) {
        return;
    }
    __atomic_fetch_add(&stage_now[s], now_ns() - begun, __ATOMIC_RELAXED);
    if (logging && s != RS64_PERF_TEXTURE) {
        __atomic_store_n(&core_now[s], sched_getcpu() + 1, __ATOMIC_RELAXED);
    }
}

void rs64_perf_count(enum Rs64PerfCounter c, unsigned n) {
    if (!rs64_perf_on) {
        return;
    }
    __atomic_fetch_add(&counter_now[c], n, __ATOMIC_RELAXED);
}

void rs64_perf_gpu(long long ns) {
    if (!rs64_perf_on) {
        return;
    }
    __atomic_fetch_add(&gpu_now, ns, __ATOMIC_RELAXED);
    __atomic_fetch_add(&gpu_samples_now, 1, __ATOMIC_RELAXED);
}

static void add_frame(struct Rs64PerfSum *sum, const struct Rs64PerfFrame *f, unsigned long long gpu_samples) {
    int i;

    sum->frames++;
    for (i = 0; i < RS64_PERF_STAGES; i++) {
        sum->stage_ns[i] += f->stage_ns[i];
    }
    for (i = 0; i < RS64_PERF_COUNTERS; i++) {
        sum->counter[i] += f->counter[i];
    }
    sum->gpu_ns += f->gpu_ns;
    sum->gpu_samples += gpu_samples;
}

void rs64_perf_frame_end(void) {
    unsigned long long gpu_samples;
    char line[1024];
    int i;

    if (!rs64_perf_on) {
        return;
    }
    take_lock();
    for (i = 0; i < RS64_PERF_STAGES; i++) {
        last.stage_ns[i] = __atomic_exchange_n(&stage_now[i], 0, __ATOMIC_RELAXED);
        last.core[i] = __atomic_exchange_n(&core_now[i], 0, __ATOMIC_RELAXED) - 1;
    }
    for (i = 0; i < RS64_PERF_COUNTERS; i++) {
        last.counter[i] = __atomic_exchange_n(&counter_now[i], 0, __ATOMIC_RELAXED);
    }
    last.gpu_ns = __atomic_exchange_n(&gpu_now, 0, __ATOMIC_RELAXED);
    gpu_samples = __atomic_exchange_n(&gpu_samples_now, 0, __ATOMIC_RELAXED);
    last.gpu_valid = gpu_samples != 0;
    last.gpu_samples = gpu_samples;
    last.frame++;
    add_frame(&window, &last, gpu_samples);
    add_frame(&total, &last, gpu_samples);
    line[0] = 0;
    if (window.frames == WINDOW_FRAMES) {
        if (printing) {
            rs64_perf_format(line, sizeof(line), "perf", &window);
        }
        memset(&window, 0, sizeof(window));
    }
    pthread_mutex_unlock(&lock);
    if (line[0] != 0) {
        fputs(line, stderr);
    }
}

const struct Rs64PerfFrame *rs64_perf_last(void) {
    return &last;
}

int rs64_perf_enabled(void) {
    return rs64_perf_on;
}

void rs64_perf_enable(int on) {
    printing = on != 0;
    follow();
}

void rs64_perf_log_stages(int on) {
    logging = on != 0;
    follow();
}

void rs64_perf_set_clock(long long (*clock)(void)) {
    now_ns = clock != NULL ? clock : monotonic_ns;
}

unsigned long rs64_perf_lock_count(void) {
    return locks;
}

void rs64_perf_format(char *out, size_t size, const char *tag, const struct Rs64PerfSum *sum) {
    double frames = sum->frames != 0 ? (double)sum->frames : 1.0;
    size_t at;
    int i;

    at = (size_t)snprintf(out, size, "%s: frames=%llu", tag, sum->frames);
    for (i = 0; i < RS64_PERF_STAGES && at < size; i++) {
        at += (size_t)snprintf(out + at, size - at, " %s=%.3f", stage_names[i], sum->stage_ns[i] / frames / 1e6);
    }
    if (at < size) {
        if (sum->gpu_samples != 0) {
            at += (size_t)snprintf(out + at, size - at, " gpu=%.3f", (double)sum->gpu_ns / sum->gpu_samples / 1e6);
        } else {
            at += (size_t)snprintf(out + at, size - at, " gpu=-");
        }
    }
    for (i = 0; i < RS64_PERF_COUNTERS && at < size; i++) {
        at += (size_t)snprintf(out + at, size - at, " %s=%.1f", counter_names[i], sum->counter[i] / frames);
    }
    if (at < size) {
        snprintf(out + at, size - at, "\n");
    }
}

const char *rs64_perf_stage_name(enum Rs64PerfStage s) {
    return stage_names[s];
}

const char *rs64_perf_counter_name(enum Rs64PerfCounter c) {
    return counter_names[c];
}
