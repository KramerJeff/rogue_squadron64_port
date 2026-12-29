#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "audio/sink.h"
#include "input/rumble.h"
#include "lifecycle.h"
#include "os/os_internal.h"

static pthread_mutex_t lifecycle_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t request_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t request_changed = PTHREAD_COND_INITIALIZER;
static int paused;
enum { WANT_RUN, WANT_PAUSE, WANT_PREVIEW };
static int wanted;
static int worker_started;
int (*rs64_lifecycle_thread_create)(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *),
                                    void *arg) = pthread_create;

void rs64_game_pause(void) {
    pthread_mutex_lock(&lifecycle_lock);
    if (!paused) {
        rs64_vi_pause(1);
        rs64_os_gate_close();
        rs64_sp_wait_idle();
        rs64_audio_sink_pause(1);
        rs64_rumble_pause(1);
        rs64_clock_pause();
        __atomic_store_n(&paused, 1, __ATOMIC_SEQ_CST);
    }
    pthread_mutex_unlock(&lifecycle_lock);
}

static void resume(int quiet) {
    pthread_mutex_lock(&lifecycle_lock);
    if (paused) {
        rs64_clock_resume();
    }
    rs64_rumble_pause(quiet);
    rs64_audio_sink_pause(quiet);
    if (paused) {
        rs64_vi_pause(0);
        rs64_os_gate_open();
        __atomic_store_n(&paused, 0, __ATOMIC_SEQ_CST);
    }
    pthread_mutex_unlock(&lifecycle_lock);
}

void rs64_game_resume(void) {
    resume(0);
}

void rs64_game_hush(void) {
    rs64_audio_sink_pause(1);
    rs64_rumble_pause(1);
}

int rs64_game_paused(void) {
    return __atomic_load_n(&paused, __ATOMIC_SEQ_CST);
}

int rs64_game_pause_requested(void) {
    int want;
    pthread_mutex_lock(&request_lock);
    want = wanted == WANT_PAUSE;
    pthread_mutex_unlock(&request_lock);
    return want;
}

static void apply(int want) {
    if (want == WANT_PAUSE) {
        rs64_game_pause();
    } else {
        resume(want == WANT_PREVIEW);
    }
}

static void *request_main(void *unused) {
    pthread_mutex_lock(&request_lock);
    for (;;) {
        int want = wanted;
        pthread_mutex_unlock(&request_lock);
        apply(want);
        pthread_mutex_lock(&request_lock);
        while (wanted == want) {
            pthread_cond_wait(&request_changed, &request_lock);
        }
    }
    return NULL;
}

static void request(int want) {
    int run_here = 0;
    pthread_mutex_lock(&request_lock);
    wanted = want;
    pthread_cond_broadcast(&request_changed);
    if (!worker_started) {
        pthread_t t;
        int err = rs64_lifecycle_thread_create(&t, NULL, request_main, NULL);
        if (err == 0) {
            pthread_detach(t);
            worker_started = 1;
        } else {
            fprintf(stderr, "rs64: could not start the pause thread: %s\n", strerror(err));
            run_here = rs64_sched_self() == NULL;
        }
    }
    pthread_mutex_unlock(&request_lock);
    if (run_here) {
        apply(want);
    }
}

void rs64_game_request_pause(int pause) {
    request(pause ? WANT_PAUSE : WANT_RUN);
}

void rs64_game_request_preview(void) {
    request(WANT_PREVIEW);
}
