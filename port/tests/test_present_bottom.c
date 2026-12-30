#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/bottom/page.h"
#include "../src/bottom/placement.h"
#include "../src/png.h"
#include "../src/present.h"
#include "../src/settings.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static pthread_mutex_t fake_lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64BottomState fake;
static int builds;
static Rs64GfxFrame top_frame;

static int fake_latest(Rs64BottomState *out) {
    pthread_mutex_lock(&fake_lock);
    *out = fake;
    pthread_mutex_unlock(&fake_lock);
    return (int)out->sequence;
}

static void fill(Rs64GfxFrame *f, int w, int h, u8 g) {
    float corners[6][2] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d;
    Rs64GfxVertex *v;
    int i;

    corners[1][0] = (float)w;
    corners[2][0] = (float)w;
    corners[2][1] = (float)h;
    corners[4][0] = (float)w;
    corners[4][1] = (float)h;
    corners[5][1] = (float)h;
    rs64_gfx_frame_reset(f);
    f->width = (u32)w;
    f->height = (u32)h;
    f->cimg = 0;
    d = rs64_gfx_frame_add_draw(f);
    memset(d, 0, sizeof(*d));
    d->othermode_h = G_CYC_1CYCLE;
    d->othermode_l = G_RM_OPA_SURF | G_RM_OPA_SURF2;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->screen_space = 1;
    d->first_vertex = 0;
    d->vertex_count = 6;
    v = rs64_gfx_frame_add_vertices(f, 6);
    for (i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = corners[i][0];
        v[i].y = corners[i][1];
        v[i].w = 1;
        v[i].g = g;
        v[i].a = 255;
    }
}

static void fake_build(const Rs64BottomState *s, Rs64GfxFrame *f) {
    __atomic_add_fetch(&builds, 1, __ATOMIC_SEQ_CST);
    fill(f, 1240, 1080, s->in_mission ? 255 : 0);
}

static int built(void) {
    return __atomic_load_n(&builds, __ATOMIC_SEQ_CST);
}

static void set_state(int in_mission, u32 sequence) {
    pthread_mutex_lock(&fake_lock);
    fake.in_mission = in_mission;
    fake.sequence = sequence;
    pthread_mutex_unlock(&fake_lock);
}

static int show_frame(void) {
    u32 want = rs64_present_presented() + 1;
    int i;

    fill(&top_frame, 320, 240, 255);
    rs64_present_submit(&top_frame);
    rs64_present_show(0);
    for (i = 0; i < 2000; i++) {
        struct timespec t = {0, 1000000L};
        if (rs64_present_presented() >= want) {
            return 1;
        }
        nanosleep(&t, NULL);
    }
    return 0;
}

static char path[512];

TEST(one_screen_keeps_placement_unavailable) {
    int i;

    rs64_present_bottom_enable(0);
    for (i = 0; i < 3; i++) {
        check(show_frame(), "one_screen_keeps_placement_unavailable: frame shown");
    }
    check(!rs64_hud_on_bottom(RS64_HUD_RADAR), "one_screen_keeps_placement_unavailable: the radar is not on the bottom");
    check(rs64_hud_on_top(RS64_HUD_RADAR), "one_screen_keeps_placement_unavailable: the radar stays on top");
    check(built() == 0, "one_screen_keeps_placement_unavailable: nothing built for the bottom");
    rs64_present_bottom_enable(1);
    check(show_frame(), "one_screen_keeps_placement_unavailable: frame shown after enable");
    check(!rs64_hud_on_bottom(RS64_HUD_RADAR),
          "one_screen_keeps_placement_unavailable: enabled without a bottom surface stays unavailable");
    check(built() == 0, "one_screen_keeps_placement_unavailable: still nothing built without a bottom surface");
    rs64_present_bottom_enable(0);
}

TEST(bottom_draws_only_when_the_snapshot_changes) {
    set_state(0, 0);
    check(rs64_present_bottom_screenshot_at_exit(path) == 0,
          "bottom_draws_only_when_the_snapshot_changes: the bottom screenshot is armed");
    check(rs64_hud_on_bottom(RS64_HUD_RADAR),
          "bottom_draws_only_when_the_snapshot_changes: a bottom screenshot counts as a bottom screen");
    check(!rs64_hud_on_top(RS64_HUD_RADAR),
          "bottom_draws_only_when_the_snapshot_changes: the radar leaves the top");
    check(show_frame(), "bottom_draws_only_when_the_snapshot_changes: first frame");
    check(built() == 1, "bottom_draws_only_when_the_snapshot_changes: the first frame builds the bottom");
    check(show_frame() && show_frame(), "bottom_draws_only_when_the_snapshot_changes: two more frames");
    check(built() == 1, "bottom_draws_only_when_the_snapshot_changes: an unchanged sequence builds nothing");
    set_state(1, 1);
    check(show_frame(), "bottom_draws_only_when_the_snapshot_changes: frame after a new sequence");
    check(built() == 2, "bottom_draws_only_when_the_snapshot_changes: a new sequence builds once");
    check(show_frame(), "bottom_draws_only_when_the_snapshot_changes: frame after that");
    check(built() == 2, "bottom_draws_only_when_the_snapshot_changes: and only once");
    rs64_present_bottom_surface_lost();
    check(!rs64_hud_on_bottom(RS64_HUD_RADAR) && rs64_hud_on_top(RS64_HUD_RADAR),
          "bottom_draws_only_when_the_snapshot_changes: a lost bottom surface puts the radar back on top");
    set_state(1, 2);
    check(show_frame(), "bottom_draws_only_when_the_snapshot_changes: frame while lost");
    check(built() == 2, "bottom_draws_only_when_the_snapshot_changes: nothing built while lost");
    rs64_present_bottom_surface_restored();
    check(rs64_hud_on_bottom(RS64_HUD_RADAR) && !rs64_hud_on_top(RS64_HUD_RADAR),
          "bottom_draws_only_when_the_snapshot_changes: a restored bottom surface takes the radar again");
    check(show_frame(), "bottom_draws_only_when_the_snapshot_changes: frame after restore");
    check(built() == 3, "bottom_draws_only_when_the_snapshot_changes: the missed sequence builds after restore");
}

TEST(screenshot_bottom_writes_a_1240x1080_png) {
    u8 *rgba = NULL;
    int w = 0;
    int h = 0;

    set_state(1, 7);
    check(rs64_present_write_bottom_screenshot(path) == 0, "screenshot_bottom_writes_a_1240x1080_png: written");
    check(rs64_png_read(path, &rgba, &w, &h) == 0 && w == 1240 && h == 1080,
          "screenshot_bottom_writes_a_1240x1080_png: 1240x1080 PNG");
    if (rgba != NULL && w == 1240 && h == 1080) {
        const u8 *p = &rgba[((size_t)540 * 1240 + 620) * 4];
        check(p[0] == 0 && p[1] == 255 && p[2] == 0, "screenshot_bottom_writes_a_1240x1080_png: the latest state is drawn");
    }
    free(rgba);
    rgba = NULL;
    set_state(0, 8);
    check(rs64_present_write_bottom_screenshot(path) == 0, "screenshot_bottom_writes_a_1240x1080_png: written again");
    if (rs64_png_read(path, &rgba, &w, &h) == 0 && w == 1240 && h == 1080) {
        const u8 *p = &rgba[((size_t)540 * 1240 + 620) * 4];
        check(p[0] == 0 && p[1] == 0 && p[2] == 0 && p[3] == 255,
              "screenshot_bottom_writes_a_1240x1080_png: outside a mission the bottom is black");
    } else {
        check(0, "screenshot_bottom_writes_a_1240x1080_png: second PNG read");
    }
    free(rgba);
}

static int wait_built(int want) {
    int i;

    for (i = 0; i < 2000 && built() < want; i++) {
        struct timespec t = {0, 1000000L};
        nanosleep(&t, NULL);
    }
    return built();
}

TEST(a_changed_setting_redraws_a_still_bottom) {
    int before;

    set_state(0, 9);
    check(show_frame() && show_frame(), "a_changed_setting_redraws_a_still_bottom: the bottom is still");
    before = built();
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_OFF);
    check(wait_built(before + 1) == before + 1, "a_changed_setting_redraws_a_still_bottom: off redraws with no new game frame");
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_ON);
    check(wait_built(before + 2) == before + 2, "a_changed_setting_redraws_a_still_bottom: on redraws too");
    check(show_frame() && show_frame() && built() == before + 2,
          "a_changed_setting_redraws_a_still_bottom: frames after it build nothing");
}

TEST(moving_an_item_redraws_a_still_bottom) {
    int before;

    set_state(1, 15);
    check(show_frame() && show_frame(), "moving_an_item_redraws_a_still_bottom: the bottom is still");
    before = built();
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
    check(rs64_hud_on_top(RS64_HUD_RADAR) && !rs64_hud_on_bottom(RS64_HUD_RADAR),
          "moving_an_item_redraws_a_still_bottom: the radar moves at once");
    check(wait_built(before + 1) == before + 1, "moving_an_item_redraws_a_still_bottom: the bottom follows");
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_BOTTOM);
    check(wait_built(before + 2) == before + 2, "moving_an_item_redraws_a_still_bottom: and back");
}

TEST(the_performance_page_is_drawn_twice_a_second) {
    int before;
    int i;

    set_state(1, 20);
    check(show_frame(), "a flight page");
    before = built();
    for (i = 0; i < 12; i++) {
        struct timespec t = {0, 50000000L};
        nanosleep(&t, NULL);
        show_frame();
    }
    check(built() == before, "that stands still is not drawn again");
    pthread_mutex_lock(&fake_lock);
    fake.page = RS64_PAGE_PERFORMANCE;
    fake.sequence = 21;
    pthread_mutex_unlock(&fake_lock);
    check(show_frame() && built() == before + 1, "the performance page is drawn");
    check(show_frame() && show_frame() && built() == before + 1, "not on every frame");
    for (i = 0; i < 24; i++) {
        struct timespec t = {0, 50000000L};
        nanosleep(&t, NULL);
        show_frame();
    }
    check(built() >= before + 3 && built() <= before + 4, "but twice a second");
    pthread_mutex_lock(&fake_lock);
    fake.page = RS64_PAGE_FLIGHT;
    fake.sequence = 22;
    pthread_mutex_unlock(&fake_lock);
    show_frame();
}

int main(void) {
    int fd;
    int mode;
    int result;

    rs64_present_bottom_source(fake_latest, fake_build);
    snprintf(path, sizeof(path), "%s/rs64_bottom_XXXXXX", getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp");
    fd = mkstemp(path);
    if (fd < 0) {
        fprintf(stderr, "FAIL temporary file\n");
        return 1;
    }
    close(fd);
    check(rs64_present_bottom_screenshot_at_exit(path) != 0, "a bottom screenshot needs a running present thread");
    check(!rs64_hud_on_bottom(RS64_HUD_RADAR), "nothing on the bottom before the present thread starts");
    mode = rs64_present_start(RS64_PRESENT_OFFSCREEN, 0, 0);
    if (mode == RS64_PRESENT_HEADLESS) {
        unlink(path);
        fprintf(stderr, "no EGL display; skipping\n");
        return failures != 0 ? 1 : 77;
    }
    result = rs64_test_run();
    unlink(path);
    return result;
}
