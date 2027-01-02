#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "os_internal.h"
#include "../fast_cores.h"
#include "../perf.h"

#define MAX_THREADS 64
#define WATCHDOG_NS (5LL * 1000 * 1000 * 1000)
#define WATCHDOG_ALONE_NS (10LL * 1000 * 1000 * 1000)
#define WATCHDOG_TICK_NS (200LL * 1000 * 1000)
#define PRI_BUCKETS 256


enum { ST_FREE, ST_STOPPED, ST_READY, ST_RUNNING, ST_WAITING, ST_IDLE, ST_DEAD };

struct HostThread {
    Rs64Thread *slot;
    int killed;
    pthread_cond_t cv;
    char alt_stack[64 * 1024];
};

struct Rs64Thread {
    OSThread *os;
    struct HostThread *host;
    int cv_ready;
    void (*entry)(void *);
    void (*main_entry)(void);
    void *arg;
    pthread_t pt;
    pthread_cond_t cv;
    int has_pthread;
    int state;
    long long seq;
    long long ready_stamp;
    long long wait_stamp;
    long long run_stamp;
    pid_t tid;
    OSMesgQueue *wait_q;
    int wait_sending;
    unsigned wakeups;
    Rs64Thread *ready_prev;
    Rs64Thread *ready_next;
    int ready_bucket;
};

static pthread_mutex_t big = PTHREAD_MUTEX_INITIALIZER;
static Rs64Thread table[MAX_THREADS];
static Rs64Thread *active[MAX_THREADS];
static int active_count;
static Rs64Thread *ready_head[PRI_BUCKETS];
static unsigned long long ready_bits[PRI_BUCKETS / 64];
static Rs64Thread *current;
static __thread Rs64Thread *self_thread;
static long long back_seq;
static long long front_seq;
static long long stamp;
static long long last_os_entry;
static long long last_host_progress;
static long long deadline;
static OSThread main_os_thread;
static int trace = -1;
static int gate_closed;
static pthread_cond_t gate_changed = PTHREAD_COND_INITIALIZER;

static const char *entry_name(Rs64Thread *t);

static long long now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static const char *state_name(int s) {
    static const char *names[] = {"free", "stopped", "ready", "running", "waiting", "idle", "dead"};
    return names[s];
}

static int ready_before(const Rs64Thread *a, const Rs64Thread *b) {
    return a->os->priority > b->os->priority || (a->os->priority == b->os->priority && a->seq < b->seq);
}

static void ready_unlink(Rs64Thread *t) {
    int b = t->ready_bucket;
    if (t->ready_prev != NULL) {
        t->ready_prev->ready_next = t->ready_next;
    } else {
        ready_head[b] = t->ready_next;
    }
    if (t->ready_next != NULL) {
        t->ready_next->ready_prev = t->ready_prev;
    }
    if (ready_head[b] == NULL) {
        ready_bits[b / 64] &= ~(1ULL << (b % 64));
    }
    t->ready_prev = NULL;
    t->ready_next = NULL;
}

static void ready_link(Rs64Thread *t) {
    OSPri pri = t->os->priority;
    int b = pri < 0 ? 0 : pri >= PRI_BUCKETS ? PRI_BUCKETS - 1 : (int)pri;
    Rs64Thread *prev = NULL;
    Rs64Thread *next = ready_head[b];
    while (next != NULL && ready_before(next, t)) {
        prev = next;
        next = next->ready_next;
    }
    t->ready_bucket = b;
    t->ready_prev = prev;
    t->ready_next = next;
    if (prev != NULL) {
        prev->ready_next = t;
    } else {
        ready_head[b] = t;
    }
    if (next != NULL) {
        next->ready_prev = t;
    }
    ready_bits[b / 64] |= 1ULL << (b % 64);
}

static void set_os_state(Rs64Thread *t, int s) {
    if (t->state == ST_READY) {
        ready_unlink(t);
    }
    t->state = s;
    if (s == ST_READY) {
        ready_link(t);
    }
    switch (s) {
        case ST_STOPPED:
            t->os->state = OS_STATE_STOPPED;
            break;
        case ST_READY:
            t->os->state = OS_STATE_RUNNABLE;
            break;
        case ST_RUNNING:
            t->os->state = OS_STATE_RUNNING;
            break;
        case ST_WAITING:
        case ST_IDLE:
            t->os->state = OS_STATE_WAITING;
            break;
        default:
            break;
    }
}

static Rs64Thread *find(OSThread *os) {
    int i;
    for (i = 0; i < active_count; i++) {
        if (active[i]->os == os) {
            return active[i];
        }
    }
    return NULL;
}

static void activate(Rs64Thread *t) {
    int i = active_count++;
    while (i > 0 && active[i - 1] > t) {
        active[i] = active[i - 1];
        i--;
    }
    active[i] = t;
}

static void deactivate(Rs64Thread *t) {
    int i = 0;
    while (i < active_count && active[i] != t) {
        i++;
    }
    if (i == active_count) {
        return;
    }
    active_count--;
    memmove(&active[i], &active[i + 1], (size_t)(active_count - i) * sizeof(active[0]));
}

static Rs64Thread *find_or_add(OSThread *os) {
    int i;
    Rs64Thread *t = find(os);
    if (t != NULL) {
        return t;
    }
    for (i = 0; i < MAX_THREADS; i++) {
        if (table[i].state == ST_FREE) {
            table[i].os = os;
            table[i].run_stamp = 0;
            if (!table[i].cv_ready) {
                pthread_cond_init(&table[i].cv, NULL);
                table[i].cv_ready = 1;
            }
            activate(&table[i]);
            return &table[i];
        }
    }
    fprintf(stderr, "rs64: more than %d threads\n", MAX_THREADS);
    abort();
}

static Rs64Thread *target_of(OSThread *os) {
    Rs64Thread *t = os == NULL ? self_thread : find(os);
    if (t == NULL) {
        fprintf(stderr, "rs64: unknown thread %p\n", (void *)os);
        abort();
    }
    return t;
}

static Rs64Thread *pick_ready(void) {
    int w;
    for (w = PRI_BUCKETS / 64 - 1; w >= 0; w--) {
        if (ready_bits[w] != 0) {
            return ready_head[w * 64 + 63 - __builtin_clzll(ready_bits[w])];
        }
    }
    return NULL;
}

static void make_ready_back(Rs64Thread *t) {
    t->seq = ++back_seq;
    t->ready_stamp = ++stamp;
    set_os_state(t, ST_READY);
}

static void make_ready_front(Rs64Thread *t) {
    t->seq = --front_seq;
    t->ready_stamp = ++stamp;
    set_os_state(t, ST_READY);
}

static void run(Rs64Thread *t) {
    if (trace < 0) {
        const char *v = getenv("RS64_OS_TRACE");
        trace = v != NULL && v[0] == '1';
    }
    if (gate_closed) {
        t = NULL;
    }
    if (trace && t != current) {
        fprintf(stderr, "switch: %s\n", t != NULL ? entry_name(t) : "(none)");
    }
    if (t != current && t != NULL) {
        rs64_perf_count(RS64_PERF_THREAD_SWITCHES, 1);
    }
    current = t;
    if (t == NULL) {
        pthread_cond_broadcast(&gate_changed);
    } else {
        t->run_stamp = ++stamp;
        set_os_state(t, ST_RUNNING);
        pthread_cond_signal(t->host != NULL ? &t->host->cv : &t->cv);
    }
}

static void free_host(struct HostThread *host) {
    stack_t off;
    if (host == NULL) {
        return;
    }
    off.ss_sp = NULL;
    off.ss_size = 0;
    off.ss_flags = SS_DISABLE;
    sigaltstack(&off, NULL);
    pthread_cond_destroy(&host->cv);
    free(host);
}

static void wait_turn(Rs64Thread *self) {
    struct HostThread *host = self->host;
    pthread_cond_t *cv = host != NULL ? &host->cv : &self->cv;
    rs64_perf_end(RS64_PERF_GAME);
    while (current != self || (host != NULL && host->killed)) {
        if (host != NULL && host->killed) {
            free_host(host);
            pthread_mutex_unlock(&big);
            pthread_exit(NULL);
        }
        pthread_cond_wait(cv, &big);
        if (host == NULL || !host->killed) {
            self->wakeups++;
        }
    }
    rs64_perf_begin(RS64_PERF_GAME);
}

static void retire(Rs64Thread *t) {
    if (t->host != NULL) {
        t->host->killed = 1;
        pthread_cond_signal(&t->host->cv);
        t->host = NULL;
    }
    t->has_pthread = 0;
    t->tid = 0;
    t->wait_q = NULL;
}

static void free_slot(Rs64Thread *t) {
    retire(t);
    if (t->state == ST_READY) {
        ready_unlink(t);
    }
    deactivate(t);
    t->state = ST_FREE;
    t->os = NULL;
    t->main_entry = NULL;
}

static void switch_away(Rs64Thread *self) {
    run(pick_ready());
    wait_turn(self);
}

void rs64_sched_lock(void) {
    pthread_mutex_lock(&big);
}

void rs64_sched_unlock(void) {
    pthread_mutex_unlock(&big);
}

Rs64Thread *rs64_sched_self(void) {
    return self_thread;
}

void rs64_sched_enter(void) {
    Rs64Thread *self = self_thread;
    __atomic_store_n(&last_os_entry, now_ns(), __ATOMIC_RELAXED);
    if (gate_closed && self != NULL && current == self) {
        make_ready_front(self);
        run(NULL);
        wait_turn(self);
    }
}

void rs64_os_gate_close(void) {
    pthread_mutex_lock(&big);
    if (self_thread != NULL) {
        fprintf(stderr, "rs64: a game thread tried to pause the game\n");
        abort();
    }
    gate_closed = 1;
    while (current != NULL) {
        pthread_cond_wait(&gate_changed, &big);
    }
    pthread_mutex_unlock(&big);
}

void rs64_os_gate_open(void) {
    pthread_mutex_lock(&big);
    gate_closed = 0;
    last_os_entry = last_host_progress = now_ns();
    if (current == NULL) {
        run(pick_ready());
    }
    pthread_mutex_unlock(&big);
}

void rs64_os_mark_progress(void) {
    __atomic_store_n(&last_os_entry, now_ns(), __ATOMIC_RELAXED);
}

static int host_waits;

void rs64_os_host_wait(int waiting) {
    __atomic_add_fetch(&host_waits, waiting ? 1 : -1, __ATOMIC_SEQ_CST);
    rs64_os_mark_progress();
}

void rs64_sched_preempt_check(void) {
    Rs64Thread *self = self_thread;
    Rs64Thread *best;
    if (self == NULL) {
        if (current == NULL) {
            run(pick_ready());
        }
        return;
    }
    best = pick_ready();
    if (best != NULL && best->os->priority > self->os->priority) {
        make_ready_front(self);
        run(best);
        wait_turn(self);
    }
}

void rs64_sched_block_on(OSMesgQueue *mq, int sending) {
    Rs64Thread *self = self_thread;
    self->wait_q = mq;
    self->wait_sending = sending;
    self->wait_stamp = ++stamp;
    set_os_state(self, ST_WAITING);
    switch_away(self);
}

void rs64_sched_wake_one(OSMesgQueue *mq, int sending) {
    Rs64Thread *best = NULL;
    int i;
    for (i = 0; i < active_count; i++) {
        Rs64Thread *t = active[i];
        if (t->state != ST_WAITING || t->wait_q != mq || t->wait_sending != sending) {
            continue;
        }
        if (best == NULL || t->os->priority > best->os->priority ||
            (t->os->priority == best->os->priority && t->seq < best->seq)) {
            best = t;
        }
    }
    if (best != NULL) {
        best->wait_q = NULL;
        make_ready_back(best);
        if (self_thread == NULL) {
            last_host_progress = now_ns();
        }
    }
}

static int starved_since(Rs64Thread *t, Rs64Thread *waiter) {
    int i;
    for (i = 0; i < active_count; i++) {
        Rs64Thread *s = active[i];
        if (s != t && s->state != ST_FREE && s->os->priority >= t->os->priority &&
            s->os->priority < waiter->os->priority && s->run_stamp > waiter->wait_stamp) {
            return 1;
        }
    }
    return 0;
}

int rs64_sched_retrace_due(OSMesgQueue *mq) {
    Rs64Thread *waiter = NULL;
    int i;
    for (i = 0; i < active_count; i++) {
        Rs64Thread *t = active[i];
        if (t->state == ST_WAITING && t->wait_q == mq && !t->wait_sending &&
            (waiter == NULL || t->os->priority > waiter->os->priority)) {
            waiter = t;
        }
    }
    if (waiter == NULL) {
        return 0;
    }
    for (i = 0; i < active_count; i++) {
        Rs64Thread *t = active[i];
        if (t->state == ST_READY && t->ready_stamp < waiter->wait_stamp &&
            t->os->priority < waiter->os->priority && !starved_since(t, waiter)) {
            return 0;
        }
    }
    return 1;
}

void rs64_sched_host_progress(void) {
    if (current == NULL) {
        run(pick_ready());
    }
}

static void thread_exit(Rs64Thread *self) {
    struct HostThread *host = self->host;
    self->os->state = OS_STATE_STOPPED;
    self->host = NULL;
    free_slot(self);
    free_host(host);
    run(pick_ready());
    pthread_mutex_unlock(&big);
    pthread_exit(NULL);
}

static void *thread_main(void *p) {
    struct HostThread *host = p;
    Rs64Thread *self;
    stack_t alt;
    alt.ss_sp = host->alt_stack;
    alt.ss_size = sizeof(host->alt_stack);
    alt.ss_flags = 0;
    sigaltstack(&alt, NULL);
    rs64_fast_cores_join();
    pthread_mutex_lock(&big);
    if (host->killed) {
        free_host(host);
        pthread_mutex_unlock(&big);
        return NULL;
    }
    self = host->slot;
    self_thread = self;
    self->tid = gettid();
    wait_turn(self);
    pthread_mutex_unlock(&big);
    self->entry(self->arg);
    pthread_mutex_lock(&big);
    thread_exit(self);
    return NULL;
}

void osCreateThread(OSThread *os, OSId id, void (*entry)(void *), void *arg, void *sp, OSPri pri) {
    Rs64Thread *t;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    t = find_or_add(os);
    if (t == self_thread) {
        fprintf(stderr, "rs64: a thread recreated itself\n");
        abort();
    }
    retire(t);
    os->id = id;
    os->priority = pri;
    t->entry = entry;
    t->arg = arg;
    set_os_state(t, ST_STOPPED);
    pthread_mutex_unlock(&big);
}

void osStartThread(OSThread *os) {
    Rs64Thread *t;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    t = target_of(os);
    if (t->state == ST_STOPPED) {
        if (!t->has_pthread) {
            pthread_attr_t attr;
            t->has_pthread = 1;
            t->host = calloc(1, sizeof(*t->host));
            t->host->slot = t;
            pthread_cond_init(&t->host->cv, NULL);
            pthread_attr_init(&attr);
            pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            if (pthread_create(&t->pt, &attr, thread_main, t->host) != 0) {
                fprintf(stderr, "rs64: pthread_create failed\n");
                abort();
            }
            pthread_attr_destroy(&attr);
        }
        make_ready_back(t);
    }
    rs64_sched_preempt_check();
    pthread_mutex_unlock(&big);
}

void osStopThread(OSThread *os) {
    Rs64Thread *t;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    t = target_of(os);
    t->wait_q = NULL;
    if (t == self_thread) {
        set_os_state(t, ST_STOPPED);
        switch_away(t);
    } else if (t->state == ST_READY || t->state == ST_WAITING || t->state == ST_IDLE) {
        set_os_state(t, ST_STOPPED);
    }
    pthread_mutex_unlock(&big);
}

void osDestroyThread(OSThread *os) {
    Rs64Thread *t;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    t = target_of(os);
    if (t == self_thread) {
        thread_exit(t);
    }
    t->os->state = OS_STATE_STOPPED;
    free_slot(t);
    pthread_mutex_unlock(&big);
}

void osYieldThread(void) {
    Rs64Thread *self;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    self = self_thread;
    make_ready_back(self);
    switch_away(self);
    pthread_mutex_unlock(&big);
}

void osSetThreadPri(OSThread *os, OSPri pri) {
    Rs64Thread *t;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    t = target_of(os);
    t->os->priority = pri;
    if (t->state == ST_READY) {
        ready_unlink(t);
        ready_link(t);
    }
    rs64_sched_preempt_check();
    pthread_mutex_unlock(&big);
}

OSPri osGetThreadPri(OSThread *os) {
    OSPri pri;
    pthread_mutex_lock(&big);
    pri = target_of(os)->os->priority;
    pthread_mutex_unlock(&big);
    return pri;
}

unsigned rs64_sched_wakeups(OSThread *os) {
    unsigned n;
    pthread_mutex_lock(&big);
    n = target_of(os)->wakeups;
    pthread_mutex_unlock(&big);
    return n;
}

OSId osGetThreadId(OSThread *os) {
    OSId id;
    pthread_mutex_lock(&big);
    id = target_of(os)->os->id;
    pthread_mutex_unlock(&big);
    return id;
}

void rs64_os_idle(void) {
    Rs64Thread *self;
    pthread_mutex_lock(&big);
    rs64_sched_enter();
    self = self_thread;
    set_os_state(self, ST_IDLE);
    switch_away(self);
    pthread_mutex_unlock(&big);
}

static const char *entry_name(Rs64Thread *t) {
    Dl_info info;
    void *addr = t->main_entry != NULL ? (void *)t->main_entry : (void *)t->entry;
    static char where[64];
    if (addr != NULL && dladdr(addr, &info)) {
        const char *file = info.dli_fname != NULL ? strrchr(info.dli_fname, '/') : NULL;
        if (info.dli_sname != NULL) {
            return info.dli_sname;
        }
        snprintf(where, sizeof(where), "%s+0x%lx", file != NULL ? file + 1 : "?",
                 (unsigned long)((const char *)addr - (const char *)info.dli_fbase));
        return where;
    }
    return "?";
}

void rs64_os_dump(void) {
    int i;
    for (i = 0; i < active_count; i++) {
        Rs64Thread *t = active[i];
        if (t->state == ST_FREE) {
            continue;
        }
        if (t->state == ST_WAITING && t->wait_q != NULL) {
            Dl_info info;
            unsigned long where = (unsigned long)t->wait_q;
            if (dladdr(t->wait_q, &info) && info.dli_fbase != NULL) {
                where -= (unsigned long)info.dli_fbase;
            }
            fprintf(stderr, "  thread %d %s pri %d %s to %s queue 0x%lx (%d of %d)\n", (int)t->os->id, entry_name(t),
                    (int)t->os->priority, state_name(t->state), t->wait_sending ? "send to" : "receive from", where,
                    (int)t->wait_q->validCount, (int)t->wait_q->msgCount);
            continue;
        }
        fprintf(stderr, "  thread %d %s pri %d %s\n", (int)t->os->id, entry_name(t), (int)t->os->priority,
                state_name(t->state));
    }
    fflush(stderr);
}

static void dump_and_abort(const char *why) {
    struct timespec grace = {1, 0};
    fprintf(stderr, "rs64 watchdog: %s\n", why);
    rs64_os_dump();
    if (current != NULL && current->has_pthread) {
        pthread_kill(current->pt, SIGABRT);
        nanosleep(&grace, NULL);
    }
    abort();
}

#ifdef _WIN32
static int blocked_in_host(Rs64Thread *t) {
    return t->tid != 0 && rs64_windows_thread_blocked((int)t->tid);
}

static long long ran_ns(Rs64Thread *t) {
    (void)t;
    return -1;
}
#else
#define THREAD_RUN_CLOCK 6

static long long ran_ns(Rs64Thread *t) {
    struct timespec ran;
    if (t->tid == 0 || clock_gettime((clockid_t)(~(unsigned)t->tid << 3 | THREAD_RUN_CLOCK), &ran) != 0) {
        return -1;
    }
    return ran.tv_sec * 1000000000LL + ran.tv_nsec;
}

static int blocked_in_host(Rs64Thread *t) {
    char path[64];
    char buf[256];
    char *paren;
    ssize_t n;
    int fd;
    if (t->tid == 0) {
        return 0;
    }
    snprintf(path, sizeof(path), "/proc/self/task/%d/stat", (int)t->tid);
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 0;
    }
    n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) {
        return 0;
    }
    buf[n] = '\0';
    paren = strrchr(buf, ')');
    return paren != NULL && paren[1] == ' ' && paren[2] != '\0' && paren[2] != 'R';
}
#endif

static void *watchdog_main(void *p) {
    struct timespec tick = {0, WATCHDOG_TICK_NS};
    long long last_tick = now_ns();
    long long spin_ns = 0;
    long long idle_ns = 0;
    long long seen_entry = 0;
    long long seen_progress = 0;
    long long seen_ran = -1;
    Rs64Thread *seen_current = NULL;
    for (;;) {
        long long now;
        long long step;
        long long entry;
        long long ran;
        int waiting;
        nanosleep(&tick, NULL);
        pthread_mutex_lock(&big);
        now = now_ns();
        step = now - last_tick;
        if (step > 2 * WATCHDOG_TICK_NS) {
            step = 2 * WATCHDOG_TICK_NS;
        }
        last_tick = now;
        entry = __atomic_load_n(&last_os_entry, __ATOMIC_RELAXED);
        if (deadline != 0 && now > deadline) {
            fprintf(stderr, "rs64: timed out\n");
            if (rs64_os_timeout_hook != NULL) {
                rs64_os_timeout_hook();
            }
            rs64_os_dump();
            _exit(4);
        }
        ran = current != NULL ? ran_ns(current) : -1;
        waiting = __atomic_load_n(&host_waits, __ATOMIC_SEQ_CST) > 0;
        if (waiting || entry != seen_entry || current != seen_current) {
            spin_ns = 0;
        } else if (current != NULL && !blocked_in_host(current)) {
            spin_ns += ran >= 0 && seen_ran >= 0 && ran - seen_ran < step ? ran - seen_ran : step;
        }
        if (waiting || gate_closed || current != NULL || pick_ready() != NULL || entry != seen_entry ||
            last_host_progress != seen_progress) {
            idle_ns = 0;
        } else {
            idle_ns += step;
        }
        seen_entry = entry;
        seen_current = current;
        seen_ran = ran;
        seen_progress = last_host_progress;
        if (current != NULL && pick_ready() != NULL && spin_ns > WATCHDOG_NS) {
            dump_and_abort("a thread ran 5 s without an OS call while another was ready");
        }
        if (current != NULL && spin_ns > WATCHDOG_ALONE_NS) {
            dump_and_abort("a thread ran 10 s without an OS call");
        }
        if (idle_ns > WATCHDOG_NS) {
            dump_and_abort("no thread can run and nothing woke one for 5 s");
        }
        pthread_mutex_unlock(&big);
    }
    return NULL;
}

void rs64_os_run(void (*entry)(void)) {
    Rs64Thread *t;
    pthread_t wd;
    pthread_mutex_lock(&big);
    t = find_or_add(&main_os_thread);
    main_os_thread.id = 0;
    main_os_thread.priority = OS_PRIORITY_APPMAX;
    t->main_entry = entry;
    t->has_pthread = 1;
    t->pt = pthread_self();
    self_thread = t;
    t->tid = gettid();
    last_os_entry = last_host_progress = now_ns();
    make_ready_front(t);
    run(t);
    pthread_mutex_unlock(&big);
    pthread_create(&wd, NULL, watchdog_main, NULL);
    pthread_detach(wd);
    pthread_mutex_lock(&big);
    wait_turn(t);
    pthread_mutex_unlock(&big);
    entry();
    pthread_mutex_lock(&big);
    thread_exit(t);
}

void (*rs64_os_timeout_hook)(void);

void rs64_os_set_timeout_ms(long long ms) {
    pthread_mutex_lock(&big);
    deadline = now_ns() + ms * 1000000LL;
    pthread_mutex_unlock(&big);
}
