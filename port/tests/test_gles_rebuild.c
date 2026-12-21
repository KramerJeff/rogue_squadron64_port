#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/overlay.h"

#define W 320
#define H 240

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[6];
static Rs64GfxDraw draws[1];
static Rs64GfxTexture textures[1];
static Rs64GfxFrame frame;
static u8 pixels[W * H * 4];
static u8 texels[2 * 2 * 4] = {200, 40, 60, 255, 200, 40, 60, 255, 200, 40, 60, 255, 200, 40, 60, 255};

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
    static u8 panel[RS64_OVERLAY_W * RS64_OVERLAY_H * 4];
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    int x, y, pw, ph, px, py, scale;

    rs64_overlay_place(W, H, W, H, &x, &y, &pw, &ph);
    scale = pw / RS64_OVERLAY_W;
    rs64_overlay_render(&s, panel);
    for (py = 0; py < RS64_OVERLAY_H; py++) {
        for (px = 0; px < RS64_OVERLAY_W; px++) {
            const u8 *p = panel + (py * RS64_OVERLAY_W + px) * 4;
            if (p[0] != 0 || p[1] != 0 || p[2] != 0) {
                *sx = x + px * scale + scale / 2;
                *sy = y + py * scale + scale / 2;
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
    rs64_overlay_draw(&s, 0, W, H, W, H);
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

int main(void) {
    if (rs64_gles_offscreen_init(W, H) != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    return rs64_test_run();
}
