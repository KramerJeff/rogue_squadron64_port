#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/font.h"
#include "../src/overlay.h"
#include "../src/settings.h"
#include "../src/window_text.h"

#define W 320
#define H 240

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[6];
static Rs64GfxDraw draws[1];
static Rs64GfxTexture textures[1];
static Rs64GfxFrame frame;
static Rs64GfxFrame text;
static u8 pixels[W * H * 4];
static u8 stripes[64 * 64 * 4];
static u8 texels[2 * 2 * 4] = {200, 40, 60, 255, 200, 40, 60, 255, 200, 40, 60, 255, 200, 40, 60, 255};

void rs64_gfx_texture_epoch_bump(void) {
}

static void corner(float x, float y, float s, float t) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];
    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1;
    v->s = s;
    v->t = t;
    v->r = v->g = v->b = v->a = 255;
    draws[0].vertex_count++;
}

static void textured_frame(void) {
    Gfx cc = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    Rs64GfxDraw *d = &draws[0];

    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.textures = textures;
    frame.width = W;
    frame.height = H;
    textures[0].width = 2;
    textures[0].height = 2;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].rgba = (u32 *)texels;
    textures[0].key = 0x5150;
    frame.texture_count = 1;
    frame.draw_count = 1;
    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = G_RM_OPA_SURF | G_RM_OPA_SURF2;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->texture[1] = -1;
    d->st_in_texels = 1;
    d->screen_space = 1;
    d->cimg = 0x200;
    corner(0, 0, 0, 0);
    corner(W, 0, 2, 0);
    corner(W, H, 2, 2);
    corner(0, 0, 0, 0);
    corner(W, H, 2, 2);
    corner(0, H, 0, 2);
}

static int panel_pixel_lit(int *sx, int *sy) {
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    char lines[RS64_OVERLAY_LINES][16];
    unsigned char rows[RS64_FONT_H];
    int x, y, pw, ph, r, b, scale;

    rs64_overlay_place(W, H, W, H, &x, &y, &pw, &ph);
    scale = pw / RS64_OVERLAY_W;
    rs64_overlay_lines(&s, lines);
    if (!rs64_font_glyph(lines[0][0], rows)) {
        return 0;
    }
    for (r = 0; r < RS64_FONT_H; r++) {
        for (b = 0; b < RS64_FONT_W; b++) {
            if (rows[r] & (0x10 >> b)) {
                *sx = x + (RS64_OVERLAY_MARGIN + b) * scale + scale / 2;
                *sy = y + (RS64_OVERLAY_MARGIN + r) * scale + scale / 2;
                return 1;
            }
        }
    }
    return 0;
}

static void draw_and_read(const char *when) {
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    char what[128];
    int sx = 0;
    int sy = 0;
    const u8 *p;

    textured_frame();
    rs64_gles_draw_frame(&frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, rs64_gles_framebuffer());
    rs64_window_text_build(&text, &s, W, H, W, H);
    rs64_gles_draw_frame_over(&text, W, H);
    rs64_gles_read_rgba(pixels);
    p = &pixels[(H / 2 * W + W / 4) * 4];
    snprintf(what, sizeof(what), "%s: the textured triangle shows the texture (got %d,%d,%d)", when, p[0], p[1], p[2]);
    check(p[0] == 200 && p[1] == 40 && p[2] == 60, what);
    check(panel_pixel_lit(&sx, &sy), "the panel has a lit pixel");
    p = &pixels[(sy * W + sx) * 4];
    snprintf(what, sizeof(what), "%s: the frame-time panel is drawn (got %d,%d,%d)", when, p[0], p[1], p[2]);
    check(p[0] > 128 && p[1] > 128 && p[2] < 128, what);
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

TEST(context_loss_rebuilds_the_picture) {
    unsigned int before;

    draw_and_read("first context");
    before = rs64_gles_generation();
    rs64_gles_context_lost();
    check(rs64_gles_generation() != before, "a lost context starts a new generation");
    check(rs64_gles_framebuffer() == 0, "a lost context forgets the picture's framebuffer");
    check(new_context(), "a second EGL context is made current");
    check(rs64_gles_target_init(W, H) == 0, "the picture's target is rebuilt in the new context");
    draw_and_read("second context");
    check(glGetError() == GL_NO_ERROR, "no GL error in the new context");
}

TEST(context_loss_rebuilds_the_anti_aliased_picture) {
    if (rs64_gles_msaa_set(RS64_AA_4X) == 0) {
        return;
    }
    draw_and_read("4x, first context");
    rs64_gles_context_lost();
    check(new_context() && rs64_gles_target_init(W, H) == 0, "4x: another context");
    draw_and_read("4x, second context");
    check(rs64_gles_draw_framebuffer() != rs64_gles_framebuffer(), "4x: the new context is still anti-aliased");
    check(glGetError() == GL_NO_ERROR, "4x: no GL error in the new context");
    rs64_gles_msaa_set(RS64_AA_OFF);
}

static void ground_frame(void) {
    static const float square[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    int i;

    textured_frame();
    textures[0].width = textures[0].height = 64;
    textures[0].rgba = (u32 *)stripes;
    textures[0].key = 0x5E1F;
    textures[0].clamp_s = textures[0].clamp_t = 0;
    draws[0].othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    draws[0].screen_space = 0;
    draws[0].terrain = 1;
    draws[0].viewport_scale[0] = draws[0].viewport_trans[0] = W / 2;
    draws[0].viewport_scale[1] = draws[0].viewport_trans[1] = H / 2;
    draws[0].vertex_count = frame.vertex_count = 0;
    for (i = 0; i < 6; i++) {
        corner(square[i][0], square[i][1], (square[i][0] + 1) * W * 2, (square[i][1] + 1) * H * 2);
    }
}

TEST(context_loss_rebuilds_the_mips) {
    static u8 first[W * H * 4];
    int i;

    for (i = 0; i < 64 * 64; i++) {
        memset(&stripes[i * 4], i % 4 < 2 ? 255 : 0, 3);
        stripes[i * 4 + 3] = 255;
    }
    rs64_gles_set_sharp_textures(1);
    ground_frame();
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(first);
    checkf(abs(first[(H / 2 * W + W / 2) * 4] - 128) < 8, "mips: distant stripes are grey, not %d", first[(H / 2 * W + W / 2) * 4]);
    rs64_gles_context_lost();
    check(new_context() && rs64_gles_target_init(W, H) == 0, "mips: another context");
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
    check(memcmp(first, pixels, sizeof(first)) == 0, "mips: the same picture in the new context");
    check(glGetError() == GL_NO_ERROR, "mips: no GL error");
    rs64_gles_set_sharp_textures(0);
}

int main(void) {
    if (rs64_gles_offscreen_init(W, H) != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    return rs64_test_run();
}
