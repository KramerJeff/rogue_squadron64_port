#include <math.h>
#include <stdint.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gfx/ground.h"
#include "../src/lamps.h"
#include "../src/sun.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

FX_ARENA(0x20000, 0x1000)

static Rs64GfxFrame frame;
static const float lens[4][4] = {{1.5f, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, 1.02f, 1}, {0, 0, -20.2f, 0}};
static const float other_lens[4][4] = {{1.5f, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, 1.5f, 1}, {0, 0, -20.2f, 0}};
static const float object[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 1280, 1}};
static float camera[4][3] = {{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}, {4, 1, 2}};

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static void matrix(Gfx **p, int slot, const float m[4][4], u32 flags) {
    u32 *out = (u32 *)arena(slot);
    int i;
    for (i = 0; i < 16; i += 2) {
        s32 a = (s32)(m[i / 4][i % 4] * 65536.0f);
        s32 b = (s32)(m[(i + 1) / 4][(i + 1) % 4] * 65536.0f);
        out[i / 2] = ((u32)a & 0xFFFF0000u) | ((u32)b >> 16);
        out[8 + i / 2] = ((u32)a << 16) | ((u32)b & 0xFFFFu);
    }
    cmd(p, 0x01000040 | (flags << 16), addr32(out));
}

static float light[3] = {0, 1, 0};

static void sun(Gfx **p, int mode, int scene) {
    u32 words[RS64_SUN_WORDS];
    int n;
    int i;
    rs64_sun_set(mode);
    rs64_sun_latch();
    n = rs64_sun_words(scene, camera, light, words);
    for (i = 0; i < n; i++) {
        cmd(p, RS64_SUN_MARK + RS64_SUN_WORDS - n + i, words[i]);
    }
}

static void triangle(Gfx **p, int back, u32 mode) {
    s16 *v = (s16 *)arena(4);
    static const s16 corners[12] = {-256, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0, 0};
    memcpy(v, corners, sizeof(corners));
    memset(arena(5), 0xFF, 64);
    cmd(p, 0x02000000 | 63, addr32(arena(5)));
    cmd(p, 0x04000000 | (3 << 10), addr32(v));
    gSPClearGeometryMode((*p)++, 0xFFFFFFFF);
    gSPSetGeometryMode((*p)++, G_ZBUFFER | G_CULL_BACK);
    gDPSetRenderMode((*p)++, mode, 0);
    cmd(p, 0xBF000000, back ? 0x00000A05u : 0x00050A00u);
    cmd(p, 0, 0);
}

static Gfx *begin(Gfx **p, const float lens_used[4][4]) {
    Gfx *list = (Gfx *)arena(0);
    *p = list + 1;
    matrix(p, 1, lens_used, G_MTX_PROJECTION | G_MTX_LOAD);
    return list;
}

static void run(Gfx *list, Gfx *p) {
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list), &frame);
    check(frame.errors == 0, "the list draws");
}

static void draw(int mode, int casting, u32 render_mode) {
    Gfx *p;
    Gfx *list = begin(&p, lens);
    sun(&p, mode, 1);
    matrix(&p, 2, object, G_MTX_LOAD);
    cmd(&p, RS64_CAST_MARK, casting);
    triangle(&p, 0, render_mode);
    triangle(&p, 1, render_mode);
    run(list, p);
}

static void world_of(const Rs64GfxVertex *v, float out[3]) {
    const float *m = frame.sun.world;
    int i;
    for (i = 0; i < 3; i++) {
        out[i] = v->x * m[i] + v->y * m[4 + i] + v->z * m[8 + i] + v->w * m[12 + i];
    }
}

static int at(const float *p, float x, float y, float z) {
    return fabsf(p[0] - x) < 0.02f && fabsf(p[1] - y) < 0.02f && fabsf(p[2] - z) < 0.02f;
}

TEST(a_camera_without_a_sun_casts_nothing) {
    rs64_sky_set(1);
    light[1] = 0;
    light[0] = 1;
    draw(RS64_SUN_ALL, 1, G_RM_ZB_OPA_SURF);
    check(frame.sun.on && frame.draws[0].sunlit, "the camera is known");
    check(frame.cast_count == 0, "nothing casts");
    light[1] = 1;
    light[0] = 0;
    draw(RS64_SUN_ALL, 1, G_RM_ZB_OPA_SURF);
    check(frame.cast_count != 0, "with a sun it does");
    rs64_sky_set(0);
}

TEST(the_sky_time_reaches_the_picture) {
    float time = 12.5f;
    u32 word;
    Gfx *p;
    Gfx *list = begin(&p, lens);
    memcpy(&word, &time, sizeof(word));
    cmd(&p, RS64_SKY_MARK, word);
    run(list, p);
    check(frame.sky && frame.sky_time == 12.5f, "the mark turns the sky on");
    list = begin(&p, lens);
    run(list, p);
    check(!frame.sky, "the next picture starts without it");
}

TEST(the_shadow_colours_reach_the_picture) {
    static const float light[RS64_LIGHT_WORDS] = {51, 102, 0, 255, 0, 51, 1, 1, 1, 0, -1, 0};
    Gfx *p;
    Gfx *list = begin(&p, lens);
    u32 i;

    for (i = 0; i < RS64_LIGHT_WORDS; i++) {
        u32 word;

        memcpy(&word, &light[i], sizeof(word));
        cmd(&p, RS64_LIGHT_MARK + i, word);
    }
    run(list, p);
    check(at(frame.sun.shadow, 0.2f, 0.4f, 0), "the light left in a shadow");
    check(at(frame.sun.beam, 1, 0, 0.2f), "the light of the sun");
}

static Gfx *lamp_words(Gfx *p, int count) {
    int i;

    for (i = 0; i < count * RS64_LAMP_WORDS; i++) {
        float value = (float)i;
        u32 word;

        memcpy(&word, &value, sizeof(word));
        cmd(&p, RS64_LAMP_MARK + (u32)i, word);
    }
    return p;
}

TEST(the_lamps_reach_the_picture) {
    Gfx *p;
    Gfx *list = begin(&p, lens);

    run(list, lamp_words(p, 2));
    check(frame.lamp_count == 2, "two lamps");
    check(at(frame.lamps[1].place, 7, 8, 9) && frame.lamps[1].range == 10 && at(frame.lamps[1].colour, 11, 12, 13), "in the order they were sent");
    list = begin(&p, lens);
    run(list, lamp_words(p, RS64_LAMPS));
    check(frame.lamp_count == RS64_LAMPS, "as many as it takes");
    list = begin(&p, lens);
    run(list, p);
    check(frame.lamp_count == 0, "the next picture starts without them");
}

TEST(off_keeps_nothing) {
    draw(RS64_SUN_OFF, 1, G_RM_ZB_OPA_SURF);
    check(!frame.sun.on && frame.cast_count == 0, "no sun and no casters");
    check(frame.draw_count == 1 && !frame.draws[0].sunlit, "the draw is the N64's");
}

TEST(clip_positions_go_back_to_the_level) {
    float p[3];
    draw(RS64_SUN_ALL, 1, G_RM_ZB_OPA_SURF);
    check(frame.sun.on && frame.draws[0].sunlit, "the draw takes shadows");
    check(at(frame.sun.eye, 2, -1, -4), "the eye is where the camera is");
    check(at(frame.sun.towards, 0, -1, 0), "the sun is straight up");
    check(at(frame.sun.ahead, -1, 0, 0), "the camera looks along x");
    world_of(&frame.cast_vertices[1], p);
    checkf(at(p, -3, 0, -4), "a corner 5 ahead and 1 down is at %f %f %f", p[0], p[1], p[2]);
}

TEST(faces_turned_away_still_cast) {
    draw(RS64_SUN_ALL, 1, G_RM_ZB_OPA_SURF);
    check(frame.vertex_count == 3, "one of the two faces is drawn");
    check(frame.cast_vertex_count == 6 && frame.cast_count == 1, "both cast, in one draw");
}

TEST(only_marked_solid_draws_cast) {
    draw(RS64_SUN_ALL, 0, G_RM_ZB_OPA_SURF);
    check(frame.sun.on && frame.cast_count == 0, "a draw that is not marked");
    draw(RS64_SUN_ALL, 1, G_RM_ZB_XLU_SURF);
    check(frame.cast_count == 0, "a see-through draw");
    draw(RS64_SUN_ALL, 1, G_RM_ZB_OPA_DECAL);
    check(frame.cast_count == 0, "a decal");
}

TEST(a_bolt_is_marked_as_bright) {
    draw(RS64_SUN_ALL, RS64_SHINES, G_RM_ZB_OPA_SURF);
    check(frame.draws[0].bright && frame.cast_count == 0, "bright and no caster");
    draw(RS64_SUN_ALL, RS64_CASTS, G_RM_ZB_OPA_SURF);
    check(!frame.draws[0].bright && frame.cast_count == 1, "an object is not");
}

TEST(a_camera_without_a_sun_places_draws_but_casts_nothing) {
    static const float up[3] = {0, -1, 0};
    u32 words[RS64_SUN_WORDS];
    Gfx *p;
    Gfx *list = begin(&p, lens);
    int i;

    rs64_sun_camera_set(1);
    rs64_sun_set(RS64_SUN_ALL);
    rs64_sun_latch();
    rs64_sun_words(1, camera, up, words);
    rs64_sun_camera_set(0);
    for (i = 0; i < RS64_SUN_WORDS; i++) {
        cmd(&p, RS64_SUN_MARK + i, words[i]);
    }
    matrix(&p, 2, object, G_MTX_LOAD);
    cmd(&p, RS64_CAST_MARK, 1);
    triangle(&p, 1, G_RM_ZB_OPA_SURF);
    run(list, p);
    check(frame.sun.on == RS64_SUN_CAMERA_ONLY && frame.draws[0].sunlit, "the draw has its place");
    check(frame.cast_count == 0, "nothing casts");
}

TEST(another_camera_takes_no_shadows) {
    Gfx *p;
    Gfx *list = begin(&p, lens);
    int pass;
    sun(&p, RS64_SUN_ALL, 1);
    matrix(&p, 2, object, G_MTX_LOAD);
    triangle(&p, 1, G_RM_ZB_OPA_SURF);
    for (pass = 0; pass < 3; pass++) {
        matrix(&p, 6 + pass, pass == 0 ? other_lens : lens, G_MTX_PROJECTION | G_MTX_LOAD);
        sun(&p, RS64_SUN_ALL, pass != 1);
        cmd(&p, RS64_CAST_MARK, 1);
        gDPSetPrimColor(p++, 0, 0, pass, 0, 0, 0);
        triangle(&p, 1, G_RM_ZB_OPA_SURF);
        cmd(&p, RS64_CAST_MARK, 0);
    }
    run(list, p);
    checkf(frame.draw_count == 4 && frame.draws[0].sunlit, "%u draws, want four", (unsigned)frame.draw_count);
    check(!frame.draws[1].sunlit, "the cockpit's lens takes none");
    check(!frame.draws[2].sunlit, "the HUD takes none");
    check(frame.draws[3].sunlit, "the same camera again does");
    check(frame.cast_vertex_count == 3, "and only it casts");
}

static s8 hills[25];
static float ground_round;

static int hill(float x, float z, float eye_x, float eye_z, Rs64GfxGround *g) {
    int i;
    for (i = 0; i < 49; i++) {
        int column = i % 7 < 1 ? 0 : i % 7 > 5 ? 4 : i % 7 - 1;
        int row = i / 7 < 1 ? 0 : i / 7 > 5 ? 4 : i / 7 - 1;
        g->around[i / 7][i % 7] = hills[row * 5 + column];
    }
    g->round = ground_round;
    g->segments = g->edge[0] = g->edge[1] = g->edge[2] = g->edge[3] = 16;
    return ground_round > 0;
}

static void ground_tile(int flat, int level) {
    static const u32 flat_colour = 0x804020FF;
    Gfx *p;
    Gfx *list = begin(&p, lens);
    s8 *heights = (s8 *)arena(6);
    u8 *paint = arena(7);
    u32 *g;
    int i;

    for (i = 0; i < 25; i++) {
        heights[i] = hills[i] = (s8)(flat ? i % 5 : i % 5 == 2 ? -8 : 0);
        if (i % 5 % (1 << level) == 0 && i / 5 % (1 << level) == 0) {
            memcpy(paint + i * 4, "\x80\x40\x20\xff", 4);
        }
    }
    sun(&p, RS64_SUN_ALL, 1);
    matrix(&p, 2, object, G_MTX_LOAD);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    g = (u32 *)p;
    memset(g, 0, 40);
    if (flat) {
        g[0] = 0x05050200;
        g[1] = g[2] = 4 << 4;
        g[3] = g[4] = g[5] = g[6] = flat_colour;
        g[9] = 512;
    } else {
        g[0] = 0x05050000 | level;
        g[1] = level * 0x01010101;
        g[2] = addr32(heights);
        g[3] = addr32(paint);
        g[4] = 25 << 16 | 100;
        g[9] = 128 << level;
    }
    g[7] = 31 << 5 >> (flat ? 0 : 2 - level);
    p += 5;
    run(list, p);
}

TEST(ground_is_drawn_rounder_when_asked) {
    Rs64GfxVertex corner;
    float first[3];
    float p[3];
    u32 i;
    int curved = 0;

    rs64_gfx_ground = hill;
    ground_round = 0;
    ground_tile(0, 0);
    check(frame.vertex_count == 96, "off, it is the usual tile");
    corner = frame.vertices[0];
    ground_round = 1;
    ground_tile(0, 0);
    checkf(frame.vertex_count == 16 * 16 * 6, "%u corners", (unsigned)frame.vertex_count);
    check(memcmp(&corner, &frame.vertices[0], sizeof(corner)) == 0, "the first corner is the same");
    world_of(&frame.vertices[0], first);
    for (i = 0; i < frame.vertex_count; i++) {
        world_of(&frame.vertices[i], p);
        curved += fabsf((p[1] - first[1]) * 16 + 6.75f) < 0.02f;
        checkf(frame.vertices[i].r == 0x80 && frame.vertices[i].g == 0x40, "its colour stays: %d %d", frame.vertices[i].r,
               frame.vertices[i].g);
    }
    check(curved > 0, "a quarter of the way down the hill is higher than a straight side");
    ground_tile(0, 1);
    for (i = 0; i < frame.vertex_count; i++) {
        check(frame.vertices[i].r == 0x80, "a middle tile has colours only at every other point");
    }
    ground_tile(1, 0);
    checkf(frame.vertex_count == 16 * 16 * 6, "a far tile too: %u corners", (unsigned)frame.vertex_count);
    checkf(frame.vertices[0].r == 0x80 && fabsf(frame.vertices[1].s - 31.0f / 16) < 0.01f, "with its picture: %f", frame.vertices[1].s);
    rs64_gfx_ground = NULL;
}

int main(void) {
    return rs64_test_run();
}
