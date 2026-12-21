#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/settings.h"

#define SIZE 64
#define SMALL 32

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[16];
static Rs64GfxDraw draws[2];
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];
static int gl_ready;
static int want;

TEST(off_is_0) {
    check(rs64_msaa_samples(RS64_AA_OFF, 8) == 0, "off_is_0");
    check(rs64_msaa_samples(RS64_AA_2X, 8) == 2, "off_is_0: 2x is 2");
    check(rs64_msaa_samples(RS64_AA_4X, 8) == 4, "off_is_0: 4x is 4");
}

TEST(four_x_clamped_to_max_2) {
    check(rs64_msaa_samples(RS64_AA_4X, 2) == 2, "4x_clamped_to_max_2");
    check(rs64_msaa_samples(RS64_AA_4X, 3) == 3, "4x_clamped_to_max_2: max 3 gives 3");
}

TEST(max_1_means_off) {
    check(rs64_msaa_samples(RS64_AA_2X, 1) == 0, "max_1_means_off: 2x");
    check(rs64_msaa_samples(RS64_AA_4X, 1) == 0, "max_1_means_off: 4x");
    check(rs64_msaa_samples(RS64_AA_4X, 0) == 0, "max_1_means_off: no samples at all");
}

static void corner(float x, float y, u8 r, u8 g, u8 b) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];
    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1;
    v->r = r;
    v->g = g;
    v->b = b;
    v->a = 255;
    draws[frame.draw_count - 1].vertex_count++;
}

static void shade_frame(int size) {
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

static void quad(int size, u8 r, u8 g, u8 b) {
    corner(0, 0, r, g, b);
    corner(size, 0, r, g, b);
    corner(size, size, r, g, b);
    corner(0, 0, r, g, b);
    corner(size, size, r, g, b);
    corner(0, size, r, g, b);
}

static int all_pixels(int size, int r, int g, int b) {
    int i;

    for (i = 0; i < size * size; i++) {
        const u8 *p = &pixels[i * 4];
        if (p[0] != r || p[1] != g || p[2] != b) {
            fprintf(stderr, "  pixel %d is %d,%d,%d, expected %d,%d,%d\n", i, p[0], p[1], p[2], r, g, b);
            return 0;
        }
    }
    return 1;
}

static void cleared_frame(int size, u8 r, u8 g, u8 b) {
    shade_frame(size);
    quad(size, r, g, b);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
}

static int framebuffer_samples(unsigned int fbo) {
    GLint samples = -1;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGetIntegerv(GL_SAMPLES, &samples);
    return samples;
}

TEST(offscreen_target_starts_without_msaa) {
    GLint max_samples = 0;
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r == 77) {
        fprintf(stderr, "no EGL display; skipping the GL cases\n");
        return;
    }
    if (!checkf(r == 0, "offscreen init returned %d", r)) {
        return;
    }
    gl_ready = 1;
    check(rs64_gles_draw_framebuffer() == rs64_gles_framebuffer(), "default: no extra framebuffer before any setting");
    glGetIntegerv(GL_MAX_SAMPLES, &max_samples);
    want = rs64_msaa_samples(RS64_AA_4X, max_samples);
}

TEST(resolve_keeps_read_pixels) {
    if (!gl_ready) {
        return;
    }
    check(rs64_gles_msaa_set(RS64_AA_4X) == want, "resolve_keeps_read_pixels: 4x uses the clamped sample count");
    check(want == 0 || rs64_gles_draw_framebuffer() != rs64_gles_framebuffer(),
          "resolve_keeps_read_pixels: 4x draws into its own framebuffer");
    check(framebuffer_samples(rs64_gles_framebuffer()) == 0,
          "resolve_keeps_read_pixels: the framebuffer others read stays single-sampled");
    check(framebuffer_samples(rs64_gles_draw_framebuffer()) >= want,
          "resolve_keeps_read_pixels: the draw framebuffer is multisampled");
    cleared_frame(SIZE, 40, 120, 200);
    check(all_pixels(SIZE, 40, 120, 200), "resolve_keeps_read_pixels: read back gives the clear colour");
}

TEST(edges_are_smoothed) {
    int i;
    int partial = 0;

    if (!gl_ready || want < 2) {
        return;
    }
    shade_frame(SIZE);
    quad(SIZE, 0, 0, 0);
    corner(0, 0, 255, 255, 255);
    corner(SIZE, 0, 255, 255, 255);
    corner(0, SIZE * 0.7f, 255, 255, 255);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
    for (i = 0; i < SIZE * SIZE; i++) {
        if (pixels[i * 4] > 0 && pixels[i * 4] < 255) {
            partial++;
        }
    }
    check(partial > 0, "edges_are_smoothed: the slanted edge has part-covered pixels");
}

TEST(target_follows_size) {
    if (!gl_ready) {
        return;
    }
    rs64_gles_target_init(SMALL, SMALL);
    cleared_frame(SMALL, 200, 30, 90);
    check(all_pixels(SMALL, 200, 30, 90), "target_follows_size: a resized target still resolves");
    rs64_gles_target_init(SIZE, SIZE);
}

TEST(off_has_no_extra_framebuffer) {
    if (!gl_ready) {
        return;
    }
    check(rs64_gles_msaa_set(RS64_AA_OFF) == 0, "off_has_no_extra_framebuffer: off uses no samples");
    check(rs64_gles_draw_framebuffer() == rs64_gles_framebuffer(),
          "off_has_no_extra_framebuffer: off draws straight into the target");
    cleared_frame(SIZE, 10, 20, 30);
    check(all_pixels(SIZE, 10, 20, 30), "off_has_no_extra_framebuffer: off still draws");
}

int main(void) {
    int result = rs64_test_run();

    return gl_ready || result != 0 ? result : 77;
}
