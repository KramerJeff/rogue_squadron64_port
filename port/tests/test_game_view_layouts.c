#include "main/math_vec_trig.c"
#include "main/model_projection_helpers.c"

#include <stddef.h>
#include <stdio.h>

#include "main/scene_slot_types.h"

#include "rs64_test.h"

TEST(bounds_test_reads_the_view_matrix_by_name) {
    struct SceneViewCamera cam;
    Mat4x3 model;
    f32 aheadMin[3] = {-1.0f, -1.0f, 9.0f};
    f32 aheadMax[3] = {1.0f, 1.0f, 11.0f};
    f32 asideMin[3] = {100.0f, -1.0f, 9.0f};
    f32 asideMax[3] = {102.0f, 1.0f, 11.0f};
    int i;

    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(model, 0, sizeof(model));
    cam.width = 0x200;
    cam.height = 0x154;
    cam.centerX = 0x100;
    cam.centerY = 0xAA;
    cam.fov = 45.0f;
    cam.nearPlane = 0.1171875f;
    cam.farPlane = 93.75f;
    for (i = 0; i < 3; i++) {
        model[i][i] = 1.0f;
        ((f32 (*)[3])&cam.mtx)[i][i] = 1.0f;
    }
    check(projectModelBoundsToScreen((BoundsView *)&cam, model, aheadMin, aheadMax, 0, 0) == 1,
          "bounds test: a box ahead is seen");
    check(projectModelBoundsToScreen((BoundsView *)&cam, model, asideMin, asideMax, 0, 0) == 0,
          "bounds test: a box far to the side is culled");
    ((f32 (*)[3])&cam.mtx)[3][0] = -101.0f;
    check(projectModelBoundsToScreen((BoundsView *)&cam, model, asideMin, asideMax, 0, 0) == 1,
          "bounds test: the view matrix moves the box into sight");
}

TEST(cull_views_line_up_with_the_scene_camera) {
    check(offsetof(ViewCullCamera, width) == offsetof(struct SceneViewCamera, width), "cull view width");
    check(offsetof(ViewCullCamera, fov) == offsetof(struct SceneViewCamera, fov), "cull view fov");
    check(offsetof(ViewCullCamera, nearPlane) == offsetof(struct SceneViewCamera, nearPlane), "cull view near");
    check(offsetof(ViewCullCamera, viewMtx) == offsetof(struct SceneViewCamera, mtx), "cull view matrix");
    check(offsetof(BoundsView, nearZ) == offsetof(struct SceneViewCamera, nearPlane), "bounds view near");
}
