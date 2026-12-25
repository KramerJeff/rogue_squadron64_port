#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/gles/sky.h"

#define SIZE 128
#define BARKHESH 2

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[32];
static Rs64GfxDraw draws[8];
static Rs64GfxFrame frame;
static u8 before[SIZE * SIZE * 4];
static u8 pixels[SIZE * SIZE * 4];

static const u8 painted[3] = {200, 30, 30};
static const u8 moon[3] = {250, 250, 250};
static const u8 ship[3] = {20, 200, 20};
static const float whole[4] = {-1, -1, 1, 1};
static const float middle[4] = {-0.25f, -0.25f, 0.25f, 0.25f};

static Rs64GfxDraw *quad(const float r[4], const u8 rgb[3], u32 mode) {
    static const u8 order[6] = {0, 1, 2, 0, 2, 3};
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d = &draws[frame.draw_count++];
    int i;

    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = mode;
    d->geometry_mode = G_ZBUFFER | G_SHADE;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->viewport_scale[0] = d->viewport_trans[0] = SIZE / 2;
    d->viewport_scale[1] = -SIZE / 2;
    d->viewport_trans[1] = SIZE / 2;
    d->viewport_scale[2] = d->viewport_trans[2] = 511;
    d->sunlit = 1;
    d->first_vertex = frame.vertex_count;
    d->vertex_count = 6;
    for (i = 0; i < 6; i++) {
        Rs64GfxVertex *v = &vertices[frame.vertex_count++];
        memset(v, 0, sizeof(*v));
        v->x = order[i] == 1 || order[i] == 2 ? r[2] : r[0];
        v->y = order[i] >= 2 ? r[3] : r[1];
        v->w = 1;
        v->r = rgb[0];
        v->g = rgb[1];
        v->b = rgb[2];
        v->a = 255;
    }
    return d;
}

static Rs64GfxDraw *far_quad(const float r[4], const u8 rgb[3], u32 mode) {
    Rs64GfxDraw *d = quad(r, rgb, mode | G_ZS_PRIM);

    d->far_sky = 1;
    d->prim_z = 32702;
    return d;
}

static void scene(float time) {
    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.width = frame.height = SIZE;
    frame.sky = 1;
    frame.sky_time = time;
    frame.scene_look = BARKHESH;
    frame.sun.on = 1;
    frame.sun.world[0] = frame.sun.world[15] = 1;
    frame.sun.world[5] = -0.9f;
    frame.sun.world[13] = -1;
    frame.sun.world[14] = 1.4f;
    frame.sun.ahead[2] = 1;
    frame.sun.towards[0] = 0.577f;
    frame.sun.towards[1] = -0.577f;
    frame.sun.towards[2] = -0.577f;
    far_quad(whole, painted, Z_UPD);
}

static void render(u8 *out) {
    frame.scene_end = frame.draw_count;
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
    check(glGetError() == GL_NO_ERROR, "no GL error");
}

static const u8 *at(const u8 *image, float x, float y) {
    return &image[((int)((1 - y) / 2 * SIZE) * SIZE + (int)((x + 1) / 2 * SIZE)) * 4];
}

static int is(const u8 *p, const u8 rgb[3]) {
    return abs(p[0] - rgb[0]) < 3 && abs(p[1] - rgb[1]) < 3 && abs(p[2] - rgb[2]) < 3;
}

static int painted_pixels(void) {
    int count = 0;
    int i;

    for (i = 0; i < SIZE * SIZE; i++) {
        count += is(&pixels[i * 4], painted);
    }
    return count;
}

static float apart(void) {
    float sum = 0;
    int i;

    for (i = 0; i < SIZE * SIZE * 4; i++) {
        sum += i % 4 == 3 ? 0 : (float)abs(before[i] - pixels[i]);
    }
    return sum / (SIZE * SIZE * 3);
}

TEST(barkhesh_gets_the_new_sky) {
    const u8 *low;

    scene(1);
    render(pixels);
    checkf(painted_pixels() == 0, "%d pixels of the old sky are left", painted_pixels());
    low = at(pixels, 0, -0.95f);
    checkf(low[2] > low[0], "the haze is blue: %d %d %d", low[0], low[1], low[2]);
}

TEST(every_other_level_keeps_its_own) {
    int look;

    for (look = 0; look < 25; look++) {
        scene(1);
        frame.scene_look = (u8)look;
        render(pixels);
        checkf((painted_pixels() == SIZE * SIZE) == (look != BARKHESH), "scene look %d", look);
        check((rs64_sky_for((u8)look) != NULL) == (look == BARKHESH), "only Barkhesh has one");
    }
}

TEST(it_stays_away_when_it_is_off_or_the_camera_is_unknown) {
    scene(1);
    frame.sky = 0;
    render(pixels);
    check(painted_pixels() == SIZE * SIZE, "off keeps the old sky");
    scene(1);
    frame.sun.on = 0;
    render(pixels);
    check(painted_pixels() == SIZE * SIZE, "without a camera the old sky stays");
    scene(1);
    draws[0].sunlit = 0;
    render(pixels);
    check(painted_pixels() == SIZE * SIZE, "another camera's sky stays");
}

TEST(things_in_front_are_left_alone) {
    scene(1);
    quad(middle, ship, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2);
    render(pixels);
    check(is(at(pixels, 0, 0), ship), "the ship is drawn as before");
    check(painted_pixels() == 0, "over the new sky");
}

TEST(clouds_hide_the_moon) {
    int hidden = 0;
    int clear = 0;
    int i;

    scene(1);
    render(before);
    scene(1);
    far_quad(whole, moon, FORCE_BL | IM_RD | GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA) | GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA));
    render(pixels);
    for (i = 0; i < SIZE * SIZE; i++) {
        hidden += memcmp(&before[i * 4], &pixels[i * 4], 3) == 0;
        clear += is(&pixels[i * 4], moon);
    }
    checkf(hidden > 50 && clear > 50, "%d pixels behind cloud and %d clear", hidden, clear);
}

static void run_to(float from, float to) {
    float t;

    for (t = from; t < to; t += 1 / 60.0f) {
        scene(t);
        render(pixels);
    }
}

TEST(clouds_move_smoothly) {
    float most = 0;
    int i;

    run_to(1, 1.1f);
    memcpy(before, pixels, sizeof(before));
    for (i = 0; i < 200; i++) {
        float step;
        scene(1.1f + i / 60.0f);
        render(pixels);
        step = apart();
        most = step > most ? step : most;
        memcpy(before, pixels, sizeof(before));
    }
    checkf(most < 1.5f, "the largest change between two pictures is %.2f", most);
    scene(1);
    render(before);
    checkf(apart() > 2, "after three seconds it moved by %.2f", apart());
}

TEST(the_running_sky_matches_a_fresh_one) {
    run_to(1, 5);
    rs64_gles_context_lost();
    memcpy(before, pixels, sizeof(before));
    rs64_gles_target_init(SIZE, SIZE);
    scene(5);
    render(pixels);
    checkf(apart() < 6, "a sky painted in parts is %.2f away from one painted at once", apart());
    check(painted_pixels() == 0, "it comes back after the context is lost");
}

TEST(a_paused_sky_stands_still) {
    scene(3);
    render(before);
    scene(3);
    render(pixels);
    render(pixels);
    check(memcmp(before, pixels, sizeof(before)) == 0, "the same time gives the same picture");
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    rs64_gles_set_grading(0);
    rs64_gles_set_glow(0);
    return rs64_test_run();
}
