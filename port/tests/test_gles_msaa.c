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

static Rs64GfxVertex vertices[32];
static Rs64GfxDraw draws[6];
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

enum { CUT_OUT, CUT_RECT, CUT_BLENDED, CUT_DITHERED };

static Rs64GfxDraw *more_draws(int from) {
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    *d = draws[from];
    d->first_vertex = frame.vertex_count;
    d->vertex_count = 0;
    return d;
}

static void sheet(int in_pixels, float z, const u8 *colour, const u8 alpha[4]) {
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    int i;

    for (i = 0; i < 6; i++) {
        int c = order[i];
        float x = c == 1 || c == 2 ? 1 : -1;
        float y = c >= 2 ? 1 : -1;
        corner(in_pixels ? (x + 1) * SIZE / 2 : x, in_pixels ? (y + 1) * SIZE / 2 : y, colour[0], colour[1], colour[2]);
        vertices[frame.vertex_count - 1].z = z;
        vertices[frame.vertex_count - 1].a = alpha[c];
    }
}

static Rs64GfxDraw *world_draw(void) {
    Rs64GfxDraw *d = more_draws(1);

    d->screen_space = 0;
    d->viewport_scale[0] = d->viewport_trans[0] = SIZE / 2;
    d->viewport_scale[1] = d->viewport_trans[1] = SIZE / 2;
    d->othermode_l |= Z_CMP | Z_UPD;
    return d;
}

static void cut_frame(int kind) {
    static const u8 white[3] = {255, 255, 255};
    static const u8 ramp[4] = {0, 204, 255, 51};
    Rs64GfxDraw *d;

    shade_frame(SIZE);
    draws[0].cimg = draws[0].zimg = 0x1000;
    quad(SIZE, 0, 0, 0);
    more_draws(0)->cimg = 0x2000;
    quad(SIZE, 0, 0, 0);
    d = kind == CUT_RECT ? more_draws(1) : world_draw();
    d->blend_color = 0x80;
    d->othermode_l |= kind == CUT_DITHERED ? G_AC_DITHER : G_AC_THRESHOLD;
    if (kind == CUT_BLENDED) {
        d->othermode_l = G_RM_ZB_XLU_SURF | G_RM_ZB_XLU_SURF2 | G_AC_THRESHOLD;
    }
    sheet(kind == CUT_RECT, 0, white, ramp);
}

static void draw_at(int setting, u8 *out) {
    rs64_gles_msaa_set(setting);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
}

static int on_the_cut(const u8 *picture, int x, int y) {
    int low = 255;
    int high = 0;
    int i;
    int j;

    for (j = y > 0 ? y - 1 : 0; j <= y + 1 && j < SIZE; j++) {
        for (i = x > 0 ? x - 1 : 0; i <= x + 1 && i < SIZE; i++) {
            int v = picture[(j * SIZE + i) * 4];
            low = v < low ? v : low;
            high = v > high ? v : high;
        }
    }
    return low == 0 && high == 255;
}

static int part_covered(const u8 *picture) {
    int n = 0;
    int i;

    for (i = 0; i < SIZE * SIZE; i++) {
        n += picture[i * 4] > 0 && picture[i * 4] < 255;
    }
    return n;
}

TEST(cut_outs_are_smoothed) {
    static u8 hard[SIZE * SIZE * 4];
    int far_off = 0;
    int i;

    if (!gl_ready || want < 2) {
        return;
    }
    cut_frame(CUT_OUT);
    draw_at(RS64_AA_OFF, hard);
    check(part_covered(hard) == 0, "cut_outs: at off every pixel is in or out");
    check(hard[0] == 0 && hard[(SIZE * SIZE - 1) * 4] == 255, "cut_outs: at off the ramp is cut");
    draw_at(RS64_AA_4X, pixels);
    checkf(part_covered(pixels) >= SIZE / 4, "cut_outs: at 4x the cut has part-covered pixels, not %d", part_covered(pixels));
    for (i = 0; i < SIZE * SIZE; i++) {
        far_off += pixels[i * 4] != hard[i * 4] && !on_the_cut(hard, i % SIZE, i / SIZE);
    }
    checkf(far_off == 0, "cut_outs: %d pixels away from the cut changed", far_off);
    check(glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE) == GL_FALSE, "cut_outs: the state is off after the frame");
}

TEST(what_is_behind_shows_through_the_cut) {
    static const u8 blue[3] = {0, 0, 255};
    static const u8 solid[4] = {255, 255, 255, 255};
    int mixed = 0;
    int wrong = 0;
    int i;

    if (!gl_ready || want < 2) {
        return;
    }
    cut_frame(CUT_OUT);
    world_draw();
    sheet(0, 0.5f, blue, solid);
    draw_at(RS64_AA_4X, pixels);
    for (i = 0; i < SIZE * SIZE; i++) {
        const u8 *p = &pixels[i * 4];
        mixed += p[0] > 0 && p[0] < 255;
        wrong += p[2] != 255;
    }
    check(mixed > 0, "behind: the cut mixes both draws");
    checkf(wrong == 0, "behind: %d pixels show neither draw", wrong);
}

TEST(the_draw_after_a_cut_out_is_solid) {
    static const u8 red[3] = {200, 0, 0};
    static const u8 clear[4] = {0, 0, 0, 0};

    if (!gl_ready || want < 2) {
        return;
    }
    cut_frame(CUT_OUT);
    world_draw();
    sheet(0, -0.5f, red, clear);
    draw_at(RS64_AA_4X, pixels);
    check(all_pixels(SIZE, 200, 0, 0), "after: an opaque draw with alpha 0 covers every sample");
}

TEST(other_alpha_tests_stay_hard) {
    static const char *const names[] = {"a cut-out", "a rectangle", "a blended draw", "a dithered draw"};
    static u8 hard[SIZE * SIZE * 4];
    int kind;

    if (!gl_ready || want < 2) {
        return;
    }
    for (kind = CUT_RECT; kind <= CUT_DITHERED; kind++) {
        cut_frame(kind);
        draw_at(RS64_AA_OFF, hard);
        draw_at(RS64_AA_4X, pixels);
        checkf(hard[(SIZE * SIZE - 1) * 4] != 0, "%s is drawn", names[kind]);
        checkf(memcmp(hard, pixels, sizeof(hard)) == 0, "%s is the same at 4x", names[kind]);
    }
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
