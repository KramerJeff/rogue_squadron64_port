#ifndef MAIN_MATH_VEC_TRIG_H
#define MAIN_MATH_VEC_TRIG_H

#include "common_types.h"
f32  fabsf(f32); /* gcc builtin, expanded inline (no fabsf is linked) */

f32  asinfApprox(f32);
f32  acosfApprox(f32);
f32  atan2Approx(f32, f32);
void mat3x3InverseInto(Mat4x3, Mat4x3);
void setMat34Identity(Mat4x3);
void translateMat34(Mat4x3, f32, f32, f32);
void buildTranslationMat34(Mat4x3, f32, f32, f32);
void applyScaleToMat3x4(Mat4x3, f32, f32, f32);
void buildScaleMat34(Mat4x3, f32, f32, f32);
void rotateMat34X(Mat4x3, f32);
void buildRotationMatrixX(Mat4x3, f32);
void rotateMat34Y(Mat4x3, f32);
void buildRotationMatrixY(Mat4x3, f32);
void rotateMat34Z(Mat4x3, f32);
void buildRotationMatrixZ(Mat4x3, f32);
f32  vec3Length(Vec3f);
f32  normalize_vector(Vec3f);
u8   isSphereInViewFrustum(void *, void *, void *, f32, f32 *);
u8   isSphereInViewFrustumN64(void *, void *, void *, f32, f32 *);
f32  rs64CameraAspect(void *);
f32 vec3NormalizeInto(Vec3f, Vec3f);
f32  vec3Dot(Vec3f, Vec3f);
f32  vec2Cross2D(Vec3f, Vec3f);
void quatFromCardinalAxis(Vec4f, u8, f32);
void quatFromAxisAngleSafe(Vec4f, Vec3f, f32);
void quatFromAxisAngle(Vec4f, Vec3f, f32);
void quatMultiply(Vec4f, Vec4f, Vec4f);
void rotateVec3ByQuat(Vec4f, Vec3f, Vec3f);
void quatToRotationMatrix(Vec4f, Mat4x3);
void convertMat3x4ToQuat(Mat4x3, Vec4f);
void slerpQuaternions(Vec4f, Vec4f, f32, Vec4f);
void rotateMat34ByQuat(Mat4x3, Vec4f);
f32 floatModulo(f32, f32);

#endif
