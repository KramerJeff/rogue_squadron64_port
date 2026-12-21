#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"

#define TOP_W 320
#define TOP_H 240
#define CRISP 200
#define BOTTOM_W 124
#define BOTTOM_H 108

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

typedef struct {
    Rs64GfxVertex vertices[6];
    Rs64GfxDraw draw;
    Rs64GfxTexture texture;
    u32 texels[4];
    Rs64GfxFrame frame;
} Quad;

static void corner(Quad *q, float x, float y, float s, float t) {
    Rs64GfxVertex *v = &q->vertices[q->frame.vertex_count++];
    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1;
    v->s = s;
    v->t = t;
    v->r = v->g = v->b = v->a = 255;
    q->draw.vertex_count++;
}

static void quad_frame(Quad *q, int w, int h, u64 key, const u32 texels[4], int nearest) {
    Gfx cc = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    Rs64GfxDraw *d = &q->draw;

    memset(q, 0, sizeof(*q));
    memcpy(q->texels, texels, sizeof(q->texels));
    q->frame.vertices = q->vertices;
    q->frame.draws = &q->draw;
    q->frame.textures = &q->texture;
    q->frame.width = w;
    q->frame.height = h;
    q->texture.width = 2;
    q->texture.height = 2;
    q->texture.clamp_s = q->texture.clamp_t = 1;
    q->texture.rgba = q->texels;
    q->texture.key = key;
    q->texture.nearest = (u8)nearest;
    q->frame.texture_count = 1;
    q->frame.draw_count = 1;
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = G_RM_OPA_SURF | G_RM_OPA_SURF2;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->texture[1] = -1;
    d->st_in_texels = 1;
    d->screen_space = 1;
    corner(q, 0, 0, 0, 0);
    corner(q, (float)w, 0, 2, 0);
    corner(q, (float)w, (float)h, 2, 2);
    corner(q, 0, 0, 0, 0);
    corner(q, (float)w, (float)h, 2, 2);
    corner(q, 0, (float)h, 0, 2);
}

static u32 rgba(u8 r, u8 g, u8 b) {
    return (u32)r | ((u32)g << 8) | ((u32)b << 16) | 0xFF000000u;
}

static int distinct_colours(const u8 *p, int n) {
    u32 seen[16];
    int count = 0;
    int i, j;

    for (i = 0; i < n; i++) {
        u32 c = (u32)p[i * 4] | ((u32)p[i * 4 + 1] << 8) | ((u32)p[i * 4 + 2] << 16);
        for (j = 0; j < count && seen[j] != c; j++) {
        }
        if (j == count) {
            if (count == 16) {
                return 17;
            }
            seen[count++] = c;
        }
    }
    return count;
}

TEST(nearest_texture_stays_crisp) {
    u32 texels[4];
    Quad q;
    Rs64GlesTarget *t = rs64_gles_target_create(CRISP, CRISP);
    u8 *pixels = malloc(CRISP * CRISP * 4);

    texels[0] = rgba(255, 0, 0);
    texels[1] = rgba(0, 255, 0);
    texels[2] = rgba(0, 0, 255);
    texels[3] = rgba(255, 255, 255);
    check(t != NULL, "a target is made");
    if (t == NULL) {
        free(pixels);
        return;
    }
    quad_frame(&q, CRISP, CRISP, 0xC0FFEE, texels, 1);
    rs64_gles_draw_frame_to(t, &q.frame);
    rs64_gles_target_read_rgba(t, pixels);
    check(distinct_colours(pixels, CRISP * CRISP) == 4, "a 2x2 nearest texture scaled to 200x200 has exactly 4 colours");
    check(pixels[0] == 255 && pixels[1] == 0 && pixels[2] == 0, "top left is texel 0");
    check(pixels[((CRISP - 1) * CRISP + CRISP - 1) * 4 + 2] == 255 && pixels[((CRISP - 1) * CRISP + CRISP - 1) * 4] == 255,
          "bottom right is texel 3");
    quad_frame(&q, CRISP, CRISP, 0xC0FFEF, texels, 0);
    rs64_gles_draw_frame_to(t, &q.frame);
    rs64_gles_target_read_rgba(t, pixels);
    check(distinct_colours(pixels, CRISP * CRISP) > 4, "the same texture without nearest is filtered");
    rs64_gles_target_destroy(t);
    free(pixels);
}

TEST(two_targets_keep_their_own_state) {
    u32 red[4], green[4];
    Quad top, bottom;
    Rs64GlesTarget *t = rs64_gles_target_create(BOTTOM_W, BOTTOM_H);
    u8 *first = malloc(TOP_W * TOP_H * 4);
    u8 *second = malloc(TOP_W * TOP_H * 4);
    u8 *low = malloc(BOTTOM_W * BOTTOM_H * 4);
    GLint bound = -1;
    int i;
    const u8 *c;

    for (i = 0; i < 4; i++) {
        red[i] = rgba(200, 40, 60);
        green[i] = rgba(20, 220, 30);
    }
    check(t != NULL, "the bottom target is made");
    if (t == NULL) {
        free(first);
        free(second);
        free(low);
        return;
    }
    check(rs64_gles_target_framebuffer(t) != 0 && rs64_gles_target_framebuffer(t) != rs64_gles_framebuffer(),
          "the bottom target has its own framebuffer");
    quad_frame(&top, TOP_W / 2, TOP_H, 0x5150, red, 0);
    top.frame.width = TOP_W;
    rs64_gles_draw_frame(&top.frame);
    rs64_gles_read_rgba(first);

    quad_frame(&bottom, BOTTOM_W, BOTTOM_H, 0x5150, green, 1);
    rs64_gles_draw_frame_to(t, &bottom.frame);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    check(bound == (GLint)rs64_gles_framebuffer(), "drawing the bottom target gives the top framebuffer back");
    rs64_gles_target_read_rgba(t, low);
    c = &low[(BOTTOM_H / 2 * BOTTOM_W + BOTTOM_W / 2) * 4];
    check(c[0] == 20 && c[1] == 220 && c[2] == 30, "the bottom uses its own texture, not the top's with the same key");

    quad_frame(&top, TOP_W / 2, TOP_H, 0x5150, red, 0);
    top.frame.width = TOP_W;
    rs64_gles_draw_frame(&top.frame);
    rs64_gles_read_rgba(second);
    check(memcmp(first, second, TOP_W * TOP_H * 4) == 0, "the second top frame is unchanged by the bottom frame");
    c = &second[(TOP_H / 2 * TOP_W + TOP_W / 4) * 4];
    check(c[0] == 200 && c[1] == 40 && c[2] == 60, "the top still shows its own texture");

    rs64_gles_target_destroy(t);
    free(first);
    free(second);
    free(low);
}

TEST(read_and_draw_bindings_are_kept_apart) {
    u32 green[4];
    Quad bottom;
    Rs64GlesTarget *t = rs64_gles_target_create(BOTTOM_W, BOTTOM_H);
    Rs64GlesTarget *window = rs64_gles_target_create(BOTTOM_W, BOTTOM_H);
    u8 *low = malloc(BOTTOM_W * BOTTOM_H * 4);
    GLint read = -1, draw = -1;
    int i;

    for (i = 0; i < 4; i++) {
        green[i] = rgba(20, 220, 30);
    }
    check(t != NULL && window != NULL, "two targets are made");
    if (t == NULL || window == NULL) {
        rs64_gles_target_destroy(t);
        rs64_gles_target_destroy(window);
        free(low);
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, rs64_gles_framebuffer());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, rs64_gles_target_framebuffer(window));
    quad_frame(&bottom, BOTTOM_W, BOTTOM_H, 0x7777, green, 1);
    rs64_gles_draw_frame_to(t, &bottom.frame);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    check(read == (GLint)rs64_gles_framebuffer(), "drawing the bottom keeps the read framebuffer");
    check(draw == (GLint)rs64_gles_target_framebuffer(window), "drawing the bottom keeps the draw framebuffer");
    rs64_gles_target_read_rgba(t, low);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    check(read == (GLint)rs64_gles_framebuffer(), "reading the bottom keeps the read framebuffer");
    check(draw == (GLint)rs64_gles_target_framebuffer(window), "reading the bottom keeps the draw framebuffer");
    glBindFramebuffer(GL_FRAMEBUFFER, rs64_gles_framebuffer());
    rs64_gles_target_destroy(t);
    rs64_gles_target_destroy(window);
    free(low);
}

TEST(target_draws_after_a_context_loss) {
    u32 green[4];
    Quad bottom;
    Rs64GlesTarget *t = rs64_gles_target_create(BOTTOM_W, BOTTOM_H);
    u8 *low = malloc(BOTTOM_W * BOTTOM_H * 4);
    const u8 *c;
    int i;

    for (i = 0; i < 4; i++) {
        green[i] = rgba(20, 220, 30);
    }
    check(t != NULL, "a target is made before the loss");
    if (t == NULL) {
        free(low);
        return;
    }
    quad_frame(&bottom, BOTTOM_W, BOTTOM_H, 0x8888, green, 1);
    rs64_gles_draw_frame_to(t, &bottom.frame);
    rs64_gles_context_lost();
    check(rs64_gles_target_init(TOP_W, TOP_H) == 0, "the top target is rebuilt after the loss");
    memset(low, 0, BOTTOM_W * BOTTOM_H * 4);
    quad_frame(&bottom, BOTTOM_W, BOTTOM_H, 0x8888, green, 1);
    rs64_gles_draw_frame_to(t, &bottom.frame);
    check(rs64_gles_target_framebuffer(t) != 0, "the bottom target has a framebuffer after the loss");
    rs64_gles_target_read_rgba(t, low);
    c = &low[(BOTTOM_H / 2 * BOTTOM_W + BOTTOM_W / 2) * 4];
    check(c[0] == 20 && c[1] == 220 && c[2] == 30, "the bottom target still draws its texture after a context loss");
    rs64_gles_target_destroy(t);
    free(low);
}

int main(void) {
    if (rs64_gles_offscreen_init(TOP_W, TOP_H) != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    return rs64_test_run();
}
