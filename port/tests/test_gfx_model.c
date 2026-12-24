#include <stdint.h>

#include "model_list.h"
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

TEST(a_reset_frame_has_no_models) {
    rs64_gfx_frame_reset(&frame);
    CHECK(frame.model_count == 0);
}

int main(void) {
    rs64_models_set(1);
    model = rs64_model_add(&shape);
    return rs64_test_run();
}
