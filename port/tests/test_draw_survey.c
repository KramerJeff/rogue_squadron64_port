#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/debug/draw_survey.h"
#include "../src/gfx/mips.h"
#include "../src/gles/gles.h"

#include "rs64_test.h"

static Rs64GfxVertex vertices[256];
static Rs64GfxDraw draws[16];
static Rs64GfxTexture textures[4];
static Rs64GfxFrame frame;
static Rs64DrawSurvey survey;

static void begin(void) {
    int i;

    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    memset(textures, 0, sizeof(textures));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.textures = textures;
    frame.texture_count = 4;
    for (i = 0; i < 4; i++) {
        textures[i].key = 100 + i;
        textures[i].width = 32;
        textures[i].height = 64;
    }
}

static void corner(float x, float y, float z, float w) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->z = z;
    v->w = w;
    draws[frame.draw_count - 1].vertex_count++;
}

static void triangle(float w0, float w1, float w2) {
    corner(0, 0, w0, w0);
    corner(1, 0, w1, w1);
    corner(1, 1, w2, w2);
}

static Rs64GfxDraw *world(void) {
    Gfx cc = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = Z_CMP | Z_UPD;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->texture[1] = -1;
    d->first_vertex = frame.vertex_count;
    triangle(10, 20, 30);
    return d;
}

static int class_of(const Rs64GfxDraw *d) {
    return rs64_draw_class(&frame, d, 0, RS64_PASS_TOP, 1);
}

static void expect(const Rs64GfxDraw *d, int want, const char *what) {
    int got = class_of(d);

    checkf(got == want, "%s is %s, not %s", what, rs64_draw_class_name(got), rs64_draw_class_name(want));
    checkf((rs64_gfx_mips_for(&frame, d, 0) != 0) ==
               (want == RS64_DRAW_WORLD || want == RS64_DRAW_WORLD_FLAT || want == RS64_DRAW_GROUND),
           "%s: filtered or not", what);
}

TEST(a_depth_tested_textured_triangle_is_the_world) {
    begin();
    expect(world(), RS64_DRAW_WORLD, "a depth-tested bilinear triangle");
}

TEST(each_rule_takes_a_draw_out_of_the_world) {
    Rs64GfxDraw *d;

    begin();
    d = world();
    d->screen_space = 1;
    expect(d, RS64_DRAW_RECT, "a texture rectangle");
    d = world();
    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    expect(d, RS64_DRAW_POINT, "a point-sampled triangle");
    d = world();
    d->othermode_l = Z_UPD;
    expect(d, RS64_DRAW_NO_DEPTH, "a triangle without a depth test");
    d = world();
    d->othermode_l |= G_AC_THRESHOLD;
    expect(d, RS64_DRAW_CUTOUT, "an alpha-threshold triangle");
    d = world();
    d->othermode_l |= G_AC_DITHER;
    expect(d, RS64_DRAW_CUTOUT, "an alpha-dithered triangle, which the renderer also cuts out");
    d = world();
    d->picture_fit_s[0] = 1.0f;
    expect(d, RS64_DRAW_PICTURE, "a backdrop drawn as triangles");
    d = world();
    d->texture_count = 0;
    expect(d, RS64_DRAW_PLAIN, "a triangle without a texture");
    d = world();
    d->othermode_h = G_CYC_COPY | G_TF_BILERP;
    expect(d, RS64_DRAW_NO_DEPTH, "copy mode, which has no depth test");
    d = world();
    d->texture[0] = 1;
    snprintf(textures[1].hd_key, sizeof(textures[1].hd_key), "pack/picture");
    expect(d, RS64_DRAW_PACK, "a pack texture");
    d = world();
    d->texture[0] = 2;
    textures[2].nearest = 1;
    expect(d, RS64_DRAW_POINT, "a texture that is always sampled by its nearest texel");
}

TEST(other_passes_are_their_own_class) {
    const Rs64GfxDraw *d;

    begin();
    d = world();
    check(rs64_draw_class(&frame, d, 0, RS64_PASS_OVER, 1) == RS64_DRAW_OVERLAY, "the text over the window");
    check(rs64_draw_class(&frame, d, 0, RS64_PASS_TARGET, 1) == RS64_DRAW_BOTTOM, "the bottom screen");
}

TEST(a_flat_projection_is_told_apart) {
    Rs64GfxDraw *d;

    begin();
    d = world();
    frame.vertex_count = d->first_vertex;
    d->vertex_count = 0;
    triangle(1, 1, 1);
    expect(d, RS64_DRAW_WORLD_FLAT, "a depth-tested model in a flat projection");
    d->othermode_l = 0;
    expect(d, RS64_DRAW_FLAT, "a flat triangle without a depth test");
}

TEST(the_sky_comes_before_the_first_depth_tested_draw) {
    begin();
    world()->othermode_l = 0;
    world();
    world()->othermode_l = 0;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    check(survey.now[RS64_DRAW_SKY].draws == 1, "one draw before it");
    check(survey.now[RS64_DRAW_WORLD].draws == 1, "the world");
    check(survey.now[RS64_DRAW_NO_DEPTH].draws == 1, "one draw after it");
}

TEST(shapes_are_told_apart) {
    Rs64GfxDraw *d;

    begin();
    d = world();
    check(rs64_draw_shape(d) == RS64_SHAPE_TRIANGLES, "model triangles");
    d->st_in_texels = d->terrain = 1;
    check(rs64_draw_shape(d) == RS64_SHAPE_TERRAIN, "a grid from the triangle generator");
    d->terrain = 0;
    check(rs64_draw_shape(d) == RS64_SHAPE_SPRITE, "a card that faces the camera");
    d->screen_space = 1;
    check(rs64_draw_shape(d) == RS64_SHAPE_RECT, "a rectangle");
}

TEST(a_frame_is_counted_by_class_and_texture) {
    Rs64GfxDraw *d;
    char line[1024];

    begin();
    world();
    world();
    d = world();
    d->texture_count = 2;
    d->texture[0] = 1;
    d->texture[1] = 2;
    textures[2].clamp_s = 1;
    textures[2].mirror_t = 1;
    d = world();
    d->screen_space = 1;
    d->texture[0] = 3;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    check(survey.now[RS64_DRAW_WORLD].draws == 3 && survey.now[RS64_DRAW_WORLD].triangles == 3, "three world draws");
    check(survey.now[RS64_DRAW_WORLD].textures == 3, "with three textures, one of them in the second unit");
    check(survey.now[RS64_DRAW_RECT].draws == 1 && survey.now[RS64_DRAW_RECT].textures == 1, "and a rectangle");
    rs64_survey_line(&survey, line, sizeof(line));
    check(strcmp(line, "survey: frame 1 top, draws/triangles/textures: world 3/3/3 rect 1/1/1\n") == 0, line);
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    check(survey.now[RS64_DRAW_WORLD].draws == 3 && survey.total[RS64_DRAW_WORLD].draws == 6, "now and in total");
    check(survey.texture_count == 4, "a texture seen again keeps its row");
}

TEST(the_report_names_each_texture) {
    FILE *f = tmpfile();
    char text[4096];
    size_t n;

    begin();
    world();
    world();
    textures[0].clamp_s = 1;
    textures[0].mirror_t = 1;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    frame.draw_count = 1;
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    if (!check(f != NULL, "a temporary file")) {
        return;
    }
    rs64_survey_report(&survey, f);
    rewind(f);
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = '\0';
    fclose(f);
    check(strstr(text, "survey total: world draws 3 triangles 3 textures 1 sharp yes additive 0\n") != NULL, text);
    check(strstr(text, "survey texture: world triangles unit 0 32x64 clamp/mirror key 0000000000000064 draws 3 triangles 3 "
                       "frames 2 last yes additive 0 order 1-1\n") != NULL,
          text);
}

TEST(depth_fills_and_empty_draws_are_not_counted) {
    Rs64GfxDraw *d;
    char line[256];

    begin();
    d = world();
    d->vertex_count = 0;
    d = world();
    d->screen_space = 1;
    d->texture_count = 0;
    d->cimg = d->zimg = 0x100;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    rs64_survey_line(&survey, line, sizeof(line));
    check(strcmp(line, "survey: frame 1 top, draws/triangles/textures: none\n") == 0, line);
}

TEST(painting_colours_the_draws_and_keeps_their_alpha) {
    Rs64GfxDraw *d;
    Rs64GfxDraw before;

    begin();
    d = world();
    d->combine_hi = 0x123456;
    d->combine_lo = 0x789ABCDE;
    d->prim_color = 0x11223344;
    before = *d;
    rs64_survey_paint(&frame, RS64_PASS_TOP);
    check((d->prim_color & 0xFF) == 0x44 && d->prim_color != before.prim_color, "a new colour and the same alpha");
    check((d->combine_hi & 0x7E00) == (before.combine_hi & 0x7E00), "the first cycle's alpha is kept");
    check((d->combine_lo & 0x00FC7E3F) == (before.combine_lo & 0x00FC7E3F), "the rest of the alpha is kept");
    check(((d->combine_lo >> 15) & 7) == G_CCMUX_PRIMITIVE && ((d->combine_lo >> 6) & 7) == G_CCMUX_PRIMITIVE,
          "both cycles draw the class colour");
}

TEST(ground_without_a_depth_test_has_its_own_class) {
    Rs64GfxDraw *d;

    begin();
    d = world();
    d->st_in_texels = d->terrain = 1;
    expect(d, RS64_DRAW_GROUND, "ground with a depth test");
    d->othermode_l = 0;
    expect(d, RS64_DRAW_GROUND, "ground without a depth test");
    check(rs64_draw_class(&frame, d, 0, RS64_PASS_TOP, 0) == RS64_DRAW_GROUND, "also before the first depth-tested draw");
}

TEST(the_last_frame_is_kept_for_each_screen) {
    FILE *f = tmpfile();
    char text[4096];
    size_t n;

    begin();
    world();
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    rs64_survey_frame(&survey, &frame, RS64_PASS_TARGET);
    if (!check(f != NULL, "a temporary file")) {
        return;
    }
    rs64_survey_report(&survey, f);
    rewind(f);
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = '\0';
    fclose(f);
    check(strstr(text, "last yes") != NULL && strstr(text, "last no") == NULL, text);
}

TEST(ground_that_another_rule_leaves_out_says_so) {
    Rs64GfxDraw *d;

    begin();
    d = world();
    d->st_in_texels = d->terrain = 1;
    d->othermode_l = G_AC_DITHER;
    expect(d, RS64_DRAW_CUTOUT, "cut-out ground");
    d->othermode_l = 0;
    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    expect(d, RS64_DRAW_POINT, "point-sampled ground");
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    snprintf(textures[0].hd_key, sizeof(textures[0].hd_key), "pack/ground");
    expect(d, RS64_DRAW_PACK, "ground from a pack");
    check(rs64_draw_shape(d) == RS64_SHAPE_TERRAIN, "the texture's row still says terrain");
}

static const char *report(void) {
    static char text[4096];
    FILE *f = tmpfile();
    size_t n = 0;

    if (check(f != NULL, "a temporary file")) {
        rs64_survey_report(&survey, f);
        rewind(f);
        n = fread(text, 1, sizeof(text) - 1, f);
        fclose(f);
    }
    text[n] = '\0';
    return text;
}

TEST(additive_draws_and_the_order_are_told) {
    Rs64GfxDraw *d;
    const char *text;

    begin();
    world();
    d = world();
    d->othermode_l |= FORCE_BL | GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1);
    d->texture[0] = 1;
    d = world();
    d->othermode_l |= FORCE_BL | GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);
    d->texture[0] = 1;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    text = report();
    check(strstr(text, "survey total: world draws 3 triangles 3 textures 2 sharp yes additive 1\n") != NULL, text);
    check(strstr(text, "key 0000000000000064 draws 1 triangles 1 frames 1 last yes additive 0 order 1-1\n") != NULL, text);
    check(strstr(text, "key 0000000000000065 draws 2 triangles 2 frames 1 last yes additive 1 order 2-3\n") != NULL, text);
}

TEST(the_cost_of_the_mips_is_told) {
    Rs64GfxDraw *d;
    const char *text;

    begin();
    world();
    world();
    d = world();
    d->othermode_l |= G_AC_THRESHOLD;
    d = world();
    d->texture[0] = 1;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    frame.draw_count = 1;
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    rs64_survey_frame(&survey, &frame, RS64_PASS_TARGET);
    text = report();
    check(strstr(text, "survey mips: 2 textures, 5464 bytes more, 1 also drawn without; last picture 1, 2732 bytes\n") != NULL, text);
}

TEST(ground_mips_cost_two_levels) {
    Rs64GfxDraw *d;
    const char *text;

    begin();
    d = world();
    d->st_in_texels = d->terrain = 1;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    text = report();
    check(strstr(text, "survey mips: 1 textures, 2560 bytes more, 0 also drawn without; last picture 1, 2560 bytes\n") != NULL, text);
}

TEST(the_boot_logos_are_not_filtered) {
    begin();
    world();
    frame.boot_logos = 1;
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    check(strstr(report(), "world draws 1 triangles 1 textures 1 sharp no additive 0\n") != NULL, report());
}

TEST(a_model_is_counted_with_its_own_triangles) {
    static Rs64GfxModelView models[2];
    Rs64GfxDraw *d;
    char line[256];

    begin();
    models[1].index_count = 300;
    frame.models = models;
    frame.model_count = 2;
    d = world();
    d->vertex_count = 0;
    d->model = 2;
    CHECK(class_of(d) == RS64_DRAW_WORLD);
    memset(&survey, 0, sizeof(survey));
    rs64_survey_frame(&survey, &frame, RS64_PASS_TOP);
    CHECK(survey.now[RS64_DRAW_WORLD].draws == 1 && survey.now[RS64_DRAW_WORLD].triangles == 100);
    rs64_survey_line(&survey, line, sizeof(line));
    check(strstr(line, "1/100/1") != NULL, line);
}
