#include "menu_overlay/bridge_level_select.c"

#include <stddef.h>
#include <stdio.h>

#include "main/scene_slot_types.h"
#include "../src/lit_faces.h"

#include "rs64_test.h"

void buildScaleMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    __builtin_memset(m, 0, sizeof(Mat4x3));
    m[0][0] = x;
    m[1][1] = y;
    m[2][2] = z;
}

void rotateMat34Y(Mat4x3 m, f32 a) {
}

void rotateMat34Z(Mat4x3 m, f32 a) {
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    m[3][0] += x;
    m[3][1] += y;
    m[3][2] += z;
}

f32 quadraticEaseInOut(f32 t) {
    return t;
}

u16 rand(void) {
    return 0;
}

void vec3Cross(Vec3f out, Vec3f a, Vec3f b) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static Vec3f last_axis[8];
static int axes;

void quatFromAxisAngleSafe(Vec4f q, Vec3f axis, f32 angle) {
    if (axes < 8) {
        __builtin_memcpy(last_axis[axes], axis, sizeof(Vec3f));
    }
    axes++;
}

void rotateMat34ByQuat(Mat4x3 m, Vec4f q) {
}

TEST(camera_matches_the_scene_camera) {
    check(offsetof(struct BridgeRenderCtxFull, lights) == offsetof(struct SceneViewCamera, lights), "camera_matches_the_scene_camera: lights");
    check(offsetof(struct BridgeRenderCtxFull, late) == offsetof(struct SceneViewCamera, lateList), "camera_matches_the_scene_camera: late");
    check(offsetof(struct BridgeRenderCtxFull, early) == offsetof(struct SceneViewCamera, earlyList), "camera_matches_the_scene_camera: early");
    check(offsetof(struct BridgeRenderCtxFull, width) == offsetof(struct SceneViewCamera, width), "camera_matches_the_scene_camera: width");
    check(offsetof(struct BridgeRenderCtxFull, centerY) == offsetof(struct SceneViewCamera, centerY), "camera_matches_the_scene_camera: centerY");
    check(offsetof(struct BridgeRenderCtxFull, farPlane) == offsetof(struct SceneViewCamera, farPlane), "camera_matches_the_scene_camera: farPlane");
    check(offsetof(struct BridgeRenderCtxFull, mtx) == offsetof(struct SceneViewCamera, mtx), "camera_matches_the_scene_camera: mtx");
    check(offsetof(struct BridgeRenderCtx, lights) == offsetof(struct SceneViewCamera, lights), "camera_matches_the_scene_camera: short lights");
    check(offsetof(struct BridgeRenderCtx, late) == offsetof(struct SceneViewCamera, lateList), "camera_matches_the_scene_camera: short late");
    check(sizeof(bridgeCameraSetup) >= sizeof(struct BridgeRenderCtxFull), "camera_matches_the_scene_camera: storage size");
    check(((uintptr_t)bridgeCameraSetup % _Alignof(struct BridgeRenderCtxFull)) == 0, "camera_matches_the_scene_camera: storage alignment");
}

TEST(mesh_list_node_is_the_instance_node) {
    check(offsetof(struct MeshListObj, node) == offsetof(struct MeshInstance, meshdef0), "mesh_list_node_is_the_instance_node");
}

TEST(blue_lights_sit_at_their_posts) {
    static const f32 posts[3][3] = {
        { -11.31f, 3.39f, 4.71f },
        { -1.47f, 3.39f, -12.15f },
        { 12.27f, 3.39f, 1.59f },
    };
    int i;

    __builtin_memset(bridgeBlueLightHobs, 0, sizeof(bridgeBlueLightHobs));
    gBridgeRenderCtx.head = NULL;
    axes = 0;
    bridgeHologramVisibility = 1.0f;
    updateBridgeBlueLightHobs();
    for (i = 0; i < 3; i++) {
        f32 *t = bridgeBlueLightHobs[4 + i].mini_meshdef0.mtx[3];
        check(t[0] == posts[i][0] && t[1] == posts[i][1] && t[2] == posts[i][2], "blue_lights_sit_at_their_posts: translation");
        check(axes == 3 && last_axis[i][1] == 0.0f && last_axis[i][0] == posts[i][2] && last_axis[i][2] == -posts[i][0],
              "blue_lights_sit_at_their_posts: tilt axis from the negated post");
    }
    check(gBridgeRenderCtx.head == (struct MeshListNode *)&bridgeBlueLightHobs[6], "blue_lights_sit_at_their_posts: list head");
}


TEST(bridge_lights_read_as_scene_lights) {
    check(offsetof(struct BridgeLight, type) == offsetof(struct Rs64Light, type), "bridge lights: type");
    check(offsetof(struct BridgeLight, pos) == offsetof(struct Rs64Light, pos), "bridge lights: pos");
    check(offsetof(struct BridgeLight, dirX) == offsetof(struct Rs64Light, dir), "bridge lights: dir");
    check(offsetof(struct BridgeLight, color) == offsetof(struct Rs64Light, color), "bridge lights: colour");
    check(offsetof(struct BridgeLight, range) == offsetof(struct Rs64Light, range), "bridge lights: range");
    check(sizeof(struct BridgeLight) >= sizeof(struct Rs64Light), "bridge lights: size");
}
