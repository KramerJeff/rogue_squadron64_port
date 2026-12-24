#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/settings.h"

#define SIZE 256

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[64];
static Rs64GfxDraw draws[8];
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];
static u8 plain[SIZE * SIZE * 4];

static const u8 night[3] = {10, 10, 14};
static const u8 red[3] = {255, 20, 20};
static const u8 grey[3] = {140, 140, 140};
static const u8 hud[3] = {40, 200, 60};

static void corner(Rs64GfxDraw *d, float x, float y, float z, const u8 rgb[3]) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->z = z;
    v->w = 1;
    v->r = rgb[0];
    v->g = rgb[1];
    v->b = rgb[2];
    v->a = 255;
    d->vertex_count++;
}

static Rs64GfxDraw *quad(float x0, float y0, float x1, float y1, float z, const u8 rgb[3], u32 mode) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = mode;
    d->geometry_mode = G_ZBUFFER | G_SHADE;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->prim_color = 0xFFFFFFFF;
    d->viewport_scale[0] = d->viewport_trans[0] = SIZE / 2;
    d->viewport_scale[1] = -SIZE / 2;
    d->viewport_trans[1] = SIZE / 2;
    d->viewport_scale[2] = d->viewport_trans[2] = 511;
    d->first_vertex = frame.vertex_count;
    corner(d, x0, y0, z, rgb);
    corner(d, x1, y0, z, rgb);
    corner(d, x1, y1, z, rgb);
    corner(d, x0, y0, z, rgb);
    corner(d, x1, y1, z, rgb);
    corner(d, x0, y1, z, rgb);
    return d;
}

static Rs64GfxDraw *solid(float x0, float y0, float x1, float y1, float z, const u8 rgb[3]) {
    return quad(x0, y0, x1, y1, z, rgb, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2);
}

static Rs64GfxDraw *clear_quad(float x0, float y0, float x1, float y1, float z, const u8 rgb[3]) {
    return quad(x0, y0, x1, y1, z, rgb, G_RM_ZB_XLU_SURF | G_RM_ZB_XLU_SURF2);
}

static Rs64GfxDraw *bolt(float x0, float y0, float x1, float y1, float z, const u8 rgb[3]) {
    Rs64GfxDraw *d = clear_quad(x0, y0, x1, y1, z, rgb);

    d->combine_hi = RS64_BOLT_COMBINE_HI;
    d->combine_lo = RS64_BOLT_COMBINE_LO;
    return d;
}

static void clear_depth(void) {
    Rs64GfxDraw *d = quad(0, 0, SIZE, SIZE, 0, night, G_RM_OPA_SURF | G_RM_OPA_SURF2);

    d->screen_space = 1;
    d->cimg = d->zimg = 0x1000;
}

static void begin(void) {
    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.width = SIZE;
    frame.height = SIZE;
    clear_depth();
    solid(-1, -1, 1, 1, 0.9f, night);
}

static void end_scene(void) {
    frame.scene_end = frame.draw_count;
    frame.scene_look = 6;
}

static void render(int glow, u8 *out) {
    rs64_gles_set_glow(glow);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
}

static const u8 *at(const u8 *image, float x, float y) {
    int col = (int)((x + 1) / 2 * SIZE);
    int row = (int)((1 - y) / 2 * SIZE);

    return &image[(row * SIZE + col) * 4];
}

static int same(void) {
    return memcmp(plain, pixels, sizeof(pixels)) == 0;
}

static void a_bolt(void) {
    begin();
    bolt(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red);
    end_scene();
}

TEST(a_bolt_lights_the_picture_around_it) {
    const u8 *beside;
    int soft;

    a_bolt();
    render(RS64_GLOW_OFF, plain);
    check(at(plain, 0, 0)[0] > 200, "bolt: it is drawn");
    render(RS64_GLOW_SOFT, pixels);
    beside = at(pixels, 0, 0.12f);
    soft = beside[0] - night[0];
    checkf(soft > 15, "bolt: red rises beside it by %d", soft);
    checkf(beside[0] - night[0] > 3 * (beside[1] - night[1]), "bolt: the glow has its colour, %d %d %d", beside[0],
           beside[1], beside[2]);
    check(at(pixels, 0, 0.12f)[0] > at(pixels, 0, 0.3f)[0], "bolt: the glow fades with distance");
    check(at(pixels, 0.95f, 0.95f)[0] < night[0] + 12, "bolt: the far corner stays dark");
    check(pixels[3] == 255, "bolt: the picture stays opaque");
    render(RS64_GLOW_STRONG, pixels);
    check(at(pixels, 0, 0.12f)[0] - night[0] > soft, "bolt: STRONG is brighter than SOFT");
}

TEST(a_lit_sprite_glows) {
    begin();
    clear_quad(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red)->light = 1;
    end_scene();
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(at(pixels, 0, 0.12f)[0] > at(plain, 0, 0.12f)[0] + 15, "sprite: it glows");
}

TEST(other_things_do_not_glow) {
    begin();
    clear_quad(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red);
    end_scene();
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(same(), "others: a see-through shape");
    begin();
    solid(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red)->light = 1;
    end_scene();
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(same(), "others: a solid shape");
    begin();
    clear_quad(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, grey)->light = 1;
    end_scene();
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(same(), "others: grey smoke");
}

TEST(a_hidden_bolt_does_not_glow) {
    begin();
    solid(-0.5f, -0.5f, 0.5f, 0.5f, 0.1f, night);
    bolt(-0.2f, -0.05f, 0.2f, 0.05f, 0.4f, red);
    end_scene();
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(same(), "hidden: behind a wall drawn first");
    begin();
    bolt(-0.2f, -0.05f, 0.2f, 0.05f, 0.4f, red);
    solid(-0.5f, -0.5f, 0.5f, 0.5f, 0.1f, night);
    end_scene();
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(same(), "hidden: behind a wall drawn later");
}

TEST(the_2d_is_left_alone) {
    const u8 *p;

    begin();
    bolt(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red);
    end_scene();
    solid(-0.1f, 0.08f, 0.1f, 0.2f, 0.1f, hud);
    render(RS64_GLOW_SOFT, pixels);
    p = at(pixels, 0, 0.12f);
    checkf(p[0] == hud[0] && p[1] == hud[1] && p[2] == hud[2], "2D: drawn over the glow unchanged, got %d %d %d", p[0], p[1], p[2]);
}

TEST(only_a_marked_scene_glows) {
    begin();
    bolt(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red);
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(same(), "unmarked: a frame without a scene end does not glow");
}

TEST(nothing_builds_up) {
    int i;

    a_bolt();
    render(RS64_GLOW_STRONG, plain);
    for (i = 0; i < 20; i++) {
        render(RS64_GLOW_STRONG, pixels);
    }
    check(same(), "again: twenty more frames change nothing");
}

TEST(grading_can_be_off_while_the_glow_is_on) {
    begin();
    solid(-1, -1, 1, 1, 0.8f, grey);
    end_scene();
    frame.scene_look = 1;
    render(RS64_GLOW_OFF, plain);
    check(at(plain, 0, 0)[0] != grey[0], "grading: on by default");
    rs64_gles_set_grading(0);
    render(RS64_GLOW_SOFT, pixels);
    checkf(at(pixels, 0, 0)[0] == grey[0], "grading: off leaves the scene, got %d", at(pixels, 0, 0)[0]);
    rs64_gles_set_grading(1);
}

TEST(a_cut_out_drawn_last_changes_nothing) {
    a_bolt();
    rs64_gles_msaa_set(RS64_AA_4X);
    render(RS64_GLOW_SOFT, plain);
    begin();
    bolt(-0.2f, -0.05f, 0.2f, 0.05f, 0.2f, red);
    quad(-0.95f, -0.95f, -0.9f, -0.9f, 0.1f, night, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2 | G_AC_THRESHOLD);
    end_scene();
    render(RS64_GLOW_SOFT, pixels);
    checkf(at(pixels, 0, 0.12f)[0] == at(plain, 0, 0.12f)[0], "cut-out: red beside the bolt is %d, want %d",
           at(pixels, 0, 0.12f)[0], at(plain, 0, 0.12f)[0]);
    rs64_gles_msaa_set(RS64_AA_OFF);
}

TEST(works_with_4x) {
    a_bolt();
    rs64_gles_msaa_set(RS64_AA_4X);
    render(RS64_GLOW_OFF, plain);
    render(RS64_GLOW_SOFT, pixels);
    check(at(pixels, 0, 0.12f)[0] > at(plain, 0, 0.12f)[0] + 15, "4x: it glows");
    rs64_gles_msaa_set(RS64_AA_OFF);
    check(glGetError() == GL_NO_ERROR, "no GL error");
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
