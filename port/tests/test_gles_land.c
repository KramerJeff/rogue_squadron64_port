#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/gles/land.h"
#include "../src/land.h"
#include "../src/land_look.h"
#include "../src/sun.h"

#define SIZE 256

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[12];
static Rs64GfxDraw draws[2];
static Rs64GfxTexture textures[1];
static u32 texels[64 * 64];
static Rs64GfxFrame frame;
static u8 plain[SIZE * SIZE * 4];
static u8 pixels[SIZE * SIZE * 4];

static void corner(Rs64GfxVertex *v, float x, float y) {
    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->z = 0.5f;
    v->w = 1;
    v->s = x > 0 ? 64 * 32 : 0;
    v->t = y > 0 ? 64 * 32 : 0;
    v->r = v->g = v->b = 128;
    v->a = 255;
}

static void quad(Rs64GfxDraw *d, u32 first) {
    Gfx cc = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_MODULATERGB);
    int i;
    static const float x[6] = {-1, 1, 1, -1, 1, -1};
    static const float y[6] = {-1, -1, 1, -1, 1, 1};

    for (i = 0; i < 6; i++) {
        corner(&vertices[first + i], x[i], y[i]);
    }
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2;
    d->geometry_mode = G_ZBUFFER | G_SHADE;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[1] = -1;
    d->texture_count = 1;
    d->texture_scale_s = d->texture_scale_t = 0x10000;
    d->viewport_scale[0] = d->viewport_trans[0] = SIZE / 2;
    d->viewport_scale[1] = -SIZE / 2;
    d->viewport_trans[1] = SIZE / 2;
    d->sunlit = 1;
    d->terrain = 1;
    d->first_vertex = first;
    d->vertex_count = 6;
}

static void paint(u32 colour) {
    int i;
    for (i = 0; i < 64 * 64; i++) {
        texels[i] = colour;
    }
    textures[0].key++;
}

static void scene(void) {
    Rs64GfxDraw *clear;

    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.textures = textures;
    frame.texture_count = 1;
    textures[0].width = textures[0].height = 64;
    textures[0].rgba = texels;
    frame.width = frame.height = SIZE;
    quad(&draws[0], 0);
    clear = &draws[0];
    clear->screen_space = 1;
    clear->terrain = clear->sunlit = 0;
    clear->texture_count = 0;
    clear->cimg = clear->zimg = 0x1000;
    vertices[0].x = vertices[3].x = vertices[5].x = 0;
    vertices[0].y = vertices[1].y = vertices[3].y = 0;
    vertices[1].x = vertices[2].x = vertices[4].x = SIZE;
    vertices[2].y = vertices[4].y = vertices[5].y = SIZE;
    quad(&draws[1], 6);
    frame.vertex_count = 12;
    frame.draw_count = 2;
    frame.sun.on = RS64_SUN_CAMERA_ONLY;
    frame.sun.world[0] = frame.sun.world[6] = 2;
    frame.sun.world[12] = 4;
    frame.sun.world[14] = 4;
    frame.sun.world[15] = 1;
    frame.sun.eye[1] = -3;
    frame.sun.towards[0] = 0.8f;
    frame.sun.towards[1] = -0.6f;
}

static int level = 19;

static void ground(int across) {
    static u8 tile[30];
    static u16 map[4 * 4];
    int i;

    for (i = 0; i < 25; i++) {
        tile[5 + i] = (u8)(s8)(across ? abs(i % 5 - 2) * across : 0);
    }
    rs64_land_load(level, map, tile, 4, 4, 32.0f, 0, 0, 0);
}

static void render(u8 *out, int land) {
    rs64_gles_set_land(land);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
    check(glGetError() == GL_NO_ERROR, "no GL error");
}

static float mean(const u8 *image, float x0, float x1) {
    int left = (int)((x0 + 1) / 2 * SIZE);
    int right = (int)((x1 + 1) / 2 * SIZE);
    double sum = 0;
    int x;
    int y;

    for (y = 32; y < SIZE - 32; y++) {
        for (x = left; x < right; x++) {
            sum += image[(y * SIZE + x) * 4];
        }
    }
    return (float)(sum / ((right - left) * (SIZE - 64)));
}

static int varied(const u8 *image) {
    int low = 255;
    int high = 0;
    int i;

    for (i = 0; i < SIZE * SIZE; i++) {
        low = image[i * 4] < low ? image[i * 4] : low;
        high = image[i * 4] > high ? image[i * 4] : high;
    }
    return high - low;
}

TEST(off_is_the_picture_without_it) {
    ground(12);
    paint(0xFFFFFFFF);
    scene();
    render(pixels, 0);
    checkf(varied(pixels) == 0 && pixels[0] == 128, "the ground is plain: %d", pixels[0]);
}

TEST(level_ground_gets_grain_and_keeps_its_brightness) {
    ground(0);
    scene();
    render(pixels, 1);
    checkf(varied(pixels) > 8, "it has grain: %d", varied(pixels));
    checkf(mean(pixels, -1, 1) > 118 && mean(pixels, -1, 1) < 138, "its brightness stays: %f", mean(pixels, -1, 1));
}

TEST(a_dark_level_has_less_grain_and_the_same_relief) {
    int full;
    float slope;

    ground(0);
    scene();
    render(pixels, 1);
    full = varied(pixels);
    level = 2;
    ground(0);
    scene();
    render(pixels, 1);
    checkf(varied(pixels) > 2 && varied(pixels) * 4 < full * 3, "grain %d, was %d", varied(pixels), full);
    ground(12);
    scene();
    render(pixels, 1);
    slope = mean(pixels, -0.4f, -0.1f) - mean(pixels, 0.1f, 0.4f);
    checkf(slope > 12, "the slopes keep their light: %f", slope);
    level = 19;
}

TEST(a_steep_wall_gets_grain_up_and_down_it) {
    int changes = 0;
    int y;

    ground(60);
    scene();
    frame.sun.world[0] = 0;
    frame.sun.world[2] = 2;
    frame.sun.world[5] = 2;
    frame.sun.world[6] = 0;
    frame.sun.world[12] = 4.25f;
    render(pixels, 1);
    for (y = 1; y < SIZE; y++) {
        changes += abs(pixels[(y * SIZE + SIZE / 2) * 4] - pixels[((y - 1) * SIZE + SIZE / 2) * 4]) > 1;
    }
    checkf(changes > SIZE / 8, "%d changes up the wall", changes);
}

TEST(far_ground_has_no_grain) {
    ground(0);
    scene();
    frame.sun.world[0] = frame.sun.world[6] = 40;
    frame.sun.eye[1] = -3000;
    render(pixels, 1);
    checkf(varied(pixels) <= 2, "it is plain: %d", varied(pixels));
}

TEST(slopes_that_face_the_sun_are_brighter) {
    float towards;
    float away;

    ground(12);
    scene();
    render(pixels, 1);
    towards = mean(pixels, -0.4f, -0.1f);
    away = mean(pixels, 0.1f, 0.4f);
    checkf(towards > 132 && away < 120, "towards the sun %f, away %f", towards, away);
}

TEST(only_the_level_ground_changes) {
    ground(12);
    scene();
    draws[1].terrain = 0;
    render(pixels, 1);
    check(varied(pixels) == 0, "an object stays plain");
    scene();
    draws[1].sunlit = 0;
    render(pixels, 1);
    check(varied(pixels) == 0, "another camera's draw stays plain");
    scene();
    frame.sun.on = 0;
    render(pixels, 1);
    check(varied(pixels) == 0, "a picture without a camera stays plain");
}

TEST(water_keeps_its_picture_and_its_shore_gets_grain) {
    ground(12);
    paint(0xFFFF8040);
    scene();
    draws[1].wet = 1;
    render(pixels, 1);
    check(varied(pixels) == 0, "blue water is left alone");
    paint(0xFF80A0C0);
    scene();
    draws[1].wet = 1;
    render(pixels, 1);
    check(varied(pixels) > 8, "sand on a shore tile is not");
    paint(0xFFFFFFFF);
}

static Rs64LandLook plain_look(void) {
    Rs64LandLook l = *rs64_land_look(19);

    l.relief = l.hollow = l.bumps = l.grain = l.mottle = 0;
    l.broad = l.rock = l.ripples = l.shine = l.sparkle = l.heat = l.cliffs = 0;
    l.brightness = l.contrast = l.saturation = 1;
    l.tint[0] = l.tint[1] = l.tint[2] = 1;
    return l;
}

static void render_look(const Rs64LandLook *l) {
    rs64_land_look_override = l;
    ground(0);
    scene();
    render(pixels, 1);
    rs64_land_look_override = NULL;
}

static int middle(int channel) {
    return pixels[(SIZE / 2 * SIZE + SIZE / 2) * 4 + channel];
}

TEST(a_look_with_nothing_in_it_leaves_the_ground_alone) {
    Rs64LandLook l = plain_look();

    paint(0xFF4080C0);
    render_look(&l);
    memcpy(plain, pixels, sizeof(plain));
    render(pixels, 0);
    check(memcmp(plain, pixels, sizeof(plain)) == 0, "the same picture");
}

TEST(brightness_and_tint_scale_the_ground) {
    Rs64LandLook l = plain_look();

    paint(0xFFFFFFFF);
    l.brightness = 1.5f;
    l.tint[1] = 0.5f;
    render_look(&l);
    checkf(abs(middle(0) - 192) < 2 && abs(middle(1) - 96) < 2 && abs(middle(2) - 192) < 2, "%d %d %d", middle(0), middle(1),
           middle(2));
}

TEST(no_saturation_is_grey) {
    Rs64LandLook l = plain_look();

    paint(0xFF4080C0);
    l.saturation = 0;
    render_look(&l);
    checkf(middle(0) == middle(1) && middle(1) == middle(2) && middle(0) > 40, "%d %d %d", middle(0), middle(1), middle(2));
    paint(0xFFFFFFFF);
}

TEST(contrast_spreads_light_and_dark_ground) {
    Rs64LandLook l = plain_look();
    int light;

    l.contrast = 1.5f;
    paint(0xFFFFFFFF);
    render_look(&l);
    light = middle(0);
    paint(0xFF404040);
    render_look(&l);
    checkf(light > 140 && middle(0) < 28, "light %d (was 128), dark %d (was 32)", light, middle(0));
    paint(0xFFFFFFFF);
}

static int effect(size_t field, u32 colour) {
    Rs64LandLook l = plain_look();

    paint(colour);
    render_look(&l);
    memcpy(plain, pixels, sizeof(plain));
    *(float *)((char *)&l + field) = 1;
    render_look(&l);
    paint(0xFFFFFFFF);
    return memcmp(plain, pixels, sizeof(plain)) != 0;
}

TEST(each_effect_shows_on_level_ground_only_where_it_belongs) {
    check(effect(offsetof(Rs64LandLook, broad), 0xFFFFFFFF), "broad patches");
    check(effect(offsetof(Rs64LandLook, ripples), 0xFFFFFFFF), "ripples");
    check(effect(offsetof(Rs64LandLook, shine), 0xFFFFFFFF), "shine");
    check(!effect(offsetof(Rs64LandLook, rock), 0xFFFFFFFF), "no rock layers on level ground");
    check(!effect(offsetof(Rs64LandLook, cliffs), 0xFFFFFFFF), "no cliff picture on level ground");
    check(!effect(offsetof(Rs64LandLook, heat), 0xFFFFFFFF), "grey ground is not hot");
    check(!effect(offsetof(Rs64LandLook, heat), 0xFF804020), "nor is blue");
    check(effect(offsetof(Rs64LandLook, heat), 0xFF1010FF), "red lava is");
}

TEST(hot_lava_turns_from_red_towards_yellow) {
    Rs64LandLook l = plain_look();
    int green;

    paint(0xFF1010FF);
    render_look(&l);
    green = middle(1);
    l.heat = 1;
    render_look(&l);
    checkf(middle(1) > green + 15 && middle(0) >= 126, "red %d, green %d (was %d)", middle(0), middle(1), green);
    paint(0xFFFFFFFF);
}

TEST(cliffs_get_rock_layers_across_them) {
    Rs64LandLook l = plain_look();

    ground(60);
    rs64_land_look_override = &l;
    scene();
    frame.sun.world[0] = 0;
    frame.sun.world[2] = 2;
    frame.sun.world[5] = 2;
    frame.sun.world[6] = 0;
    frame.sun.world[12] = 4.25f;
    render(plain, 1);
    l.rock = 1;
    render(pixels, 1);
    rs64_land_look_override = NULL;
    check(memcmp(plain, pixels, sizeof(plain)) != 0, "the cliff changes");
}

static int turns_up_the_wall(void) {
    int turns = 0;
    int way = 0;
    int y;

    for (y = 34; y < SIZE - 32; y++) {
        int d = pixels[(y * SIZE + SIZE / 2) * 4] - pixels[((y - 1) * SIZE + SIZE / 2) * 4];
        if (d != 0) {
            turns += way * d < 0;
            way = d < 0 ? -1 : 1;
        }
    }
    return turns;
}

TEST(a_cliffs_picture_is_not_smeared_down_it) {
    Rs64LandLook l = plain_look();
    int smeared;
    int i;

    ground(60);
    for (i = 0; i < 64 * 64; i++) {
        texels[i] = i / 64 % 4 < 2 ? 0xFF404040 : 0xFFC0C0C0;
    }
    textures[0].key++;
    rs64_land_look_override = &l;
    scene();
    for (i = 6; i < 12; i++) {
        vertices[i].t = vertices[i].t > 0 ? 34 * 32 : 26 * 32;
    }
    frame.sun.world[0] = 0;
    frame.sun.world[2] = 2;
    frame.sun.world[4] = 0.25f;
    frame.sun.world[5] = 2;
    frame.sun.world[6] = 0;
    frame.sun.world[12] = 4.5f;
    render(pixels, 1);
    smeared = turns_up_the_wall();
    l.cliffs = 1;
    rs64_gles_set_sharp_textures(1);
    render(pixels, 1);
    rs64_gles_set_sharp_textures(0);
    rs64_land_look_override = NULL;
    checkf(turns_up_the_wall() > smeared + 3, "%d bands up the cliff, was %d", turns_up_the_wall(), smeared);
    paint(0xFFFFFFFF);
}

TEST(a_new_look_shows_without_loading_the_level_again) {
    Rs64LandLook l = plain_look();

    ground(0);
    scene();
    render(pixels, 1);
    l.brightness = 0.5f;
    rs64_land_look_override = &l;
    render(pixels, 1);
    rs64_land_look_override = NULL;
    checkf(abs(middle(0) - 64) < 2, "it is darker at once: %d", middle(0));
}

TEST(a_probe_paints_the_ground_itself) {
    ground(12);
    scene();
    rs64_gles_land_probe = "o = vec4(0.0, 1.0, land_foot() > 0.0 ? 1.0 : 0.0, 1.0); return;";
    rs64_gles_shader_forget();
    render(pixels, 1);
    rs64_gles_land_probe = NULL;
    rs64_gles_shader_forget();
    checkf(middle(0) == 0 && middle(1) == 255 && middle(2) == 255, "%d %d %d", middle(0), middle(1), middle(2));
}

TEST(it_comes_back_after_the_context_is_lost) {
    int same = 0;
    int i;

    ground(12);
    scene();
    render(plain, 1);
    rs64_gles_context_lost();
    rs64_gles_target_init(SIZE, SIZE);
    scene();
    render(pixels, 1);
    for (i = 0; i < SIZE * SIZE; i++) {
        same += memcmp(&plain[i * 4], &pixels[i * 4], 3) == 0;
    }
    check(same == SIZE * SIZE, "the same picture");
}

TEST(it_works_with_sun_shadows) {
    static Rs64GfxDraw cast;
    static Rs64GfxVertex cast_vertices[3];

    ground(12);
    scene();
    render(plain, 1);
    scene();
    frame.sun.on = RS64_SUN_FULL;
    frame.casts = &cast;
    frame.cast_vertices = cast_vertices;
    cast.vertex_count = 3;
    frame.cast_count = 1;
    frame.cast_vertex_count = 3;
    render(pixels, 1);
    check(rs64_gles_sun_works() && varied(pixels) > 8, "both are drawn");
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
