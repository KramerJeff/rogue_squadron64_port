#include "os_internal.h"

#ifdef __ANDROID__
#include <android/choreographer.h>
#include <android/looper.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

typedef ALooper *(*LooperPrepare)(int opts);
typedef int (*LooperPoll)(int timeout, int *fd, int *events, void **data);
typedef AChoreographer *(*ChoreographerGet)(void);
typedef void (*ChoreographerPost)(AChoreographer *c, AChoreographer_frameCallback64 cb, void *data);
typedef void (*LooperWake)(ALooper *looper);

static LooperPrepare looper_prepare;
static LooperPoll looper_poll;
static LooperWake looper_wake;
static ALooper *looper;
static int posted;
static ChoreographerGet choreographer_get;
static ChoreographerPost choreographer_post;
static AChoreographer *choreographer;
static pthread_mutex_t start_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t start_done = PTHREAD_COND_INITIALIZER;
static int start_state;

static void on_frame(int64_t frame_ns, void *unused) {
    rs64_vi_display_frame((long long)frame_ns);
    if (rs64_vi_paused()) {
        posted = 0;
    } else {
        choreographer_post(choreographer, on_frame, NULL);
    }
}

static void wake_looper(void) {
    looper_wake(looper);
}

static void *choreographer_main(void *unused) {
    looper = looper_prepare(0);
    choreographer = choreographer_get();
    pthread_mutex_lock(&start_lock);
    start_state = choreographer != NULL && looper != NULL ? 1 : -1;
    pthread_cond_broadcast(&start_done);
    pthread_mutex_unlock(&start_lock);
    if (start_state < 0) {
        return NULL;
    }
    for (;;) {
        if (!posted && !rs64_vi_paused()) {
            posted = 1;
            choreographer_post(choreographer, on_frame, NULL);
        }
        looper_poll(-1, NULL, NULL, NULL);
    }
    return NULL;
}

int rs64_choreographer_start(void) {
    void *lib = dlopen("libandroid.so", RTLD_NOW);
    pthread_t thread;
    int ok;

    if (lib == NULL) {
        return 0;
    }
    looper_prepare = (LooperPrepare)dlsym(lib, "ALooper_prepare");
    looper_poll = (LooperPoll)dlsym(lib, "ALooper_pollOnce");
    looper_wake = (LooperWake)dlsym(lib, "ALooper_wake");
    choreographer_get = (ChoreographerGet)dlsym(lib, "AChoreographer_getInstance");
    choreographer_post = (ChoreographerPost)dlsym(lib, "AChoreographer_postFrameCallback64");
    if (looper_prepare == NULL || looper_poll == NULL || looper_wake == NULL || choreographer_get == NULL ||
        choreographer_post == NULL) {
        return 0;
    }
    if (pthread_create(&thread, NULL, choreographer_main, NULL) != 0) {
        return 0;
    }
    pthread_detach(thread);
    pthread_mutex_lock(&start_lock);
    while (start_state == 0) {
        pthread_cond_wait(&start_done, &start_lock);
    }
    ok = start_state > 0;
    pthread_mutex_unlock(&start_lock);
    if (ok) {
        rs64_vi_resume_hook = wake_looper;
    } else {
        fprintf(stderr, "rs64: no Choreographer, pacing from swaps\n");
    }
    return ok;
}
#else
int rs64_choreographer_start(void) {
    return 0;
}
#endif
