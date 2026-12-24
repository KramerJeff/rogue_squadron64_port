#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/gles/grade.h"
#include "../src/settings.h"

#define SIZE 64
#define SMALL 32

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[SIZE * SIZE * 12];
static Rs64GfxDraw draws[2];
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];

static void corner(float x, float y, const u8 *c) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1;
    v->r = c[0];
    v->g = c[1];
    v->b = c[2];
    v->a = 255;
    draws[frame.draw_count - 1].vertex_count++;
}

static void begin(int size) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d;

    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.width = size;
    frame.height = size;
    d = &draws[frame.draw_count++];
    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = G_RM_OPA_SURF | G_RM_OPA_SURF2;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->screen_space = 1;
}

static void box(float x0, float y0, float x1, float y1, const u8 *c) {
    corner(x0, y0, c);
    corner(x1, y0, c);
    corner(x1, y1, c);
    corner(x0, y0, c);
    corner(x1, y1, c);
    corner(x0, y1, c);
}

static void render(void) {
    memset(pixels, 0x55, sizeof(pixels));
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
}

static int all_pixels(int size, int r, int g, int b, int slack) {
    int i;

    for (i = 0; i < size * size; i++) {
        const u8 *p = &pixels[i * 4];
        if (abs(p[0] - r) > slack || abs(p[1] - g) > slack || abs(p[2] - b) > slack) {
            fprintf(stderr, "  pixel %d is %d,%d,%d, expected %d,%d,%d\n", i, p[0], p[1], p[2], r, g, b);
            return 0;
        }
    }
    return 1;
}

static void check_flat(int size, const char *when) {
    static const u8 colour[3] = {40, 120, 200};

    begin(size);
    box(0, 0, size, size, colour);
    render();
    checkf(all_pixels(size, 40, 120, 200, 0), "%s: a flat colour reads back", when);
}

static void check_output_size(int size, const char *when) {
    int w;
    int h;

    rs64_gles_size(&w, &h);
    checkf(w == size && h == size, "%s: the output is %dx%d, want %d", when, w, h, size);
}

static void check_draw_size(int size, const char *when) {
    int w;
    int h;

    rs64_gles_draw_size(&w, &h);
    checkf(w == size && h == size, "%s: the picture is drawn at %dx%d, want %d", when, w, h, size);
}

static int slanted_edge_steps(void) {
    static const u8 black[3] = {0, 0, 0};
    static const u8 white[3] = {255, 255, 255};
    int steps = 0;
    int i;

    begin(SIZE);
    box(0, 0, SIZE, SIZE, black);
    corner(0, 0, white);
    corner(SIZE, 0, white);
    corner(0, SIZE * 0.7f, white);
    render();
    for (i = 0; i < SIZE * SIZE; i++) {
        steps += pixels[i * 4] > 0 && pixels[i * 4] < 255;
    }
    return steps;
}

static int new_context(void) {
    EGLDisplay d = eglGetCurrentDisplay();
    EGLSurface s = eglGetCurrentSurface(EGL_DRAW);
    EGLContext c = eglGetCurrentContext();
    EGLint id = 0;
    EGLint n = 0;
    EGLConfig config;
    const EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLint config_attrs[] = {EGL_CONFIG_ID, 0, EGL_NONE};

    if (!eglQueryContext(d, c, EGL_CONFIG_ID, &id)) {
        return 0;
    }
    config_attrs[1] = id;
    if (!eglChooseConfig(d, config_attrs, &config, 1, &n) || n < 1) {
        return 0;
    }
    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(d, c);
    c = eglCreateContext(d, config, EGL_NO_CONTEXT, context_attrs);
    return c != EGL_NO_CONTEXT && eglMakeCurrent(d, s, s, c);
}

TEST(off_has_no_extra_framebuffer) {
    check(rs64_gles_draw_framebuffer() == rs64_gles_framebuffer(), "off: the picture is drawn straight into the target");
    check_draw_size(SIZE, "off");
    check(slanted_edge_steps() == 0, "off: the slanted edge is hard");
}

TEST(on_draws_at_twice_the_size) {
    check(rs64_gles_supersample_set(1) == 1, "on: it is on");
    check(rs64_gles_draw_framebuffer() != rs64_gles_framebuffer(), "on: the picture has its own framebuffer");
    check_draw_size(SIZE * 2, "on");
    check_output_size(SIZE, "on");
    check_flat(SIZE, "on");
    check(slanted_edge_steps() > 0, "on: the slanted edge has part-covered pixels");
}

TEST(four_drawn_pixels_make_one) {
    static const u8 black[3] = {0, 0, 0};
    static const u8 white[3] = {255, 255, 255};
    int x;
    int y;

    begin(SIZE);
    box(0, 0, SIZE, SIZE, black);
    for (y = 0; y < SIZE; y++) {
        for (x = 0; x < SIZE; x++) {
            box(x, y, x + 0.5f, y + 0.5f, white);
        }
    }
    render();
    check(all_pixels(SIZE, 64, 64, 64, 1), "average: one white pixel in four gives a quarter grey everywhere");
}

TEST(works_with_anti_aliasing) {
    int plain = slanted_edge_steps();
    int samples = rs64_gles_msaa_set(RS64_AA_4X);
    GLint got = 0;

    check_flat(SIZE, "with 4x");
    checkf(samples == 0 || slanted_edge_steps() > plain, "with 4x: the edge is smoother still than %d", plain);
    glBindFramebuffer(GL_FRAMEBUFFER, rs64_gles_draw_framebuffer());
    glGetIntegerv(GL_SAMPLES, &got);
    checkf(got >= samples, "with 4x: the big picture is multisampled, %d", got);
    check(rs64_gles_supersample_set(0) == 0, "with 4x: off again");
    check_draw_size(SIZE, "4x alone");
    check_flat(SIZE, "4x alone");
    check(rs64_gles_supersample_set(1) == 1, "with 4x: on again");
    check_flat(SIZE, "with 4x again");
    rs64_gles_msaa_set(RS64_AA_OFF);
    check_flat(SIZE, "4x off");
    check(glGetError() == GL_NO_ERROR, "with 4x: no GL error");
}

TEST(grading_covers_the_big_picture) {
    static const u8 scene[3] = {150, 90, 60};
    static u8 plain[sizeof(pixels)];

    begin(SIZE);
    box(0, 0, SIZE, SIZE, scene);
    frame.scene_end = 1;
    frame.scene_look = 1;
    rs64_gles_supersample_set(0);
    render();
    memcpy(plain, pixels, sizeof(plain));
    check(plain[0] != scene[0] || plain[1] != scene[1], "grade: the scene's colour changes");
    rs64_gles_supersample_set(1);
    render();
    check(memcmp(plain, pixels, sizeof(plain)) == 0, "grade: the same colours when supersampled");
}

TEST(follows_the_size) {
    rs64_gles_target_init(SMALL, SMALL);
    check_draw_size(SMALL * 2, "small");
    check_flat(SMALL, "small");
    rs64_gles_target_init(SIZE, SIZE);
    check_draw_size(SIZE * 2, "back to full size");
    check_flat(SIZE, "back to full size");
}

TEST(a_lost_context_is_rebuilt) {
    rs64_gles_msaa_set(RS64_AA_4X);
    rs64_gles_context_lost();
    check(new_context() && rs64_gles_target_init(SIZE, SIZE) == 0, "lost: another context");
    check_draw_size(SIZE * 2, "lost");
    check_flat(SIZE, "lost");
    check(glGetError() == GL_NO_ERROR, "lost: no GL error");
    rs64_gles_msaa_set(RS64_AA_OFF);
}

TEST(too_big_falls_back_to_off) {
    GLint most = 0;
    int w;
    int h;

    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &most);
    rs64_gles_target_init(most / 2 + 1, 1);
    rs64_gles_draw_size(&w, &h);
    checkf(w == most / 2 + 1 && h == 1, "too big: drawn at the output size, not %dx%d", w, h);
    check(rs64_gles_draw_framebuffer() == rs64_gles_framebuffer(), "too big: no extra framebuffer");
    check(glGetError() == GL_NO_ERROR, "too big: no GL error");
    rs64_gles_target_init(SIZE, SIZE);
    check_draw_size(SIZE * 2, "it comes back at a size that fits");
    check_flat(SIZE, "it comes back");
}

TEST(off_again) {
    check(rs64_gles_supersample_set(0) == 0, "off again: it is off");
    check(rs64_gles_draw_framebuffer() == rs64_gles_framebuffer(), "off again: straight into the target");
    check_flat(SIZE, "off again");
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
