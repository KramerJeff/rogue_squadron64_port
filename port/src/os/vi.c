#include <pthread.h>
#include <time.h>

#include "os_internal.h"
#include <PR/os_vi.h>

static pthread_mutex_t vi_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t vi_resumed = PTHREAD_COND_INITIALIZER;
static int paused;
static int started;
static int posting;
static OSMesgQueue *vi_mq;
static OSMesg vi_msg;
static u32 vi_retrace = 1;
static u32 swap_count;
static void *current_fb;
static OSViMode current_mode;
static int mode_set;
static u32 features;
static u8 black;

void (*rs64_vi_swap_hook)(void *frame_buffer);

static unsigned long tick;

void rs64_vi_retrace(void) {
    OSMesgQueue *mq;
    OSMesg msg;
    u32 retrace;
    pthread_mutex_lock(&vi_lock);
    if (paused) {
        pthread_mutex_unlock(&vi_lock);
        return;
    }
    tick++;
    mq = vi_mq;
    msg = vi_msg;
    retrace = vi_retrace;
    if (mq == NULL || retrace == 0 || tick % retrace != 0) {
        pthread_mutex_unlock(&vi_lock);
        return;
    }
    posting++;
    pthread_mutex_unlock(&vi_lock);
    rs64_os_post_retrace(mq, msg);
    pthread_mutex_lock(&vi_lock);
    posting--;
    pthread_cond_broadcast(&vi_resumed);
    pthread_mutex_unlock(&vi_lock);
}

#define PERIOD_NS (1000000000LL / 60)
#define LONGEST_FRAME_NS (100000000LL)

static int display;
static int resync = 1;
static long long last_frame_ns;
static long long last_tick_ns;
static long long acc_ns;
static long long acc_at_ns;
static long long display_period_ns;
static int long_frames;

static long long mono_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

void (*rs64_vi_resume_hook)(void);

void rs64_vi_pause(int on) {
    int resumed;
    pthread_mutex_lock(&vi_lock);
    resumed = paused && !on;
    paused = on;
    resync = 1;
    pthread_cond_broadcast(&vi_resumed);
    while (on && posting > 0) {
        pthread_cond_wait(&vi_resumed, &vi_lock);
    }
    pthread_mutex_unlock(&vi_lock);
    if (resumed && rs64_vi_resume_hook != NULL) {
        rs64_vi_resume_hook();
    }
}

int rs64_vi_paused(void) {
    int p;
    pthread_mutex_lock(&vi_lock);
    p = paused;
    pthread_mutex_unlock(&vi_lock);
    return p;
}

unsigned long rs64_vi_ticks(void) {
    unsigned long n;
    pthread_mutex_lock(&vi_lock);
    n = tick;
    pthread_mutex_unlock(&vi_lock);
    return n;
}

void rs64_vi_display_pacing(int on) {
    pthread_mutex_lock(&vi_lock);
    display = on != 0;
    resync = 1;
    last_frame_ns = 0;
    last_tick_ns = mono_ns();
    pthread_cond_broadcast(&vi_resumed);
    pthread_mutex_unlock(&vi_lock);
}

static void measure_period_locked(long long d) {
    if (display_period_ns == 0 || long_frames >= 4) {
        display_period_ns = d;
        long_frames = 0;
    } else if (d * 2 >= display_period_ns * 3) {
        long_frames++;
    } else {
        long_frames = 0;
        display_period_ns += (d - display_period_ns) / 16;
    }
}

long long rs64_vi_display_period(void) {
    long long ns;
    pthread_mutex_lock(&vi_lock);
    ns = display_period_ns;
    pthread_mutex_unlock(&vi_lock);
    return ns;
}

static int pace_locked(long long t) {
    long long pd = display_period_ns > 0 ? display_period_ns : PERIOD_NS;
    long long n = (PERIOD_NS + pd / 2) / pd;
    long long q;
    long long threshold;
    long long cap;
    int locked;

    if (n < 1) {
        n = 1;
    }
    q = n * pd;
    locked = (q > PERIOD_NS ? q - PERIOD_NS : PERIOD_NS - q) * 100 < PERIOD_NS;
    if (!locked) {
        q = PERIOD_NS;
    }
    threshold = q - pd / 2;
    cap = 2 * q - pd > q + pd * 3 / 4 ? 2 * q - pd : q + pd * 3 / 4;
    acc_ns += t - acc_at_ns;
    acc_at_ns = t;
    if (acc_ns > cap) {
        acc_ns = cap;
    }
    if (acc_ns < threshold) {
        return 0;
    }
    acc_ns -= q;
    if (locked && acc_ns < pd / 2) {
        acc_ns = 0;
    }
    last_tick_ns = t;
    return 1;
}

int rs64_vi_display_frame(long long frame_ns) {
    long long d;
    int due = 0;

    pthread_mutex_lock(&vi_lock);
    d = frame_ns - last_frame_ns;
    if (last_frame_ns != 0 && d <= 0) {
        pthread_mutex_unlock(&vi_lock);
        return 0;
    }
    last_frame_ns = frame_ns;
    if (!display || paused) {
        resync = 1;
    } else if (resync) {
        resync = 0;
        acc_ns = 0;
        acc_at_ns = frame_ns;
    } else {
        if (d < LONGEST_FRAME_NS) {
            measure_period_locked(d);
        }
        due = pace_locked(frame_ns);
    }
    pthread_mutex_unlock(&vi_lock);
    if (due) {
        rs64_vi_retrace();
    }
    return due;
}

static int display_fallback_locked(struct timespec *until) {
    long long now = mono_ns();
    long long due = last_frame_ns + PERIOD_NS * 3 / 2;

    if (due < last_tick_ns + PERIOD_NS) {
        due = last_tick_ns + PERIOD_NS;
    }
    if (now < due) {
        until->tv_sec = due / 1000000000LL;
        until->tv_nsec = due % 1000000000LL;
        return 0;
    }
    last_tick_ns = now - due < PERIOD_NS ? due : now;
    acc_ns = 0;
    acc_at_ns = last_tick_ns;
    return 1;
}

static void *vi_main(void *p) {
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (;;) {
        pthread_mutex_lock(&vi_lock);
        if (paused) {
            while (paused) {
                pthread_cond_wait(&vi_resumed, &vi_lock);
            }
            clock_gettime(CLOCK_MONOTONIC, &next);
            last_tick_ns = mono_ns();
        }
        if (display) {
            struct timespec until;
            int fallback = display_fallback_locked(&until);
            pthread_mutex_unlock(&vi_lock);
            if (fallback) {
                rs64_vi_retrace();
            } else {
                clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
            }
            clock_gettime(CLOCK_MONOTONIC, &next);
            continue;
        }
        pthread_mutex_unlock(&vi_lock);
        next.tv_nsec += 1000000000L / 60;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        rs64_vi_retrace();
    }
    return NULL;
}

void osCreateViManager(OSPri pri) {
    pthread_t t;
    pthread_mutex_lock(&vi_lock);
    if (!started) {
        started = 1;
        pthread_create(&t, NULL, vi_main, NULL);
        pthread_detach(t);
    }
    pthread_mutex_unlock(&vi_lock);
}

void osViSetEvent(OSMesgQueue *mq, OSMesg msg, u32 retraceCount) {
    pthread_mutex_lock(&vi_lock);
    vi_mq = mq;
    vi_msg = msg;
    vi_retrace = retraceCount;
    pthread_mutex_unlock(&vi_lock);
}

void osViSetMode(OSViMode *mode) {
    pthread_mutex_lock(&vi_lock);
    current_mode = *mode;
    mode_set = 1;
    features = 0;
    black = 0;
    pthread_mutex_unlock(&vi_lock);
}

void osViBlack(u8 active) {
    black = active;
}

void osViSetSpecialFeatures(u32 func) {
    static const u32 pairs[4][2] = {{OS_VI_GAMMA_ON, OS_VI_GAMMA_OFF},
                                    {OS_VI_GAMMA_DITHER_ON, OS_VI_GAMMA_DITHER_OFF},
                                    {OS_VI_DIVOT_ON, OS_VI_DIVOT_OFF},
                                    {OS_VI_DITHER_FILTER_ON, OS_VI_DITHER_FILTER_OFF}};
    int i;

    pthread_mutex_lock(&vi_lock);
    for (i = 0; i < 4; i++) {
        if (func & pairs[i][0]) {
            features = (features & ~pairs[i][1]) | pairs[i][0];
        }
        if (func & pairs[i][1]) {
            features = (features & ~pairs[i][0]) | pairs[i][1];
        }
    }
    pthread_mutex_unlock(&vi_lock);
}

int rs64_vi_mode(OSViMode *mode, u32 *special_features) {
    int set;

    pthread_mutex_lock(&vi_lock);
    set = mode_set;
    if (set) {
        *mode = current_mode;
    }
    *special_features = features;
    pthread_mutex_unlock(&vi_lock);
    return set;
}

void osViSwapBuffer(void *frameBufPtr) {
    rs64_os_mark_progress();
    pthread_mutex_lock(&vi_lock);
    current_fb = frameBufPtr;
    swap_count++;
    pthread_mutex_unlock(&vi_lock);
    if (rs64_vi_swap_hook != NULL) {
        rs64_vi_swap_hook(frameBufPtr);
    }
}

u32 osViGetCurrentField(void) {
    return 0;
}

u32 rs64_vi_swap_count(void) {
    u32 n;
    pthread_mutex_lock(&vi_lock);
    n = swap_count;
    pthread_mutex_unlock(&vi_lock);
    return n;
}

void *rs64_vi_current_fb(void) {
    void *fb;
    pthread_mutex_lock(&vi_lock);
    fb = current_fb;
    pthread_mutex_unlock(&vi_lock);
    return fb;
}
