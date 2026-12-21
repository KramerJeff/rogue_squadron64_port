// Conversions between Mat4x3 matrices and frames. A frame is a Mat4x3 used as three vectors: row 0 the
// position, row 1 the forward axis, row 2 the up axis. Builds a scaled matrix from a frame
// (buildMat34FromFrame*), extracts a frame from a matrix, converts between a frame and Euler angles in
// degrees, re-orthonormalizes a frame, and tests a point against an axis-aligned box (isPointWithinBoundingBox).
#include "common.h"

#include "rs_math.h"
#include "main/math_vec_trig.h"
#include "main/matrix_frame_math.h"

void buildMat34FromFrame(Mat4x3 m, Mat4x3 frame, f32 scale) {
    m[0][0] = ((frame[2][1] * frame[1][2]) - (frame[2][2] * frame[1][1])) * scale;
    m[1][0] = ((frame[2][2] * frame[1][0]) - (frame[2][0] * frame[1][2])) * scale;
    m[2][0] = ((frame[2][0] * frame[1][1]) - (frame[2][1] * frame[1][0])) * scale;
    m[0][1] = frame[2][0] * scale;
    m[1][1] = frame[2][1] * scale;
    m[2][1] = frame[2][2] * scale;
    m[0][2] = frame[1][0] * scale;
    m[1][2] = frame[1][1] * scale;
    m[2][2] = frame[1][2] * scale;
    m[3][0] = frame[0][0];
    m[3][1] = frame[0][1];
    m[3][2] = frame[0][2];
}

void buildMat34FromFrameScaled3(Mat4x3 m, Mat4x3 frame, Vec3f scale) {
    m[0][0] = ((frame[2][1] * frame[1][2]) - (frame[2][2] * frame[1][1])) * scale[0];
    m[1][0] = ((frame[2][2] * frame[1][0]) - (frame[2][0] * frame[1][2])) * scale[0];
    m[2][0] = ((frame[2][0] * frame[1][1]) - (frame[2][1] * frame[1][0])) * scale[0];
    m[0][1] = frame[2][0] * scale[1];
    m[1][1] = frame[2][1] * scale[1];
    m[2][1] = frame[2][2] * scale[1];
    m[0][2] = frame[1][0] * scale[2];
    m[1][2] = frame[1][1] * scale[2];
    m[2][2] = frame[1][2] * scale[2];
    m[3][0] = frame[0][0];
    m[3][1] = frame[0][1];
    m[3][2] = frame[0][2];
}

// The type of m might be wrong, can't say for certain at the moment...
void extractFrameFromMat34(Mat4x3 frame, Mat4x3 m) {
    frame[0][0] = m[3][0];
    frame[0][1] = m[3][1];
    frame[0][2] = m[3][2];
    frame[1][0] = m[0][2];
    frame[1][1] = m[1][2];
    frame[1][2] = m[2][2];
    frame[2][0] = m[0][1];
    frame[2][1] = m[1][1];
    frame[2][2] = m[2][1];
    orthonormalizeFrame(frame);
}

void setFrameFromEulerAngles(Mat4x3 frame, f32 angleX, f32 angleY, f32 angleZ) {
    Mat4x3 rot;
    buildRotationMatrixX(rot, angleX);
    rotateMat34Y(rot, angleY);
    rotateMat34Z(rot, angleZ);
    frame[1][0] = rot[0][2];
    frame[1][1] = rot[1][2];
    frame[1][2] = rot[2][2];
    frame[2][0] = rot[0][1];
    frame[2][1] = rot[1][1];
    frame[2][2] = rot[2][1];
}

void computeFrameEulerAngles(Mat4x3 frame, Vec3f angles) {
    Vec3f fwd;
    Vec3f up;
    Mat4x3 rot;

    angles[1] = RADIAN_TO_DEGREE_F(atan2Approx(frame[1][0], frame[1][2]));
    buildRotationMatrixY(rot, -angles[1]);
    transformVec3ByMat34(rot, frame[1], fwd);
    transformVec3ByMat34(rot, frame[2], up);
    fwd[0] = 0.0f;
    angles[0] = RADIAN_TO_DEGREE_F(-atan2Approx(fwd[1], fwd[2]));
    buildRotationMatrixX(rot, -angles[0]);
    transformVec3ByMat34(rot, up, fwd);
    if (fwd[1] >= 0.0f) {
        angles[2] = 0.0f;
    } else {
        angles[2] = 180.0f;
        angles[0] = -angles[0];
        angles[1] = -angles[1];
    }
}

void orthonormalizeFrame(Mat4x3 frame) {
    Vec3f side;

    normalize_vector(frame[1]);
    vec3Cross(side, frame[2], frame[1]);
    normalize_vector(side);
    vec3Cross(frame[2], frame[1], side);
}

#include "fp_asm_helpers.h"

void orthonormalizeFrameAndSnapToZero(Mat4x3 frame) {
    Vec3f side;

    normalize_vector(frame[1]);
    vec3Cross(side, frame[2], frame[1]);
    normalize_vector(side);
    vec3Cross(frame[2], frame[1], side);
    if (fabsfAsm(frame[1][0]) < 1e-7f) {
        frame[1][0] = 0.0f;
    }
    if (fabsfAsm(frame[1][1]) < 1e-7f) {
        frame[1][1] = 0.0f;
    }
    if (fabsfAsm(frame[1][2]) < 1e-7f) {
        frame[1][2] = 0.0f;
    }
    if (fabsfAsm(frame[2][0]) < 1e-7f) {
        frame[2][0] = 0.0f;
    }
    if (fabsfAsm(frame[2][1]) < 1e-7f) {
        frame[2][1] = 0.0f;
    }
    if (fabsfAsm(frame[2][2]) < 1e-7f) {
        frame[2][2] = 0.0f;
    }
}

// Garbage word in the rodata alignment padding after the 1e-7f literal.
const u32 D_main_8003ADBC_pad = 0xAFB00014;

struct UnkBoundingBox {
    u8 pad00[0x10];
    f32 min[3];
    u8 pad1C[0xC];
    f32 size[3];
};

s32 isPointWithinBoundingBox(f32 *point, struct UnkBoundingBox *box, s32 ignoreY) {
    if (point[0] < box->min[0]) {
        return 0;
    }
    if (box->min[0] + box->size[0] < point[0]) {
        return 0;
    }
    if (point[2] < box->min[2]) {
        return 0;
    }
    if (box->min[2] + box->size[2] < point[2]) {
        return 0;
    }
    if (ignoreY == 0) {
        if (point[1] < box->min[1]) {
            return 0;
        }
        if (box->min[1] + box->size[1] < point[1]) {
            return 0;
        }
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/main/matrix_frame_math", fake_func_8005A11C);
