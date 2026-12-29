#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "../fast_cores.h"
#include "os_internal.h"
#include <PR/mbi.h>
#include <PR/os_rdp.h>

void (*rs64_gfx_task_hook)(OSTask *task);
void (*rs64_audio_task_hook)(OSTask *task);

enum GfxState { GFX_IDLE, GFX_RUNNING, GFX_YIELDED, GFX_HELD, GFX_POSTING };

struct Worker {
    pthread_t thread;
    int started;
    int queued;
    int busy;
    OSTask task;
    void (*hook)(OSTask *task);
};

static OSTask *loaded;
static pthread_mutex_t rcp_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t rcp_changed = PTHREAD_COND_INITIALIZER;
static enum GfxState gfx_state;
static struct Worker gfx_worker;
static struct Worker audio_worker;

static OSTask take_task(struct Worker *w, void (**hook)(OSTask *task)) {
    OSTask task;
    pthread_mutex_lock(&rcp_lock);
    while (!w->queued) {
        pthread_cond_wait(&rcp_changed, &rcp_lock);
    }
    w->queued = 0;
    task = w->task;
    *hook = w->hook;
    pthread_mutex_unlock(&rcp_lock);
    return task;
}

static void run_hook(void (*hook)(OSTask *task), OSTask *task) {
    rs64_os_mark_progress();
    hook(task);
    rs64_os_mark_progress();
}

static void *gfx_main(void *unused) {
    rs64_fast_cores_join();
    for (;;) {
        void (*hook)(OSTask *task);
        OSTask task = take_task(&gfx_worker, &hook);
        int post;
        run_hook(hook, &task);
        pthread_mutex_lock(&rcp_lock);
        post = gfx_state == GFX_RUNNING;
        gfx_state = post ? GFX_POSTING : GFX_HELD;
        gfx_worker.busy = 0;
        pthread_cond_broadcast(&rcp_changed);
        pthread_mutex_unlock(&rcp_lock);
        if (post) {
            rs64_os_post_event(OS_EVENT_SP);
            rs64_os_post_event(OS_EVENT_DP);
            pthread_mutex_lock(&rcp_lock);
            gfx_state = GFX_IDLE;
            pthread_cond_broadcast(&rcp_changed);
            pthread_mutex_unlock(&rcp_lock);
        }
    }
    return NULL;
}

static void *audio_main(void *unused) {
    for (;;) {
        void (*hook)(OSTask *task);
        OSTask task = take_task(&audio_worker, &hook);
        run_hook(hook, &task);
        rs64_os_post_event(OS_EVENT_SP);
        pthread_mutex_lock(&rcp_lock);
        audio_worker.busy = 0;
        pthread_cond_broadcast(&rcp_changed);
        pthread_mutex_unlock(&rcp_lock);
    }
    return NULL;
}

static void queue_locked(struct Worker *w, void *(*entry)(void *), OSTask *tp, void (*hook)(OSTask *task)) {
    if (!w->started) {
        if (pthread_create(&w->thread, NULL, entry, NULL) != 0) {
            fprintf(stderr, "rs64: cannot start an RCP worker thread\n");
            abort();
        }
        pthread_detach(w->thread);
        w->started = 1;
    }
    w->task = *tp;
    w->hook = hook;
    w->busy = 1;
    w->queued = 1;
    pthread_cond_broadcast(&rcp_changed);
}

static int gfx_paused_locked(void) {
    return gfx_state == GFX_IDLE || gfx_state == GFX_YIELDED || gfx_state == GFX_HELD;
}

void rs64_sp_wait_idle(void) {
    pthread_mutex_lock(&rcp_lock);
    while (gfx_worker.busy || gfx_state == GFX_POSTING || audio_worker.busy) {
        pthread_cond_wait(&rcp_changed, &rcp_lock);
    }
    pthread_mutex_unlock(&rcp_lock);
}

static void start_gfx(OSTask *tp) {
    int post = 0;
    pthread_mutex_lock(&rcp_lock);
    if (gfx_state == GFX_YIELDED) {
        gfx_state = GFX_RUNNING;
    } else if (gfx_state == GFX_HELD) {
        gfx_state = GFX_IDLE;
        pthread_cond_broadcast(&rcp_changed);
        post = 1;
    } else {
        while (gfx_state != GFX_IDLE || audio_worker.busy) {
            pthread_cond_wait(&rcp_changed, &rcp_lock);
        }
        gfx_state = GFX_RUNNING;
        queue_locked(&gfx_worker, gfx_main, tp, rs64_gfx_task_hook);
    }
    pthread_mutex_unlock(&rcp_lock);
    if (post) {
        rs64_os_post_event(OS_EVENT_SP);
        rs64_os_post_event(OS_EVENT_DP);
    }
}

static void start_audio(OSTask *tp) {
    pthread_mutex_lock(&rcp_lock);
    while (!gfx_paused_locked() || audio_worker.busy) {
        pthread_cond_wait(&rcp_changed, &rcp_lock);
    }
    queue_locked(&audio_worker, audio_main, tp, rs64_audio_task_hook);
    pthread_mutex_unlock(&rcp_lock);
}

void osSpTaskLoad(OSTask *tp) {
    loaded = tp;
}

void osSpTaskStartGo(OSTask *tp) {
    int gfx = tp->t.type == M_GFXTASK;
    if (gfx && rs64_gfx_task_hook != NULL) {
        start_gfx(tp);
        return;
    }
    if (tp->t.type == M_AUDTASK && rs64_audio_task_hook != NULL) {
        start_audio(tp);
        return;
    }
    rs64_sp_wait_idle();
    rs64_os_post_event(OS_EVENT_SP);
    if (gfx) {
        rs64_os_post_event(OS_EVENT_DP);
    }
}

void osSpTaskYield(void) {
    int post;
    pthread_mutex_lock(&rcp_lock);
    post = gfx_state == GFX_RUNNING;
    if (post) {
        gfx_state = GFX_YIELDED;
    }
    pthread_mutex_unlock(&rcp_lock);
    if (post) {
        rs64_os_post_event(OS_EVENT_SP);
    }
}

OSYieldResult osSpTaskYielded(OSTask *tp) {
    OSYieldResult r;
    pthread_mutex_lock(&rcp_lock);
    r = gfx_state == GFX_YIELDED || gfx_state == GFX_HELD ? OS_TASK_YIELDED : 0;
    pthread_mutex_unlock(&rcp_lock);
    return r;
}

void osDpGetCounters(u32 *counters) {
    int i;
    for (i = 0; i < 4; i++) {
        counters[i] = 0;
    }
}

void osDpSetStatus(u32 data) {
}
