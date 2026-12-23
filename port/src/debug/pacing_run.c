#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "../os/os_internal.h"
#include "pacing_log.h"

#define RETRACE_PRIORITY 0x75

static PFNEGLGETNEXTFRAMEIDANDROIDPROC next_frame_id;
static PFNEGLGETFRAMETIMESTAMPSANDROIDPROC frame_timestamps;
static PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC timestamp_supported;
static PFNEGLGETCOMPOSITORTIMINGANDROIDPROC compositor_timing;
static EGLDisplay display = EGL_NO_DISPLAY;
static EGLSurface surface = EGL_NO_SURFACE;
static int timed;
static long long panel_ns;
static const void *panel_surface;
static pthread_t reader;
static int reading;
static int stop;

static long long monotonic_ns(void) {
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int on_retrace(void) {
    return osGetThreadPri(NULL) == RETRACE_PRIORITY;
}

static int find_functions(EGLDisplay d) {
    const char *extensions = eglQueryString(d, EGL_EXTENSIONS);

    if (extensions == NULL || strstr(extensions, "EGL_ANDROID_get_frame_timestamps") == NULL) {
        return 0;
    }
    next_frame_id = (PFNEGLGETNEXTFRAMEIDANDROIDPROC)eglGetProcAddress("eglGetNextFrameIdANDROID");
    frame_timestamps = (PFNEGLGETFRAMETIMESTAMPSANDROIDPROC)eglGetProcAddress("eglGetFrameTimestampsANDROID");
    timestamp_supported =
        (PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC)eglGetProcAddress("eglGetFrameTimestampSupportedANDROID");
    compositor_timing = (PFNEGLGETCOMPOSITORTIMINGANDROIDPROC)eglGetProcAddress("eglGetCompositorTimingANDROID");
    return next_frame_id != NULL && frame_timestamps != NULL && timestamp_supported != NULL && compositor_timing != NULL;
}

static void take_surface(void) {
    EGLDisplay d = eglGetCurrentDisplay();
    EGLSurface s = eglGetCurrentSurface(EGL_DRAW);

    if (d == display && s == surface) {
        return;
    }
    display = d;
    surface = s;
    timed = d != EGL_NO_DISPLAY && s != EGL_NO_SURFACE && find_functions(d) &&
            eglSurfaceAttrib(d, s, EGL_TIMESTAMPS_ANDROID, EGL_TRUE) &&
            timestamp_supported(d, s, EGL_DISPLAY_PRESENT_TIME_ANDROID);
}

static int frame_id(Rs64PacingId *id) {
    EGLuint64KHR next = 0;

    take_surface();
    if (!timed) {
        return 0;
    }
    if (!next_frame_id(display, surface, &next)) {
        surface = EGL_NO_SURFACE;
        return 0;
    }
    id->frame = next;
    id->surface = surface;
    return 1;
}

static void ask_panel(EGLDisplay d, EGLSurface s) {
    static const EGLint interval = EGL_COMPOSITE_INTERVAL_ANDROID;
    EGLnsecsANDROID ns = 0;

    if (panel_surface != s) {
        panel_surface = s;
        panel_ns = 0;
    }
    if (compositor_timing(d, s, 1, &interval, &ns) && ns > 0) {
        panel_ns = (long long)ns;
    }
}

static int display_time(const Rs64PacingId *id, long long *ns) {
    static const EGLint wanted = EGL_DISPLAY_PRESENT_TIME_ANDROID;
    EGLnsecsANDROID value = EGL_TIMESTAMP_INVALID_ANDROID;
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLSurface s = (EGLSurface)id->surface;

    if (!frame_timestamps(d, s, id->frame, 1, &wanted, &value)) {
        return -1;
    }
    if (value == EGL_TIMESTAMP_PENDING_ANDROID) {
        return 0;
    }
    if (value <= 0) {
        return -1;
    }
    ask_panel(d, s);
    *ns = (long long)value;
    return 1;
}

static void periods(long long *panel, long long *callbacks) {
    *panel = panel_ns;
    *callbacks = rs64_vi_display_period();
}

static void *read_events(void *unused) {
    setpriority(PRIO_PROCESS, (id_t)gettid(), 10);
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        rs64_pacing_log_wait();
        rs64_pacing_log_drain();
    }
    return unused;
}

void rs64_pacing_log_install(void (*write)(const char *line)) {
    Rs64PacingSource source = {monotonic_ns, rs64_clock_paused_ns, periods, on_retrace, frame_id, display_time, write};

    write("pacing: log on\n");
    rs64_pacing_log_start(&source);
    reading = pthread_create(&reader, NULL, read_events, NULL) == 0;
    if (!reading) {
        write("pacing: no thread to read the log\n");
    }
}

static void to_stderr(const char *line) {
    fputs(line, stderr);
}

static void finish(void) {
    if (!reading) {
        return;
    }
    __atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
    rs64_pacing_log_wake();
    pthread_join(reader, NULL);
    rs64_pacing_log_total();
}

void rs64_pacing_log_from_env(void) {
    const char *v = getenv("RS64_PACING_LOG");

    if (v == NULL || strcmp(v, "1") != 0) {
        return;
    }
    rs64_pacing_log_install(to_stderr);
    atexit(finish);
}
