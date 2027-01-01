#define _GNU_SOURCE
#include <sched.h>

#include <SDL.h>
#include <stdio.h>

#include "../app_start.h"
#include "bottom_surface.h"
#include "input/pads.h"
#include "input/rumble.h"
#include "jni_bridge.h"
#include "present_events.h"
#include "fast_cores.h"
#include "frame_rate.h"
#include "perf_log.h"
#include "run_log.h"
#include "rs64_native.h"
#include "text_entry.h"

#ifdef RS64_PACING_LOG
#include <android/log.h>

#include "debug/pacing_log.h"

static void pacing_line(const char *line) {
    __android_log_write(ANDROID_LOG_INFO, "rs64-pacing", line);
    fputs(line, stderr);
}
#endif

static const Rs64AppHooks hooks = {rs64_android_request_relaunch, rs64_android_fatal, rs64_android_rom_rejected};

static void rumble(int on) {
    rs64_rumble_route(on, rs64_input_rumble, rs64_android_vibrate);
}

static int choose_cores(int tid, unsigned cores) {
    cpu_set_t set;
    int i;

    CPU_ZERO(&set);
    for (i = 0; i < 32; i++) {
        if (cores & (1u << i)) {
            CPU_SET(i, &set);
        }
    }
    return sched_setaffinity(tid, sizeof(set), &set);
}

static void pump(void) {
    SDL_Event e;

    rs64_text_entry_follow();
    if (!SDL_WaitEventTimeout(&e, 100)) {
        return;
    }
    do {
        if (e.type == SDL_QUIT) {
            rs64_exit(0);
        }
        rs64_text_entry_event(&e);
        rs64_present_app_event(e.type);
    } while (SDL_PollEvent(&e));
}

static void open_run_log(void) {
    const char *files = SDL_AndroidGetInternalStoragePath();
    char dir[1024];

    if (files != NULL && snprintf(dir, sizeof(dir), "%s/logs", files) < (int)sizeof(dir)) {
        rs64_run_log_open(dir);
        rs64_perf_log_set_dir(dir);
    }
}

int SDL_main(int argc, char **argv) {
    open_run_log();
#ifdef RS64_PACING_LOG
    rs64_pacing_log_install(pacing_line);
#endif
    rs64_app_hooks_set(&hooks);
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "1");
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE_PAUSEAUDIO, "1");
    if (SDL_Init(SDL_INIT_EVENTS | SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        rs64_android_fatal(SDL_GetError());
        return 2;
    }
    rs64_input_internal_pads = rs64_android_internal_pads;
    rs64_rumble_sink = rumble;
    rs64_device_battery = rs64_android_battery;
    rs64_fast_cores_start("/sys/devices/system/cpu", rs64_frame_rate_in_flight, choose_cores);
    rs64_android_bottom_start();
    return rs64_app_run_beside(rs64_main, argc, argv, pump);
}
