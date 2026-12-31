#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include "model_list.h"
#include "model_light.h"
#include "../src/model_lights.h"
#include "../src/gles/gles.h"
#include "../src/gles/model.h"
#include "../src/perf.h"
#include "../src/settings.h"
#include "../src/sun.h"
#include "../src/widescreen.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

#define SIZE 64
#define PIXELS 256
#define COLOUR 0x00100000u
#define DEPTH 0x00140000u
#define HALF 100
#define LIGHT_TOLERANCE 1

#define FOG_MULTIPLIER 1388936
#define FOG_OFFSET -1304211

enum { MODEL, TRIANGLES };

typedef struct {
    u32 cull;
    int depth;
    int textured;
    int flipped;
    int graded;
    s16 tall;
    const float (*place)[4];
    int lamps;
    const struct Rs64LitMaterial *material;
    int fogged;
    int bolt;
    int sun;
    int casting;
    int holes;
} Scene;

static Rs64GfxFrame frame;
static u8 drawn[2][PIXELS * PIXELS * 4];
static Rs64ModelVertex corners[24];
static u16 outward[36];
static u16 inward[36];
static const Rs64ModelGroup whole[1] = {{0, 36}};
static u32 models[2];

static const float turned[4][4] = {{0.8f, 0.24f, -0.55f, 0}, {0, 0.916f, 0.4f, 0}, {0.6f, -0.32f, 0.733f, 0}, {15, -10, -420, 1}};
static const float before[4][4] = {{0.8f, 0.24f, -0.55f, 0}, {0, 0.916f, 0.4f, 0}, {0.6f, -0.32f, 0.733f, 0}, {90, 60, 480, 1}};
static const float forward_matrix[4][4] = {{1.7f, 0, 0, 0}, {0, -1.7f, 0, 0}, {0, 0, 1.02f, 1}, {0, 0, -20.2f, 0}};
static const float around[4][4] = {{0.8f, 0.24f, -0.55f, 0}, {0, 0.916f, 0.4f, 0}, {0.6f, -0.32f, 0.733f, 0}, {15, -10, -20, 1}};

static void make_box(void) {
    static const s8 faces[6][3][3] = {
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}},
    };
    static const s8 around_face[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    static const u8 two[6] = {0, 1, 2, 0, 2, 3};
    int f;
    int i;

    for (f = 0; f < 6; f++) {
        const s8(*axis)[3] = faces[f];
        for (i = 0; i < 4; i++) {
            Rs64ModelVertex *v = &corners[f * 4 + i];
            int u = around_face[i][0];
            int w = around_face[i][1];
            v->x = (float)(HALF * (axis[0][0] + u * axis[1][0] + w * axis[2][0]));
            v->y = (float)(HALF * (axis[0][1] + u * axis[1][1] + w * axis[2][1]));
            v->z = (float)(HALF * (axis[0][2] + u * axis[1][2] + w * axis[2][2]));
            v->nx = axis[0][0];
            v->ny = axis[0][1];
            v->nz = axis[0][2];
            v->s = (float)((u + 1) * 128);
            v->t = (float)((w + 1) * 128);
            v->r = (u8)(40 + f * 40);
            v->g = (u8)(i * 80);
            v->b = (u8)(250 - f * 30);
            v->a = 255;
        }
        for (i = 0; i < 6; i++) {
            outward[f * 6 + i] = (u16)(f * 4 + two[i]);
            inward[f * 6 + i] = (u16)(f * 4 + two[5 - i]);
        }
    }
}

static void fill(Gfx **p, u32 image, u32 value) {
    gDPSetColorImage((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SIZE, image);
    gDPSetCycleType((*p)++, G_CYC_FILL);
    gDPSetFillColor((*p)++, value);
    gDPFillRectangle((*p)++, 0, 0, SIZE - 1, SIZE - 1);
}

static void backdrop(Gfx **p, int slot, float half, float x, float z, const u8 rgb[3]) {
    static const u16 six[6] = {0, 1, 2, 0, 2, 3};
    static const float where[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    Rs64ModelVertex v[4];
    Rs64ModelShape shape = {v, 4, six, 6, whole, 1};
    float place[4][4];
    int i;

    memset(v, 0, sizeof(v));
    for (i = 0; i < 4; i++) {
        v[i].x = where[i][0] * half;
        v[i].y = where[i][1] * half;
        v[i].r = rgb[0];
        v[i].g = rgb[1];
        v[i].b = rgb[2];
        v[i].a = 255;
    }
    memcpy(place, ahead_matrix, sizeof(place));
    place[3][0] = x;
    place[3][2] = z;
    matrix(p, slot, place, G_MTX_LOAD);
    triangle_list(p, slot + 1, &shape, 0, 6);
}

static void sun(Gfx **p) {
    static const float light[RS64_LIGHT_WORDS] = {128, 128, 128, 255, 255, 255, 1, 1, 1, 0, -1, 0};
    static const float words[RS64_SUN_WORDS - 1] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0.54f, -0.36f, -0.76f};
    int i;

    for (i = 0; i < RS64_SUN_WORDS; i++) {
        u32 word = 1;
        if (i < RS64_SUN_WORDS - 1) {
            memcpy(&word, &words[i], 4);
        }
        cmd(p, RS64_SUN_MARK + (u32)i, word);
    }
    for (i = 0; i < RS64_LIGHT_WORDS; i++) {
        u32 word;

        memcpy(&word, &light[i], 4);
        cmd(p, RS64_LIGHT_MARK + (u32)i, word);
    }
}

static void draw(const Scene *s, int path) {
    static Rs64ModelVertex lit[24];
    Rs64ModelShape shape = {lit, 24, s->flipped ? inward : outward, 36, whole, 1};
    Gfx *list = (Gfx *)arena(0);
    Gfx *p = list + 1;
    s16 tall = s->tall != 0 ? s->tall : SIZE / 2;
    int i;

    memcpy(lit, corners, sizeof(lit));
    gDPSetScissor(p++, G_SC_NON_INTERLACE, 0, 0, SIZE, SIZE);
    gDPSetDepthImage(p++, DEPTH);
    gDPSetRenderMode(p++, G_RM_NOOP, G_RM_NOOP2);
    fill(&p, DEPTH, 0xFFFCFFFC);
    fill(&p, COLOUR, 0x08430843);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    matrix(&p, 1, s->sun ? forward_matrix : lens_matrix, G_MTX_PROJECTION | G_MTX_LOAD);
    matrix(&p, 2, s->sun ? before : s->place != NULL ? s->place : turned, G_MTX_LOAD);
    view(&p, SIZE / 2, tall, SIZE / 2, SIZE / 2);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gSPSetGeometryMode(p++, s->cull);
    if (s->fogged) {
        gSPSetGeometryMode(p++, G_FOG);
        cmd(&p, 0xBC000008, s->place == around ? 40000 : FOG_MULTIPLIER);
        cmd(&p, 0xBC00000A, s->place == around ? 20000 : (u32)FOG_OFFSET);
        gDPSetFogColor(p++, 200, 60, 220, 255);
        gDPSetCycleType(p++, G_CYC_2CYCLE);
    }
    if (s->fogged) {
        gDPSetRenderMode(p++, G_RM_FOG_SHADE_A, G_RM_ZB_OPA_SURF2);
    } else if (s->depth) {
        gDPSetRenderMode(p++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    } else {
        gDPSetRenderMode(p++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    }
    if (s->textured) {
        picture(&p, 3);
        gDPSetCombineMode(p++, G_CC_MODULATERGBA, G_CC_MODULATERGBA);
        if (s->holes) {
            for (i = 0; i < 16; i += 2) {
                put16(arena(3) + i * 2, (u16)((i + 1) * 0x1A46) & 0xFFFE);
            }
            gDPSetAlphaCompare(p++, G_AC_THRESHOLD);
        }
    } else {
        gSPTexture(p++, 0, 0, 0, 0, G_OFF);
        gDPSetCombineMode(p++, G_CC_SHADE, G_CC_SHADE);
    }
    if (s->sun) {
        sun(&p);
        cmd(&p, RS64_CAST_MARK, (u32)s->casting);
    }
    if (path == MODEL) {
        if (s->material != NULL) {
            Rs64ModelLighting lighting;
            link_lamps(s->lamps);
            CHECK(rs64_model_lighting(lamps_near, lamps_mesh, s->material, &lighting));
            light_words(&p, &lighting);
        }
        cmd(&p, RS64_MODEL_MARK, rs64_model_mark(models[s->flipped], 0));
    } else {
        if (s->material != NULL) {
            light_quads(lit, s->lamps, s->material);
        }
        triangle_list(&p, 4, &shape, 0, 36);
    }
    cmd(&p, RS64_MODEL_MARK, 0);
    cmd(&p, RS64_CAST_MARK, 0);
    if (s->sun) {
        gSPClearGeometryMode(p++, G_CULL_BOTH);
        gDPSetAlphaCompare(p++, G_AC_NONE);
        gSPTexture(p++, 0, 0, 0, 0, G_OFF);
        gDPSetCombineMode(p++, G_CC_SHADE, G_CC_SHADE);
        backdrop(&p, 6, 600, 0, 700, (const u8[3]){180, 170, 160});
    }
    if (s->bolt != 0) {
        gSPClearGeometryMode(p++, G_CULL_BOTH);
        gDPSetCombine(p++, RS64_BOLT_COMBINE_HI, RS64_BOLT_COMBINE_LO);
        gDPSetPrimColor(p++, 0, 0, 255, 255, 255, 255);
        gDPSetRenderMode(p++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
        backdrop(&p, 8, 70, (float)s->bolt, -800, (const u8[3]){255, 40, 40});
    }
    if (s->graded) {
        cmd(&p, RS64_SCENE_END_MARK, 1);
    }
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_task_begin();
    rs64_gfx_interpret(addr32(list), &frame);
    checkf(frame.errors == 0 && frame.unknown == 0, "the list has no errors");
    checkf(frame.model_count == (path == MODEL), "the list has %u models", frame.model_count);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(drawn[path]);
}

static int differing(const u8 *a, const u8 *b) {
    int n = 0;
    int i;

    for (i = 0; i < PIXELS * PIXELS; i++) {
        n += memcmp(&a[i * 4], &b[i * 4], 4) != 0;
    }
    return n;
}

static int covered(const u8 *shot) {
    int n = 0;
    int i;

    for (i = 0; i < PIXELS * PIXELS; i++) {
        n += memcmp(&shot[i * 4], shot, 4) != 0;
    }
    return n;
}

static void same_by_both(const Scene *s, const char *name) {
    int bad;

    draw(s, TRIANGLES);
    draw(s, MODEL);
    bad = differing(drawn[MODEL], drawn[TRIANGLES]);
    printf("%s: %d of %d pixels differ, %d drawn\n", name, bad, PIXELS * PIXELS, covered(drawn[MODEL]));
    checkf(bad <= PIXELS * PIXELS / 2000, "%s: %d pixels differ", name, bad);
    checkf(covered(drawn[MODEL]) > PIXELS * PIXELS / 20, "%s: the box is in the picture", name);
    CHECK(glGetError() == GL_NO_ERROR);
}

static int widest(const u8 *a, const u8 *b) {
    int most = 0;
    int i;

    for (i = 0; i < PIXELS * PIXELS * 4; i++) {
        int by = abs(a[i] - b[i]);
        most = by > most ? by : most;
    }
    return most;
}

static void close_by_both(const Scene *s, const char *name) {
    static u8 bare[sizeof(drawn[0])];
    Scene plain = *s;
    int most;

    plain.material = NULL;
    plain.fogged = 0;
    draw(&plain, MODEL);
    memcpy(bare, drawn[MODEL], sizeof(bare));
    draw(s, TRIANGLES);
    draw(s, MODEL);
    most = widest(drawn[MODEL], drawn[TRIANGLES]);
    printf("%s: %d of %d pixels differ, by %d at most\n", name, differing(drawn[MODEL], drawn[TRIANGLES]), PIXELS * PIXELS, most);
    checkf(most <= LIGHT_TOLERANCE, "%s: a channel differs by %d", name, most);
    checkf(differing(bare, drawn[MODEL]) > PIXELS * PIXELS / 20, "%s: it changes the picture", name);
    CHECK(glGetError() == GL_NO_ERROR);
}

static const float down[3] = {0.48f, 0.6f, 0.64f};
static const float side[3] = {-0.8f, 0.0f, 0.6f};
static const float inside[3] = {0.05f, -0.03f, 0.08f};
static const float near_by[3] = {-0.9f, -0.4f, -0.7f};
static const float dim[3] = {0.3f, 0.25f, 0.4f};
static const float warm[3] = {0.7f, 0.5f, 0.2f};
static const float strong[3] = {2.5f, 0.4f, 1.1f};
static const struct Rs64LitMaterial matt = {1.0f, 1.0f, 0.0f, 0, {0}};
static const struct Rs64LitMaterial mixed = {0.6f, 0.8f, 0.0f, 0, {0}};
static const struct Rs64LitMaterial shiny = {1.0f, 1.0f, 0.7f, 12, {0}};

static void close_enough(const Scene *s, const char *name) {
    int bad;

    draw(s, TRIANGLES);
    draw(s, MODEL);
    bad = differing(drawn[MODEL], drawn[TRIANGLES]);
    printf("%s: %d of %d pixels differ, by %d at most\n", name, bad, PIXELS * PIXELS, widest(drawn[MODEL], drawn[TRIANGLES]));
    checkf(bad <= PIXELS * PIXELS / 500, "%s: %d pixels differ", name, bad);
    checkf(frame.sun.on && frame.cast_count != 0, "%s: the sun is up", name);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST(ambient_light_is_the_same_by_both_paths) {
    lamp(0, 0, down, dim, 0);
    close_by_both(&(Scene){.depth = 1, .lamps = 1, .material = &matt}, "ambient");
    lamp(1, 0, down, warm, 0);
    close_by_both(&(Scene){.depth = 1, .lamps = 2, .material = &mixed}, "two ambients, dull material");
    close_by_both(&(Scene){.depth = 1, .lamps = 0, .material = &matt}, "no light at all");
}

TEST(direction_lights_are_the_same_by_both_paths) {
    lamp(0, 0, down, dim, 0);
    lamp(1, 1, down, warm, 0);
    close_by_both(&(Scene){.depth = 1, .lamps = 2, .material = &matt}, "ambient and direction");
    lamp(2, 1, side, dim, 0);
    close_by_both(&(Scene){.depth = 1, .lamps = 3, .material = &mixed, .textured = 1}, "two directions, textured");
}

TEST(point_lights_are_the_same_by_both_paths) {
    lamp(0, 2, inside, warm, 0);
    close_by_both(&(Scene){.depth = 1, .lamps = 1, .material = &matt}, "point without a range");
    lamp(0, 2, inside, warm, 1.1f);
    close_by_both(&(Scene){.depth = 1, .lamps = 1, .material = &matt}, "point with a range");
    lamp(0, 2, near_by, warm, 1.3f);
    close_by_both(&(Scene){.depth = 1, .lamps = 1, .material = &matt}, "point that reaches some corners");
}

TEST(the_quirks_of_the_light_are_the_same_by_both_paths) {
    lamp(0, 1, down, strong, 0);
    close_by_both(&(Scene){.depth = 1, .lamps = 1, .material = &matt}, "a light above one");
    lamp(1, 2, inside, strong, 2.0f);
    close_by_both(&(Scene){.depth = 1, .lamps = 2, .material = &shiny}, "highlights that wrap");
    lamp(1, 3, inside, strong, 2.0f);
    close_by_both(&(Scene){.depth = 1, .lamps = 2, .material = &shiny}, "a spot light is ignored");
}

TEST(all_the_lights_there_is_room_for) {
    int i;

    for (i = 0; i < RS64_MODEL_LIGHTS; i++) {
        lamp(i, 1 + i % 2, i % 3 == 0 ? down : i % 3 == 1 ? inside : near_by, dim, i % 4 == 3 ? 1.2f : 0);
    }
    close_by_both(&(Scene){.depth = 1, .lamps = RS64_MODEL_LIGHTS, .material = &mixed}, "eight lights");
}

TEST(lights_do_not_stay_for_the_next_model) {
    static u8 before[sizeof(drawn[0])];

    draw(&(Scene){.depth = 1}, MODEL);
    memcpy(before, drawn[MODEL], sizeof(before));
    lamp(0, 0, down, dim, 0);
    draw(&(Scene){.depth = 1, .lamps = 1, .material = &matt}, MODEL);
    draw(&(Scene){.depth = 1}, MODEL);
    CHECK(differing(before, drawn[MODEL]) == 0);
}

TEST(fog_is_the_same_by_both_paths) {
    close_by_both(&(Scene){.depth = 1, .fogged = 1}, "fog");
    close_by_both(&(Scene){.depth = 1, .fogged = 1, .textured = 1, .cull = G_CULL_BACK}, "fog, textured");
    close_by_both(&(Scene){.depth = 1, .fogged = 1, .place = around}, "fog around the camera");
    lamp(0, 0, down, dim, 0);
    lamp(1, 1, down, warm, 0);
    close_by_both(&(Scene){.depth = 1, .fogged = 1, .lamps = 2, .material = &matt}, "fog and light");
}

TEST(a_box_is_the_same_by_both_paths) {
    same_by_both(&(Scene){.depth = 1}, "shaded box");
    same_by_both(&(Scene){.depth = 1, .cull = G_CULL_BACK}, "shaded box, culled");
    same_by_both(&(Scene){.depth = 1, .textured = 1, .cull = G_CULL_BACK}, "textured box");
}

TEST(culling_picks_the_same_faces_by_both_paths) {
    static u8 front[sizeof(drawn[0])];

    same_by_both(&(Scene){.cull = G_CULL_BACK}, "outward box");
    memcpy(front, drawn[MODEL], sizeof(front));
    same_by_both(&(Scene){.cull = G_CULL_BACK, .flipped = 1}, "inward box");
    checkf(differing(front, drawn[MODEL]) > PIXELS * PIXELS / 20, "turning the faces round shows the other side");
    same_by_both(&(Scene){.cull = G_CULL_BOTH}, "outward box, both bits");
    checkf(differing(front, drawn[MODEL]) == 0, "the front bit changes nothing");
    same_by_both(&(Scene){.cull = G_CULL_FRONT}, "outward box, front bit alone");
    same_by_both(&(Scene){.cull = 0, .flipped = 1}, "inward box, no culling");
}

TEST(culling_follows_a_view_turned_upside_down) {
    same_by_both(&(Scene){.cull = G_CULL_BACK, .tall = -SIZE / 2}, "outward box, upside down");
    same_by_both(&(Scene){.cull = G_CULL_BACK, .tall = -SIZE / 2, .flipped = 1}, "inward box, upside down");
}

TEST(culling_holds_for_faces_that_pass_the_camera) {
    same_by_both(&(Scene){.cull = G_CULL_BACK, .flipped = 1, .place = around}, "inward box around the camera");
    same_by_both(&(Scene){.cull = 0, .depth = 1, .place = around}, "box around the camera");
}

TEST(passes_after_a_model_cover_the_whole_picture) {
    static u8 plain[sizeof(drawn[0])];

    rs64_gles_set_grading(0);
    draw(&(Scene){.cull = G_CULL_BACK, .flipped = 1, .graded = 1}, MODEL);
    memcpy(plain, drawn[MODEL], sizeof(plain));
    rs64_gles_set_grading(1);
    same_by_both(&(Scene){.cull = G_CULL_BACK, .flipped = 1, .graded = 1}, "graded box");
    checkf(differing(plain, drawn[MODEL]) > PIXELS * PIXELS / 2, "the grading is applied");
    rs64_gles_set_glow(RS64_GLOW_STRONG);
    same_by_both(&(Scene){.cull = G_CULL_BACK, .flipped = 1, .graded = 1}, "graded box with glow on");
    rs64_gles_set_glow(RS64_GLOW_OFF);
}

TEST(a_model_hides_the_lights_behind_it) {
    static u8 plain[sizeof(drawn[0])];
    Scene hidden = {.depth = 1, .cull = G_CULL_BACK, .graded = 1, .bolt = 1};
    Scene beside = {.depth = 1, .cull = G_CULL_BACK, .graded = 1, .bolt = 330};

    rs64_gles_set_glow(RS64_GLOW_OFF);
    draw(&hidden, TRIANGLES);
    memcpy(plain, drawn[TRIANGLES], sizeof(plain));
    rs64_gles_set_glow(RS64_GLOW_STRONG);
    same_by_both(&hidden, "a light behind the box");
    CHECK(frame.models[0].index_count == 36);
    checkf(differing(plain, drawn[MODEL]) == 0, "%d pixels of a hidden light", differing(plain, drawn[MODEL]));
    same_by_both(&beside, "a light beside the box");
    rs64_gles_set_glow(RS64_GLOW_OFF);
    draw(&beside, MODEL);
    memcpy(plain, drawn[MODEL], sizeof(plain));
    rs64_gles_set_glow(RS64_GLOW_STRONG);
    draw(&beside, MODEL);
    checkf(differing(plain, drawn[MODEL]) > PIXELS * PIXELS / 50, "the light beside it glows");
    rs64_gles_set_glow(RS64_GLOW_OFF);
}

TEST(a_model_casts_and_takes_the_shadow_of_the_sun) {
    static u8 shaded[sizeof(drawn[0])];
    static u8 no_caster[sizeof(drawn[0])];
    static u8 no_sun[sizeof(drawn[0])];
    int at_box = 0;
    int i;

    close_enough(&(Scene){.depth = 1, .sun = 1, .casting = 1, .cull = G_CULL_BACK}, "sun");
    memcpy(shaded, drawn[MODEL], sizeof(shaded));
    close_enough(&(Scene){.depth = 1, .sun = 1, .casting = 1, .textured = 1}, "sun, textured");
    memcpy(no_sun, drawn[MODEL], sizeof(no_sun));
    close_enough(&(Scene){.depth = 1, .sun = 1, .casting = 1, .textured = 1, .holes = 1}, "sun, holes");
    checkf(differing(no_sun, drawn[MODEL]) > PIXELS * PIXELS / 50, "the sun comes through the holes");
    draw(&(Scene){.depth = 1, .sun = 1, .casting = 0, .cull = G_CULL_BACK}, MODEL);
    memcpy(no_caster, drawn[MODEL], sizeof(no_caster));
    checkf(differing(shaded, no_caster) > PIXELS * PIXELS / 50, "%d pixels in shade", differing(shaded, no_caster));
    frame.sun.on = 0;
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(no_sun);
    draw(&(Scene){.depth = 1, .sun = 1, .casting = 1, .cull = G_CULL_BACK}, MODEL);
    frame.draw_count = frame.draws[frame.draw_count - 1].model == 0 ? frame.draw_count - 1 : frame.draw_count;
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(shaded);
    for (i = 0; i < PIXELS * PIXELS; i++) {
        at_box += memcmp(&shaded[i * 4], shaded, 4) != 0 && memcmp(&shaded[i * 4], &no_sun[i * 4], 4) != 0;
    }
    checkf(at_box > PIXELS * PIXELS / 100, "%d pixels of the model itself are in shade", at_box);
}

TEST(a_picture_of_nothing_but_a_model_is_drawn) {
    static u8 want[sizeof(drawn[0])];
    Rs64GfxFrame alone;
    Rs64GfxModelView where;
    Rs64GfxDraw one;
    u32 first;
    int wrong = 0;
    int i;

    draw(&(Scene){.cull = G_CULL_BACK}, MODEL);
    memcpy(want, drawn[MODEL], sizeof(want));
    for (first = 0; first < frame.draw_count && frame.draws[first].model == 0; first++) {
    }
    where = frame.models[0];
    one = frame.draws[first];
    draw(&(Scene){.place = around}, MODEL);
    alone = frame;
    alone.models = &where;
    alone.draws = &one;
    alone.draw_count = 1;
    alone.vertex_count = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, rs64_gles_framebuffer());
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    rs64_gles_draw_frame(&alone);
    rs64_gles_read_rgba(drawn[MODEL]);
    for (i = 0; i < PIXELS * PIXELS; i++) {
        wrong += memcmp(&want[i * 4], want, 4) != 0 && memcmp(&want[i * 4], &drawn[MODEL][i * 4], 4) != 0;
    }
    checkf(wrong == 0, "%d pixels of the lone model are wrong", wrong);
}

TEST(a_model_leaves_the_state_as_it_was) {
    GLint indices = -1;

    draw(&(Scene){.cull = G_CULL_BACK}, MODEL);
    CHECK(!glIsEnabled(GL_CULL_FACE));
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &indices);
    CHECK(indices == 0);
    draw(&(Scene){.cull = 0, .depth = 1}, TRIANGLES);
    draw(&(Scene){.cull = 0, .depth = 1}, MODEL);
    checkf(differing(drawn[MODEL], drawn[TRIANGLES]) <= PIXELS * PIXELS / 2000, "triangles after a culled model are whole");
}

TEST(a_removed_model_gives_back_its_buffers) {
    static u8 before_removal[sizeof(drawn[0])];
    int i;
    Rs64ModelShape shape = {corners, 24, outward, 36, whole, 1};
    u32 kept = models[0];
    u32 held;

    draw(&(Scene){.depth = 1}, MODEL);
    held = rs64_gles_models_held();
    models[0] = rs64_model_add(&shape);
    draw(&(Scene){.depth = 1}, MODEL);
    CHECK(rs64_gles_models_held() == held + 1);
    memcpy(before_removal, drawn[MODEL], sizeof(before_removal));
    rs64_model_remove(models[0]);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(drawn[MODEL]);
    checkf(differing(before_removal, drawn[MODEL]) == 0, "a picture already on its way keeps the model");
    models[0] = kept;
    for (i = 0; i < 4; i++) {
        draw(&(Scene){.depth = 1}, MODEL);
    }
    CHECK(rs64_gles_models_held() == held);
    CHECK(glGetError() == GL_NO_ERROR);
    models[0] = kept;
}

static GLint uploaded(void) {
    GLint bytes = 0;

    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
    return bytes;
}

static u32 fine_model(u32 triangles) {
    static u16 many[30000];
    Rs64ModelGroup group = {0, triangles * 3};
    Rs64ModelShape shape = {corners, 24, many, triangles * 3, &group, 1};
    u32 i;

    for (i = 0; i < triangles * 3; i++) {
        many[i] = outward[i % 36];
    }
    return rs64_model_add(&shape);
}

TEST(the_work_of_a_frame_does_not_grow_with_the_model) {
    static const u32 sizes[2] = {100, 10000};
    u32 kept = models[0];
    GLint bytes[2];
    u32 vertices[2];
    u32 commands[2];
    int i;

    for (i = 0; i < 2; i++) {
        models[0] = fine_model(sizes[i]);
        draw(&(Scene){.depth = 1}, MODEL);
        CHECK(frame.models[0].index_count == sizes[i] * 3);
        draw(&(Scene){.depth = 1}, MODEL);
        bytes[i] = uploaded();
        vertices[i] = frame.vertex_count;
        commands[i] = frame.commands;
        rs64_model_remove(models[0]);
    }
    models[0] = kept;
    printf("%u and %u triangles: %d and %d bytes uploaded, %u and %u vertices copied, %u and %u commands\n", sizes[0], sizes[1],
           bytes[0], bytes[1], vertices[0], vertices[1], commands[0], commands[1]);
    CHECK(bytes[0] == bytes[1] && bytes[0] > 0 && bytes[0] < 8192);
    CHECK(vertices[0] == vertices[1] && commands[0] == commands[1]);
}

static unsigned long long links_since(void) {
    rs64_perf_frame_end();
    return rs64_perf_last()->counter[RS64_PERF_SHADER_LINKS];
}

TEST(model_shaders_are_warmed_when_the_path_is_on) {
    int off;
    int on;

    rs64_gles_shader_forget();
    rs64_models_set(0);
    off = rs64_gles_warm_shaders(1);
    rs64_models_set(1);
    rs64_gles_shader_forget();
    on = rs64_gles_warm_shaders(1);
    checkf(on > off, "%d shaders warmed with the path on, %d with it off", on, off);
    draw(&(Scene){.depth = 1, .sun = 1, .casting = 1, .textured = 1, .holes = 1}, TRIANGLES);
    rs64_perf_enable(1);
    links_since();
    draw(&(Scene){.depth = 1, .cull = G_CULL_BACK}, MODEL);
    CHECK(links_since() == 0);
    draw(&(Scene){.depth = 1, .sun = 1, .casting = 1}, MODEL);
    CHECK(links_since() == 0);
    rs64_perf_enable(0);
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

TEST(context_loss_rebuilds_the_model) {
    static u8 before[sizeof(drawn[0])];

    draw(&(Scene){.depth = 1, .cull = G_CULL_BACK}, MODEL);
    memcpy(before, drawn[MODEL], sizeof(before));
    rs64_gles_context_lost();
    CHECK(new_context() && rs64_gles_target_init(PIXELS, PIXELS) == 0);
    draw(&(Scene){.depth = 1, .cull = G_CULL_BACK}, MODEL);
    checkf(differing(before, drawn[MODEL]) == 0, "the model is the same in the new context");
    CHECK(rs64_gles_models_held() == 1);
    CHECK(glGetError() == GL_NO_ERROR);
}

static const Rs64Lamp *lamp_near;

static void lamp_words(Gfx **p) {
    int i;

    for (i = 0; i < RS64_LAMP_WORDS; i++) {
        u32 word;

        memcpy(&word, (const u8 *)lamp_near + i * 4, 4);
        cmd(p, RS64_LAMP_MARK + (u32)i, word);
    }
}

static void draw_building(u32 building) {
    Gfx *list = (Gfx *)arena(0);
    Gfx *p = list + 1;
    Rs64ModelShape shape = {corners, 24, outward, 36, whole, 1};

    gDPSetScissor(p++, G_SC_NON_INTERLACE, 0, 0, SIZE, SIZE);
    gDPSetDepthImage(p++, DEPTH);
    gDPSetRenderMode(p++, G_RM_NOOP, G_RM_NOOP2);
    fill(&p, DEPTH, 0xFFFCFFFC);
    fill(&p, COLOUR, 0x08430843);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    matrix(&p, 1, lens_matrix, G_MTX_PROJECTION | G_MTX_LOAD);
    if (lamp_near != NULL) {
        sun(&p);
        lamp_words(&p);
    }
    matrix(&p, 2, turned, G_MTX_LOAD);
    view(&p, SIZE / 2, SIZE / 2, SIZE / 2, SIZE / 2);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gDPSetRenderMode(p++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    picture(&p, 3);
    gDPSetCombineMode(p++, G_CC_SHADE, G_CC_SHADE);
    cmd(&p, RS64_WHOLE_MARK, building);
    cmd(&p, RS64_WHOLE_TINT_MARK, 0xFFFFFFFF);
    triangle_list(&p, 4, &shape, 0, 36);
    cmd(&p, RS64_WHOLE_MARK, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_task_begin();
    rs64_gfx_interpret(addr32(list), &frame);
    CHECK(frame.errors == 0 && frame.model_count == ((building & RS64_WHOLE_HIDE) == 0));
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(drawn[MODEL]);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST(a_building_is_drawn_with_its_own_picture) {
    static const u8 red_then_blue[16] = {0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0, 0, 0, 0, 0};
    static u8 first[sizeof(drawn[0])];
    static Rs64ModelVertex plain[24];
    const Rs64ModelPicture two = {8, 4, 1, red_then_blue, sizeof(red_then_blue)};
    const Rs64ModelGroup group = {0, 36, 0, (u8)rs64_model_picture_add(&two)};
    const Rs64ModelShape shape = {plain, 24, outward, 36, &group, 1};
    int red = 0;
    int blue = 0;
    int i;
    u32 building;

    memcpy(plain, corners, sizeof(plain));
    for (i = 0; i < 24; i++) {
        plain[i].s = plain[i].s / 256.0f;
        plain[i].t = plain[i].t / 256.0f;
        plain[i].r = plain[i].g = plain[i].b = 255;
    }
    building = rs64_model_add(&shape);
    draw_building(building);
    for (i = 0; i < PIXELS * PIXELS; i++) {
        const u8 *p = &drawn[MODEL][i * 4];
        red += p[0] > 100 && p[2] < 20;
        blue += p[2] > 100 && p[0] < 20;
    }
    checkf(red > PIXELS * PIXELS / 40 && blue > PIXELS * PIXELS / 40, "%d red and %d blue pixels", red, blue);
    memcpy(first, drawn[MODEL], sizeof(first));
    rs64_gles_context_lost();
    CHECK(new_context() && rs64_gles_target_init(PIXELS, PIXELS) == 0);
    draw_building(building);
    checkf(differing(first, drawn[MODEL]) == 0, "the picture is back after a lost context");
    rs64_gles_shader_forget();
    CHECK(rs64_gles_warm_buildings(0) == 2);
    draw_building(building | RS64_WHOLE_HIDE);
    draw_building(building | RS64_WHOLE_HIDE);
    rs64_perf_enable(1);
    links_since();
    draw_building(building);
    CHECK(links_since() == 0);
    rs64_perf_enable(0);
}

static long brightness(int channel) {
    long sum = 0;
    int i;

    for (i = 0; i < PIXELS * PIXELS; i++) {
        sum += drawn[MODEL][i * 4 + channel];
    }
    return sum;
}

TEST(a_lamp_lights_the_outside_of_a_new_model) {
    static const Rs64Lamp dark = {{0, 0, 0}, 0.001f, {1, 1, 1}};
    Rs64Lamp by_the_eye = {{0, 0, 0}, 200, {0.5f, 0.5f, 0.5f}};
    Rs64Lamp inside = {{0, 0, 0}, 200, {0.5f, 0.5f, 0.5f}};
    static Rs64ModelVertex red[24];
    const Rs64ModelGroup group = {0, 36, 0, 0, .painted = 1};
    const Rs64ModelShape shape = {red, 24, outward, 36, &group, 1};
    static u8 unlit[sizeof(drawn[0])];
    long before[2];
    u32 building;
    int i;

    for (i = 0; i < 3; i++) {
        inside.place[i] = turned[3][i] / 256.0f;
    }
    memcpy(red, corners, sizeof(red));
    for (i = 0; i < 24; i++) {
        red[i].r = 100;
        red[i].g = red[i].b = 0;
    }
    building = rs64_model_add(&shape);
    lamp_near = &dark;
    draw_building(building);
    before[0] = brightness(0);
    before[1] = brightness(1);
    memcpy(unlit, drawn[MODEL], sizeof(unlit));
    lamp_near = &by_the_eye;
    draw_building(building);
    checkf(brightness(0) > before[0] + PIXELS * PIXELS, "red from %ld to %ld", before[0], brightness(0));
    checkf(labs(brightness(1) - before[1]) < PIXELS, "a white lamp on red paint shows red: %ld, %ld", before[1], brightness(1));
    lamp_near = &inside;
    draw_building(building);
    checkf(differing(unlit, drawn[MODEL]) == 0, "%d pixels lit through the wall", differing(unlit, drawn[MODEL]));
    lamp_near = NULL;
}

int main(void) {
    int started = rs64_gles_offscreen_init(PIXELS, PIXELS);
    Rs64ModelShape shape = {corners, 24, outward, 36, whole, 1};

    if (started != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    make_box();
    rs64_models_set(1);
    models[0] = rs64_model_add(&shape);
    shape.indices = inward;
    models[1] = rs64_model_add(&shape);
    return rs64_test_run();
}
