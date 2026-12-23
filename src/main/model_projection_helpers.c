// Small model and path helpers. placeOnSplineWithOrientation places an object on a cubic spline at time t and
// derives its pitch, yaw and banked roll (degrees) from the spline direction; setupActorAnchorTransformType1 and
// applyDatItemWorldOffset are its callers' entry points. projectModelBoundsToScreen tests a model's bounding box
// against the view (gUnitCubeCorners / gUnitCubeEdges); quadraticEaseInOut and lerpVec3 are plain math helpers.
#include "common.h"

#include "main/model_projection_helpers.h"
#include "main/scene_slot_types.h"
#include "main/192E0.h"


typedef struct SplineVec3 {
    f32 x;
    f32 y;
    f32 z;
} SplineVec3;

f32 asinfApprox(f32);
void buildRotationMatrixY(Mat4x3, f32);
f32 normalize_vector(Vec3f);
void transformVec3ByMat34(Mat4x3, Vec3f, Vec3f);

void placeOnSplineWithOrientation(void *spline, void *offv, void *outv, void *rotv, f32 rollGain, f32 unused UNUSED,
                                         f32 t) {
#define off ((f32 *)offv)
#define out ((SplineVec3 *)outv)
#define rot ((f32 *)rotv)
    SplineVec3 p0;
    SplineVec3 p1;
    SplineVec3 delta;
    SplineVec3 unitDir;
    Mat4x3 m;
    f32 prevYaw;
    f32 diff;

    t = (t * 0.999f) + 0.001f;
    prevYaw = rot[1];
    evalCubicSplineAtTime(spline, t - 0.0009f, &p0);
    p0.x += off[0];
    p0.y += off[1];
    p0.z += off[2];
    evalCubicSplineAtTime(spline, t, &p1);
    p1.x += off[0];
    p1.y += off[1];
    p1.z += off[2];
    delta.x = p1.x - p0.x;
    delta.y = p1.y - p0.y;
    delta.z = p1.z - p0.z;
    *out = p1;
    unitDir = delta;
    unitDir.y = 0.0f;
    normalize_vector((f32 *)&unitDir);
    if (unitDir.x < 0.0f && unitDir.z < 0.0f) {
        rot[1] = fabsfAsm(asinfApprox(-unitDir.x) * 57.29578f) - 180.0f;
    } else if (unitDir.x >= 0.0f && unitDir.z < 0.0f) {
        rot[1] = -fabsfAsm(asinfApprox(unitDir.x) * 57.29578f) - 180.0f;
    } else if (unitDir.x < 0.0f && unitDir.z >= 0.0f) {
        rot[1] = -fabsfAsm(asinfApprox(-unitDir.x) * 57.29578f);
    } else {
        rot[1] = fabsfAsm(asinfApprox(unitDir.x) * 57.29578f);
    }
    buildRotationMatrixY(m, -rot[1]);
    transformVec3ByMat34(m, (f32 *)&delta, (f32 *)&unitDir);
    unitDir.x = 0.0f;
    normalize_vector((f32 *)&unitDir);
    if (unitDir.y < 0.0f && unitDir.z < 0.0f) {
        rot[0] = fabsfAsm(asinfApprox(-unitDir.z) * 57.29578f) - 270.0f;
    } else if (unitDir.y >= 0.0f && unitDir.z < 0.0f) {
        rot[0] = -fabsfAsm(asinfApprox(-unitDir.z) * 57.29578f) - 90.0f;
    } else if (unitDir.y < 0.0f && unitDir.z >= 0.0f) {
        rot[0] = -fabsfAsm(asinfApprox(unitDir.z) * 57.29578f) - 270.0f;
    } else {
        rot[0] = fabsfAsm(asinfApprox(unitDir.z) * 57.29578f) - 90.0f;
    }
    diff = rot[1] - prevYaw;
    if (diff > 180.0f) {
        diff -= 360.0f;
    }
    if (diff < -180.0f) {
        diff += 360.0f;
    }
    diff = rot[2] + (diff * rollGain);
    rot[2] = diff * 0.9375f;
#undef off
#undef out
#undef rot
}

typedef struct BoundsView {
    void *pad0[4];
    s32 pad10[4];
    f32 fov;
    f32 nearZ;
} BoundsView;

Vec3f gUnitCubeCorners[8] = {
    { -1.0f, -1.0f, -1.0f },
    { 1.0f, 1.0f, -1.0f },
    { 1.0f, -1.0f, -1.0f },
    { -1.0f, 1.0f, -1.0f },
    { -1.0f, -1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f },
    { 1.0f, -1.0f, 1.0f },
    { -1.0f, 1.0f, 1.0f },
};
u8 gUnitCubeEdges[12][2] = {
    { 0, 2 },
    { 1, 2 },
    { 1, 3 },
    { 0, 3 },
    { 4, 6 },
    { 5, 6 },
    { 5, 7 },
    { 4, 7 },
    { 0, 4 },
    { 2, 6 },
    { 3, 7 },
    { 1, 5 },
};
u32 D_main_8009FCC8[2] = { 0xE4400004, 0x8FC20044 };

f32 sinf(f32);
f32 cosf(f32);

static f32 rs64BoundsXScale(struct SceneViewCamera *cam) {
    f32 aspect = rs64CameraAspect(cam);
    f32 wide = rs64_camera_wide_scale(0, aspect);
    f32 half = cam->fov * 0.008726646f;

    if (wide <= 1.0f) {
        return 1.3333334f;
    }
    return cosf(half) / (sinf(half) * aspect * wide);
}

u8 projectModelBoundsToScreen(BoundsView *view, void *modelMtx, f32 *min, f32 *max, u8 mode, s32 unused UNUSED) {
    Vec3f cube[8];
    Vec3f proj;
    Mat4x3 mat;
    u8 i;
    u8 outcode0;
    u8 outcode1;
    f32 *corner;
    f32 *edgeB;
    f32 *edgeA;
    f32 xScale = rs64BoundsXScale((struct SceneViewCamera *)view);

    mat3x4Multiply((f32 (*)[3])((struct SceneViewCamera *)view)->mtx.m, (f32 (*)[3])modelMtx, (f32 (*)[3])mat);
    for (i = 0; i < 8; i++) {
        cube[i][0] = gUnitCubeCorners[i][0] < 0.0f ? min[0] : max[0];
        cube[i][1] = gUnitCubeCorners[i][1] < 0.0f ? min[1] : max[1];
        cube[i][2] = gUnitCubeCorners[i][2] < 0.0f ? min[2] : max[2];
        corner = cube[i];
        transformVec3ByMat34(mat, corner, corner);
        if (mode == 0) {
            if (corner[2] == 0.0f) {
                return 1;
            }
            proj[0] = corner[0] * (1.0f / corner[2]);
            proj[1] = corner[1] * (1.0f / corner[2]);
            proj[2] = corner[2] * (1.0f / corner[2]);
            if (view->nearZ < proj[2] && fabsfAsm(proj[0]) < 1.0f && fabsfAsm(proj[1]) < 1.0f) {
                return 1;
            }
        }
        cube[i][0] *= xScale;
        cube[i][1] *= 1.3333334f;
    }
    for (i = 0; i < 12; i++) {
        edgeA = cube[gUnitCubeEdges[i][0]];
        outcode1 = 0;
        outcode0 = 0;
        if (edgeA[2] <= view->nearZ && cube[gUnitCubeEdges[i][1]][2] <= view->nearZ) {
            continue;
        }
        if (edgeA[0] < -edgeA[2]) {
            outcode0 = 1;
        }
        if (edgeA[2] < edgeA[0]) {
            outcode0 |= 2;
        }
        if (edgeA[1] < -edgeA[2]) {
            outcode0 |= 4;
        }
        if (edgeA[2] < edgeA[1]) {
            outcode0 |= 8;
        }
        edgeB = cube[gUnitCubeEdges[i][1]];
        if (edgeB[0] < -edgeB[2]) {
            outcode1 = 1;
        }
        if (edgeB[2] < edgeB[0]) {
            outcode1 |= 2;
        }
        if (edgeB[1] < -edgeB[2]) {
            outcode1 |= 4;
        }
        if (edgeB[2] < edgeB[1]) {
            outcode1 |= 8;
        }
        if (!(outcode0 & outcode1)) {
            return 1;
        }
    }
    return 0;
}

void applyDatItemWorldOffset(void *spline, f32 *offset, f32 *out) {
    evalCubicSplineAtTime(spline, 0.0f, out);
    out[0] += offset[0];
    out[1] += offset[1];
    out[2] += offset[2];
}

struct UnkAnchorTransform {
    u8 pad00[8];
    s32 roll;
};

void setupActorAnchorTransformType1(void *spline, void *offset, void *out, void *angles, f32 t) {
    struct UnkAnchorTransform *rot = angles;
    placeOnSplineWithOrientation(spline, offset, out, rot, 1.0f, 1.0f, t);
    rot->roll = 0;
}

f32 quadraticEaseInOut(f32 t) {
    f32 inv;

    if (t < 0.0f) {
        t = 0.0f;
    } else if (t > 1.0f) {
        t = 1.0f;
    }
    if (!(t <= 0.5f)) {
        inv = 1.0f - t;
        return 1.0f - (2.0f * inv * inv);
    } else {
        return 2.0f * t * t;
    }
}

void lerpVec3(Vec3f out, Vec3f a, Vec3f b, f32 t) {
    out[0] = (a[0] * (1.0f - t)) + (b[0] * t);
    out[1] = (a[1] * (1.0f - t)) + (b[1] * t);
    out[2] = (a[2] * (1.0f - t)) + (b[2] * t);
}

// DO NOT DELTE ME I'M REQUIRED FOR MATCHING
static const u32 rodata_padding[] UNUSED = {
    0xAFA2001C,
    0x0C011409,
    0xA02000C0,
};

INCLUDE_ASM("asm/nonmatchings/main/model_projection_helpers", fake_func_800663AC);
