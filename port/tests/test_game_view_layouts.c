#include "main/math_vec_trig.c"
#include "main/model_projection_helpers.c"

#include <stddef.h>
#include <stdio.h>

#include "main/scene_slot_types.h"

#include "levels.h"

#include "../src/draw_distance.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
s32 gCutsceneFrame;
u8 gCinematicActive;
struct SceneViewSlot gSceneViewSlots[1];
u32 gScreenWidth;
s32 gDisplayFullHeight;
f32 gViewAspectScale;
enum Level gCurrentLevel;
u32 gMissionFlags;
#define LOW_CAMERA_REACH 29.1f

static int draw_step;

int rs64_settings_get(Rs64Setting s) {
    return s == RS64_SET_DRAW_DISTANCE ? draw_step : 0;
}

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

static void scene_view(struct SceneViewCamera *cam) {
    int i;

    __builtin_memset(cam, 0, sizeof(*cam));
    cam->width = 0x200;
    cam->height = 0x154;
    cam->fov = 45.0f;
    cam->nearPlane = 0.1171875f;
    cam->farPlane = 93.75f;
    for (i = 0; i < 3; i++) {
        ((f32 (*)[3])&cam->mtx)[i][i] = 1.0f;
    }
    gScreenWidth = 0x200;
    gDisplayFullHeight = 0x180;
    gViewAspectScale = 5.0f / 3.0f;
}

static u8 seen_at(void *cam, f32 x, f32 y, f32 radius) {
    f32 pos[3] = {x, y, 10.0f};

    return isSphereInViewFrustum(cam, NULL, pos, radius, NULL);
}

static u8 seen_on_n64(void *cam, f32 x, f32 y, f32 radius) {
    f32 pos[3] = {x, y, 10.0f};

    return isSphereInViewFrustumN64(cam, NULL, pos, radius, NULL);
}

static void view_shape(float aspect) {
    gMenuOverlayActive = 1;
    gMenuOverlayScreen = 0;
    rs64_widescreen_set_current(aspect);
}

TEST(drawing_culls_to_the_display) {
    struct SceneViewCamera cam;
    f32 old_edge = 10.0f * 0.41421356f * 1.8823529f;
    f32 new_edge = 10.0f * 0.41421356f * 20.0f / 9.0f;
    f32 between = (old_edge + new_edge) / 2.0f;
    int side;

    scene_view(&cam);
    for (side = -1; side <= 1; side += 2) {
        view_shape(4.0f / 3.0f);
        check(seen_at(&cam, side * (old_edge - 0.1f), 0.0f, 0.0f) == 1, "off: a point inside the picture is seen");
        check(seen_at(&cam, side * between, 0.0f, 0.0f) == 0, "off: a point beside the picture is culled");
        check(seen_at(&cam, side * between, 0.0f, 0.1f) == 0, "off: a sphere beside the picture is culled");
        view_shape(16.0f / 9.0f);
        check(seen_at(&cam, side * between, 0.0f, 0.1f) == 0, "16:9: the zoom fills the display, nothing widens");
        view_shape(20.0f / 9.0f);
        check(seen_at(&cam, side * between, 0.0f, 0.0f) == 1, "fill: a point at the side is seen");
        check(seen_at(&cam, side * between, 0.0f, 0.1f) == 1, "fill: a sphere at the side is seen");
        check(seen_at(&cam, side * (new_edge + 0.5f), 0.0f, 0.1f) == 0, "fill: a sphere off the display is culled");
        check(seen_at(&cam, 0.0f, side * 5.0f, 0.1f) == 0, "fill: the height does not widen");
        check(seen_on_n64(&cam, side * between, 0.0f, 0.1f) == 0, "fill: game behaviour keeps the N64 cone");
    }
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(the_bounds_test_reaches_the_display_edge) {
    struct SceneViewCamera cam;
    Mat4x3 model;
    f32 min[3] = {8.6f, -0.1f, 10.0f};
    f32 max[3] = {8.8f, 0.1f, 10.1f};
    int i;

    scene_view(&cam);
    __builtin_memset(model, 0, sizeof(model));
    for (i = 0; i < 3; i++) {
        model[i][i] = 1.0f;
    }
    view_shape(4.0f / 3.0f);
    check(projectModelBoundsToScreen((BoundsView *)&cam, model, min, max, 1, 0) == 0, "off: a box at the side is culled");
    view_shape(20.0f / 9.0f);
    check(projectModelBoundsToScreen((BoundsView *)&cam, model, min, max, 1, 0) == 1, "fill: a box at the side is seen");
    min[0] += 2.0f;
    max[0] += 2.0f;
    check(projectModelBoundsToScreen((BoundsView *)&cam, model, min, max, 1, 0) == 0, "fill: a box off the display is culled");
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(a_full_height_mission_cutscene_keeps_the_n64_cone_for_the_game) {
    struct SceneViewCamera *cam = &gSceneViewSlots[0].cam;
    struct SceneViewCamera n64;
    f32 y;
    f32 x;

    scene_view(&n64);
    n64.width = gScreenWidth = 320;
    n64.height = 170;
    n64.fov = RS64_CUTSCENE_FOV;
    gDisplayFullHeight = 240;
    gViewAspectScale = 4.0f / 3.0f;
    *cam = n64;
    cam->height = 224;
    cam->fov = RS64_CUTSCENE_FULL_FOV;
    rs64_widescreen_set_current(20.0f / 9.0f);
    for (y = -8.0f; y <= 8.0f; y += 0.37f) {
        for (x = -14.0f; x <= 14.0f; x += 0.53f) {
            checkf(seen_on_n64(cam, x, y, 0.0f) == seen_on_n64(&n64, x, y, 0.0f), "point %f %f", x, y);
            checkf(seen_on_n64(cam, x, y, 0.3f) == seen_on_n64(&n64, x, y, 0.3f), "sphere %f %f", x, y);
        }
    }
    check(cam->height == 224 && cam->fov == RS64_CUTSCENE_FULL_FOV, "the camera itself is not changed");
    check(seen_at(cam, 0.0f, 5.5f, 0.0f) == 1, "drawing sees above the old bar");
    check(seen_on_n64(cam, 0.0f, 5.5f, 0.0f) == 0, "the game does not");
    rs64_widescreen_set_current(4.0f / 3.0f);
}

u8 isSphereVisibleInSceneView(void *pos, f32 radius);

TEST(a_longer_far_plane_is_for_drawing_only) {
    struct SceneViewCamera cam;
    struct SceneViewCamera n64;
    f32 pos[3] = {0.0f, 0.0f, 0.0f};
    f32 depth;
    int drawn = 0;

    scene_view(&cam);
    gCinematicActive = 0;
    for (draw_step = RS64_DIST_FAR; draw_step <= RS64_DIST_MAX; draw_step++) {
        n64 = cam;
        n64.farPlane = 38.0f;
        rs64_mission_cells(2048);
        rs64_draw_ratio(LOW_CAMERA_REACH);
        cam.farPlane = rs64_long_far(38.0f);
        check(cam.farPlane > 38.0f, "the camera's far plane is longer");
        for (pos[2] = 30.0f; pos[2] < 80.0f; pos[2] += 0.25f) {
            depth = pos[2];
            checkf(isSphereInViewFrustumN64(&cam, NULL, pos, 1.0f, NULL) == (depth - 1.0f < 38.0f),
                   "the game sees a sphere at %f as on the n64", depth);
            checkf(isSphereInViewFrustumN64(&cam, NULL, pos, 0.0f, NULL) == (depth < 38.0f),
                   "the game sees a point at %f as on the n64", depth);
            checkf(isSphereInViewFrustum(&cam, NULL, pos, 1.0f, NULL) == (depth - 1.0f < cam.farPlane),
                   "a sphere at %f is drawn up to the camera's far plane", depth);
            drawn += isSphereInViewFrustum(&cam, NULL, pos, 1.0f, NULL) != isSphereInViewFrustumN64(&n64, NULL, pos, 1.0f, NULL);
        }
    }
    gSceneViewSlots[0].active = 1;
    gSceneViewSlots[0].cam = cam;
    pos[2] = 36.0f;
    check(isSphereVisibleInSceneView(pos, 1.0f) == 1, "a spawner sees a place on the n64's screen");
    pos[2] = 45.0f;
    check(isSphereVisibleInSceneView(pos, 1.0f) == 0, "a spawner past the n64's far plane is free to spawn");
    check(drawn > 0, "more is drawn than the game sees");
    draw_step = RS64_DIST_N64;
}
