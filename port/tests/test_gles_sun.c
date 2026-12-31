#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/land.h"

#define SIZE 256

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[64];
static Rs64GfxVertex cast_vertices[64];
static Rs64GfxDraw draws[8];
static Rs64GfxDraw casts[4];
static Rs64GfxTexture textures[1];
static u32 texels[16];
static Rs64GfxFrame frame;
static u8 plain[SIZE * SIZE * 4];
static u8 pixels[SIZE * SIZE * 4];

static const u8 sand[3] = {200, 200, 200};
static const u8 hull[3] = {120, 160, 120};

static void corner(Rs64GfxVertex *v, float x, float y, float z, const u8 rgb[3]) {
    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->z = z;
    v->w = 1;
    v->s = x > 0 ? 64 : 0;
    v->t = y > 0 ? 64 : 0;
    v->r = rgb[0];
    v->g = rgb[1];
    v->b = rgb[2];
    v->a = 255;
}

static void square(Rs64GfxVertex *v, const float r[4], float z, const u8 rgb[3]) {
    corner(&v[0], r[0], r[1], z, rgb);
    corner(&v[1], r[2], r[1], z, rgb);
    corner(&v[2], r[2], r[3], z, rgb);
    corner(&v[3], r[0], r[1], z, rgb);
    corner(&v[4], r[2], r[3], z, rgb);
    corner(&v[5], r[0], r[3], z, rgb);
}

static Rs64GfxDraw *quad(const float r[4], float z, const u8 rgb[3]) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2;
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
    square(&vertices[frame.vertex_count], r, z, rgb);
    frame.vertex_count += 6;
    return d;
}

static const float whole[4] = {-1, -1, 1, 1};
static const float ship[4] = {0.3f, -0.1f, 0.5f, 0.1f};

static void level(float shadow, float beam) {
    int i;

    for (i = 0; i < 3; i++) {
        frame.sun.shadow[i] = shadow;
        frame.sun.beam[i] = beam;
    }
}

static void scene(void) {
    Rs64GfxDraw *d;

    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    memset(casts, 0, sizeof(casts));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.casts = casts;
    frame.cast_vertices = cast_vertices;
    frame.textures = textures;
    frame.width = frame.height = SIZE;
    d = quad(whole, 0, sand);
    d->screen_space = 1;
    d->cimg = d->zimg = 0x1000;
    vertices[1].x = vertices[2].x = vertices[4].x = SIZE;
    vertices[2].y = vertices[4].y = vertices[5].y = SIZE;
    quad(whole, 0.9f, sand)->terrain = 1;
    quad(ship, 0.2f, hull);
    frame.sun.on = 1;
    frame.sun.world[0] = frame.sun.world[6] = frame.sun.world[9] = frame.sun.world[15] = 1;
    frame.sun.eye[1] = -1.5f;
    frame.sun.ahead[1] = 1;
    frame.sun.towards[0] = 0.6f;
    frame.sun.towards[1] = -0.8f;
    level(100 / 255.0f, 125 / 255.0f);
    square(cast_vertices, ship, 0.2f, hull);
    casts[0].vertex_count = 6;
    frame.cast_count = 1;
    frame.cast_vertex_count = 6;
}

static void render(u8 *out) {
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
    check(glGetError() == GL_NO_ERROR, "no GL error");
}

static const u8 *at(const u8 *image, float x, float y) {
    int col = (int)((x + 1) / 2 * SIZE);
    int row = (int)((1 - y) / 2 * SIZE);

    return &image[(row * SIZE + col) * 4];
}

static void without_sun(void) {
    scene();
    frame.sun.on = 0;
    render(plain);
}

static int same_at(float x, float y) {
    return memcmp(at(plain, x, y), at(pixels, x, y), 4) == 0;
}

TEST(a_ship_shades_the_ground_away_from_the_sun) {
    const u8 *shade;

    without_sun();
    check(at(plain, -0.125f, 0)[0] == 200, "without a sun the ground is plain");
    scene();
    render(pixels);
    shade = at(pixels, -0.125f, 0);
    checkf(abs(shade[0] - 100) < 4 && abs(shade[2] - 100) < 4, "the shadow has the level's own light: %d %d %d", shade[0], shade[1], shade[2]);
    check(same_at(-0.6f, 0) && same_at(0.8f, 0) && same_at(-0.125f, 0.4f), "the ground around it is not shaded");
    check(same_at(0.4f, 0), "the ship does not shade its own top");
}

static int shaded(float shadow, float beam, const u8 colour[3]) {
    int i;

    scene();
    level(shadow / 255, beam / 255);
    for (i = 6; i < 12; i++) {
        vertices[i].r = colour[0];
        vertices[i].g = colour[1];
        vertices[i].b = colour[2];
    }
    render(pixels);
    return at(pixels, -0.125f, 0)[0];
}

TEST(each_level_has_its_own_darkness) {
    static const u8 lit[3] = {200, 200, 200};
    int bright = shaded(160, 50, lit);
    int dark = shaded(80, 150, lit);

    checkf(abs(bright - 160) < 4, "a bright level: %d", bright);
    checkf(abs(dark - 80) < 4, "a dark one: %d", dark);
}

TEST(an_object_is_shaded_less_than_the_ground) {
    int red;

    scene();
    draws[1].terrain = 0;
    render(pixels);
    red = at(pixels, -0.125f, 0)[0];
    checkf(abs(red - 124) < 4, "its own shading is painted in already: %d", red);
}

TEST(a_shadow_is_never_black) {
    static const u8 lit[3] = {200, 200, 200};
    int least = shaded(4, 245, lit);

    checkf(abs(least - 50) < 4, "a quarter of the light stays: %d", least);
}

static void ridge_on(int level, float height) {
    static u8 tiles[60];
    static const u16 map[16] = {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0};
    int i;

    for (i = 0; i < 25; i++) {
        tiles[35 + i] = (u8)(s8)(i % 5 % 4 == 0 ? 0 : -height * 16);
    }
    rs64_land_load(level, map, tiles, 4, 4, 16.0f, 0.9f, -4.0f, -4.0f);
}

static void ridge(float height) {
    ridge_on(0, height);
}

TEST(a_hill_shades_the_ground_and_what_stands_there) {
    const u8 *shade;

    ridge(1.5f);
    scene();
    frame.cast_count = 0;
    render(plain);
    check(at(plain, -0.125f, 0.6f)[0] == 200, "nothing at OFF");
    rs64_gles_set_hills(1);
    render(pixels);
    shade = at(pixels, -0.125f, 0.6f);
    checkf(abs(shade[0] - 100) < 4, "the ground has the level's own light: %d", shade[0]);
    check(same_at(-0.95f, 0.6f), "further away it is lit");
    checkf(at(pixels, 0.4f, 0)[0] < hull[0], "a ship under the crest is shaded: %d", at(pixels, 0.4f, 0)[0]);
    ridge(0.1f);
    render(pixels);
    check(at(pixels, 0.4f, 0)[0] == hull[0], "a ship above it is not");
    rs64_gles_set_hills(0);
    render(pixels);
    check(memcmp(plain, pixels, sizeof(plain)) == 0, "OFF is the same picture");
}

TEST(kile_ii_is_shaded_less) {
    int red;

    ridge_on(7, 1.5f);
    scene();
    frame.cast_count = 0;
    rs64_gles_set_hills(1);
    render(pixels);
    rs64_gles_set_hills(0);
    red = at(pixels, -0.125f, 0.6f)[0];
    checkf(red > 140 && red < 190, "between the shade and the sun: %d", red);
}

TEST(a_lamp_shines_into_a_shadow) {
    static const u8 by_a_lamp[3] = {240, 240, 240};
    int near_lamp = shaded(40, 100, by_a_lamp);

    checkf(near_lamp > 140 && near_lamp < 170, "only the sun is taken away: %d", near_lamp);
}

TEST(ground_the_sun_does_not_light_gets_no_darker) {
    static const u8 unlit[3] = {60, 60, 60};
    int left = shaded(60, 150, unlit);

    checkf(abs(left - 60) < 3, "the light it had: %d", left);
}

TEST(the_edge_is_soft) {
    int between = 0;
    int i;

    scene();
    render(pixels);
    for (i = 0; i < SIZE; i++) {
        int red = pixels[(SIZE / 2 * SIZE + i) * 4];
        between += red > 110 && red < 190 && red != hull[0];
    }
    checkf(between >= 2, "%d pixels between light and shade", between);
}

TEST(see_through_texels_let_the_sun_pass) {
    int solid;
    int i;

    without_sun();
    for (solid = 0; solid < 2; solid++) {
        scene();
        for (i = 0; i < 16; i++) {
            texels[i] = solid ? 0xFFFFFFFF : 0x00FFFFFF;
        }
        textures[0].width = textures[0].height = 4;
        textures[0].rgba = texels;
        textures[0].key = 77 + (u64)solid;
        frame.texture_count = 1;
        casts[0].texture_count = 1;
        casts[0].texture_scale_s = casts[0].texture_scale_t = 0x10000;
        casts[0].othermode_l = G_AC_THRESHOLD;
        render(pixels);
        check(same_at(-0.125f, 0) == !solid, solid ? "a solid picture casts" : "an empty one does not");
    }
}

static void lamp(float x, float y, float z, float red, float range) {
    Rs64Lamp *l = &frame.lamps[frame.lamp_count++];

    *l = (Rs64Lamp){{x, y, z}, range, {red, 0, 0}};
}

TEST(a_lamp_lights_the_side_of_a_ship_that_faces_it) {
    int before;
    int lit;

    scene();
    render(pixels);
    before = at(pixels, 0.4f, 0)[0];
    lamp(0.4f, -0.2f, 0, 0.5f, 1);
    render(pixels);
    lit = at(pixels, 0.4f, 0)[0];
    checkf(abs(lit - before - 76) < 5, "its red goes from %d to %d", before, lit);
    check(at(pixels, 0.4f, 0)[1] == hull[1], "its green stays");
    render(plain);
    scene();
    lamp(0.4f, 0.6f, 0, 0.5f, 1);
    render(pixels);
    checkf(at(pixels, 0.4f, 0)[0] == before, "a lamp behind it adds nothing: %d", at(pixels, 0.4f, 0)[0]);
}

TEST(the_ground_has_its_lamp_light_from_the_game) {
    scene();
    render(plain);
    lamp(-0.6f, 0.5f, 0, 0.5f, 2);
    render(pixels);
    check(same_at(-0.6f, 0) && same_at(-0.125f, 0), "it is not lit twice");
}

TEST(a_lamp_shines_without_sun_shadows) {
    scene();
    frame.sun.on = 2;
    frame.cast_count = 0;
    lamp(0.4f, -0.2f, 0, 0.5f, 1);
    render(pixels);
    checkf(abs(at(pixels, 0.4f, 0)[0] - hull[0] - 76) < 5, "red %d", at(pixels, 0.4f, 0)[0]);
}

TEST(a_shadow_does_not_dim_a_lamp) {
    int dark;
    int lit;

    scene();
    draws[1].terrain = 0;
    vertices[6].r = vertices[7].r = vertices[8].r = vertices[9].r = vertices[10].r = vertices[11].r = 100;
    render(pixels);
    dark = at(pixels, -0.125f, 0)[0];
    lamp(-0.125f, 0.5f, 0, 0.5f, 1);
    render(pixels);
    lit = at(pixels, -0.125f, 0)[0];
    checkf(dark < 70 && abs(lit - dark - 76) < 6, "from %d to %d", dark, lit);
}

TEST(a_bolt_keeps_its_own_colour) {
    scene();
    lamp(0.4f, -0.2f, 0, 0.5f, 1);
    draws[2].bright = 1;
    render(pixels);
    check(at(pixels, 0.4f, 0)[0] == hull[0], "a lamp adds nothing to it");
}

TEST(two_lamps_add_up) {
    scene();
    lamp(0.4f, -0.2f, 0, 0.2f, 1);
    lamp(0.4f, -0.2f, 0, 0.3f, 1);
    render(pixels);
    checkf(abs(at(pixels, 0.4f, 0)[0] - hull[0] - 76) < 5, "red %d", at(pixels, 0.4f, 0)[0]);
}

TEST(draws_from_another_camera_are_left_alone) {
    without_sun();
    scene();
    draws[1].sunlit = 0;
    render(pixels);
    check(memcmp(plain, pixels, sizeof(pixels)) == 0, "the picture is the plain one");
}

TEST(the_picture_is_the_same_after_the_sun_goes) {
    without_sun();
    scene();
    render(pixels);
    scene();
    frame.sun.on = 0;
    render(pixels);
    check(memcmp(plain, pixels, sizeof(pixels)) == 0, "nothing is left behind");
}

TEST(other_targets_take_no_shadows) {
    Rs64GlesTarget *t = rs64_gles_target_create(SIZE, SIZE);

    scene();
    rs64_gles_draw_frame_to(t, &frame);
    rs64_gles_target_read_rgba(t, pixels);
    check(at(pixels, -0.125f, 0)[0] == 200, "the ground is plain");
    rs64_gles_target_destroy(t);
}

TEST(it_comes_back_after_the_context_is_lost) {
    scene();
    render(plain);
    rs64_gles_context_lost();
    rs64_gles_target_init(SIZE, SIZE);
    scene();
    render(pixels);
    check(rs64_gles_sun_works() && at(pixels, -0.125f, 0)[0] < 105, "the shadow is there again");
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
