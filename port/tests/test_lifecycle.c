#include "PR/ultratypes.h"
#include <PR/os_thread.h>
#include <PR/os_message.h>
#include <PR/os_time.h>
#include <PR/mbi.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/app_pause.h"
#include "../src/audio/sink.h"
#include "../src/input/rumble.h"
#include "../src/lifecycle.h"
#include "../src/panel.h"
#include "../src/os/os_internal.h"
#include "fixtures.h"

static OSMesgQueue vi_queue;
static OSMesg vi_buf[1];
static OSMesgQueue sp;
static OSMesg sp_buf[8];
static OSMesgQueue never;
static OSMesg never_buf[1];
static OSMesgQueue wake_queue;
static OSMesg wake_buf[1];
static OSThread waker;
static int retraces;
static int woke;
static int hook_done;
static int got_sp;

static int load(int *p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void start_controller(void *(*controller)(void *)) {
    pthread_t t;
    if (pthread_create(&t, NULL, controller, NULL) != 0) {
        fail("no controller thread");
    }
    pthread_detach(t);
}

static void case_clock_frozen_while_paused(void) {
    OSTime t0;
    OSTime t1;
    OSTime t2;
    t0 = osGetTime();
    rs64_game_pause();
    if (!rs64_game_paused()) {
        fail("not paused after rs64_game_pause");
    }
    if (!rs64_audio_sink_paused()) {
        fail("audio not paused");
    }
    sleep_ms(200);
    rs64_game_resume();
    if (rs64_game_paused()) {
        fail("still paused after rs64_game_resume");
    }
    if (rs64_audio_sink_paused()) {
        fail("audio still paused");
    }
    t1 = osGetTime();
    if (t1 - t0 >= 937500) {
        fail("the clock advanced while paused");
    }
    sleep_ms(50);
    t2 = osGetTime();
    if (t2 - t1 < 1875000) {
        fail("the clock did not advance after resume");
    }
    exit(0);
}

static void *cycle_controller(void *unused) {
    int i;
    int before;
    for (i = 0; i < 100; i++) {
        rs64_game_pause();
        if (i == 50) {
            before = load(&retraces);
            rs64_os_post_mesg(&wake_queue, NULL, 0);
            sleep_ms(100);
            if (load(&retraces) != before || load(&woke) != 0) {
                fail("a game thread ran while paused");
            }
        }
        rs64_game_resume();
    }
    before = load(&retraces);
    sleep_ms(300);
    if (load(&retraces) <= before) {
        fail("retraces stopped after the last resume");
    }
    if (load(&woke) != 1) {
        fail("the woken game thread did not run after resume");
    }
    exit(0);
}

static void wakes(void *arg) {
    for (;;) {
        osRecvMesg(&wake_queue, NULL, OS_MESG_BLOCK);
        __atomic_add_fetch(&woke, 1, __ATOMIC_SEQ_CST);
    }
}

static void case_pause_resume_100_times(void) {
    osCreateMesgQueue(&vi_queue, vi_buf, 1);
    osCreateViManager(OS_PRIORITY_VIMGR);
    osViSetEvent(&vi_queue, NULL, 1);
    osCreateMesgQueue(&wake_queue, wake_buf, 1);
    osCreateThread(&waker, 2, wakes, NULL, NULL, 20);
    osStartThread(&waker);
    start_controller(cycle_controller);
    for (;;) {
        osRecvMesg(&vi_queue, NULL, OS_MESG_BLOCK);
        __atomic_add_fetch(&retraces, 1, __ATOMIC_SEQ_CST);
    }
}

static void hook_slow(OSTask *task) {
    sleep_ms(150);
    __atomic_store_n(&hook_done, 1, __ATOMIC_SEQ_CST);
}

static void *sp_controller(void *unused) {
    int i;
    sleep_ms(20);
    rs64_game_pause();
    if (!load(&hook_done)) {
        fail("pause returned with a task in flight");
    }
    sleep_ms(50);
    if (load(&got_sp)) {
        fail("a game thread ran while paused");
    }
    rs64_game_resume();
    for (i = 0; i < 1000 && !load(&got_sp); i++) {
        sleep_ms(1);
    }
    if (!load(&got_sp)) {
        fail("the game thread did not run after resume");
    }
    exit(0);
}

static void events_setup(void) {
    osCreateMesgQueue(&sp, sp_buf, 8);
    osCreateMesgQueue(&never, never_buf, 1);
    osSetEventMesg(OS_EVENT_SP, &sp, (OSMesg)0x81);
}

static void case_pause_waits_for_sp(void) {
    OSTask task;
    memset(&task, 0, sizeof(task));
    events_setup();
    rs64_gfx_task_hook = hook_slow;
    task.t.type = M_GFXTASK;
    osSpTaskLoad(&task);
    osSpTaskStartGo(&task);
    start_controller(sp_controller);
    osRecvMesg(&sp, NULL, OS_MESG_BLOCK);
    __atomic_store_n(&got_sp, 1, __ATOMIC_SEQ_CST);
    osRecvMesg(&never, NULL, OS_MESG_BLOCK);
}

static void case_pause_waits_for_audio_task(void) {
    OSTask task;
    memset(&task, 0, sizeof(task));
    events_setup();
    rs64_audio_task_hook = hook_slow;
    start_controller(sp_controller);
    task.t.type = M_AUDTASK;
    osSpTaskLoad(&task);
    osSpTaskStartGo(&task);
    osRecvMesg(&sp, NULL, OS_MESG_BLOCK);
    __atomic_store_n(&got_sp, 1, __ATOMIC_SEQ_CST);
    osRecvMesg(&never, NULL, OS_MESG_BLOCK);
}

static void *request_controller(void *unused) {
    int i;
    int before;
    for (i = 0; i < 1000 && !rs64_game_paused(); i++) {
        sleep_ms(1);
    }
    if (!rs64_game_paused()) {
        fail("a requested pause did not happen");
    }
    before = load(&retraces);
    sleep_ms(100);
    if (load(&retraces) != before) {
        fail("a game thread ran while paused");
    }
    rs64_game_request_pause(0);
    sleep_ms(300);
    if (rs64_game_paused() || load(&retraces) <= before) {
        fail("a requested resume did not happen");
    }
    exit(0);
}

static void case_request_pause_from_a_game_thread(void) {
    osCreateMesgQueue(&vi_queue, vi_buf, 1);
    osCreateViManager(OS_PRIORITY_VIMGR);
    osViSetEvent(&vi_queue, NULL, 1);
    start_controller(request_controller);
    rs64_game_request_pause(1);
    if (!rs64_game_pause_requested()) {
        fail("a pause request is not seen at once");
    }
    for (;;) {
        osRecvMesg(&vi_queue, NULL, OS_MESG_BLOCK);
        __atomic_add_fetch(&retraces, 1, __ATOMIC_SEQ_CST);
    }
}

static void *quiet_controller(void *unused) {
    sleep_ms(50);
    rs64_game_pause();
    sleep_ms(5600);
    rs64_game_resume();
    exit(0);
}

static void case_watchdog_quiet_while_paused(void) {
    events_setup();
    start_controller(quiet_controller);
    osRecvMesg(&never, NULL, OS_MESG_BLOCK);
}

static OSMesgQueue done_queue;
static OSMesg done_buf[1];
static OSMesgQueue big_vi_queue;
static OSMesg big_vi_buf[16];
static OSThread busy;
static int resumed;
static int holding;
static int holding_seen;
static int requests;
static int last_request;

static long long mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void *resume_later(void *unused) {
    sleep_ms(100);
    __atomic_store_n(&resumed, 1, __ATOMIC_SEQ_CST);
    rs64_game_resume();
    return NULL;
}

static void run_paused_first(void (*entry)(void)) {
    rs64_game_pause();
    start_controller(resume_later);
    rs64_os_run(entry);
}

static void signals_done(void *arg) {
    osSendMesg(&done_queue, NULL, OS_MESG_BLOCK);
}

static void case_pause_before_os_run(void) {
    if (!load(&resumed)) {
        fail("the game started while paused");
    }
    osCreateMesgQueue(&done_queue, done_buf, 1);
    osCreateThread(&waker, 2, signals_done, NULL, NULL, 20);
    osStartThread(&waker);
    osRecvMesg(&done_queue, NULL, OS_MESG_BLOCK);
    exit(0);
}

static void *restart_controller(void *unused) {
    unsigned long before;
    long long start;
    long long elapsed;
    unsigned long allowed;
    sleep_ms(50);
    rs64_game_pause();
    sleep_ms(300);
    before = rs64_vi_ticks();
    start = mono_ns();
    rs64_game_resume();
    sleep_ms(50);
    elapsed = mono_ns() - start;
    allowed = (unsigned long)(elapsed / 16666667LL) + 2;
    if (rs64_vi_ticks() - before > allowed) {
        fprintf(stderr, "%lu retraces in %lld ms after resume\n", rs64_vi_ticks() - before, elapsed / 1000000);
        fail("a burst of retraces after resume");
    }
    exit(0);
}

static void case_vi_restarts_after_resume(void) {
    osCreateMesgQueue(&big_vi_queue, big_vi_buf, 16);
    osCreateViManager(OS_PRIORITY_VIMGR);
    osViSetEvent(&big_vi_queue, NULL, 1);
    start_controller(restart_controller);
    for (;;) {
        osRecvMesg(&big_vi_queue, NULL, OS_MESG_BLOCK);
        __atomic_add_fetch(&retraces, 1, __ATOMIC_SEQ_CST);
    }
}

static void *late_tick(void *unused) {
    sleep_ms(150);
    rs64_vi_retrace();
    return NULL;
}

static void *stale_controller(void *unused) {
    int i;
    int before;
    sleep_ms(50);
    __atomic_store_n(&holding, 1, __ATOMIC_SEQ_CST);
    for (i = 0; i < 1000 && !load(&holding_seen); i++) {
        sleep_ms(1);
    }
    if (!load(&holding_seen)) {
        fail("the busy thread did not start holding");
    }
    start_controller(late_tick);
    rs64_game_pause();
    before = load(&retraces);
    rs64_game_resume();
    sleep_ms(50);
    if (load(&retraces) != before) {
        fail("a retrace from the pause arrived at resume");
    }
    exit(0);
}

static void holds(void *arg) {
    for (;;) {
        if (load(&holding)) {
            __atomic_store_n(&holding, 0, __ATOMIC_SEQ_CST);
            __atomic_store_n(&holding_seen, 1, __ATOMIC_SEQ_CST);
            sleep_ms(300);
        }
        osRecvMesg(&never, NULL, OS_MESG_NOBLOCK);
    }
}

static void case_no_stale_retrace_at_resume(void) {
    osCreateMesgQueue(&big_vi_queue, big_vi_buf, 16);
    osCreateMesgQueue(&never, never_buf, 1);
    osViSetEvent(&big_vi_queue, NULL, 1);
    osCreateThread(&busy, 3, holds, NULL, NULL, 10);
    osStartThread(&busy);
    start_controller(stale_controller);
    for (;;) {
        osRecvMesg(&big_vi_queue, NULL, OS_MESG_BLOCK);
        __atomic_add_fetch(&retraces, 1, __ATOMIC_SEQ_CST);
    }
}

static int no_thread(pthread_t *t, const pthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    return EAGAIN;
}

static void case_request_without_worker_runs_inline(void) {
    rs64_lifecycle_thread_create = no_thread;
    rs64_game_request_pause(1);
    if (!rs64_game_paused()) {
        fail("a request with no worker thread did not pause");
    }
    rs64_game_request_pause(0);
    if (rs64_game_paused()) {
        fail("a request with no worker thread did not resume");
    }
    exit(0);
}

static void case_request_without_worker_on_game_thread(void) {
    rs64_lifecycle_thread_create = no_thread;
    rs64_game_request_pause(1);
    sleep_ms(50);
    if (rs64_game_paused()) {
        fail("a game thread paused the game");
    }
    exit(0);
}

static int motor_seen = -1;

static void motor_sink(int on) {
    motor_seen = on;
}

static void case_rumble_stops_while_paused(void) {
    rs64_rumble_sink = motor_sink;
    rs64_rumble_set(1);
    if (motor_seen != 1) {
        fail("the motor did not start");
    }
    rs64_game_pause();
    if (motor_seen != 0) {
        fail("a pause left the motor running");
    }
    rs64_game_resume();
    if (motor_seen != 1) {
        fail("a resume did not restart the motor the game left on");
    }
    exit(0);
}

static void hook_forever(OSTask *task) {
    for (;;) {
        sleep_ms(1000);
    }
}

static long long hush_mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void *hush_controller(void *unused) {
    long long start;
    sleep_ms(50);
    start = hush_mono_ns();
    rs64_game_hush();
    if (hush_mono_ns() - start > 200000000LL) {
        fail("hushing waited for the game");
    }
    if (!rs64_audio_sink_paused()) {
        fail("hushing left the sound playing");
    }
    if (motor_seen != 0) {
        fail("hushing left the motor running");
    }
    rs64_game_resume();
    if (rs64_audio_sink_paused()) {
        fail("a resume after a hush with no pause left the sound off");
    }
    if (motor_seen != 1) {
        fail("a resume after a hush with no pause left the motor off");
    }
    exit(0);
}

static void case_hush_does_not_wait_for_the_game(void) {
    OSTask task;
    memset(&task, 0, sizeof(task));
    events_setup();
    rs64_rumble_sink = motor_sink;
    rs64_rumble_set(1);
    rs64_gfx_task_hook = hook_forever;
    task.t.type = M_GFXTASK;
    osSpTaskLoad(&task);
    osSpTaskStartGo(&task);
    start_controller(hush_controller);
    osRecvMesg(&never, NULL, OS_MESG_BLOCK);
}

static void run_without_os(void (*entry)(void)) {
    entry();
}

static void tap_select(void) {
    RS64InputState in;
    memset(&in, 0, sizeof(in));
    in.buttons = RS64_PAD_BACK;
    rs64_panel_input(&in);
    in.buttons = 0;
    rs64_panel_input(&in);
}

static void case_the_panel_goes_straight_back_to_flight(void) {
    rs64_lifecycle_thread_create = no_thread;
    rs64_app_pause_take(0);
    tap_select();
    if (!rs64_panel_open() || !rs64_game_paused()) {
        fail("opening the panel did not stop the game");
    }
    tap_select();
    if (rs64_panel_open() || rs64_game_paused()) {
        fail("closing the panel did not start the game again");
    }
    if (rs64_app_pause_take(1)) {
        fail("the panel asked the mission for its pause menu");
    }
    exit(0);
}

static void case_a_preview_runs_without_sound(void) {
    rs64_lifecycle_thread_create = no_thread;
    rs64_rumble_sink = motor_sink;
    rs64_rumble_set(1);
    rs64_game_request_pause(1);
    rs64_game_request_preview();
    if (rs64_game_paused() || rs64_game_pause_requested()) {
        fail("the preview did not start the game");
    }
    if (!rs64_audio_sink_paused() || motor_seen != 0) {
        fail("the preview can be heard or felt");
    }
    rs64_game_request_pause(1);
    if (!rs64_game_paused()) {
        fail("the game did not stop after the preview");
    }
    rs64_game_request_preview();
    rs64_game_request_pause(0);
    if (rs64_game_paused() || rs64_audio_sink_paused() || motor_seen != 1) {
        fail("going on from a preview left the sound or the motor off");
    }
    exit(0);
}

struct test_case {
    const char *name;
    void (*entry)(void);
    int os;
    int slow;
};

static const struct test_case cases[] = {
    {"clock_frozen_while_paused", case_clock_frozen_while_paused, 0},
    {"pause_resume_100_times", case_pause_resume_100_times, 1},
    {"pause_waits_for_sp", case_pause_waits_for_sp, 1},
    {"pause_waits_for_audio_task", case_pause_waits_for_audio_task, 1},
    {"request_pause_from_a_game_thread", case_request_pause_from_a_game_thread, 1},
    {"watchdog_quiet_while_paused", case_watchdog_quiet_while_paused, 1, 1},
    {"pause_before_os_run", case_pause_before_os_run, 2},
    {"vi_restarts_after_resume", case_vi_restarts_after_resume, 1},
    {"no_stale_retrace_at_resume", case_no_stale_retrace_at_resume, 1},
    {"request_without_worker_runs_inline", case_request_without_worker_runs_inline, 0},
    {"request_without_worker_on_game_thread", case_request_without_worker_on_game_thread, 1},
    {"rumble_stops_while_paused", case_rumble_stops_while_paused, 0},
    {"hush_does_not_wait_for_the_game", case_hush_does_not_wait_for_the_game, 1},
    {"a_preview_runs_without_sound", case_a_preview_runs_without_sound, 0},
    {"the_panel_goes_straight_back_to_flight", case_the_panel_goes_straight_back_to_flight, 0},
};

static void run_case(const void *arg) {
    const struct test_case *c = arg;
    if (c->os == 2) {
        run_paused_first(c->entry);
    } else if (c->os) {
        rs64_os_run(c->entry);
    } else {
        run_without_os(c->entry);
    }
}

int main(int argc, char **argv) {
    size_t i;
    int failures = 0;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (argc > 1 ? strcmp(argv[1], cases[i].name) != 0 : cases[i].slow) {
            continue;
        }
        failures += fx_fork_case(cases[i].name, cases[i].slow ? 9 : 5, run_case, &cases[i]);
    }
    if (failures == 0) {
        printf("test_lifecycle: ok\n");
    }
    return failures != 0;
}
