#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <PR/ultratypes.h>

#include "../src/gles/gles.h"
#include "../src/overlay.h"
#include "../src/present.h"
#include "../src/settings.h"
#include "../src/present_events.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

static int forbidden;
static int violations;
static int draws;
static int warmed;
static int warmed_late;
static int warmed_sun;
static int drawing;
static int hold_ms;
static int hold_forever;
static int release_hold;
static int draw_done;

static int load(int *p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void store(int *p, int v) {
    __atomic_store_n(p, v, __ATOMIC_SEQ_CST);
}

static void gl_used(void) {
    if (load(&forbidden)) {
        __atomic_add_fetch(&violations, 1, __ATOMIC_SEQ_CST);
    }
}

int rs64_gles_offscreen_init(int width, int height) {
    return 0;
}

int rs64_gles_target_init(int width, int height) {
    gl_used();
    return 0;
}

int rs64_gles_window_bind(void) {
    gl_used();
    return 0;
}

void rs64_gles_warm_dome(void) {
}

int rs64_gles_warm_buildings(int sun) {
    gl_used();
    return 0;
}

int rs64_gles_warm_sky(void) {
    return 0;
}

void rs64_gles_set_hills(int on) {
}

void rs64_trench_set(int on) {
}

int rs64_trench_sun(float out[3]) {
    return 0;
}

void rs64_gles_set_land(int on) {
}

int rs64_gles_warm_land(int sun) {
    return 0;
}

int rs64_gles_warm_lamps(int sun) {
    return 0;
}

int rs64_gles_warm_shaders(int sun) {
    gl_used();
    if (sun) {
        __atomic_add_fetch(&warmed_sun, 1, __ATOMIC_SEQ_CST);
        return 0;
    }
    __atomic_add_fetch(&warmed, 1, __ATOMIC_SEQ_CST);
    store(&warmed_late, load(&draws) != 0);
    return 0;
}

void rs64_gles_draw_frame(const Rs64GfxFrame *f) {
    gl_used();
    store(&draw_done, 0);
    store(&drawing, 1);
    if (load(&hold_forever)) {
        while (!load(&release_hold)) {
            sleep_ms(5);
        }
    } else if (load(&hold_ms) > 0) {
        sleep_ms(load(&hold_ms));
    }
    store(&drawing, 0);
    store(&draw_done, 1);
    __atomic_add_fetch(&draws, 1, __ATOMIC_SEQ_CST);
}

void rs64_gles_read_rgba(u8 *out) {
    gl_used();
    memset(out, 0, 320 * 240 * 4);
}

void rs64_gles_size(int *width, int *height) {
    *width = 320;
    *height = 240;
}

unsigned int rs64_gles_framebuffer(void) {
    return 1;
}

void rs64_gles_context_lost(void) {
}

int rs64_gles_supersample_set(int on) {
    (void)on;
    return 0;
}

int rs64_gles_msaa_set(int setting) {
    (void)setting;
    return 0;
}

void rs64_gles_set_widescreen(int on) {
    (void)on;
}

void rs64_gles_set_sharp_textures(int on) {
    (void)on;
}

void rs64_gles_set_grading(int on) {
    (void)on;
}

void rs64_gles_set_glow(int strength) {
    (void)strength;
}

int rs64_gles_sun_works(void) {
    return 1;
}

unsigned int rs64_gles_generation(void) {
    return 0;
}

Rs64GlesTarget *rs64_gles_target_create(int width, int height) {
    gl_used();
    return NULL;
}

void rs64_gles_draw_frame_to(Rs64GlesTarget *t, const Rs64GfxFrame *f) {
    gl_used();
}

void rs64_gles_target_read_rgba(Rs64GlesTarget *t, u8 *out) {
    gl_used();
}

unsigned int rs64_gles_target_framebuffer(const Rs64GlesTarget *t) {
    return 0;
}

void rs64_game_request_preview(void) {
}

void rs64_game_request_pause(int pause) {
}

static int exit_expected;
static int exited;

void rs64_exit(int code) {
    if (load(&exit_expected)) {
        store(&exited, 1);
        for (;;) {
            sleep_ms(1000);
        }
    }
    exit(code);
}

static Rs64GfxFrame frame;

static void submit_and_show(void) {
    rs64_present_frame_sent();
    rs64_present_submit(&frame);
    rs64_present_show(0);
}

static int wait_for(int *p, int value, int ms) {
    long long until = now_ms() + ms;
    while (load(p) != value && now_ms() < until) {
        sleep_ms(1);
    }
    return load(p) == value;
}

static int wait_presented_above(u32 n, int ms) {
    long long until = now_ms() + ms;
    while (rs64_present_presented() <= n && now_ms() < until) {
        sleep_ms(1);
    }
    return rs64_present_presented() > n;
}

static pthread_t ran_on;
static int runs;

static int note_thread(void *arg) {
    ran_on = pthread_self();
    __atomic_add_fetch(&runs, 1, __ATOMIC_SEQ_CST);
    return *(int *)arg;
}

TEST(run_happens_on_the_present_thread) {
    int answer = 42;

    check(rs64_present_run(note_thread, &answer) == 42, "run: the result comes back to the caller");
    check(load(&runs) == 1, "run: the function runs once");
    check(!pthread_equal(ran_on, pthread_self()), "run: the function runs on the present thread");
}

TEST(handshake_waits_for_draw) {
    store(&hold_ms, 150);
    submit_and_show();
    check(wait_for(&drawing, 1, 1000), "handshake: the draw starts");
    rs64_present_surface_lost();
    check(load(&draw_done), "handshake: losing the surface waits for the draw in flight");
    store(&hold_ms, 0);
}

TEST(shaders_are_warmed_once_before_the_first_picture) {
    check(load(&draws) > 0 && load(&warmed) == 1, "warm shaders: once, however many pictures are drawn");
    check(!load(&warmed_late), "warm shaders: before the first picture");
}

TEST(nothing_drawn_while_lost) {
    u32 shown = rs64_present_presented();
    int before = load(&draws);
    int i;

    store(&forbidden, 1);
    for (i = 0; i < 5; i++) {
        submit_and_show();
    }
    check(rs64_present_write_screenshot("/nonexistent/x.png") != 0, "swap skip: no screenshot while lost");
    check(rs64_present_run(note_thread, &before) == -1 && load(&runs) == 1, "swap skip: nothing runs while lost");
    sleep_ms(50);
    check(load(&violations) == 0, "swap skip: no GL call after the surface is lost");
    check(load(&draws) == before, "swap skip: no frame drawn while lost");
    check(rs64_present_presented() == shown, "swap skip: no frame shown while lost");
    store(&forbidden, 0);
}

TEST(drawn_again_after_restore) {
    u32 shown = rs64_present_presented();

    rs64_present_surface_restored();
    submit_and_show();
    check(wait_presented_above(shown, 1000), "restore: frames are shown again");
}

static int events[32];
static int event_count;

static void note_event(int event) {
    int at = __atomic_fetch_add(&event_count, 1, __ATOMIC_SEQ_CST);

    if (at < 32) {
        store(&events[at], event);
    }
}

TEST(sun_shaders_are_warmed_once_when_sun_shadows_come_on) {
    int i;

    check(load(&warmed_sun) == 0, "warm shaders: no sun shaders while sun shadows are off");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    for (i = 0; i < 3; i++) {
        int before = load(&draws);

        submit_and_show();
        check(wait_for(&draws, before + 1, 1000), "warm shaders: a picture is drawn at REMASTER");
    }
    check(load(&warmed_sun) == 1, "warm shaders: the sun shaders once, when sun shadows come on");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_N64);
}

TEST(the_show_hook_follows_each_frame) {
    int answer = 7;
    int tries;

    check(rs64_present_show_hook == NULL, "show hook: NULL until debug code sets it");
    store(&event_count, 0);
    rs64_present_run(note_thread, &answer);
    rs64_present_show_hook = note_event;
    submit_and_show();
    rs64_present_run(note_thread, &answer);
    submit_and_show();
    rs64_present_run(note_thread, &answer);
    check(load(&event_count) == 4, "show hook: two events for each frame");
    check(load(&events[0]) == RS64_SHOW_ASKED && load(&events[1]) == RS64_SHOW_NO_WINDOW,
          "show hook: the game asks, then the frame is out, without a window");
    check(load(&events[2]) == RS64_SHOW_ASKED && load(&events[3]) == RS64_SHOW_NO_WINDOW, "show hook: and again");
    rs64_present_surface_lost();
    submit_and_show();
    check(load(&event_count) == 6 && load(&events[4]) == RS64_SHOW_ASKED && load(&events[5]) == RS64_SHOW_LOST,
          "show hook: a frame asked for while the surface is lost is lost");
    rs64_present_show_hook = NULL;
    rs64_present_surface_restored();
    for (tries = 0; tries < 100 && rs64_present_run(note_thread, &answer) != answer; tries++) {
        sleep_ms(1);
    }
    check(tries < 100, "show hook: the present thread has the surface back");
}

static int submits_done;

static void *game_frames(void *unused) {
    int i;
    for (i = 0; i < 40; i++) {
        submit_and_show();
    }
    store(&submits_done, 1);
    return NULL;
}

TEST(held_present_thread) {
    pthread_t game;
    long long start;
    u32 shown;

    store(&hold_forever, 1);
    submit_and_show();
    check(wait_for(&drawing, 1, 1000), "held: the present thread is held in a draw");
    start = now_ms();
    rs64_present_surface_lost();
    check(now_ms() - start < 1000, "held: losing the surface returns while the present thread is held");
    pthread_create(&game, NULL, game_frames, NULL);
    pthread_detach(game);
    check(wait_for(&submits_done, 1, 2000), "held: the game keeps submitting frames while the present thread is held");
    shown = rs64_present_presented();
    store(&hold_forever, 0);
    store(&release_hold, 1);
    sleep_ms(50);
    store(&release_hold, 0);
    rs64_present_surface_restored();
    submit_and_show();
    check(wait_presented_above(shown, 1000), "held: frames are shown again once the thread lets go and the surface is back");
}

TEST(exit_waits_for_the_picture_of_the_frame_it_was_asked_for) {
    const char *path = "test_present_lifecycle_exit.png";
    u32 before = rs64_present_presented();
    int drawn;

    store(&hold_forever, 1);
    submit_and_show();
    check(wait_for(&drawing, 1, 1000), "exit: the present thread is held in a draw");
    drawn = load(&draws);
    rs64_present_show(0);
    check(!rs64_present_frame_sent(), "exit: a frame sent before the exit was asked for does not stop the game");
    store(&exit_expected, 1);
    rs64_present_screenshot_at_exit(path);
    check(rs64_present_exit_after_frames(2), "exit: a screenshot arms the exit");
    store(&hold_forever, 0);
    store(&release_hold, 1);
    rs64_present_submit(&frame);
    rs64_present_show(0);
    rs64_present_show(0);
    rs64_present_show(0);
    check(!rs64_present_frame_sent(), "exit: the game goes on after the first new frame");
    rs64_present_submit(&frame);
    rs64_present_show(0);
    check(wait_presented_above(before + 5, 1000), "exit: the old frames and one new frame are shown");
    sleep_ms(50);
    check(!load(&exited), "exit: shows and older frames do not count");
    check(rs64_present_frame_sent(), "exit: the game stops at the second new frame");
    rs64_present_submit(&frame);
    check(wait_for(&exited, 1, 1000), "exit: drawing the second new frame ends the run");
    check(load(&draws) == drawn + 4, "exit: no later frame is drawn");
    remove(path);
}

int main(void) {
    memset(&frame, 0, sizeof(frame));
    if (rs64_present_start(RS64_PRESENT_OFFSCREEN, 0, 0) != RS64_PRESENT_OFFSCREEN) {
        fprintf(stderr, "FAIL the stub present thread starts\n");
        return 1;
    }
    _exit(rs64_test_run());
}
