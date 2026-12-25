#include <string.h>

#include <PR/ultratypes.h>

#include "../src/gfx/static_model.h"

#include "rs64_test.h"

static Rs64ModelVertex corners[4];
static u16 indices[6] = {0, 1, 2, 0, 2, 3};
static Rs64ModelGroup groups[2] = {{0, 3}, {3, 3}};

static Rs64ModelShape square(void) {
    Rs64ModelShape s = {corners, 4, indices, 6, groups, 2};
    return s;
}

TEST(a_model_keeps_its_own_copy) {
    Rs64ModelShape s = square();
    const Rs64ModelShape *kept;
    u32 model;

    corners[2].x = 7.0f;
    model = rs64_model_add(&s);
    CHECK(model != 0);
    corners[2].x = 0.0f;
    indices[4] = 1;
    groups[1].index_count = 0;
    kept = rs64_model_lock(model);
    CHECK(kept != NULL);
    if (kept != NULL) {
        CHECK(kept->vertex_count == 4 && kept->index_count == 6 && kept->group_count == 2);
        CHECK(kept->vertices[2].x == 7.0f && kept->indices[4] == 2 && kept->groups[1].index_count == 3);
        rs64_model_unlock();
    }
    indices[4] = 2;
    groups[1].index_count = 3;
    rs64_model_remove(model);
    CHECK(rs64_model_removed(model));
    kept = rs64_model_lock(model);
    CHECK(kept != NULL);
    if (kept != NULL) {
        rs64_model_unlock();
    }
    rs64_model_finish(model);
    CHECK(rs64_model_lock(model) == NULL);
}

TEST(pictures_are_numbered_from_one) {
    static const u8 blocks[8] = {1, 2, 3};
    Rs64ModelPicture p = {4, 4, 1, blocks, sizeof(blocks)};
    u32 first = rs64_model_picture_add(&p);
    u32 second = rs64_model_picture_add(&p);

    CHECK(first == 1 && second == 2);
    CHECK(rs64_model_picture(0) == NULL && rs64_model_picture(3) == NULL && rs64_model_picture(1000) == NULL);
    CHECK(rs64_model_picture(2) != NULL && rs64_model_picture(2)->data == blocks && rs64_model_picture(2)->width == 4);
}

TEST(a_mark_is_given_only_when_the_path_is_on) {
    Rs64ModelShape s = square();
    u32 model = rs64_model_add(&s);
    Rs64ModelGroup g;
    u32 found = 0;
    u32 mark;

    CHECK(rs64_model_mark(model, 1) == 0);
    rs64_models_set(1);
    mark = rs64_model_mark(model, 1);
    CHECK(mark != 0);
    CHECK(rs64_model_mark(model, 2) == 0);
    CHECK(rs64_model_mark(0, 0) == 0);
    CHECK(rs64_model_find(mark, &found, &g) && found == model && g.first_index == 3 && g.index_count == 3);
    CHECK(!rs64_model_find(0, &found, &g));
    rs64_model_remove(model);
    CHECK(rs64_model_mark(model, 1) == 0);
    CHECK(!rs64_model_find(mark, &found, &g));
    rs64_models_set(0);
}

TEST(a_removed_models_number_is_not_given_again) {
    Rs64ModelShape s = square();
    u32 first = rs64_model_add(&s);
    u32 second;

    rs64_models_set(1);
    rs64_model_remove(first);
    second = rs64_model_add(&s);
    CHECK(second != 0 && second != first);
    rs64_model_remove(first);
    CHECK(rs64_model_mark(second, 0) != 0);
    rs64_model_remove(second);
    rs64_models_set(0);
}

TEST(bad_shapes_are_refused) {
    static const Rs64ModelGroup outside[1] = {{3, 6}};
    static const Rs64ModelGroup far_outside[1] = {{0xFFFFFFFDu, 6}};
    static const Rs64ModelGroup uneven[1] = {{0, 4}};
    static const u16 wild[3] = {0, 1, 4};
    Rs64ModelShape s = square();

    s.vertex_count = 0;
    CHECK(rs64_model_add(&s) == 0);
    s = square();
    s.vertex_count = 65537;
    CHECK(rs64_model_add(&s) == 0);
    s = square();
    s.group_count = 0;
    CHECK(rs64_model_add(&s) == 0);
    s.group_count = RS64_MODEL_GROUPS + 1;
    CHECK(rs64_model_add(&s) == 0);
    s.group_count = 1;
    s.groups = outside;
    CHECK(rs64_model_add(&s) == 0);
    s.groups = far_outside;
    CHECK(rs64_model_add(&s) == 0);
    s.groups = uneven;
    CHECK(rs64_model_add(&s) == 0);
    s = square();
    s.indices = wild;
    s.index_count = 3;
    s.group_count = 1;
    CHECK(rs64_model_add(&s) == 0);
}

TEST(a_full_table_refuses_and_recovers) {
    static u32 all[RS64_MODELS];
    Rs64ModelShape s = square();
    int i;

    for (i = 0; i < RS64_MODELS; i++) {
        all[i] = rs64_model_add(&s);
        if (all[i] == 0) {
            checkf(0, "model %d has no room", i);
            return;
        }
    }
    CHECK(rs64_model_add(&s) == 0);
    rs64_model_finish(all[5]);
    CHECK(rs64_model_add(&s) == 0);
    rs64_model_remove(all[5]);
    all[5] = rs64_model_add(&s);
    CHECK(all[5] != 0);
    for (i = 0; i < RS64_MODELS; i++) {
        rs64_model_remove(all[i]);
        rs64_model_finish(all[i]);
    }
}

TEST(a_removed_model_keeps_its_shape_while_there_is_room) {
    Rs64ModelShape s = square();
    u32 first = rs64_model_add(&s);
    u32 second;
    const Rs64ModelShape *kept;

    rs64_model_remove(first);
    second = rs64_model_add(&s);
    kept = rs64_model_lock(first);
    CHECK(kept != NULL);
    if (kept != NULL) {
        rs64_model_unlock();
    }
    CHECK(!rs64_model_removed(second));
    rs64_model_remove(second);
    rs64_model_finish(first);
    rs64_model_finish(second);
}
