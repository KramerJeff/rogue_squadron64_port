#include <stdlib.h>

#include <PR/ultratypes.h>

#include "../src/debug/static_models.h"
#include "../src/gfx/static_model.h"
#include "../src/mesh_cover.h"

#include "rs64_test.h"

static Rs64CoverSource source;

void rs64_mesh_cover_source(Rs64CoverSource to) {
    source = to;
}

void rs64_mesh_cover_counts(Rs64CoverCounts *out) {
    *out = (Rs64CoverCounts){0};
}

static int on_with(const char *value) {
    static const Rs64ModelVertex corners[3];
    static const u16 indices[3] = {0, 1, 2};
    static const Rs64ModelGroup whole[1] = {{0, 3}};
    Rs64ModelShape shape = {corners, 3, indices, 3, whole, 1};
    u32 model = rs64_model_add(&shape);
    int on;

    if (value != NULL) {
        setenv("RS64_STATIC_MODELS", value, 1);
    } else {
        unsetenv("RS64_STATIC_MODELS");
    }
    source = NULL;
    rs64_models_set(0);
    rs64_static_models_install();
    on = rs64_model_mark(model, 0) != 0;
    CHECK(on == (source == rs64_static_model_build));
    rs64_model_remove(model);
    return on;
}

TEST(the_switch_is_off_unless_it_is_1) {
    CHECK(!on_with(NULL));
    CHECK(!on_with("0"));
    CHECK(!on_with(""));
    CHECK(on_with("1"));
}
