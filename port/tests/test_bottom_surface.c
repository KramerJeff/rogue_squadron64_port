#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <PR/ultratypes.h>

#include "../src/bottom/placement.h"
#include "../src/settings.h"
#include "../src/gles/gles.h"
#include "../src/overlay.h"
#include "../src/perf.h"
#include "../src/present.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

static int forbidden;
static int violations;
static int readies;
static int opens;
static int closes;
static int shows;
static int showing;
static int show_hold_ms;
static int show_done_before_close;
static int open_while_top_lost;
static int top_lost;
static void *opened;
static pthread_mutex_t fake_lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64BottomState fake;
static Rs64GfxFrame frame;
static int target_dummy;
static int win_a;
static int win_b;
static int win_c;

static int load(int *p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void store(int *p, int v) {
    __atomic_store_n(p, v, __ATOMIC_SEQ_CST);
}

static void bump(int *p) {
    __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST);
}

static void gl_used(void) {
    if (load(&forbidden)) {
        bump(&violations);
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
    return 0;
}

void rs64_gles_draw_frame(const Rs64GfxFrame *f) {
    gl_used();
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
    return (Rs64GlesTarget *)&target_dummy;
}

void rs64_gles_draw_frame_to(Rs64GlesTarget *t, const Rs64GfxFrame *f) {
    gl_used();
}

void rs64_gles_target_read_rgba(Rs64GlesTarget *t, u8 *out) {
    gl_used();
}

unsigned int rs64_gles_target_framebuffer(const Rs64GlesTarget *t) {
    return 7;
}

void rs64_game_request_preview(void) {
}

void rs64_game_request_pause(int pause) {
}

void rs64_exit(int code) {
    exit(code);
}

static int fake_latest(Rs64BottomState *out) {
    pthread_mutex_lock(&fake_lock);
    *out = fake;
    pthread_mutex_unlock(&fake_lock);
    return (int)out->sequence;
}

static Rs64BottomState built;
static int builds;
static Rs64BottomState game;
static int hud_dummy;

static void fake_build(const Rs64BottomState *s, Rs64GfxFrame *f) {
    built = *s;
    builds++;
}

void rs64_bottom_read_game(void *hud, void *radar, Rs64BottomState *out) {
    *out = game;
}

void rs64_bottom_art_prepare_on_game_thread(const u16 *texture_ids, int count) {
}

void rs64_bottom_art_reset(void) {
}

u32 rs64_bottom_art_version(void) {
    return 0;
}

static void next_snapshot(void) {
    pthread_mutex_lock(&fake_lock);
    fake.in_mission = 1;
    fake.sequence++;
    pthread_mutex_unlock(&fake_lock);
}

static void fake_ready(void) {
    bump(&readies);
}

static int fake_open(void *window) {
    if (load(&top_lost)) {
        bump(&open_while_top_lost);
    }
    bump(&opens);
    opened = window;
    return 0;
}

static void fake_show(unsigned int framebuffer, int width, int height) {
    gl_used();
    if (framebuffer != 7 || width != 1240 || height != 1080) {
        fprintf(stderr, "FAIL show got framebuffer %u size %dx%d\n", framebuffer, width, height);
        failures++;
    }
    store(&showing, 1);
    if (load(&show_hold_ms) > 0) {
        sleep_ms(load(&show_hold_ms));
    }
    store(&showing, 0);
    bump(&shows);
}

static void fake_close(void) {
    store(&show_done_before_close, !load(&showing));
    bump(&closes);
    opened = NULL;
}

static const Rs64BottomSurfaceOps ops = {fake_ready, fake_open, fake_show, fake_close};

static int show_frame(void) {
    u32 want = rs64_present_presented() + 1;
    long long until = now_ms() + 2000;

    rs64_present_submit(&frame);
    rs64_present_show(0);
    while (now_ms() < until) {
        if (rs64_present_presented() >= want) {
            return 1;
        }
        sleep_ms(1);
    }
    return 0;
}

static int wait_for(int *p, int value, int ms) {
    long long until = now_ms() + ms;
    while (load(p) < value && now_ms() < until) {
        show_frame();
    }
    show_frame();
    return load(p) >= value;
}

static int on_bottom(void) {
    return rs64_hud_on_bottom(RS64_HUD_RADAR) && rs64_hud_on_bottom(RS64_HUD_SHIELDS) &&
           rs64_hud_on_bottom(RS64_HUD_LIVES) && rs64_hud_on_bottom(RS64_HUD_WEAPON) &&
           !rs64_hud_on_top(RS64_HUD_RADAR) && !rs64_hud_on_top(RS64_HUD_WEAPON);
}

static int on_top(void) {
    return !rs64_hud_on_bottom(RS64_HUD_RADAR) && !rs64_hud_on_bottom(RS64_HUD_SHIELDS) &&
           rs64_hud_on_top(RS64_HUD_RADAR) && rs64_hud_on_top(RS64_HUD_SHIELDS) && rs64_hud_on_top(RS64_HUD_LIVES) &&
           rs64_hud_on_top(RS64_HUD_WEAPON);
}

TEST(no_surface_keeps_the_items_on_top) {
    int i;

    for (i = 0; i < 3; i++) {
        next_snapshot();
        check(show_frame(), "no surface: frame shown");
    }
    check(load(&readies) == 1, "no surface: the bottom is told once that the window exists");
    check(load(&opens) == 0, "no surface: nothing opened");
    check(load(&shows) == 0, "no surface: nothing shown");
    check(on_top(), "no surface: the items stay on top");
}

TEST(lost_bottom_falls_back_to_top_the_same_frame) {
    int before;

    rs64_present_bottom_surface_window(&win_a);
    next_snapshot();
    check(wait_for(&opens, 1, 1000), "lost_bottom: the surface that arrived after start is opened");
    check(opened == &win_a, "lost_bottom: the window given is the one opened");
    check(on_bottom(), "lost_bottom: the items move to the bottom once it is open");
    next_snapshot();
    check(wait_for(&shows, 1, 1000), "lost_bottom: a new snapshot is shown on the bottom");
    rs64_present_bottom_surface_window(NULL);
    check(on_top(), "lost_bottom: the items are back on top as soon as the surface is lost");
    check(load(&closes) == 1, "lost_bottom: the surface is let go before the call returns");
    before = load(&shows);
    next_snapshot();
    check(show_frame() && show_frame(), "lost_bottom: frames shown while lost");
    check(load(&shows) == before, "lost_bottom: nothing shown on a lost bottom");
    check(on_top(), "lost_bottom: the items stay on top");
}

TEST(restored_bottom_takes_the_items_back) {
    int round;

    for (round = 0; round < 3; round++) {
        int o = load(&opens);
        int s = load(&shows);
        int c = load(&closes);
        void *win = round % 2 == 0 ? (void *)&win_b : (void *)&win_a;

        rs64_present_bottom_surface_window(win);
        next_snapshot();
        check(wait_for(&opens, o + 1, 1000), "restored_bottom: the new surface is opened");
        check(opened == win, "restored_bottom: the new window is the one opened");
        check(on_bottom(), "restored_bottom: the items move back to the bottom");
        next_snapshot();
        check(wait_for(&shows, s + 1, 1000), "restored_bottom: the bottom is shown again");
        rs64_present_bottom_surface_window(NULL);
        check(load(&closes) == c + 1, "restored_bottom: each loss lets go once");
        check(on_top(), "restored_bottom: each loss puts the items back on top");
    }
    round = load(&opens);
    rs64_present_bottom_surface_window(&win_c);
    check(wait_for(&opens, round + 1, 1000) && on_bottom(), "restored_bottom: back on the bottom for the next case");
}

static void *lose_bottom(void *unused) {
    rs64_present_bottom_surface_window(NULL);
    return NULL;
}

TEST(lost_during_draw_waits_for_the_draw) {
    pthread_t t;
    int s = load(&shows);
    int c = load(&closes);
    long long start;

    check(opened == &win_c, "lost_during_draw: the bottom is open");
    store(&show_hold_ms, 150);
    next_snapshot();
    rs64_present_submit(&frame);
    rs64_present_show(0);
    start = now_ms();
    while (!load(&showing) && now_ms() - start < 1000) {
        sleep_ms(1);
    }
    check(load(&showing), "lost_during_draw: the bottom draw starts");
    pthread_create(&t, NULL, lose_bottom, NULL);
    pthread_join(t, NULL);
    check(load(&shows) == s + 1, "lost_during_draw: the loss waits for the draw in flight");
    check(load(&closes) == c + 1, "lost_during_draw: the surface is let go before the call returns");
    check(load(&show_done_before_close), "lost_during_draw: the surface is let go only after the draw");
    store(&show_hold_ms, 0);
    check(on_top(), "lost_during_draw: the items are back on top");
}

TEST(top_lost_and_bottom_lost_both_stop_drawing) {
    int o = load(&opens);
    int i;

    rs64_present_bottom_surface_window(&win_a);
    check(wait_for(&opens, o + 1, 1000) && on_bottom(), "both_lost: the bottom is open first");
    store(&top_lost, 1);
    rs64_present_surface_lost();
    rs64_present_bottom_surface_window(NULL);
    check(on_top(), "both_lost: the items are on top with both surfaces lost");
    o = load(&opens);
    rs64_present_bottom_surface_window(&win_b);
    store(&forbidden, 1);
    for (i = 0; i < 5; i++) {
        next_snapshot();
        rs64_present_submit(&frame);
        rs64_present_show(0);
    }
    sleep_ms(60);
    check(load(&violations) == 0, "both_lost: no GL call and no bottom show with the top lost");
    check(load(&opens) == o, "both_lost: a bottom surface given while the top is lost waits for the top");
    check(load(&open_while_top_lost) == 0, "both_lost: nothing opened while the top is lost");
    check(on_top(), "both_lost: the items stay on top while the bottom is not open");
    store(&forbidden, 0);
    store(&top_lost, 0);
    rs64_present_surface_restored();
    next_snapshot();
    check(wait_for(&opens, o + 1, 1000), "both_lost: the bottom opens once the top is back");
    check(opened == &win_b, "both_lost: the latest window is opened");
    check(on_bottom(), "both_lost: the items move to the bottom again");
    rs64_present_bottom_surface_window(NULL);
    check(on_top(), "both_lost: and back on top when it goes");
}

TEST(a_changed_setting_waits_for_the_top_surface) {
    int o = load(&opens);
    int shown;

    rs64_present_bottom_surface_window(&win_a);
    check(wait_for(&opens, o + 1, 1000) && on_bottom(), "setting_change: the bottom is open");
    next_snapshot();
    check(show_frame() && show_frame(), "setting_change: the bottom is drawn");
    rs64_present_surface_lost();
    store(&forbidden, 1);
    shown = load(&shows);
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_OFF);
    sleep_ms(60);
    check(load(&violations) == 0 && load(&shows) == shown, "setting_change: nothing drawn with the top lost");
    store(&forbidden, 0);
    rs64_present_surface_restored();
    check(wait_for(&shows, shown + 1, 1000), "setting_change: the bottom follows once the top is back");
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_ON);
    rs64_present_bottom_surface_window(NULL);
}

static unsigned long long rebuilds_after_frame(void) {
    show_frame();
    return rs64_perf_last()->counter[RS64_PERF_BOTTOM_REBUILDS];
}

static unsigned long long run_frames(int n) {
    unsigned long long total = 0;
    int i;

    for (i = 0; i < n; i++) {
        rs64_bottom_capture(&hud_dummy, NULL);
        total += rebuilds_after_frame();
    }
    return total + rebuilds_after_frame();
}

TEST(identical_frames_rebuild_the_bottom_once) {
    unsigned long long rebuilt;
    int o = load(&opens);
    int b;

    rs64_present_bottom_surface_window(&win_a);
    check(wait_for(&opens, o + 1, 1000) && on_bottom(), "identical_frames: the bottom is open");
    rs64_present_bottom_source(rs64_bottom_latest, fake_build);
    rs64_perf_enable(1);
    rebuilds_after_frame();
    rebuilds_after_frame();
    memset(&game, 0, sizeof(game));
    game.in_mission = 1;
    game.shield_upper = RS64_RGBA(0x4F, 0xD9, 0x26, 0xB9);
    game.has_weapon = 1;
    game.weapon_id = 0;
    game.lives = 3;
    rebuilt = run_frames(60);
    checkf(rebuilt == 1, "identical_frames: 60 identical frames rebuild once, got %llu", rebuilt);
    b = builds;
    rebuilt = run_frames(60);
    checkf(rebuilt == 0, "identical_frames: 60 more identical frames rebuild nothing, got %llu", rebuilt);
    check(builds == b, "identical_frames: nothing built");
    game.shield_upper = RS64_RGBA(0xEA, 0x00, 0x00, 0x40);
    rebuilt = run_frames(30);
    checkf(rebuilt == 1, "identical_frames: a shield change rebuilds once, got %llu", rebuilt);
    check(built.shield_upper == RS64_RGBA(0xEA, 0x00, 0x00, 0x40), "identical_frames: the rebuild shows the new shields");
    game.weapon_id = 2;
    rebuilt = run_frames(30);
    checkf(rebuilt == 1, "identical_frames: a weapon switch rebuilds once, got %llu", rebuilt);
    check(built.weapon_id == 2, "identical_frames: the rebuild shows the new weapon");
    rs64_perf_enable(0);
    rs64_present_bottom_source(fake_latest, fake_build);
    rs64_present_bottom_surface_window(NULL);
    check(on_top(), "identical_frames: back on top when the bottom goes");
}

int main(void) {
    memset(&frame, 0, sizeof(frame));
    rs64_present_bottom_source(fake_latest, fake_build);
    rs64_present_bottom_enable(1);
    rs64_present_bottom_surface_ops(&ops);
    if (rs64_present_start(RS64_PRESENT_OFFSCREEN, 0, 0) != RS64_PRESENT_OFFSCREEN) {
        fprintf(stderr, "FAIL the stub present thread starts\n");
        return 1;
    }
    _exit(rs64_test_run());
}
