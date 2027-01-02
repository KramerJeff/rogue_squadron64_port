#include <math.h>
#include <stdint.h>

#include "model_list.h"
#include "../src/gfx/bunker.h"
#include "../src/gfx/rubble.h"
#include "../src/sun.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxFrame frame;
static Gfx *list;
static Gfx *at;
static u32 model;

static const Rs64ModelVertex corners[3] = {
    {0, 0, 0, 0, 0, 1, 0, 0, 10, 20, 30, 255},
    {100, 0, 0, 0, 0, 1, 64, 0, 10, 20, 30, 255},
    {0, 100, 0, 0, 0, 1, 0, 64, 10, 20, 30, 255},
};
static const u16 indices[6] = {0, 1, 2, 0, 2, 1};
static const Rs64ModelGroup groups[2] = {{0, 3}, {3, 3}};
static const Rs64ModelShape shape = {corners, 3, indices, 6, groups, 2};

static void begin(void) {
    list = (Gfx *)arena(0);
    at = list + 1;
    matrix(&at, 1, lens_matrix, G_MTX_PROJECTION | G_MTX_LOAD);
    matrix(&at, 2, ahead_matrix, G_MTX_LOAD);
    view(&at, 32, 32, 32, 32);
    gSPClearGeometryMode(at++, 0xFFFFFFFF);
    gSPTexture(at++, 0, 0, 0, 0, G_OFF);
    gDPSetCombineMode(at++, G_CC_SHADE, G_CC_SHADE);
}

static void end(void) {
    gSPEndDisplayList(at++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_task_begin();
    rs64_gfx_interpret(addr32(list), &frame);
}

static void mark(u32 group) {
    cmd(&at, RS64_MODEL_MARK, rs64_model_mark(model, group));
}

TEST(a_model_is_a_draw_of_its_own) {
    begin();
    triangle_list(&at, 10, &shape, 0, 3);
    mark(0);
    cmd(&at, RS64_MODEL_MARK, 0);
    triangle_list(&at, 12, &shape, 0, 3);
    end();
    checkf(frame.errors == 0 && frame.unknown == 0, "no errors");
    checkf(frame.draw_count == 3 && frame.vertex_count == 6, "%u draws, %u vertices", frame.draw_count, frame.vertex_count);
    if (frame.draw_count == 3) {
        CHECK(frame.draws[0].model == 0 && frame.draws[0].vertex_count == 3);
        CHECK(frame.draws[1].model == 1 && frame.draws[1].vertex_count == 0);
        CHECK(frame.draws[2].model == 0 && frame.draws[2].vertex_count == 3 && frame.draws[2].first_vertex == 3);
        CHECK(frame.draws[1].combine_lo == frame.draws[0].combine_lo);
        CHECK(frame.draws[1].viewport_scale[0] == 32.0f);
    }
}

TEST(two_groups_do_not_merge) {
    begin();
    mark(0);
    mark(1);
    mark(1);
    end();
    CHECK(frame.draw_count == 3 && frame.model_count == 3);
    if (frame.model_count == 3) {
        CHECK(frame.models[0].model == model && frame.models[0].first_index == 0 && frame.models[0].index_count == 3);
        CHECK(frame.models[1].first_index == 3 && frame.models[1].index_count == 3);
        CHECK(frame.draws[0].model == 1 && frame.draws[1].model == 2 && frame.draws[2].model == 3);
    }
}

TEST(the_matrices_and_the_fog_are_the_ones_at_the_mark) {
    static const float moved[4][4] = {{2, 0, 0, 0}, {0, 3, 0, 0}, {0, 0, 4, 0}, {5, 6, -7, 1}};
    static const float later[4][4] = {{9, 0, 0, 0}, {0, 9, 0, 0}, {0, 0, 9, 0}, {9, 9, 9, 1}};
    int i;

    begin();
    matrix(&at, 3, moved, G_MTX_LOAD);
    cmd(&at, 0xBC000008, 1234);
    cmd(&at, 0xBC00000A, (u32)-567);
    mark(0);
    matrix(&at, 4, later, G_MTX_LOAD);
    matrix(&at, 5, later, G_MTX_PROJECTION | G_MTX_LOAD);
    cmd(&at, 0xBC000008, 1);
    cmd(&at, 0xBC00000A, 2);
    end();
    CHECK(frame.errors == 0 && frame.model_count == 1);
    if (frame.model_count == 1) {
        const Rs64GfxModelView *m = &frame.models[0];
        for (i = 0; i < 16; i++) {
            checkf(m->modelview[i] == moved[i / 4][i % 4], "modelview %d is %f", i, m->modelview[i]);
            checkf(near(m->projection[i], lens_matrix[i / 4][i % 4], 0.0001), "projection %d is %f", i, m->projection[i]);
        }
        CHECK(m->fog_multiplier == 1234 && m->fog_offset == -567);
    }
}

TEST(a_model_binds_the_texture_in_use) {
    begin();
    picture(&at, 6);
    mark(0);
    end();
    CHECK(frame.errors == 0 && frame.draw_count == 1 && frame.texture_count == 1);
    if (frame.draw_count == 1) {
        CHECK(frame.draws[0].texture_count == 1 && frame.draws[0].texture[0] == 0);
        CHECK(frame.draws[0].texture_scale_s == 0x8000);
    }
}

TEST(a_zero_mark_draws_nothing) {
    begin();
    cmd(&at, RS64_MODEL_MARK, 0);
    end();
    CHECK(frame.errors == 0 && frame.draw_count == 0 && frame.model_count == 0);
}

TEST(a_model_stands_for_the_faces_that_follow) {
    begin();
    mark(0);
    triangle_list(&at, 10, &shape, 0, 6);
    mark(1);
    triangle_list(&at, 12, &shape, 0, 3);
    cmd(&at, RS64_MODEL_MARK, 0);
    triangle_list(&at, 14, &shape, 0, 3);
    end();
    CHECK(frame.errors == 0 && frame.model_count == 2);
    checkf(frame.draw_count == 3 && frame.vertex_count == 3, "%u draws, %u vertices", frame.draw_count, frame.vertex_count);
}

TEST(a_model_that_is_gone_leaves_the_faces) {
    u32 gone = rs64_model_add(&shape);
    u32 old = rs64_model_mark(gone, 0);

    rs64_model_remove(gone);
    begin();
    mark(0);
    cmd(&at, RS64_MODEL_MARK, old);
    triangle_list(&at, 10, &shape, 0, 3);
    end();
    CHECK(frame.errors == 0 && frame.model_count == 1);
    CHECK(frame.draw_count == 2 && frame.vertex_count == 3);
}

TEST(a_model_covers_no_further_than_its_own_list) {
    Gfx *own;

    begin();
    own = (Gfx *)arena(20);
    cmd(&at, 0x06000000, addr32(own));
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&own, 0, 0);
    cmd(&own, RS64_MODEL_MARK, rs64_model_mark(model, 0));
    gSPEndDisplayList(own++);
    end();
    CHECK(frame.errors == 0 && frame.model_count == 1);
    checkf(frame.vertex_count == 3, "%u vertices after the called list", frame.vertex_count);
}

TEST(the_lights_go_to_the_next_model_alone) {
    Rs64ModelLighting l;

    memset(&l, 0, sizeof(l));
    l.lit = 2;
    l.diffuse_part = 0.5f;
    l.light[0].colour[1] = 0.25f;
    l.light[0].range = 3.0f;
    begin();
    light_words(&at, &l);
    mark(0);
    mark(1);
    end();
    CHECK(frame.errors == 0 && frame.unknown == 0 && frame.model_count == 2);
    if (frame.model_count == 2) {
        CHECK(frame.models[0].lighting.lit == 2 && frame.models[0].lighting.diffuse_part == 0.5f);
        CHECK(frame.models[0].lighting.light[0].colour[1] == 0.25f && frame.models[0].lighting.light[0].range == 3.0f);
        CHECK(frame.models[1].lighting.lit == 0);
        CHECK(!frame.models[0].fogged);
    }
}

TEST(a_count_of_lights_that_is_too_high_is_dropped) {
    begin();
    cmd(&at, RS64_MODEL_LIGHT_MARK, 2 + RS64_MODEL_LIGHTS);
    cmd(&at, RS64_MODEL_LIGHT_MARK + 0x7F, 1);
    mark(0);
    end();
    CHECK(frame.model_count == 1 && frame.models[0].lighting.lit == 0);
}

static void sun(void) {
    static const float words[RS64_SUN_WORDS - 1] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0.6f, -0.8f, 0};
    int i;

    for (i = 0; i < RS64_SUN_WORDS; i++) {
        u32 word = 1;
        if (i < RS64_SUN_WORDS - 1) {
            memcpy(&word, &words[i], 4);
        }
        cmd(&at, RS64_SUN_MARK + (u32)i, word);
    }
}

TEST(a_model_casts_in_place_of_its_faces) {
    begin();
    sun();
    gDPSetRenderMode(at++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    mark(0);
    cmd(&at, RS64_CAST_MARK, 1);
    mark(1);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_MODEL_MARK, 0);
    triangle_list(&at, 12, &shape, 0, 3);
    mark(0);
    cmd(&at, RS64_CAST_MARK, 0);
    end();
    CHECK(frame.errors == 0 && frame.sun.on);
    checkf(frame.cast_count == 3 && frame.cast_vertex_count == 3, "%u casts, %u vertices", frame.cast_count, frame.cast_vertex_count);
    if (frame.cast_count == 3) {
        CHECK(frame.casts[0].model == 2 && frame.casts[0].vertex_count == 0 && frame.casts[0].texture_count == 0);
        CHECK(frame.casts[1].model == 0 && frame.casts[1].vertex_count == 3);
        CHECK(frame.casts[2].model == 3);
    }
}

TEST(a_model_without_depth_casts_nothing) {
    begin();
    sun();
    cmd(&at, RS64_CAST_MARK, 1);
    gDPSetRenderMode(at++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    mark(0);
    end();
    CHECK(frame.model_count == 1 && frame.cast_count == 0);
}

TEST(a_model_with_cut_outs_casts_with_its_picture) {
    begin();
    sun();
    cmd(&at, RS64_CAST_MARK, 1);
    gDPSetRenderMode(at++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gDPSetAlphaCompare(at++, G_AC_THRESHOLD);
    picture(&at, 6);
    mark(0);
    end();
    CHECK(frame.cast_count == 1 && frame.casts[0].texture_count == 1);
}

TEST(a_mark_is_not_a_widescreen_word) {
    u32 before = rs64_gfx_wide_words();

    begin();
    mark(0);
    end();
    CHECK(rs64_gfx_wide_words() == before);
    CHECK((RS64_MODEL_MARK & ~(RS64_SUN_WORDS - 1u)) != RS64_SUN_MARK);
}

static u32 building;

static void whole(u32 number, float away) {
    float place[4][4] = {{0.5f, 0, 0, 0}, {0, 0.5f, 0, 0}, {0, 0, 0.5f, 0}, {0, 0, 0, 1}};

    place[3][2] = -away * 128.0f;
    begin();
    matrix(&at, 3, place, G_MTX_LOAD);
    cmd(&at, RS64_WHOLE_MARK, number);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 6);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.errors == 0 && frame.unknown == 0);
}

TEST(a_whole_model_is_detailed_at_every_distance) {
    static const float away[3] = {1.0f, 81.0f, 400.0f};
    int i;

    for (i = 0; i < 3; i++) {
        whole(building, away[i]);
        checkf(frame.model_count == 2 && frame.draw_count == 2 && frame.vertex_count == 0,
               "%.0f away: %u models, %u draws, %u vertices", away[i], frame.model_count, frame.draw_count, frame.vertex_count);
        CHECK(frame.model_count > 0 && frame.models[0].model == building && frame.models[0].first_index == 0);
    }
}

TEST(a_whole_model_brings_its_own_pictures) {
    whole(building, 10.0f);
    if (frame.model_count == 2) {
        CHECK(frame.models[0].picture == 1 && frame.models[1].picture == 2);
        CHECK(frame.draws[0].model == 1 && frame.draws[1].model == 2);
        CHECK(frame.draws[0].texture_count == 1 && frame.draws[0].texture[0] == -1);
        CHECK((frame.draws[0].geometry_mode & G_CULL_BACK) == 0);
    }
}

TEST(a_whole_model_can_only_hide) {
    whole(building | RS64_WHOLE_HIDE, 10.0f);
    CHECK(frame.model_count == 0 && frame.draw_count == 0 && frame.vertex_count == 0);
}

TEST(a_whole_model_that_is_gone_leaves_the_faces) {
    u32 gone = rs64_model_add(&shape);

    rs64_model_remove(gone);
    rs64_model_finish(gone);
    whole(gone, 10.0f);
    CHECK(frame.model_count == 0 && frame.vertex_count == 6);
}

TEST(a_whole_model_covers_the_lists_it_wraps_and_no_more) {
    Gfx *own;

    begin();
    own = (Gfx *)arena(20);
    cmd(&at, RS64_WHOLE_MARK, building);
    cmd(&at, 0x06000000, addr32(own));
    cmd(&at, RS64_WHOLE_MARK, 0);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&own, 0, 0);
    cmd(&own, RS64_MODEL_LIGHT_MARK, 2);
    cmd(&own, RS64_MODEL_MARK, rs64_model_mark(model, 0));
    triangle_list(&own, 12, &shape, 0, 6);
    cmd(&own, RS64_MODEL_MARK, rs64_model_mark(model, 1));
    triangle_list(&own, 14, &shape, 0, 6);
    gSPEndDisplayList(own++);
    end();
    CHECK(frame.errors == 0);
    checkf(frame.model_count == 2 && frame.vertex_count == 3, "%u models, %u vertices", frame.model_count, frame.vertex_count);
    if (frame.model_count == 2) {
        CHECK(frame.models[0].model == building && frame.models[1].model == building);
    }
}

TEST(a_whole_model_is_lit_from_the_level) {
    static const float turned[4][4] = {{0, 0, -0.5f, 0}, {0, 0.5f, 0, 0}, {0.5f, 0, 0, 0}, {0, 0, -100, 1}};
    static const float light[3] = {0.6f, -0.8f, 0.0f};
    const Rs64ModelLighting *l;
    u32 word;
    int i;

    begin();
    for (i = 0; i < 3; i++) {
        memcpy(&word, &light[i], 4);
        cmd(&at, RS64_LIGHT_MARK + 9 + (u32)i, word);
    }
    matrix(&at, 3, turned, G_MTX_LOAD);
    cmd(&at, RS64_WHOLE_MARK, building);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.model_count == 2);
    if (frame.model_count != 2) {
        return;
    }
    l = &frame.models[1].lighting;
    CHECK(l->lit == 2 && l->light[0].point == 0.0f);
    checkf(near(l->light[0].place[0], 0, 0.001) && near(l->light[0].place[1], -0.8, 0.001) && near(l->light[0].place[2], 0.6, 0.001),
           "light from %f %f %f", l->light[0].place[0], l->light[0].place[1], l->light[0].place[2]);
    CHECK(near(l->ambient[1], 0.54 * 0.4, 0.001) && near(l->ambient[2], 0.50 * 0.2, 0.001));
    CHECK(near(l->light[0].colour[1], 0.58 * 0.4, 0.001) && near(l->light[0].colour[0], 0.66, 0.001));
}

TEST(a_stretched_wreck_is_cropped_to_its_size) {
    float place[4][4] = {{0.5f, 0, 0, 0}, {0, 0.05f, 0, 0}, {0, 0, 0.5f, 0}, {0, 0, -1280.0f, 1}};
    u32 i;

    rs64_rubble_pictures(1, 1);
    begin();
    matrix(&at, 3, place, G_MTX_LOAD);
    cmd(&at, RS64_WHOLE_MARK, building | 3u << RS64_RUBBLE_SHIFT);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 6);
    cmd(&at, RS64_WHOLE_MARK, 0);
    mark(0);
    triangle_list(&at, 12, &shape, 0, 3);
    end();
    CHECK(frame.errors == 0 && frame.unknown == 0);
    checkf(frame.model_count == 3, "%u models", (unsigned)frame.model_count);
    for (i = 0; i < 2 && frame.model_count == 3; i++) {
        const float *m = frame.models[i].modelview;
        check(strcmp(rs64_rubble_name(frame.models[i].model), "bld_c_dst") == 0, "the cropped one");
        checkf(fabsf(m[0] / m[5] - 1.0f) < 0.06f && fabsf(m[10] / m[5] - 1.0f) < 0.06f, "scaled %f %f %f", m[0], m[5], m[10]);
    }
    checkf(frame.models[2].modelview[5] < 0.051f && frame.models[2].modelview[0] > 0.49f, "the next one keeps its own place");
}

TEST(a_bunker_is_chosen_by_its_finished_size) {
    const float size[3] = {2000, 1000, 1000};
    const Rs64BunkerShape shapes[2] = {{{2000, 1000, 1000}, building}, {{4000, 1000, 1000}, building}};
    float place[4][4] = {{0.5f, 0, 0, 0}, {0, 0.25f, 0, 0}, {0, 0, 0.25f, 0}, {0, 0, -1280.0f, 1}};

    rs64_bunker_shapes(shapes, 2);
    begin();
    matrix(&at, 3, place, G_MTX_LOAD);
    cmd(&at, RS64_WHOLE_MARK, building | rs64_bunker_kind(size) << RS64_RUBBLE_SHIFT);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 6);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.errors == 0 && frame.unknown == 0 && frame.model_count == 2);
    checkf(fabsf(frame.models[0].modelview[0] - 0.25f) < 0.001f && fabsf(frame.models[0].modelview[5] - 0.25f) < 0.001f, "%f across, %f up",
           frame.models[0].modelview[0], frame.models[0].modelview[5]);
}

TEST(a_wreck_of_the_usual_shape_keeps_its_model) {
    whole(building | 3u << RS64_RUBBLE_SHIFT, 10.0f);
    check(frame.model_count == 2 && frame.models[0].model == building, "its own model");
}

TEST(a_late_group_waits_for_the_see_through_turn) {
    Rs64ModelGroup parts[2];
    Rs64ModelShape lamp = shape;
    u32 number;
    u32 turn;

    memcpy(parts, shape.groups, sizeof(parts));
    parts[0].level = parts[1].level = 0;
    parts[1].glows = parts[1].soft = parts[1].late = 1;
    lamp.groups = parts;
    lamp.group_count = 2;
    number = rs64_model_add(&lamp);
    begin();
    for (turn = 0; turn < 2; turn++) {
        cmd(&at, RS64_WHOLE_MARK, number | (turn != 0 ? RS64_WHOLE_HIDE : 0));
        triangle_list(&at, 10, &shape, 0, 3);
        cmd(&at, RS64_WHOLE_MARK, 0);
        if (turn == 0) {
            cmd(&at, RS64_WHOLE_MARK, building);
            triangle_list(&at, 10, &shape, 0, 3);
            cmd(&at, RS64_WHOLE_MARK, 0);
        }
    }
    end();
    checkf(frame.model_count == 4, "%u models", frame.model_count);
    CHECK(frame.models[0].model == number && frame.models[1].model == building && frame.models[2].model == building);
    CHECK(frame.models[3].model == number && (frame.draws[3].othermode_l & ZMODE_XLU) == ZMODE_XLU);
    rs64_model_remove(number);
}

TEST(a_painted_bunker_follows_its_level) {
    Rs64ModelGroup parts[2];
    Rs64ModelShape painted = shape;
    const float size[3] = {2000, 1000, 1000};
    Rs64BunkerShape made = {{2000, 1000, 1000}, 0};
    float light[2] = {0.0f, 0.0f};
    int i;

    memcpy(parts, shape.groups, sizeof(parts));
    parts[0].level = parts[1].level = 0;
    parts[0].painted = parts[1].painted = 1;
    painted.groups = parts;
    painted.group_count = 2;
    made.model = rs64_model_add(&painted);
    rs64_bunker_shapes(&made, 1);
    for (i = 0; i < 2; i++) {
        begin();
        sun();
        cmd(&at, RS64_WHOLE_MARK, made.model | rs64_bunker_kind(size) << RS64_RUBBLE_SHIFT);
        cmd(&at, RS64_WHOLE_TINT_MARK, i == 0 ? 0xFF808080 : 0xFF404040);
        triangle_list(&at, 10, &shape, 0, 3);
        cmd(&at, RS64_WHOLE_MARK, 0);
        end();
        CHECK(frame.model_count == 2);
        light[i] = frame.models[0].lighting.ambient[0];
    }
    checkf(near(light[0], 0.64, 0.001) && near(light[1], 0.32, 0.001), "%f in full light, %f in half", light[0], light[1]);
    rs64_model_remove(made.model);
}

TEST(a_glowing_model_brings_its_own_light) {
    Rs64ModelGroup parts[2];
    Rs64ModelShape night = shape;
    u32 number;

    memcpy(parts, shape.groups, sizeof(parts));
    parts[0].level = parts[1].level = 0;
    parts[0].glows = 1;
    night.groups = parts;
    night.group_count = 2;
    number = rs64_model_add(&night);
    begin();
    sun();
    cmd(&at, RS64_CAST_MARK, 1);
    cmd(&at, RS64_WHOLE_MARK, number);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    checkf(frame.model_count == 2 && frame.cast_count == 2, "%u models, %u casts", frame.model_count, frame.cast_count);
    if (frame.model_count == 2) {
        CHECK(frame.models[0].lighting.lit == 0 && frame.models[1].lighting.lit == 2);
        CHECK(frame.draws[0].sunlit == 0 && frame.draws[1].sunlit != 0);
    }
    rs64_model_remove(number);
}

TEST(a_soft_model_lets_the_scene_show_through) {
    Rs64ModelGroup part = shape.groups[0];
    Rs64ModelShape haze = shape;
    u32 number;

    part.level = 0;
    part.glows = part.soft = 1;
    haze.groups = &part;
    haze.group_count = 1;
    number = rs64_model_add(&haze);
    begin();
    sun();
    cmd(&at, RS64_CAST_MARK, 1);
    cmd(&at, RS64_WHOLE_MARK, number);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    checkf(frame.model_count == 1 && frame.cast_count == 0, "%u models, %u casts", frame.model_count, frame.cast_count);
    if (frame.model_count == 1) {
        u32 mode = frame.draws[0].othermode_l;

        CHECK((mode & Z_CMP) != 0 && (mode & Z_UPD) == 0 && (mode & FORCE_BL) != 0);
        CHECK((mode >> 16) == ((GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA) | GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA)) >> 16));
        CHECK((frame.draws[0].geometry_mode & G_CULL_BACK) != 0 && !frame.models[0].fogged);
    }
    rs64_model_remove(number);
}

TEST(a_painted_model_takes_white_light_and_no_tint) {
    Rs64ModelGroup parts[2];
    Rs64ModelShape painted = shape;
    u32 number;

    memcpy(parts, shape.groups, sizeof(parts));
    parts[0].level = parts[1].level = 0;
    parts[0].painted = 1;
    painted.groups = parts;
    painted.group_count = 2;
    number = rs64_model_add(&painted);
    begin();
    cmd(&at, RS64_WHOLE_MARK, number);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.model_count == 2);
    if (frame.model_count == 2) {
        const Rs64ModelLighting *white = &frame.models[0].lighting;
        const Rs64ModelLighting *tinted = &frame.models[1].lighting;
        CHECK(white->lit == 2 && white->ambient[0] == white->ambient[2] && white->ambient[0] > 0.5f);
        CHECK(white->light[0].colour[0] == white->light[0].colour[2] && white->light[0].colour[0] > 0.5f);
        CHECK(near(tinted->ambient[2], 0.50 * 0.2, 0.001) && near(tinted->light[0].colour[1], 0.58 * 0.4, 0.001));
    }
    rs64_model_remove(number);
}

TEST(a_ship_takes_white_light_scaled_by_the_level) {
    Rs64ModelGroup part = shape.groups[0];
    Rs64ModelShape ship = shape;
    u32 number;

    part.level = 0;
    part.tinted = 1;
    ship.groups = &part;
    ship.group_count = 1;
    number = rs64_model_add(&ship);
    begin();
    cmd(&at, RS64_WHOLE_MARK, number);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFF3366FF);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.model_count == 1);
    if (frame.model_count == 1) {
        const Rs64ModelLighting *l = &frame.models[0].lighting;
        CHECK(l->lit == 2 && l->ambient[0] > 0.5f);
        CHECK(near(l->ambient[1], l->ambient[0] * 0.4, 0.001) && near(l->ambient[2], l->ambient[0] * 0.2, 0.001));
        CHECK(near(l->light[0].colour[2], l->light[0].colour[0] * 0.2, 0.001));
    }
    rs64_model_remove(number);
}

TEST(a_ship_takes_the_colours_of_the_level) {
    static const float light[RS64_LIGHT_WORDS] = {4, 4, 4, 52, 80, 114, 0.5f, 0.5f, 0.5f, 0, -1, 0};
    Rs64LevelLight level;
    float ambient[3];
    float sun[3];
    float most[3];
    static const u32 tints[2] = {0xFFFFFFFF, 0xFF336680};
    Rs64ModelGroup part = shape.groups[0];
    Rs64ModelShape ship = shape;
    u32 number;
    int i;
    int k;

    part.level = 0;
    part.tinted = 1;
    ship.groups = &part;
    ship.group_count = 1;
    number = rs64_model_add(&ship);
    begin();
    for (i = 0; i < RS64_LIGHT_WORDS; i++) {
        u32 word;

        memcpy(&word, &light[i], 4);
        cmd(&at, RS64_LIGHT_MARK + (u32)i, word);
    }
    for (k = 0; k < 2; k++) {
        cmd(&at, RS64_WHOLE_MARK, number);
        cmd(&at, RS64_WHOLE_TINT_MARK, tints[k]);
        triangle_list(&at, 10, &shape, 0, 3);
        cmd(&at, RS64_WHOLE_MARK, 0);
    }
    end();
    CHECK(frame.model_count == 2);
    memcpy(&level, light, sizeof(level));
    rs64_light_on(RS64_LIT_SHIP, &level, ambient, sun, most);
    if (frame.model_count == 2) {
        const Rs64ModelLighting *plain = &frame.models[0].lighting;
        const Rs64ModelLighting *dark = &frame.models[1].lighting;
        CHECK(near(plain->ambient[0], ambient[0] * 0.85, 0.001) && near(plain->ambient[2], ambient[2] * 0.85, 0.001));
        CHECK(near(plain->light[0].colour[1], sun[1] * 0.85, 0.001));
        checkf(near(dark->ambient[0], ambient[0] * 128 / 255, 0.001), "a ship the level has dimmed already is not dimmed twice: %f",
               dark->ambient[0]);
    }
    rs64_model_remove(number);
}

TEST(the_shaded_side_of_a_ship_stays_brighter_than_that_of_a_building) {
    const Rs64ModelLighting *building_light;
    const Rs64ModelLighting *ship_light;
    Rs64ModelGroup parts[2] = {shape.groups[0], shape.groups[0]};
    Rs64ModelShape both = shape;
    u32 number;

    parts[0].level = parts[1].level = 0;
    parts[0].painted = 1;
    parts[1].tinted = 1;
    both.groups = parts;
    both.group_count = 2;
    number = rs64_model_add(&both);
    begin();
    cmd(&at, RS64_WHOLE_MARK, number);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFFFFFFFF);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.model_count == 2);
    if (frame.model_count == 2) {
        building_light = &frame.models[0].lighting;
        ship_light = &frame.models[1].lighting;
        CHECK(near(building_light->ambient[0], 0.64, 0.001) && near(building_light->light[0].colour[0], 0.74, 0.001));
        CHECK(ship_light->ambient[0] >= 0.72f && ship_light->ambient[0] < 0.85f);
        CHECK(ship_light->ambient[0] + ship_light->light[0].colour[0] > 1.1f);
    }
    rs64_model_remove(number);
}

TEST(a_whole_model_is_solid_over_a_see_through_card) {
    begin();
    gDPSetRenderMode(at++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gDPSetAlphaCompare(at++, G_AC_THRESHOLD);
    cmd(&at, RS64_WHOLE_MARK, building);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.draw_count == 2);
    if (frame.draw_count == 2) {
        u32 l = frame.draws[0].othermode_l;
        CHECK((l & Z_UPD) && (l & Z_CMP) && !(l & FORCE_BL) && (l & 3) == G_AC_NONE && (l & ZMODE_DEC) == ZMODE_OPA);
    }
}

TEST(a_whole_model_can_take_another_pose) {
    begin();
    cmd(&at, RS64_WHOLE_MARK, building);
    cmd(&at, RS64_WHOLE_TINT_MARK, 0xFFFFFFFF);
    cmd(&at, RS64_WHOLE_POSE_MARK, 2);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, building);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    end();
    CHECK(frame.errors == 0 && frame.unknown == 0 && frame.model_count == 3);
    CHECK(frame.models[0].first_index == 9 && frame.models[1].first_index == 0);
    CHECK((frame.draws[0].geometry_mode & G_CULL_BACK) && !(frame.draws[1].geometry_mode & G_CULL_BACK));
}

TEST(a_whole_model_casts_a_shadow) {
    begin();
    sun();
    cmd(&at, RS64_CAST_MARK, 1);
    cmd(&at, RS64_WHOLE_MARK, building);
    triangle_list(&at, 10, &shape, 0, 3);
    cmd(&at, RS64_WHOLE_MARK, 0);
    cmd(&at, RS64_CAST_MARK, 0);
    end();
    CHECK(frame.cast_count == 2 && frame.cast_vertex_count == 0);
    if (frame.cast_count == 2) {
        CHECK(frame.casts[0].model == 1 && frame.casts[1].model == 2 && frame.casts[0].texture_count == 0);
    }
}

static int dome_mesh;

static void dome(float away, float up, int hide) {
    static const short way[3] = {256, 0, 0};
    u32 words[2];

    rs64_domes_set(1);
    rs64_domes_latch();
    rs64_dome_show(&dome_mesh, 2.0f, up);
    rs64_dome_hit(way, 0.5f, 0);
    CHECK(rs64_dome_words(&dome_mesh, hide, words));
    whole(words[0], away);
}

TEST(a_dome_takes_the_place_of_its_faces) {
    const Rs64GfxDraw *d = &frame.draws[0];

    dome(4.0f, 1.0f, 0);
    d = &frame.draws[0];
    CHECK(frame.draw_count == 1 && frame.dome_count == 1 && frame.model_count == 0 && frame.vertex_count > 1000);
    CHECK(d->dome == 1 && d->vertex_count == frame.vertex_count && d->texture_count == 0 && !d->sunlit);
    CHECK((d->othermode_l & FORCE_BL) && (d->othermode_l & Z_CMP) && !(d->othermode_l & Z_UPD));
    CHECK(frame.domes[0].dome.clock == 2.0f && frame.domes[0].dome.hits == 1);
    checkf(fabsf(frame.domes[0].eye[2] - 4.0f) < 0.02f && fabsf(frame.domes[0].eye[1]) < 0.02f, "the eye is at %f %f %f",
           frame.domes[0].eye[0], frame.domes[0].eye[1], frame.domes[0].eye[2]);
}

TEST(a_dome_draws_its_far_side_first) {
    int order[256] = {0};
    int last = 0;
    u32 i;

    order[RS64_DOME_BACK] = 1;
    order[RS64_DOME_FRONT] = 2;
    dome(4.0f, 1.0f, 0);
    for (i = 0; i < frame.vertex_count; i++) {
        CHECK(order[frame.vertices[i].r] >= last);
        last = order[frame.vertices[i].r];
    }
    CHECK(frame.vertices[0].r == RS64_DOME_HALO && last == 2);
}

TEST(a_dome_seen_from_inside_has_only_a_far_side) {
    u32 i;

    dome(0.2f, 1.0f, 0);
    CHECK(frame.vertex_count > 0);
    for (i = 0; i < frame.vertex_count; i++) {
        CHECK(frame.vertices[i].r == RS64_DOME_BACK);
    }
}

TEST(a_dome_that_is_hidden_or_down_draws_nothing) {
    dome(4.0f, 1.0f, 1);
    CHECK(frame.draw_count == 0 && frame.vertex_count == 0);
    dome(4.0f, 0.0f, 0);
    CHECK(frame.draw_count == 0 && frame.vertex_count == 0);
}

TEST(a_reset_frame_has_no_models) {
    rs64_gfx_frame_reset(&frame);
    CHECK(frame.model_count == 0);
}

int main(void) {
    static const u16 many[12] = {0, 1, 2, 0, 2, 1, 0, 1, 2, 0, 2, 1};
    static const Rs64ModelGroup levels[4] = {{0, 3, 0, 1}, {3, 3, 0, 2}, {6, 3, 1, 1}, {9, 3, 2, 1, .closed = 1}};
    static const Rs64ModelShape detailed = {corners, 3, many, 12, levels, 4};

    rs64_models_set(1);
    model = rs64_model_add(&shape);
    building = rs64_model_add(&detailed);
    return rs64_test_run();
}
