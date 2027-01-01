#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gfx/hd_pack.h"
#include "../src/debug/debug.h"
#include "../src/gles/gles.h"
#include "../src/gles/sun.h"
#include "../src/widescreen.h"

#define SIZE 64
#define BARS_W 160
#define BARS_H 60

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[64];
static Rs64GfxDraw draws[8];
static Rs64GfxTexture textures[2];
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];

static void begin(void) {
    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.textures = textures;
    frame.width = SIZE;
    frame.height = SIZE;
}

static void combine(Rs64GfxDraw *d, Gfx g) {
    d->combine_hi = g.words.w0 & 0xFFFFFF;
    d->combine_lo = g.words.w1;
}

static Rs64GfxDraw *draw(u32 cycle, u32 render_mode, Gfx cc) {
    Rs64GfxDraw *d = &draws[frame.draw_count++];
    d->othermode_h = cycle | G_TF_POINT;
    d->othermode_l = render_mode;
    combine(d, cc);
    d->texture[0] = d->texture[1] = -1;
    d->cimg = 0x200;
    d->zimg = 0x100;
    d->viewport_scale[0] = SIZE / 2;
    d->viewport_scale[1] = SIZE / 2;
    d->viewport_trans[0] = SIZE / 2;
    d->viewport_trans[1] = SIZE / 2;
    d->first_vertex = frame.vertex_count;
    return d;
}

static void corner(float x, float y, float z, float s, float t, u8 r, u8 g, u8 b, u8 a) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];
    v->x = x;
    v->y = y;
    v->z = z;
    v->w = 1;
    v->s = s;
    v->t = t;
    v->r = r;
    v->g = g;
    v->b = b;
    v->a = a;
    frame.draws[frame.draw_count - 1].vertex_count++;
}

static void screen_quad(float x0, float y0, float x1, float y1, float s1, float t1, u8 r, u8 g, u8 b, u8 a) {
    frame.draws[frame.draw_count - 1].screen_space = 1;
    corner(x0, y0, 0, 0, 0, r, g, b, a);
    corner(x1, y0, 0, s1, 0, r, g, b, a);
    corner(x1, y1, 0, s1, t1, r, g, b, a);
    corner(x0, y0, 0, 0, 0, r, g, b, a);
    corner(x1, y1, 0, s1, t1, r, g, b, a);
    corner(x0, y1, 0, 0, t1, r, g, b, a);
}

static void clip_quad(float z, u8 r, u8 g, u8 b) {
    corner(-1, -1, z, 0, 0, r, g, b, 255);
    corner(1, -1, z, 0, 0, r, g, b, 255);
    corner(1, 1, z, 0, 0, r, g, b, 255);
    corner(-1, -1, z, 0, 0, r, g, b, 255);
    corner(1, 1, z, 0, 0, r, g, b, 255);
    corner(-1, 1, z, 0, 0, r, g, b, 255);
}

static void depth_clear(void) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d = draw(G_CYC_FILL, 0, cc);
    d->cimg = 0x100;
    d->fill_color = 0xFFFCFFFC;
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 255, 255, 255, 255);
}

static const u8 *pixel(int x, int y) {
    return &pixels[(y * SIZE + x) * 4];
}

static int near_rgb(const u8 *p, int r, int g, int b, int tolerance) {
    int ok = abs(p[0] - r) <= tolerance && abs(p[1] - g) <= tolerance && abs(p[2] - b) <= tolerance;
    if (!ok) {
        fprintf(stderr, "  pixel is %d,%d,%d, expected %d,%d,%d\n", p[0], p[1], p[2], r, g, b);
    }
    return ok;
}

static void render(void) {
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
}

TEST(clear_and_shade) {
    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 255, 0, 255);
    render();
    check(near_rgb(pixel(32, 32), 0, 255, 0, 0), "clear_and_shade: green at the centre");
}

TEST(texture_modulate) {
    static u8 checker[2 * 2 * 4] = {255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255, 255};
    Rs64GfxDraw *d;

    begin();
    textures[0].width = 2;
    textures[0].height = 2;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].rgba = (u32 *)checker;
    textures[0].key = 0x1234;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    screen_quad(0, 0, SIZE, SIZE, 2, 2, 255, 255, 255, 255);
    render();
    check(near_rgb(pixel(16, 16), 255, 255, 255, 0), "texture_modulate: top-left texel white");
    check(near_rgb(pixel(48, 16), 0, 0, 0, 0), "texture_modulate: top-right texel black");
    check(near_rgb(pixel(16, 48), 0, 0, 0, 0), "texture_modulate: bottom-left texel black");
    check(near_rgb(pixel(48, 48), 255, 255, 255, 0), "texture_modulate: bottom-right texel white");
}

TEST(triangle_st_scaled) {
    static u8 checker[2 * 2 * 4] = {255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255, 255};
    Rs64GfxDraw *d;

    begin();
    textures[0].width = 2;
    textures[0].height = 2;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].rgba = (u32 *)checker;
    textures[0].key = 0x5678;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->texture_count = 1;
    d->texture[0] = 0;
    d->texture_scale_s = 0x8000;
    d->texture_scale_t = 0x8000;
    corner(-1, -1, 0, 0, 0, 255, 255, 255, 255);
    corner(1, -1, 0, 128, 0, 255, 255, 255, 255);
    corner(1, 1, 0, 128, 128, 255, 255, 255, 255);
    corner(-1, -1, 0, 0, 0, 255, 255, 255, 255);
    corner(1, 1, 0, 128, 128, 255, 255, 255, 255);
    corner(-1, 1, 0, 0, 128, 255, 255, 255, 255);
    render();
    check(near_rgb(pixel(16, 16), 255, 255, 255, 0), "triangle_st_scaled: top-left texel white");
    check(near_rgb(pixel(48, 16), 0, 0, 0, 0), "triangle_st_scaled: raw s times scale over 32 gives texels");
}

TEST(prim_combine) {
    Rs64GfxDraw *d;

    begin();
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_PRIMITIVE, G_CC_PRIMITIVE));
    d->prim_color = 0x0000FFFF;
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 255, 0, 0, 255);
    render();
    check(near_rgb(pixel(32, 32), 0, 0, 255, 0), "prim_combine: blue");
}

TEST(alpha_blend) {
    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 255, 0, 255);
    draw(G_CYC_1CYCLE, G_RM_XLU_SURF | G_RM_XLU_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 255, 0, 0, 128);
    render();
    check(near_rgb(pixel(32, 32), 128, 128, 0, 3), "alpha_blend: half red over green");
}

TEST(depth_test) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);

    begin();
    depth_clear();
    draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    clip_quad(0.5f, 255, 0, 0);
    draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    clip_quad(-0.5f, 0, 255, 0);
    render();
    check(near_rgb(pixel(32, 32), 0, 255, 0, 0), "depth_test: nearer quad drawn second wins");

    begin();
    depth_clear();
    draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    clip_quad(-0.5f, 0, 255, 0);
    draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    clip_quad(0.5f, 255, 0, 0);
    render();
    check(near_rgb(pixel(32, 32), 0, 255, 0, 0), "depth_test: farther quad drawn second loses");
}

static const u8 *tower_behind_the_dome(u8 far_sky, u32 depth_source, u16 prim_z) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d;

    begin();
    depth_clear();
    d = draw(G_CYC_1CYCLE, Z_UPD | depth_source, cc);
    d->far_sky = far_sky;
    d->prim_z = prim_z;
    clip_quad(0.5f, 0, 0, 255);
    d = draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    d->far_sky = far_sky;
    clip_quad(0.9f, 255, 0, 0);
    render();
    return pixel(32, 32);
}

TEST(mist_in_front_of_an_object_keeps_its_own_depth_under_the_far_sky) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d;

    begin();
    depth_clear();
    draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    clip_quad(0.5f, 255, 0, 0);
    d = draw(G_CYC_1CYCLE, G_RM_ZB_XLU_SURF | G_RM_ZB_XLU_SURF2 | G_ZS_PRIM, cc);
    d->far_sky = 1;
    d->prim_z = 32703;
    clip_quad(0.0f, 0, 0, 255);
    render();
    check(near_rgb(pixel(32, 32), 0, 0, 255, 0), "far sky: near mist with a far fixed depth still covers the object");
}

TEST(a_sky_at_the_far_plane_leaves_far_objects_whole) {
    check(near_rgb(tower_behind_the_dome(1, G_ZS_PRIM, 32702), 255, 0, 0, 0), "far sky: the object shows over the sky");
    check(near_rgb(tower_behind_the_dome(0, G_ZS_PRIM, 32702), 0, 0, 255, 0), "far sky: without the mark the dome hides it");
    check(near_rgb(tower_behind_the_dome(1, G_ZS_PIXEL, 32702), 0, 0, 255, 0), "far sky: a draw with its own depth keeps it");
    check(near_rgb(tower_behind_the_dome(1, G_ZS_PRIM, 0), 0, 0, 255, 0), "far sky: a near fixed depth changes nothing");
}

TEST(a_sky_whose_depth_grows_with_w_stays_at_the_far_plane) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d;
    u32 i;

    begin();
    depth_clear();
    d = draw(G_CYC_1CYCLE, Z_UPD | G_ZS_PRIM, cc);
    d->far_sky = 1;
    d->prim_z = 32703;
    clip_quad(0.5f, 0, 0, 255);
    for (i = d->first_vertex; i < frame.vertex_count; i++) {
        vertices[i].x *= 18.0f;
        vertices[i].y *= 18.0f;
        vertices[i].z *= 18.0f;
        vertices[i].w *= 18.0f;
    }
    draw(G_CYC_1CYCLE, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2, cc);
    clip_quad(0.9f, 255, 0, 0);
    render();
    check(near_rgb(pixel(32, 32), 255, 0, 0, 0), "far sky: a dome 18 units away is at the far plane too");
}

TEST(rectangles_after_the_sky_are_not_at_the_far_plane) {
    Rs64GfxDraw d;

    memset(&d, 0, sizeof(d));
    d.far_sky = 1;
    d.othermode_l = Z_UPD | G_ZS_PRIM;
    d.prim_z = 32703;
    check(rs64_gfx_at_far_plane(&d), "far sky: the sky is at the far plane");
    d.screen_space = 1;
    check(!rs64_gfx_at_far_plane(&d), "far sky: a rectangle with the sky's fixed depth is not");
}

TEST(clip_y_grows_down) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);

    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, cc);
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 0, 255, 255);
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, cc);
    corner(-1, 0, 0, 0, 0, 255, 0, 0, 255);
    corner(1, 0, 0, 0, 0, 255, 0, 0, 255);
    corner(1, 1, 0, 0, 0, 255, 0, 0, 255);
    corner(-1, 0, 0, 0, 0, 255, 0, 0, 255);
    corner(1, 1, 0, 0, 0, 255, 0, 0, 255);
    corner(-1, 1, 0, 0, 0, 255, 0, 0, 255);
    render();
    check(near_rgb(pixel(32, 48), 255, 0, 0, 0), "clip_y_grows_down: positive clip y is the lower half");
    check(near_rgb(pixel(32, 16), 0, 0, 255, 0), "clip_y_grows_down: the upper half is untouched");
}

TEST(framebuffer_stays_opaque) {
    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 10, 20, 30, 0);
    draw(G_CYC_1CYCLE, G_RM_XLU_SURF | G_RM_XLU_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE / 2, SIZE, 0, 0, 200, 0, 0, 64);
    render();
    check(pixel(48, 32)[3] == 255, "framebuffer_stays_opaque: an alpha 0 draw leaves the screen opaque");
    check(pixel(16, 32)[3] == 255, "framebuffer_stays_opaque: a blended draw leaves the screen opaque");
    check(near_rgb(pixel(48, 32), 10, 20, 30, 0), "framebuffer_stays_opaque: colour still written");
}

TEST(unknown_combine_falls_back) {
    Rs64GfxDraw *d;

    begin();
    rs64_gles_test_break_next_shader();
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineLERP(0, 0, 0, ENVIRONMENT, 0, 0, 0, 1, 0, 0, 0, ENVIRONMENT, 0, 0, 0, 1));
    d->env_color = 0x000000FF;
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 255, 0, 255, 255);
    render();
    check(near_rgb(pixel(32, 32), 255, 0, 255, 0), "unknown_combine_falls_back: drawn in vertex colour");
}

TEST(fog_by_shade_alpha) {
    Rs64GfxDraw *d;

    begin();
    d = draw(G_CYC_2CYCLE, GBL_c1(G_BL_CLR_FOG, G_BL_A_SHADE, G_BL_CLR_IN, G_BL_1MA) | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_PASS2));
    d->fog_color = 0x0000FFFF;
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 255, 0, 0, 64);
    render();
    check(near_rgb(pixel(32, 32), 191, 0, 64, 2), "fog_by_shade_alpha: a quarter of the way to the fog colour");
}

TEST(fog_by_fog_alpha) {
    Rs64GfxDraw *d;

    begin();
    d = draw(G_CYC_2CYCLE, GBL_c1(G_BL_CLR_FOG, G_BL_A_FOG, G_BL_CLR_IN, G_BL_1MA) | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_PASS2));
    d->fog_color = 0x0000FF40;
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 255, 0, 0, 255);
    render();
    check(near_rgb(pixel(32, 32), 191, 0, 64, 2), "fog_by_fog_alpha: the fog colour's own alpha picks the mix");
}

TEST(bilerp_texel_centres_on_integers) {
    static u8 stripe[2 * 4] = {255, 255, 255, 255, 0, 0, 0, 255};
    Rs64GfxDraw *d;

    begin();
    textures[0].width = 2;
    textures[0].height = 1;
    textures[0].rgba = (u32 *)stripe;
    textures[0].key = 0x9ABC;
    textures[0].clamp_s = textures[0].clamp_t = 0;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    corner(-1, -1, 0, 0, 0, 255, 255, 255, 255);
    corner(1, -1, 0, 1, 0, 255, 255, 255, 255);
    corner(1, 1, 0, 1, 1, 255, 255, 255, 255);
    corner(-1, -1, 0, 0, 0, 255, 255, 255, 255);
    corner(1, 1, 0, 1, 1, 255, 255, 255, 255);
    corner(-1, 1, 0, 0, 1, 255, 255, 255, 255);
    render();
    check(near_rgb(pixel(0, 32), 253, 253, 253, 4), "bilerp: s = 0 samples texel 0 alone");
    check(near_rgb(pixel(32, 32), 125, 125, 125, 4), "bilerp: s = 0.5 is halfway to texel 1");
}

static u8 big[256 * 256 * 4];

static const u8 *big_pixel(int x, int y) {
    return &big[(y * 256 + x) * 4];
}

TEST(fill_scales_to_target) {
    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 0, 0, 255);
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(16, 16, 32, 32, 0, 0, 255, 0, 0, 255);
    rs64_gles_target_init(256, 256);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(big);
    check(near_rgb(big_pixel(64, 64), 255, 0, 0, 0), "fill_scales_to_target: top-left corner inside");
    check(near_rgb(big_pixel(127, 127), 255, 0, 0, 0), "fill_scales_to_target: bottom-right corner inside");
    check(near_rgb(big_pixel(63, 63), 0, 0, 0, 0), "fill_scales_to_target: left of the corner outside");
    check(near_rgb(big_pixel(128, 128), 0, 0, 0, 0), "fill_scales_to_target: right of the corner outside");
    rs64_gles_target_init(SIZE, SIZE);
}

#define WIDE 288

static u8 wide[WIDE * WIDE * 4];
static u8 red_blue[2 * 4] = {255, 0, 0, 255, 0, 0, 255, 255};

static const u8 *wide_pixel(int x, int y) {
    return &wide[(y * WIDE + x) * 4];
}

static Rs64GfxDraw *red_blue_draw(u32 cycle, u32 filter, Gfx cc) {
    Rs64GfxDraw *d;

    textures[0].width = 2;
    textures[0].height = 1;
    textures[0].rgba = (u32 *)red_blue;
    textures[0].key = 0x5EED;
    textures[0].clamp_s = textures[0].clamp_t = 0;
    frame.texture_count = 1;
    d = draw(cycle, G_RM_OPA_SURF | G_RM_OPA_SURF2, cc);
    d->othermode_h = cycle | filter;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    return d;
}

static void render_wide(void) {
    rs64_gles_target_init(WIDE, WIDE);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(wide);
    rs64_gles_target_init(SIZE, SIZE);
}

TEST(sharp_texrect_even) {
    int pair;

    begin();
    red_blue_draw(G_CYC_COPY, G_TF_POINT, (Gfx)gsDPSetCombineMode(G_CC_DECALRGBA, G_CC_DECALRGBA));
    screen_quad(0, 0, 8, 8, 8, 1, 255, 255, 255, 255);
    render_wide();
    for (pair = 0; pair < 4; pair++) {
        int x;
        int red = 0;
        int mixed = 0;
        for (x = pair * 9; x < pair * 9 + 9; x++) {
            const u8 *p = wide_pixel(x, 10);
            red += p[0];
            mixed += p[0] != 0 && p[0] != 255;
        }
        check(red >= 255 * 9 / 2 - 64 && red <= 255 * 9 / 2 + 64, "sharp_texrect_even: each texel covers 4.5 pixels");
        check(mixed <= 2, "sharp_texrect_even: at most one blended pixel per edge");
    }
    check(near_rgb(wide_pixel(2, 10), 255, 0, 0, 0), "sharp_texrect_even: a texel's middle is pure");
}

TEST(sharp_skips_3d) {
    int x;
    int mixed = 0;

    begin();
    red_blue_draw(G_CYC_1CYCLE, G_TF_POINT, (Gfx)gsDPSetCombineMode(G_CC_DECALRGBA, G_CC_DECALRGBA));
    corner(-1, -1, 0, 0, 0, 255, 255, 255, 255);
    corner(1, -1, 0, 8, 0, 255, 255, 255, 255);
    corner(1, 1, 0, 8, 1, 255, 255, 255, 255);
    corner(-1, -1, 0, 0, 0, 255, 255, 255, 255);
    corner(1, 1, 0, 8, 1, 255, 255, 255, 255);
    corner(-1, 1, 0, 0, 1, 255, 255, 255, 255);
    render_wide();
    for (x = 0; x < WIDE; x++) {
        const u8 *p = wide_pixel(x, 100);
        mixed += p[0] != 0 && p[0] != 255;
    }
    check(mixed == 0, "sharp_skips_3d: point-sampled 3D keeps hard texel edges");
}

TEST(sharp_skips_bilinear) {
    begin();
    red_blue_draw(G_CYC_1CYCLE, G_TF_BILERP, (Gfx)gsDPSetCombineMode(G_CC_DECALRGBA, G_CC_DECALRGBA));
    screen_quad(0, 0, 8, 8, 2, 1, 255, 255, 255, 255);
    render_wide();
    check(wide_pixel(18, 10)[0] > 64 && wide_pixel(18, 10)[0] < 192, "sharp_skips_bilinear: bilinear 2D still blends between texels");
}

TEST(sharp_constant_t_on_a_row_edge) {
    static u8 rows[2 * 2 * 4] = {255, 0, 0, 255, 255, 0, 0, 255, 0, 0, 255, 255, 0, 0, 255, 255};
    Rs64GfxDraw *d;

    begin();
    textures[0].width = 2;
    textures[0].height = 2;
    textures[0].rgba = (u32 *)rows;
    textures[0].key = 0x0ED6E;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    frame.texture_count = 1;
    d = draw(G_CYC_COPY, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_DECALRGBA, G_CC_DECALRGBA));
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    d->screen_space = 1;
    corner(0, 0, 0, 0, 1, 255, 255, 255, 255);
    corner(8, 0, 0, 2, 1, 255, 255, 255, 255);
    corner(8, 8, 0, 2, 1, 255, 255, 255, 255);
    corner(0, 0, 0, 0, 1, 255, 255, 255, 255);
    corner(8, 8, 0, 2, 1, 255, 255, 255, 255);
    corner(0, 8, 0, 0, 1, 255, 255, 255, 255);
    render_wide();
    check(near_rgb(wide_pixel(10, 10), 0, 0, 255, 0), "sharp_constant_t: a constant t on a row edge picks that row, as nearest does");
    check(near_rgb(wide_pixel(30, 20), 0, 0, 255, 0), "sharp_constant_t: the whole strip is that row");
}

static void wr32(u8 *p, u32 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static void wr64(u8 *p, u64 v) {
    wr32(p, (u32)v);
    wr32(p + 4, (u32)(v >> 32));
}

TEST(hd_ktx2_uv_scaling) {
    static const u8 magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
    u32 body_off = 80 + 24 + 4;
    u32 body_len = 8 * 8 * 4;
    u8 *ktx = calloc(1, body_off + body_len);
    u8 *px = ktx + body_off;
    int x, y;
    Rs64GfxDraw *d;

    memcpy(ktx, magic, 12);
    wr32(ktx + 12, RS64_VK_FORMAT_R8G8B8A8_UNORM);
    wr32(ktx + 16, 1);
    wr32(ktx + 20, 8);
    wr32(ktx + 24, 8);
    wr32(ktx + 36, 1);
    wr32(ktx + 40, 1);
    wr32(ktx + 48, 80 + 24);
    wr32(ktx + 52, 4);
    wr64(ktx + 80, body_off);
    wr64(ktx + 88, body_len);
    wr64(ktx + 96, body_len);
    wr32(ktx + 80 + 24, 4);

    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            u8 *c = &px[(y * 8 + x) * 4];
            int q = (y >= 4 ? 2 : 0) + (x >= 4 ? 1 : 0);
            c[0] = (q == 0 || q == 3) ? 255 : 0;
            c[1] = (q == 1) ? 255 : 0;
            c[2] = (q == 2) ? 255 : 0;
            c[3] = 255;
        }
    }

    begin();
    memset(&textures[0], 0, sizeof(textures[0]));
    textures[0].width = 8;
    textures[0].height = 8;
    textures[0].n64_width = 2;
    textures[0].n64_height = 2;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].ktx2 = ktx;
    textures[0].ktx2_size = body_off + body_len;
    textures[0].key = 0x9999;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    screen_quad(0, 0, SIZE, SIZE, 2, 2, 255, 255, 255, 255);
    render();

    check(near_rgb(pixel(16, 16), 255, 0, 0, 0), "hd_ktx2: top-left quadrant red");
    check(near_rgb(pixel(48, 16), 0, 255, 0, 0), "hd_ktx2: top-right quadrant green");
    check(near_rgb(pixel(16, 48), 0, 0, 255, 0), "hd_ktx2: bottom-left quadrant blue");
    check(near_rgb(pixel(48, 48), 255, 0, 0, 0), "hd_ktx2: bottom-right quadrant red");

    begin();
    textures[0].alpha_is_red = 1;
    textures[0].key = 0x999A;
    frame.texture_count = 1;
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 10, 20, 30, 255);
    d = draw(G_CYC_1CYCLE, G_RM_XLU_SURF | G_RM_XLU_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    screen_quad(0, 0, SIZE, SIZE, 2, 2, 255, 255, 255, 255);
    render();
    check(near_rgb(pixel(16, 16), 255, 0, 0, 0), "alpha_is_red: red stays solid");
    check(near_rgb(pixel(48, 16), 10, 20, 30, 0), "alpha_is_red: green is clear");
    check(near_rgb(pixel(16, 48), 10, 20, 30, 0), "alpha_is_red: blue is clear");

    begin();
    textures[0].strength = 128;
    frame.texture_count = 1;
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 100, 100, 100, 255);
    d = draw(G_CYC_1CYCLE, G_RM_XLU_SURF | G_RM_XLU_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA_PRIM, G_CC_MODULATERGBA_PRIM));
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    d->prim_color = 0xFFFFFFFF;
    screen_quad(0, 0, SIZE, SIZE, 2, 2, 255, 255, 255, 255);
    render();
    free(ktx);
    textures[0].ktx2 = NULL;
    textures[0].alpha_is_red = 0;
    textures[0].strength = 0;
    check(near_rgb(pixel(16, 16), 114, 50, 50, 2), "strength: colour and alpha are both halved");
}

TEST(a_picture_part_is_drawn_from_its_offset) {
    static const struct {
        float s, t;
        u8 rgb[3];
        const char *what;
    } parts[] = {
        {0, 0, {255, 0, 0}, "picture part: no offset"},
        {5, 1, {0, 255, 0}, "picture part: moved right"},
        {1, 5, {0, 0, 255}, "picture part: moved down"},
    };
    static u8 quarters[8 * 8 * 4];
    u32 i;
    int x;
    int y;

    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            u8 *c = &quarters[(y * 8 + x) * 4];
            c[0] = x < 4 && y < 4 ? 255 : 0;
            c[1] = x >= 4 && y < 4 ? 255 : 0;
            c[2] = y >= 4 ? 255 : 0;
            c[3] = 255;
        }
    }
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        Rs64GfxDraw *d;
        begin();
        memset(&textures[0], 0, sizeof(textures[0]));
        textures[0].width = textures[0].height = 8;
        textures[0].clamp_s = textures[0].clamp_t = 1;
        textures[0].rgba = (u32 *)quarters;
        textures[0].key = 0x9A47;
        frame.texture_count = 1;
        d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
                 (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
        d->texture_count = 1;
        d->texture[0] = 0;
        d->st_in_texels = 1;
        d->picture_s[0] = parts[i].s;
        d->picture_t[0] = parts[i].t;
        screen_quad(0, 0, SIZE, SIZE, 2, 2, 255, 255, 255, 255);
        render();
        check(near_rgb(pixel(32, 32), parts[i].rgb[0], parts[i].rgb[1], parts[i].rgb[2], 0), parts[i].what);
    }
}

#define BAR_COLUMNS 16
#define BAR_ROWS 8
#define BAR_ZOOM 4

static void bars_draw(int triangles, int column) {
    Rs64GfxDraw *d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
                          (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    float x0 = column * SIZE / 2.0f;
    float x1 = x0 + SIZE / 2.0f;

    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->picture_s[0] = column * BAR_COLUMNS / 2;
    if (!triangles) {
        d->st_in_texels = 1;
        screen_quad(x0, 0, x1, SIZE, BAR_COLUMNS / 2, BAR_ROWS, 255, 255, 255, 255);
        return;
    }
    d->picture_fit_s[0] = (BAR_COLUMNS / 2) / (BAR_COLUMNS / 2 - 1.0f);
    d->picture_fit_t[0] = BAR_ROWS / (BAR_ROWS - 1.0f);
    d->texture_scale_s = (BAR_COLUMNS / 2 - 1) * 32 * 65536 / 0x1000;
    d->texture_scale_t = (BAR_ROWS - 1) * 32 * 65536 / 0x1000;
    d->viewport_scale[1] = -SIZE / 2;
    x0 = x0 * 2 / SIZE - 1;
    x1 = x1 * 2 / SIZE - 1;
    corner(x0, 1, 0, 0, 0, 255, 255, 255, 255);
    corner(x1, 1, 0, 0x1000, 0, 255, 255, 255, 255);
    corner(x1, -1, 0, 0x1000, 0x1000, 255, 255, 255, 255);
    corner(x0, 1, 0, 0, 0, 255, 255, 255, 255);
    corner(x1, -1, 0, 0x1000, 0x1000, 255, 255, 255, 255);
    corner(x0, -1, 0, 0, 0x1000, 255, 255, 255, 255);
}

TEST(picture_tiles_drawn_as_triangles_match_the_rectangles) {
    static u8 bars[BAR_COLUMNS * BAR_ZOOM * BAR_ROWS * BAR_ZOOM * 4];
    static u8 rectangles[SIZE * SIZE * 4];
    int wrong = 0;
    int pass;
    u32 i;

    for (i = 0; i < sizeof(bars) / 4; i++) {
        bars[i * 4] = (u8)(i % (BAR_COLUMNS * BAR_ZOOM) * 4);
        bars[i * 4 + 1] = (u8)(i / (BAR_COLUMNS * BAR_ZOOM) * 8);
        bars[i * 4 + 3] = 255;
    }
    for (pass = 0; pass < 2; pass++) {
        begin();
        memset(&textures[0], 0, sizeof(textures[0]));
        textures[0].width = BAR_COLUMNS * BAR_ZOOM;
        textures[0].height = BAR_ROWS * BAR_ZOOM;
        textures[0].n64_width = BAR_COLUMNS;
        textures[0].n64_height = BAR_ROWS;
        textures[0].clamp_s = textures[0].clamp_t = 1;
        textures[0].rgba = (u32 *)bars;
        textures[0].key = 0x9A49;
        frame.texture_count = 1;
        bars_draw(pass, 0);
        bars_draw(pass, 1);
        render();
        if (pass == 0) {
            memcpy(rectangles, pixels, sizeof(rectangles));
        }
    }
    for (i = 0; i < sizeof(pixels); i++) {
        wrong += abs(pixels[i] - rectangles[i]) > 1;
    }
    checkf(wrong == 0, "picture tiles as triangles: %d values differ from the same tiles as rectangles", wrong);
}

TEST(hd_ktx2_corrupt_mip_falls_back_cleanly) {
    static const u8 magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
    u32 body_off = 80 + 2 * 24 + 4;
    u32 lvl0_len = 4 * 4 * 4;
    u8 *ktx = calloc(1, body_off + lvl0_len + 8);
    Rs64GfxDraw *d;

    memcpy(ktx, magic, 12);
    wr32(ktx + 12, RS64_VK_FORMAT_R8G8B8A8_UNORM);
    wr32(ktx + 16, 1);
    wr32(ktx + 20, 4);
    wr32(ktx + 24, 4);
    wr32(ktx + 36, 1);
    wr32(ktx + 40, 2);
    wr32(ktx + 48, 80 + 48);
    wr32(ktx + 52, 4);
    wr64(ktx + 80, body_off);
    wr64(ktx + 88, lvl0_len);
    wr64(ktx + 96, lvl0_len);
    wr64(ktx + 104, body_off + lvl0_len);
    wr64(ktx + 112, 4);
    wr64(ktx + 120, 4);
    wr32(ktx + 80 + 48, 4);

    begin();
    memset(&textures[0], 0, sizeof(textures[0]));
    textures[0].width = 4;
    textures[0].height = 4;
    textures[0].n64_width = 4;
    textures[0].n64_height = 4;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].ktx2 = ktx;
    textures[0].ktx2_size = body_off + lvl0_len + 8;
    textures[0].key = 0x999A;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
             (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    screen_quad(0, 0, SIZE, SIZE, 4, 4, 200, 100, 50, 255);
    render();
    free(ktx);
    textures[0].ktx2 = NULL;

    check(near_rgb(pixel(32, 32), 200, 100, 50, 1), "hd_ktx2_corrupt_mip: falls back to white texel modulated by vertex colour");
}

#define CUT_WIDE 64
#define CUT_WIDTH 32
#define CUT_ROWS 16
#define CUT_LEVELS 4

static u8 *cut_ktx(int width, int first, int astc, int levels, u32 *size) {
    static const u8 magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
    u32 at = 80 + 24 * (u32)levels + 4;
    u8 *ktx = calloc(1, 0x4000);
    int level;

    memcpy(ktx, magic, 12);
    wr32(ktx + 12, astc ? RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK : RS64_VK_FORMAT_R8G8B8A8_UNORM);
    wr32(ktx + 16, 1);
    wr32(ktx + 20, (u32)width);
    wr32(ktx + 24, CUT_ROWS);
    wr32(ktx + 36, 1);
    wr32(ktx + 40, (u32)levels);
    for (level = 0; level < levels; level++) {
        int unit = astc ? 4 : 1;
        int columns = ((width >> level) + unit - 1) / unit;
        int rows = ((CUT_ROWS >> level) + unit - 1) / unit;
        u32 start = at;
        int x;
        int y;

        for (y = 0; y < rows; y++) {
            for (x = 0; x < columns; x++) {
                int column = (first >> level) / unit + x;
                int shade = (column * 37 + y * 11 + level * 60) & 0xFF;
                if (astc) {
                    static const u8 plain[8] = {0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
                    memcpy(ktx + at, plain, 8);
                    ktx[at + 8] = ktx[at + 9] = (u8)shade;
                    ktx[at + 10] = ktx[at + 11] = (u8)(255 - shade);
                    ktx[at + 14] = ktx[at + 15] = 255;
                    at += 16;
                } else {
                    ktx[at] = (u8)shade;
                    ktx[at + 1] = (u8)(255 - shade);
                    ktx[at + 3] = 255;
                    at += 4;
                }
            }
        }
        wr64(ktx + 80 + level * 24, start);
        wr64(ktx + 88 + level * 24, at - start);
        wr64(ktx + 96 + level * 24, at - start);
    }
    *size = at;
    return ktx;
}

typedef struct {
    int stored, first, astc, levels;
    int width, crop_x, n64_width, picture_s;
    u32 key;
} CutPicture;

static void show_picture(const CutPicture *p, float shown) {
    u32 size;
    u8 *ktx = cut_ktx(p->stored, p->first, p->astc, p->levels, &size);
    Rs64GfxDraw *d;

    begin();
    memset(&textures[0], 0, sizeof(textures[0]));
    textures[0].width = (u16)p->width;
    textures[0].height = CUT_ROWS;
    textures[0].n64_width = (u16)p->n64_width;
    textures[0].n64_height = CUT_ROWS;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].crop_x = (u16)p->crop_x;
    textures[0].ktx2 = ktx;
    textures[0].ktx2_size = size;
    textures[0].key = p->key;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    d->picture_s[0] = (float)p->picture_s;
    screen_quad(0, 0, shown, shown / 2, CUT_WIDTH, CUT_ROWS, 255, 255, 255, 255);
    render();
    free(ktx);
    textures[0].ktx2 = NULL;
}

static void cut_picture(int cut, int astc, float shown, int side, int levels) {
    CutPicture p = {CUT_WIDTH, side, astc, levels, CUT_WIDTH, 0, CUT_WIDTH, 0, 0};

    if (cut) {
        p.stored += 2 * side;
        p.first = 0;
        p.crop_x = side;
    }
    p.key = 0xC07000 + (u32)(cut + astc * 2 + side * 4 + levels * 0x1000);
    show_picture(&p, shown);
}

static int astc_works(void) {
    const char *extensions = (const char *)glGetString(GL_EXTENSIONS);
    return extensions != NULL && strstr(extensions, "GL_KHR_texture_compression_astc_ldr") != NULL;
}

TEST(a_cut_picture_is_the_picture_without_its_sides) {
    static const float sizes[] = {64, 41, 20, 11, 6};
    static u8 want[sizeof(pixels)];
    int with_astc = astc_works();
    int astc;
    int i;

    for (astc = 0; astc <= with_astc; astc++) {
        for (i = 0; i < (int)(sizeof(sizes) / sizeof(sizes[0])); i++) {
            cut_picture(0, astc, sizes[i], CUT_WIDE, CUT_LEVELS);
            memcpy(want, pixels, sizeof(want));
            check(want[1] != want[0] || want[2] != 0, "the picture is drawn");
            cut_picture(1, astc, sizes[i], CUT_WIDE, CUT_LEVELS);
            checkf(memcmp(want, pixels, sizeof(want)) == 0, "%s at %.0f pixels: cut and stored alone are the same",
                   astc ? "ASTC" : "RGBA", sizes[i]);
        }
    }
    printf("ASTC pictures %s\n", with_astc ? "checked" : "not supported here, skipped");
}

TEST(a_cut_picture_uses_only_the_levels_that_split_cleanly) {
    static const float sizes[] = {32, 16, 8, 4};
    static const int sides[] = {2, 8};
    static u8 want[sizeof(pixels)];
    int with_astc = astc_works();
    int astc;
    int i;

    for (astc = 0; astc <= with_astc; astc++) {
        for (i = 0; i < 4; i++) {
            cut_picture(0, astc, sizes[i], sides[astc], 2);
            memcpy(want, pixels, sizeof(want));
            cut_picture(1, astc, sizes[i], sides[astc], CUT_LEVELS);
            checkf(memcmp(want, pixels, sizeof(want)) == 0, "%s at %.0f pixels: only the two clean levels are used",
                   astc ? "ASTC" : "RGBA", sizes[i]);
        }
    }
}

TEST(a_picture_that_cannot_be_cut_as_its_index_says_shows_its_middle) {
    static const struct {
        const char *what;
        CutPicture cut, whole;
    } cases[] = {
        {"narrower than the index says", {80, 0, 0, 4, 32, 64, 32, 8, 0xC17001}, {80, 0, 0, 4, 80, 0, 160, 72, 0xC17002}},
        {"wider than the index says", {96, 0, 0, 4, 32, 8, 32, 0, 0xC17003}, {96, 0, 0, 4, 96, 0, 48, 8, 0xC17004}},
        {"ASTC whose side is inside a block", {36, 0, 1, 1, 32, 2, 32, 0, 0xC17005}, {36, 0, 1, 1, 36, 0, 36, 2, 0xC17006}},
    };
    static u8 want[sizeof(pixels)];
    int count = astc_works() ? 3 : 2;
    int i;

    for (i = 0; i < count; i++) {
        show_picture(&cases[i].whole, 40);
        memcpy(want, pixels, sizeof(want));
        check(want[0] != 255 || want[1] != 255, "the whole picture is drawn");
        show_picture(&cases[i].cut, 40);
        checkf(memcmp(want, pixels, sizeof(want)) == 0, "%s: the middle of the whole picture shows, not %d,%d,%d",
               cases[i].what, pixel(4, 4)[0], pixel(4, 4)[1], pixel(4, 4)[2]);
    }
}

static u8 display[128 * SIZE * 4];

static void render_display(int widescreen) {
    rs64_gles_target_init(128, SIZE);
    rs64_gles_set_widescreen(widescreen);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(display);
    rs64_gles_set_widescreen(0);
    rs64_gles_target_init(SIZE, SIZE);
}

static int reds(int row) {
    int n = 0;
    int x;

    for (x = 0; x < 128; x++) {
        n += display[(row * 128 + x) * 4] == 255;
    }
    return n;
}

static int red_at(int x, int row) {
    return display[(row * 128 + x) * 4] == 255;
}

static void red_rect(float x0, float x1, int stretch) {
    Rs64GfxDraw *d;

    begin();
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    d->scissor[2] = SIZE * 4;
    d->scissor[3] = SIZE * 4;
    d->stretch = (u8)stretch;
    screen_quad(x0, 0, x1, SIZE, 0, 0, 255, 0, 0, 255);
}

TEST(a_stretched_rectangle_spans_the_display) {
    red_rect(0, SIZE, 1);
    render_display(1);
    check(red_at(0, 0) && red_at(127, 0) && red_at(0, SIZE - 1) && red_at(127, SIZE - 1),
          "stretched: both outer columns are drawn");
    check(reds(32) == 128, "stretched: so is every column between them");
    red_rect(SIZE / 2, SIZE, 1);
    render_display(1);
    check(!red_at(63, 32) && red_at(64, 32) && red_at(127, 32), "stretched: half way is the display's middle");
    red_rect(SIZE * 3 / 4, SIZE, 1);
    render_display(1);
    check(!red_at(95, 32) && red_at(96, 32), "stretched: three quarters is three quarters of the display");
}

TEST(an_unstretched_rectangle_keeps_the_picture) {
    red_rect(0, SIZE, 0);
    render_display(1);
    check(!red_at(0, 32) && !red_at(127, 32) && reds(32) == 85, "not stretched: the 4:3 picture only");
}

TEST(the_stretch_mark_does_nothing_at_off) {
    static u8 plain[sizeof(display)];

    red_rect(SIZE / 4, SIZE / 2, 0);
    render_display(0);
    memcpy(plain, display, sizeof(display));
    red_rect(SIZE / 4, SIZE / 2, 1);
    render_display(0);
    check(memcmp(plain, display, sizeof(display)) == 0, "off: the same picture with and without the mark");
}

#define MANY 100

static Rs64GfxVertex many_vertices[MANY * 3];
static Rs64GfxDraw many_draws[MANY];
static u8 white_texel[4] = {255, 255, 255, 255};
static u8 grey_texel[4] = {128, 128, 128, 255};

enum Change { SAME, BLEND, PRIM, PROGRAM, TEXTURE, SCISSOR, DEPTH };

static void many_frame(enum Change change, int three_d) {
    Gfx cc = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    Gfx other = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_MODULATERGB);
    int i;

    memset(&frame, 0, sizeof(frame));
    memset(many_draws, 0, sizeof(many_draws));
    memset(textures, 0, sizeof(textures));
    frame.vertices = many_vertices;
    frame.draws = many_draws;
    frame.textures = textures;
    frame.width = SIZE;
    frame.height = SIZE;
    textures[0].width = textures[0].height = 1;
    textures[0].rgba = (u32 *)white_texel;
    textures[0].key = 0xA11;
    textures[1].width = textures[1].height = 1;
    textures[1].rgba = (u32 *)grey_texel;
    textures[1].key = 0xA12;
    frame.texture_count = 2;
    for (i = 0; i < MANY; i++) {
        Rs64GfxDraw *d = &many_draws[frame.draw_count++];
        int second = i >= MANY / 2 && change != SAME;
        int v;
        d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
        d->othermode_l = second && change == BLEND ? G_RM_XLU_SURF | G_RM_XLU_SURF2
                         : second && change == DEPTH ? G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2
                                                     : G_RM_OPA_SURF | G_RM_OPA_SURF2;
        combine(d, second && change == PROGRAM ? other : cc);
        d->prim_color = second && change == PRIM ? 0xFF0000FF : 0xFFFFFFFF;
        d->texture_count = 1;
        d->texture[0] = second && change == TEXTURE ? 1 : 0;
        d->texture[1] = -1;
        d->st_in_texels = 1;
        d->screen_space = !three_d;
        d->cimg = 0x200;
        d->zimg = 0x100;
        d->viewport_scale[0] = d->viewport_scale[1] = SIZE / 2;
        d->viewport_trans[0] = d->viewport_trans[1] = SIZE / 2;
        if (second && change == SCISSOR) {
            d->scissor[2] = SIZE * 2;
            d->scissor[3] = SIZE * 2;
        }
        d->first_vertex = frame.vertex_count;
        for (v = 0; v < 3; v++) {
            Rs64GfxVertex *p = &many_vertices[frame.vertex_count++];
            memset(p, 0, sizeof(*p));
            p->x = (float)((i % 8) * 8 + (v == 1 ? 8 : 0));
            p->y = (float)((i / 8 % 8) * 8 + (v == 2 ? 8 : 0));
            p->w = 1;
            p->r = (u8)(i * 2);
            p->g = (u8)(255 - i * 2);
            p->b = 40;
            p->a = 255;
            d->vertex_count++;
        }
    }
}

static unsigned long long frame_counter(enum Rs64PerfCounter c, unsigned long long *programs) {
    unsigned long long n;

    rs64_perf_enable(1);
    rs64_gles_draw_frame(&frame);
    rs64_perf_frame_end();
    rs64_gles_draw_frame(&frame);
    rs64_perf_frame_end();
    n = rs64_perf_last()->counter[c];
    if (programs != NULL) {
        *programs = rs64_perf_last()->counter[RS64_PERF_PROGRAM_CHANGES];
    }
    rs64_perf_enable(0);
    return n;
}

static Rs64GfxTexture many[1200];

static void add_textures(u64 first, u32 count, int pack) {
    static u8 texel[4] = {255, 255, 255, 255};
    u32 i;

    for (i = 0; i < count; i++) {
        Rs64GfxTexture *t = &many[frame.texture_count++];
        memset(t, 0, sizeof(*t));
        t->key = first + i;
        t->width = t->height = 1;
        t->rgba = (u32 *)texel;
        if (pack) {
            snprintf(t->hd_key, sizeof(t->hd_key), "none");
            rs64_hd_pack_mark_drawn(first + i);
        }
    }
}

static void show_textures(u64 first, u32 count, int pack) {
    begin();
    frame.textures = many;
    add_textures(first, count, pack);
    rs64_gles_draw_frame(&frame);
}

static void old_pack_textures_and_a_nearly_full_cache(u64 old) {
    int i;

    rs64_gles_draw_forget();
    show_textures(old, 10, 1);
    for (i = 0; i < 3700; i++) {
        show_textures(0, 0, 0);
    }
    show_textures(old + 0x10000, 900, 0);
    for (i = 0; i < 300; i++) {
        show_textures(0, 0, 0);
    }
}

static u32 still_drawn(u64 first, u32 count) {
    u32 n = 0;
    u32 i;

    for (i = 0; i < count; i++) {
        n += rs64_hd_pack_is_drawn(first + i) != 0;
    }
    return n;
}

TEST(a_full_cache_drops_n64_textures_before_pack_ones) {
    const u64 old = 0x100000;
    const u64 fresh = 0x200000;
    int i;

    show_textures(old, 100, 1);
    for (i = 0; i < 300; i++) {
        show_textures(0, 0, 0);
    }
    show_textures(0x300000, 900, 0);
    for (i = 0; i < 300; i++) {
        show_textures(0, 0, 0);
    }
    show_textures(0x400000, 900, 0);
    check(still_drawn(old, 100) == 100, "pack textures outlive N64 ones");
    for (i = 0; i < 300; i++) {
        show_textures(0, 0, 0);
    }
    show_textures(fresh, 1000, 1);
    check(still_drawn(old, 100) == 0, "too many pack textures: the ones not on screen go, and are marked as gone");
    check(still_drawn(fresh, 1000) == 1000, "the ones on screen stay");
}

TEST(pack_textures_not_seen_for_long_are_dropped) {
    const u64 old = 0x500000;

    old_pack_textures_and_a_nearly_full_cache(old);
    check(still_drawn(old, 10) == 10, "they stay while there is room");
    show_textures(0x600000, 200, 0);
    check(still_drawn(old, 10) == 0, "pack textures from an old level go");
}

TEST(a_frame_keeps_the_cached_textures_it_uses) {
    const u64 old = 0x700000;

    old_pack_textures_and_a_nearly_full_cache(old);
    begin();
    frame.textures = many;
    add_textures(0x800000, 200, 0);
    add_textures(old, 10, 1);
    rs64_gles_draw_frame(&frame);
    check(still_drawn(old, 10) == 10, "new textures do not push out old ones later in the same frame");
}

TEST(hundred_draws_one_state_few_gl_calls) {
    unsigned long long programs = 0;
    unsigned long long calls;

    many_frame(SAME, 0);
    calls = frame_counter(RS64_PERF_GL_CALLS, &programs);
    checkf(calls < 20, "100 draws in one state make %llu GL calls, want under 20", calls);
    checkf(programs == 1, "100 draws in one state change program %llu times, want 1", programs);
}

TEST(one_state_change_costs_under_six_calls) {
    static const char *names[] = {"same", "blend", "prim colour", "program", "texture", "scissor", "depth"};
    int change;

    for (change = BLEND; change <= DEPTH; change++) {
        int three_d = change == DEPTH;
        unsigned long long base;
        unsigned long long calls;
        many_frame(SAME, three_d);
        base = frame_counter(RS64_PERF_GL_CALLS, NULL);
        many_frame((enum Change)change, three_d);
        calls = frame_counter(RS64_PERF_GL_CALLS, NULL);
        checkf(calls < base + 6, "a %s change costs %llu GL calls, want under 6", names[change], calls - base);
    }
}

TEST(merged_draws_keep_every_triangle) {
    int i;

    many_frame(SAME, 0);
    render();
    for (i = 0; i < 64; i++) {
        const u8 *p = pixel((i % 8) * 8 + 1, (i / 8) * 8 + 1);
        int at = i + 64 < MANY ? i + 64 : i;
        checkf(near_rgb(p, at * 2, 255 - at * 2, 40, 1), "merged draws: triangle %d drawn in order", at);
    }
}

TEST(only_the_bottom_target_drops_its_depth) {
    static u8 first[SIZE * SIZE * 4];
    static u8 second[SIZE * SIZE * 4];
    Rs64GlesTarget *target = rs64_gles_target_create(SIZE, SIZE);

    begin();
    draw(G_CYC_1CYCLE, Z_CMP | Z_UPD | G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE / 2, SIZE, 0, 0, 0, 255, 0, 255);
    check(frame_counter(RS64_PERF_TILE_DISCARDS, NULL) == 0, "the top screen keeps its depth for the next frame");
    rs64_gles_draw_frame_to(target, &frame);
    rs64_gles_target_read_rgba(target, first);
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_gles_draw_frame_to(target, &frame);
    rs64_perf_frame_end();
    rs64_perf_enable(0);
    check(rs64_perf_last()->counter[RS64_PERF_TILE_DISCARDS] == 1, "a target drops its depth once a picture");
    rs64_gles_target_read_rgba(target, second);
    check(memcmp(first, second, sizeof(first)) == 0, "the next picture is the same without the old depth");
    rs64_gles_target_destroy(target);
}

TEST(a_shader_is_linked_once) {
    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_PRIMITIVE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 255, 0, 255);
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_gles_draw_frame(&frame);
    rs64_perf_frame_end();
    check(rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS] == 1, "a new combine links one shader");
    rs64_gles_draw_frame(&frame);
    rs64_perf_frame_end();
    check(rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS] == 0, "the next frame reuses it");
    rs64_perf_enable(0);
}

static unsigned long long links_in_a_picture(void) {
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_gles_draw_frame(&frame);
    rs64_perf_frame_end();
    rs64_perf_enable(0);
    return rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS];
}

TEST(warmed_shaders_are_not_built_while_drawing) {
    static u8 cold[SIZE * SIZE * 4];
    unsigned long long links;
    int count;

    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_PRIMITIVE, G_CC_PRIMITIVE));
    frame.draws[0].combine_hi = 0x00ffffff;
    frame.draws[0].combine_lo = 0xfffe793c;
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 255, 0, 255);
    rs64_gles_shader_forget();
    check(links_in_a_picture() == 1, "a cold shader is built in the middle of the picture");
    render();
    memcpy(cold, pixels, sizeof(cold));
    rs64_gles_shader_forget();
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    count = rs64_gles_warm_shaders(0);
    rs64_perf_frame_end();
    links = rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS];
    checkf(count > 10 && links == (unsigned long long)count, "warming builds each of its %d shaders once, not %llu", count,
           links);
    rs64_gles_warm_shaders(0);
    rs64_perf_frame_end();
    check(rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS] == 0, "warming again builds nothing");
    check(links_in_a_picture() == 0, "a warmed shader is ready when it is drawn");
    render();
    check(memcmp(cold, pixels, sizeof(cold)) == 0, "a warmed shader draws the same picture");
}

static unsigned long long links_in_a_warming(int sun) {
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_gles_warm_shaders(sun);
    rs64_perf_frame_end();
    rs64_perf_enable(0);
    return rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS];
}

TEST(sun_shaders_are_warmed_only_with_sun_shadows) {
    unsigned long long links;
    Rs64GfxDraw d;
    int kind;

    begin();
    rs64_gles_shader_forget();
    links_in_a_warming(0);
    links = links_in_a_warming(1);
    checkf(links == 10, "turning sun shadows on builds their 10 shaders, not %llu", links);
    check(links_in_a_warming(1) == 0, "warming them again builds nothing");
    memset(&d, 0, sizeof(d));
    d.combine_hi = 0x00ffffff;
    d.combine_lo = 0xfffe793c;
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    for (kind = RS64_SUNLIT_GROUND; kind <= RS64_SUNLIT_OBJECT; kind++) {
        rs64_gles_program(&d, 0, 0, kind);
    }
    rs64_perf_frame_end();
    rs64_perf_enable(0);
    check(rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS] == 0, "ground and objects in the sun are ready to draw");
}

#define ZOOM_W 192
#define ZOOM_H 108

static u8 zoom_pixels[ZOOM_W * ZOOM_H * 4];

static const u8 *zoom_pixel(int x, int y) {
    return &zoom_pixels[(y * ZOOM_W + x) * 4];
}

static void bordered_frame(u8 area) {
    begin();
    frame.width = 640;
    frame.height = 170;
    frame.vi.valid = 1;
    frame.vi.top = 35.0f;
    frame.vi.height = 170.0f;
    frame.vi.first_row = 0.0f;
    frame.vi.lines_per_row = 1.0f;
    frame.area = area;
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    draws[0].area = area;
    draws[0].wide = (area & RS64_AREA_WIDE) != 0;
    screen_quad(0, 0, 640, 170, 0, 0, 0, 255, 0, 255);
    screen_quad(280, 65, 360, 105, 0, 0, 255, 0, 0, 255);
}

static void render_zoom(int w, int h, int widescreen) {
    rs64_gles_target_init(w, h);
    rs64_gles_set_widescreen(widescreen);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(zoom_pixels);
    rs64_gles_set_widescreen(0);
    rs64_gles_target_init(SIZE, SIZE);
}

static int red_run(const u8 *first, int step) {
    int i;
    int n = 0;

    for (i = 0; i < (step == 1 ? ZOOM_W : ZOOM_H); i++) {
        const u8 *p = first + (size_t)i * step * 4;
        n += p[0] == 255 && p[1] == 0;
    }
    return n;
}

TEST(a_zoomed_frame_has_no_bands) {
    int across;
    int down;

    bordered_frame(0);
    render_zoom(ZOOM_W, ZOOM_H, 1);
    check(near_rgb(zoom_pixel(96, 5), 0, 0, 0, 0), "no zoom: a black band above");
    check(near_rgb(zoom_pixel(96, 102), 0, 0, 0, 0), "no zoom: a black band below");
    check(near_rgb(zoom_pixel(5, 54), 0, 0, 0, 0), "no zoom: a black side");
    bordered_frame(RS64_AREA_ZOOM);
    render_zoom(ZOOM_W, ZOOM_H, 1);
    check(near_rgb(zoom_pixel(96, 0), 0, 255, 0, 0), "zoom: the top row is drawn");
    check(near_rgb(zoom_pixel(96, ZOOM_H - 1), 0, 255, 0, 0), "zoom: the bottom row is drawn");
    check(near_rgb(zoom_pixel(0, 54), 0, 255, 0, 0), "zoom: the left column is drawn");
    check(near_rgb(zoom_pixel(ZOOM_W - 1, 54), 0, 255, 0, 0), "zoom: the right column is drawn");
    across = red_run(zoom_pixel(0, 54), 1);
    down = red_run(zoom_pixel(96, 0), ZOOM_W);
    checkf(abs(across - 25) <= 1 && abs(down - 25) <= 1, "zoom: the square is %dx%d, want 25x25", across, down);
}

TEST(a_zoom_does_nothing_with_widescreen_off) {
    static u8 plain[ZOOM_W * ZOOM_H * 4];

    bordered_frame(0);
    render_zoom(ZOOM_W, ZOOM_H, 0);
    memcpy(plain, zoom_pixels, sizeof(plain));
    bordered_frame(RS64_AREA_ZOOM | RS64_AREA_FIT | RS64_AREA_WIDE);
    render_zoom(ZOOM_W, ZOOM_H, 0);
    check(memcmp(plain, zoom_pixels, sizeof(plain)) == 0, "off: the flags change no pixel");
}

#define FILL_W 240

static u8 fill_pixels[FILL_W * ZOOM_H * 4];

static int first_blue(int w, int row) {
    int x = 0;

    while (x < w && fill_pixels[(row * w + x) * 4 + 2] != 255) {
        x++;
    }
    return x;
}

static int blues_everywhere(int w) {
    int i;
    int n = 0;

    for (i = 0; i < w * ZOOM_H; i++) {
        n += fill_pixels[i * 4 + 2] == 255;
    }
    return n;
}

static void stretched_over_zoom(int w, float x0, float x1) {
    bordered_frame(RS64_AREA_ZOOM);
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    draws[1].area = RS64_AREA_ZOOM;
    draws[1].stretch = 1;
    draws[1].scissor[2] = 640 * 4;
    draws[1].scissor[3] = 170 * 4;
    screen_quad(x0, 0, x1, 170, 0, 0, 0, 0, 255, 255);
    rs64_gles_target_init(w, ZOOM_H);
    rs64_gles_set_widescreen(1);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(fill_pixels);
    rs64_gles_set_widescreen(0);
    rs64_gles_target_init(SIZE, SIZE);
}

static void check_stretch_under_zoom(int w) {
    int edge;

    stretched_over_zoom(w, 0, 640);
    checkf(blues_everywhere(w) == w * ZOOM_H, "stretch under zoom, %d wide: %d of %d pixels covered", w, blues_everywhere(w),
           w * ZOOM_H);
    stretched_over_zoom(w, 480, 640);
    edge = first_blue(w, 54);
    checkf(edge == w * 3 / 4, "stretch under zoom, %d wide: a wipe a quarter done starts at %d, want %d", w, edge, w * 3 / 4);
    checkf(blues_everywhere(w) == w / 4 * ZOOM_H, "stretch under zoom, %d wide: the wipe covers %d pixels, want %d", w,
           blues_everywhere(w), w / 4 * ZOOM_H);
}

TEST(a_stretched_draw_spans_a_zoomed_picture_with_black_sides) {
    check_stretch_under_zoom(FILL_W);
}

TEST(a_stretched_draw_spans_a_zoomed_picture_with_trimmed_sides) {
    check_stretch_under_zoom(ZOOM_W);
}

#define PICTURE_SIDE 80
#define PICTURE_BANDS 10

static void picture_tile(int stretch, float x0, float y0, float x1, float y1) {
    Rs64GfxDraw *d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2,
                          (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));

    d->area = frame.area;
    d->wide = 1;
    d->stretch = (u8)stretch;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->st_in_texels = 1;
    d->picture_s[0] = PICTURE_SIDE + x0;
    d->picture_t[0] = y0;
    screen_quad(x0, y0, x1, y1, x1 - x0, y1 - y0, 255, 255, 255, 255);
}

static void check_picture_under_zoom(int w, int stretch) {
    static u8 bands[PICTURE_BANDS * 2 * 4];
    float side = stretch ? 0 : PICTURE_SIDE;
    double scale;
    double offset;
    int wrong = 0;
    int i;
    int x;

    for (i = 0; i < PICTURE_BANDS * 2; i++) {
        bands[i * 4] = (u8)(i % PICTURE_BANDS * 20 + 20);
        bands[i * 4 + 1] = i < PICTURE_BANDS ? 0 : 255;
        bands[i * 4 + 3] = 255;
    }
    bordered_frame(RS64_AREA_ZOOM);
    frame.draw_count = frame.vertex_count = 0;
    memset(draws, 0, sizeof(draws));
    memset(&textures[0], 0, sizeof(textures[0]));
    textures[0].width = PICTURE_BANDS;
    textures[0].height = 2;
    textures[0].n64_width = 640 + 2 * PICTURE_SIDE;
    textures[0].n64_height = 170;
    textures[0].clamp_s = textures[0].clamp_t = 1;
    textures[0].rgba = (u32 *)bands;
    textures[0].key = 0x9A48;
    frame.texture_count = 1;
    for (i = 0; i < 2; i++) {
        picture_tile(stretch, -side, i * 85.0f, 320, i * 85.0f + 85);
        picture_tile(stretch, 320, i * 85.0f, 640 + side, i * 85.0f + 85);
    }
    rs64_gles_columns(640, w, ZOOM_H, 1, rs64_vi_place_zoom(&frame.vi, w, ZOOM_H, RS64_AREA_ZOOM), &scale, &offset);
    if (stretch) {
        scale = w / 640.0;
        offset = 0;
    }
    rs64_gles_target_init(w, ZOOM_H);
    rs64_gles_set_widescreen(1);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(fill_pixels);
    rs64_gles_set_widescreen(0);
    rs64_gles_target_init(SIZE, SIZE);
    for (x = 0; x < w; x++) {
        double place = ((x + 0.5 - offset) / scale + PICTURE_SIDE) * PICTURE_BANDS / (640 + 2 * PICTURE_SIDE);
        int band = (int)place;
        if (place - band < 0.05 || place - band > 0.95) {
            continue;
        }
        for (i = 0; i < 2; i++) {
            const u8 *p = &fill_pixels[((i ? 80 : 28) * w + x) * 4];
            wrong += p[0] != band * 20 + 20 || p[1] != i * 255;
        }
    }
    checkf(wrong == 0, "picture tiles under a zoom, %d wide, stretch %d: %d spots show another part", w, stretch, wrong);
}

TEST(picture_tiles_keep_their_parts_under_a_zoom) {
    int stretch;

    for (stretch = 0; stretch < 2; stretch++) {
        check_picture_under_zoom(ZOOM_W, stretch);
        check_picture_under_zoom(FILL_W, stretch);
    }
}

static int hook_passes[8];
static int hook_calls;
static const Rs64GfxFrame *hook_frame;

static void note_frame(const Rs64GfxFrame *f, int pass) {
    hook_frame = f;
    hook_passes[hook_calls++ % 8] = pass;
}

TEST(the_frame_hook_sees_each_pass) {
    Rs64GlesTarget *target = rs64_gles_target_create(SIZE, SIZE);

    check(rs64_gles_frame_hook == NULL, "frame hook: NULL until debug code sets it");
    begin();
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 255, 0, 255);
    hook_calls = 0;
    render();
    check(hook_calls == 0, "frame hook: not set, not called");
    rs64_gles_frame_hook = note_frame;
    render();
    rs64_gles_draw_frame_to(target, &frame);
    rs64_gles_draw_frame_over(&frame, SIZE, SIZE);
    rs64_gles_frame_hook = NULL;
    check(hook_calls == 3 && hook_frame == &frame, "frame hook: once for each picture drawn");
    check(hook_passes[0] == RS64_PASS_TOP && hook_passes[1] == RS64_PASS_TARGET && hook_passes[2] == RS64_PASS_OVER,
          "frame hook: the top screen, a target such as the bottom screen, and what is drawn over the window");
    rs64_gles_target_destroy(target);
}

static void render_wide_bars(u8 *out, int painted) {
    begin();
    frame.width = 64;
    frame.height = 48;
    frame.vi.valid = 0;
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    screen_quad(0, 0, 64, 48, 0, 0, 0, 255, 0, 255);
    rs64_gles_bar_colour = NULL;
    if (painted) {
        rs64_paint_bars();
    }
    rs64_gles_target_init(BARS_W, BARS_H);
    rs64_gles_set_widescreen(1);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
    rs64_gles_set_widescreen(0);
    rs64_gles_bar_colour = NULL;
    rs64_gles_target_init(SIZE, SIZE);
}

TEST(bars_are_painted_only_when_asked) {
    static u8 out[BARS_W * BARS_H * 4];
    const u8 *left = &out[(BARS_H / 2 * BARS_W + 2) * 4];
    const u8 *right = &out[(BARS_H / 2 * BARS_W + BARS_W - 3) * 4];
    const u8 *middle = &out[(BARS_H / 2 * BARS_W + BARS_W / 2) * 4];

    render_wide_bars(out, 0);
    check(near_rgb(left, 0, 0, 0, 0) && near_rgb(right, 0, 0, 0, 0), "bars: black by default");
    check(near_rgb(middle, 0, 255, 0, 0), "bars: the picture is between them");
    render_wide_bars(out, 1);
    check(near_rgb(left, 255, 0, 255, 0) && near_rgb(right, 255, 0, 255, 0), "bars: magenta sides when painted");
    check(near_rgb(middle, 0, 255, 0, 0), "bars: the picture keeps its colour");
}

TEST(bands_are_painted_only_when_asked) {
    int painted;

    for (painted = 0; painted < 2; painted++) {
        int c = painted ? 255 : 0;
        begin();
        frame.vi.valid = 1;
        frame.vi.top = 30;
        frame.vi.height = 180;
        frame.vi.lines_per_row = 180.0f / SIZE;
        draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
        screen_quad(0, 0, SIZE, SIZE, 0, 0, 0, 255, 0, 255);
        rs64_gles_bar_colour = NULL;
        if (painted) {
            rs64_paint_bars();
        }
        render();
        rs64_gles_bar_colour = NULL;
        check(near_rgb(pixel(32, 0), c, 0, c, 0) && near_rgb(pixel(32, SIZE - 1), c, 0, c, 0), "bands: top and bottom");
        check(near_rgb(pixel(32, 32), 0, 255, 0, 0), "bands: the picture is between them");
    }
}

static int is_rgb(const u8 *p, int r, int g, int b) {
    return p[0] == r && p[1] == g && p[2] == b;
}

static void cutscene_scene(u8 area) {
    bordered_frame(area);
    if (area & RS64_AREA_WIDE) {
        screen_quad(-640, 0, 1280, 170, 0, 0, 0, 255, 0, 255);
    }
}

static void flight_scene(u8 area) {
    begin();
    frame.width = 320;
    frame.height = 224;
    frame.vi.valid = 1;
    frame.vi.top = 8.0f;
    frame.vi.height = 221.0f;
    frame.vi.first_row = 1.0f;
    frame.vi.lines_per_row = 1.0f;
    frame.area = area;
    draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    draws[0].area = area;
    draws[0].wide = 1;
    draws[0].scissor[2] = 319 * 4;
    draws[0].scissor[3] = 223 * 4;
    screen_quad(-200, 0, 520, 224, 0, 0, 0, 0, 255, 255);
}

static void check_painted_zoom(void (*scene)(u8 area), int w, u8 area, int want_bars, const char *name) {
    static u8 plain[FILL_W * ZOOM_H * 4];
    int bars = 0;
    int wrong = 0;
    int painted;
    int i;

    for (painted = 0; painted < 2; painted++) {
        scene(area);
        if (painted) {
            rs64_paint_bars();
        }
        rs64_gles_target_init(w, ZOOM_H);
        rs64_gles_set_widescreen(1);
        rs64_gles_draw_frame(&frame);
        rs64_gles_read_rgba(painted ? fill_pixels : plain);
        rs64_gles_set_widescreen(0);
        rs64_gles_bar_colour = NULL;
        rs64_gles_target_init(SIZE, SIZE);
    }
    for (i = 0; i < w * ZOOM_H; i++) {
        const u8 *before = &plain[i * 4];
        const u8 *after = &fill_pixels[i * 4];
        int bar = is_rgb(before, 0, 0, 0);

        bars += bar;
        wrong += bar ? !is_rgb(after, 255, 0, 255) : memcmp(before, after, 4) != 0;
    }
    checkf(wrong == 0, "%s, %d wide: %d pixels are painted wrongly", name, w, wrong);
    checkf((bars != 0) == want_bars, "%s, %d wide: %d bar pixels", name, w, bars);
}

TEST(only_the_bars_a_zoom_leaves_are_painted) {
    check_painted_zoom(cutscene_scene, ZOOM_W, 0, 1, "no zoom");
    check_painted_zoom(cutscene_scene, ZOOM_W, RS64_AREA_ZOOM, 0, "zoom");
    check_painted_zoom(cutscene_scene, FILL_W, RS64_AREA_ZOOM, 1, "zoom");
    check_painted_zoom(cutscene_scene, ZOOM_W, RS64_AREA_ZOOM | RS64_AREA_FIT, 1, "fit");
    check_painted_zoom(cutscene_scene, FILL_W, RS64_AREA_ZOOM | RS64_AREA_WIDE, 0, "wide zoom");
}

TEST(a_zoomed_flight_leaves_no_bar_to_paint) {
    static const int widths[] = {155, ZOOM_W, FILL_W};
    u32 i;

    for (i = 0; i < sizeof(widths) / sizeof(widths[0]); i++) {
        check_painted_zoom(flight_scene, widths[i], RS64_AREA_WIDE, 1, "flight without the zoom");
        check_painted_zoom(flight_scene, widths[i], RS64_AREA_WIDE | RS64_AREA_ZOOM, 0, "flight");
    }
}

TEST(a_trimmed_wide_picture_reaches_the_right_edge) {
    static const int widths[] = {153, 154, 155, 156, 160};
    u32 i;

    for (i = 0; i < sizeof(widths) / sizeof(widths[0]); i++) {
        int w = widths[i];

        flight_scene(RS64_AREA_WIDE | RS64_AREA_ZOOM);
        rs64_gles_target_init(w, ZOOM_H);
        rs64_gles_set_widescreen(1);
        rs64_gles_draw_frame(&frame);
        rs64_gles_read_rgba(fill_pixels);
        rs64_gles_set_widescreen(0);
        rs64_gles_target_init(SIZE, SIZE);
        checkf(blues_everywhere(w) == w * ZOOM_H, "flight at %dx%d: %d of %d pixels drawn", w, ZOOM_H, blues_everywhere(w),
               w * ZOOM_H);
    }
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r == 77) {
        fprintf(stderr, "no EGL display; skipping\n");
        return 77;
    }
    if (r != 0) {
        fprintf(stderr, "FAIL offscreen init returned %d\n", r);
        return 1;
    }
    return rs64_test_run();
}

TEST(a_wide_draw_reaches_the_last_column) {
    int area;

    for (area = RS64_AREA_ZOOM | RS64_AREA_WIDE; area <= (RS64_AREA_ZOOM | RS64_AREA_WIDE | RS64_AREA_FIT); area += RS64_AREA_FIT) {
        bordered_frame((u8)area);
        draws[0].scissor[0] = 0;
        draws[0].scissor[1] = 0;
        draws[0].scissor[2] = 639 * 4;
        draws[0].scissor[3] = 170 * 4;
        render_zoom(ZOOM_W, ZOOM_H, 1);
        checkf(near_rgb(zoom_pixel(0, 54), 0, 255, 0, 0), "area %d: the left column is drawn", area);
        checkf(near_rgb(zoom_pixel(ZOOM_W - 1, 54), 0, 255, 0, 0), "area %d: the right column is drawn", area);
    }
}

static float picture_side;

static void picture_quad(u8 area, int picture, float lines, int rectangle) {
    static u8 blue[4 * 4] = {0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255};
    Rs64GfxDraw *d;

    bordered_frame(area);
    frame.vi.height = lines;
    frame.draw_count = frame.vertex_count = 0;
    memset(draws, 0, sizeof(draws));
    memset(&textures[0], 0, sizeof(textures[0]));
    textures[0].width = textures[0].height = 2;
    textures[0].n64_width = 640;
    textures[0].n64_height = 170;
    textures[0].rgba = (u32 *)blue;
    textures[0].key = 0x9A4A;
    frame.texture_count = 1;
    d = draw(G_CYC_1CYCLE, G_RM_OPA_SURF | G_RM_OPA_SURF2, (Gfx)gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA));
    d->area = area;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->picture_fit_s[0] = d->picture_fit_t[0] = picture;
    d->picture_side = picture_side;
    d->viewport_scale[0] = 640;
    d->viewport_trans[0] = 320;
    d->viewport_scale[1] = d->viewport_trans[1] = 85;
    d->scissor[2] = 639 * 4;
    d->scissor[3] = 170 * 4;
    if (rectangle) {
        d->wide = 1;
        screen_quad(0, 0, 640, 170, 0, 255, 255, 255, 255, 255);
    } else {
        clip_quad(0, 255, 255, 255);
    }
    render_zoom(ZOOM_W, ZOOM_H, 1);
}

TEST(picture_triangles_reach_the_last_column) {
    int picture;

    for (picture = 0; picture < 2; picture++) {
        picture_quad(RS64_AREA_ZOOM | RS64_AREA_FIT, picture, 170.0f, 0);
        check(near_rgb(zoom_pixel(ZOOM_W / 2, 54), 0, 0, 255, 0), "picture triangles: the middle is drawn");
        check(near_rgb(zoom_pixel(ZOOM_W - 1, 54), 0, 0, picture ? 255 : 0, 0), "picture triangles: the last column");
    }
}

TEST(picture_triangles_stay_off_the_sides) {
    picture_quad(0, 1, 170.0f, 0);
    check(near_rgb(zoom_pixel(ZOOM_W / 2, 54), 0, 0, 255, 0), "picture triangles with sides: the middle is drawn");
    check(near_rgb(zoom_pixel(4, 54), 0, 0, 0, 0), "picture triangles with sides: the left side is black");
    check(near_rgb(zoom_pixel(ZOOM_W - 5, 54), 0, 0, 0, 0), "picture triangles with sides: the right side is black");
}

TEST(picture_triangles_reach_over_their_own_sides) {
    picture_side = 1000.0f;
    picture_quad(0, 1, 170.0f, 0);
    picture_side = 0.0f;
    check(near_rgb(zoom_pixel(4, 54), 0, 0, 255, 0), "picture triangles with side art: the left side is drawn");
    check(near_rgb(zoom_pixel(ZOOM_W - 5, 54), 0, 0, 255, 0), "picture triangles with side art: the right side is drawn");
}

TEST(picture_triangles_cover_the_columns_of_the_rectangles) {
    static u8 rectangle[ZOOM_W];
    int with_sides = 0;
    int height;
    int triangles;
    int x;

    for (height = 181; height <= 205; height++) {
        int wrong = 0;

        for (triangles = 0; triangles < 2; triangles++) {
            picture_quad(RS64_AREA_ZOOM | RS64_AREA_FIT, 1, (float)height, !triangles);
            for (x = 0; x < ZOOM_W; x++) {
                u8 drawn = zoom_pixel(x, 54)[2] > 127;

                if (triangles) {
                    wrong += drawn != rectangle[x];
                } else {
                    rectangle[x] = drawn;
                }
            }
        }
        with_sides += rectangle[0] == 0 && rectangle[ZOOM_W / 2];
        checkf(wrong == 0, "picture of %d lines: %d columns differ from the rectangle's", height, wrong);
    }
    check(with_sides > 4, "several of the pictures have sides");
}
