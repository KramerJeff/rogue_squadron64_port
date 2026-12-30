#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "fast_cores.h"

#define MAX_CORES 32
#define MAX_THREADS 64
#define SECOND_NS 1000000000LL

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static pthread_key_t leaving;
static int threads[MAX_THREADS];
static int thread_count;
static unsigned fast;
static unsigned all;
static int using_fast;
static int complained;
static long long asked_ns;
static int (*is_wanted)(void);
static int (*set_cores)(int tid, unsigned cores);

static void leave(void *tid) {
    int i;

    pthread_mutex_lock(&lock);
    for (i = 0; i < thread_count; i++) {
        if (threads[i] == (int)(intptr_t)tid) {
            threads[i] = threads[--thread_count];
            break;
        }
    }
    pthread_mutex_unlock(&lock);
}

static void make_key(void) {
    pthread_key_create(&leaving, leave);
}

static void ask_locked(int tid) {
    if (set_cores(tid, using_fast ? fast : all) != 0 && !complained) {
        complained = 1;
        fprintf(stderr, "rs64: cannot choose the cores: %s\n", strerror(errno));
    }
}

unsigned rs64_fast_cores_pick(const long *khz, int count) {
    unsigned cores = 0;
    long top = 0;
    int kept = 0;
    int i;

    for (i = 0; i < count; i++) {
        if (khz[i] <= 0) {
            return 0;
        }
        top = khz[i] > top ? khz[i] : top;
    }
    for (i = 0; i < count; i++) {
        if (khz[i] >= top / 4 * 3) {
            cores |= 1u << i;
            kept++;
        }
    }
    return kept >= 2 && kept < count ? cores : 0;
}

static int read_speeds(const char *cpu_dir, long *khz) {
    int count = 0;

    while (count < MAX_CORES) {
        char path[512];
        FILE *f;

        snprintf(path, sizeof(path), "%s/cpu%d", cpu_dir, count);
        if (access(path, F_OK) != 0) {
            break;
        }
        khz[count] = 0;
        snprintf(path, sizeof(path), "%s/cpu%d/cpufreq/cpuinfo_max_freq", cpu_dir, count);
        f = fopen(path, "rb");
        if (f != NULL) {
            if (fscanf(f, "%ld", &khz[count]) != 1) {
                khz[count] = 0;
            }
            fclose(f);
        }
        count++;
    }
    return count;
}

int rs64_fast_cores_start(const char *cpu_dir, int (*wanted)(void), int (*apply)(int tid, unsigned cores)) {
    long khz[MAX_CORES];
    int count = read_speeds(cpu_dir, khz);
    unsigned cores = rs64_fast_cores_pick(khz, count);

    pthread_mutex_lock(&lock);
    all = count >= 32 ? ~0u : (1u << count) - 1;
    is_wanted = wanted;
    set_cores = apply;
    using_fast = 0;
    complained = 0;
    __atomic_store_n(&fast, cores, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&lock);
    if (cores != 0) {
        fprintf(stderr, "rs64: flying uses cores 0x%x of 0x%x\n", cores, all);
    }
    return cores != 0;
}

void rs64_fast_cores_join(void) {
    int tid;

    if (__atomic_load_n(&fast, __ATOMIC_ACQUIRE) == 0) {
        return;
    }
    tid = gettid();
    pthread_once(&once, make_key);
    pthread_mutex_lock(&lock);
    if (thread_count < MAX_THREADS && pthread_setspecific(leaving, (void *)(intptr_t)tid) == 0) {
        threads[thread_count++] = tid;
        if (using_fast) {
            ask_locked(tid);
        }
    }
    pthread_mutex_unlock(&lock);
}

void rs64_fast_cores_frame(long long now_ns) {
    int want;
    int i;

    if (__atomic_load_n(&fast, __ATOMIC_ACQUIRE) == 0) {
        return;
    }
    want = is_wanted() != 0;
    if (want == using_fast && (!want || now_ns - asked_ns < SECOND_NS)) {
        return;
    }
    pthread_mutex_lock(&lock);
    using_fast = want;
    asked_ns = now_ns;
    for (i = 0; i < thread_count; i++) {
        ask_locked(threads[i]);
    }
    pthread_mutex_unlock(&lock);
}
