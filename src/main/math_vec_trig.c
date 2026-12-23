// Vector, matrix and quaternion math. Approximate asin, acos and atan2 (asinfApprox, acosfApprox,
// atan2Approx); Mat4x3 builders (identity, translation, scale, X/Y/Z rotations in degrees); vec3 length,
// normalize and dot; quaternions (axis-angle, multiply, slerp, to and from matrices); floatMatrixToFixed; and
// isSphereInViewFrustum, the view-frustum test of a point or sphere against a scene camera.
// A Mat4x3 holds the 3x3 rotation in rows 0-2 and the translation in row 3; a quaternion is (w, x, y, z).
#include "common.h"
#include "main/scene_slots.h"

#include "PR/gu.h"
#include "rs_math.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "PR/os.h"
#include "PR/mbi.h"
#include "PR/sptask.h"
#include "PR/ultratypes.h"
#include "main/display_list_builder.h"
#include "main/video_scheduler.h"

double fabs(double); /* gcc builtin, expanded inline (no fabs is linked) */

u8 quatNextAxis[4] = { 1, 2, 0, 0 };
f32 gCachedFovDegrees = 0.0f;
f32 gCachedFovCotangent = 0.0f;
Vec3f gUnitDiagonalVec3 = { 0.57735026f, 0.57735026f, 0.57735026f };
u32 D_main_80037858[2] = { 0xCB460483, 0x4A062814 };


f32 asinfApprox(f32 y) {
    f32 s2;
    f32 t3;
    f32 t5;
    f32 t7;
    f32 p;
    f32 x UB_INIT(0);
    f32 z;
    s32 a;
    s32 b;
    s32 c;
    s32 d;
    u8 mid;

    if (y > 0.999999f) {
        return 1.5707964f;
    }
    if (y < -0.999999f) {
        return -1.5707964f;
    }
    a = y < 0.70710677f;
    b = y > -0.70710677f;
    mid = a & b;
    if (!mid) {
        /* x is only set here, and only read again under the same !mid test */
        x = y;
        if (x < 0.0f) {
            z = -sqrtfAsm(1.0f - x * x);
        } else {
            z = sqrtfAsm(1.0f - x * x);
        }
    } else {
        z = y;
    }
    c = z < 0.001f;
    d = z > -0.001f;
    if (!(c & d)) {
        s2 = z * z;
        t3 = z * s2;
        t5 = t3 * s2;
        t7 = t5 * s2;
        p = t7 * s2;
        z = z + t3 * 0.16666667f + t5 * 0.075f + t7 * 0.04464286f + p * 0.047446f;
    }
    if (!mid) {
        if (x < 0.0f) {
            return -1.5707964f - z;
        }
        return 1.5707964f - z;
    }
    return z;
}

f32 acosfApprox(f32 x) {
    return M_HALF_PI_F - asinfApprox(x);
}

f32 atan2Approx(f32 y, f32 x) {
    f32 s;
    f32 c;

    s = (y * y) + (x * x);
    if (s > 0.0f) {
        s = sqrtfAsmMovable(s);
        c = x / s;
        s = y / s;
        if (fabs((f64) s) < fabs((f64) c)) {
            if (s >= 0.0f) {
                if (c >= 0.0f) {
                    return asinfApprox(s);
                }
                return 3.1415927f - asinfApprox(s);
            }
            if (c >= 0.0f) {
                return 6.2831855f - asinfApprox(-s);
            }
            return 3.1415927f + asinfApprox(-s);
        }
        if (s >= 0.0f) {
            if (c >= 0.0f) {
                return 1.5707964f - asinfApprox(c);
            }
            return 1.5707964f + asinfApprox(-c);
        }
        if (c >= 0.0f) {
            return 4.712389f + asinfApprox(c);
        }
        return 4.712389f - asinfApprox(-c);
    }
    return 0.0f;
}

void mat3x3InverseInto(Mat4x3 dst, Mat4x3 src) {
    f32 cof00;
    f32 m11;
    f32 m22;
    f32 cof01;
    f32 temp_ft1_3 UNUSED;
    f32 m10;
    f32 cof02;
    f32 m20;
    f32 invDet;
    f32 m12;
    f32 m21;

    m11 = src[1][1];
    m22 = src[2][2];
    m21 = src[2][1];
    m12 = src[1][2];
    m10 = src[1][0];
    m20 = src[2][0];
    cof00   =   (m11 * m22) - (m21 * m12);
    cof01 = -((m10 * m22) - (m20 * m12));
    cof02 =   (m10 * m21) - (m20 * m11);
    invDet = 1.0f / ((src[0][0] * cof00) + (src[0][1] * cof01) + (src[0][2] * cof02));
    dst[0][0] =  invDet * cof00;
    dst[1][0] =  invDet * cof01;
    dst[2][0] =  invDet * cof02;
    dst[0][1] = -invDet * ((src[0][1] * src[2][2]) - (src[2][1] * src[0][2]));
    dst[1][1] =  invDet * ((src[0][0] * src[2][2]) - (src[2][0] * src[0][2]));
    dst[2][1] = -invDet * ((src[0][0] * src[2][1]) - (src[2][0] * src[0][1]));
    dst[0][2] =  invDet * ((src[0][1] * src[1][2]) - (src[1][1] * src[0][2]));
    dst[1][2] = -invDet * ((src[0][0] * src[1][2]) - (src[1][0] * src[0][2]));
    dst[2][2] =  invDet * ((src[0][0] * src[1][1]) - (src[1][0] * src[0][1]));
    dst[3][0] = ((-src[3][0] * dst[0][0]) - (src[3][1] * dst[0][1])) - (src[3][2] * dst[0][2]);
    dst[3][1] = ((-src[3][0] * dst[1][0]) - (src[3][1] * dst[1][1])) - (src[3][2] * dst[1][2]);
    dst[3][2] = ((-src[3][0] * dst[2][0]) - (src[3][1] * dst[2][1])) - (src[3][2] * dst[2][2]);
}

typedef struct { s16 i[4][4]; u16 f[4][4]; } FmMtx;
void floatMatrixToFixed(FmMtx *m, f32 *mf) {
    s32 i, j, e;
    f32 *src;
    FmMtx *p UB_INIT(0);
    f32 *row;
    src = mf;
    for (i = 0; i < 3; i++) {
        p = m;
        row = src + (i << 1) + i;
        for (j = 0; j < 3; j++) {
            p->i[j][i] = (e = row[j] * 65536.0f) >> 16;
            p->f[j][i] = e;
        }
        e = mf[9] * 16777216.0f;
        p->i[3][i] = e >> 16;
        p->f[3][i] = e;
        mf++;
    }
    p->i[2][3] = p->f[2][3] = 0;
    p->i[1][3] = p->f[1][3] = 0;
    p->i[0][3] = p->f[0][3] = 0;
    p->i[3][3] = 1;
    p->f[3][3] = 0;
}

void setMat34Identity(Mat4x3 m) {
    m[2][0] = m[2][1] = m[3][2] = m[1][0] = m[1][2] = m[3][1] = m[0][1] = m[0][2] = m[3][0] = 0.0f;
    m[0][0] = m[1][1] = m[2][2] = 1.0f;
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    m[3][0] += x;
    m[3][1] += y;
    m[3][2] += z;
}

void buildTranslationMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    m[3][0] = x;
    m[3][1] = y;
    m[3][2] = z;
    m[2][0] = m[2][1] = m[1][0] = m[1][2] = m[0][1] = m[0][2] = 0.0f;
    m[0][0] = m[1][1] = m[2][2] = 1.0f;
}

void applyScaleToMat3x4(Mat4x3 m, f32 sx, f32 sy, f32 sz) {
    Mat4x3 scale;

    scale[0][0] = sx;
    scale[1][1] = sy;
    scale[2][2] = sz;
    scale[2][0] = scale[2][1] = scale[3][2] = scale[1][0] = scale[1][2] = scale[3][1] = scale[0][1] = scale[0][2] = scale[3][0] = 0.0f;
    mat3x4Multiply(scale, m, m);
}

void buildScaleMat34(Mat4x3 m, f32 sx, f32 sy, f32 sz) {
    f32 zero UNUSED = 0.0f;
    m[0][0] = sx;
    m[1][1] = sy;
    m[2][2] = sz;
    m[2][0] = m[2][1] = m[3][2] = m[1][0] = m[1][2] = m[3][1] = m[0][1] = m[0][2] = m[3][0] = 0.0f;
}

void rotateMat34X(Mat4x3 m, f32 degrees) {
    Mat4x3 rot;
    f32 sinA;
    f32 cosA;

    sinA = sinf(DEGREE_TO_RADIAN_F(degrees));
    cosA = cosf(DEGREE_TO_RADIAN_F(degrees));
    rot[2][1] = sinA;
    rot[1][1] = cosA;
    rot[2][2] = cosA;
    rot[1][2] = -sinA;
    rot[1][0] = rot[2][0] = rot[3][1] = rot[3][2] = rot[0][1] = rot[0][2] = rot[3][0] = 0.0f;
    rot[0][0] = 1.0f;
    mat3x4Multiply(rot, m, m);
}

void buildRotationMatrixX(Mat4x3 m, f32 degrees) {
    f32 sinA;
    f32 cosA;

    sinA = sinf(DEGREE_TO_RADIAN_F(degrees));
    cosA = cosf(DEGREE_TO_RADIAN_F(degrees));
    m[2][1] = sinA;
    m[1][1] = cosA;
    m[2][2] = cosA;
    m[1][2] = -sinA;
    m[1][0] = m[2][0] = m[3][1] = m[3][2] = m[0][1] = m[0][2] = m[3][0] = 0.0f;
    m[0][0] = 1.0f;
}

void rotateMat34Y(Mat4x3 m, f32 degrees) {
    Mat4x3 rot;
    f32 sinA;
    f32 cosA;

    sinA = sinf(DEGREE_TO_RADIAN_F(degrees));
    cosA = cosf(DEGREE_TO_RADIAN_F(degrees));
    rot[0][2] = sinA;
    rot[0][0] = cosA;
    rot[2][2] = cosA;
    rot[2][0] = -sinA;
    rot[1][2] = rot[2][1] = rot[3][1] = rot[3][2] = rot[0][1] = rot[1][0] = rot[3][0] = 0.0f;
    rot[1][1] = 1.0f;
    mat3x4Multiply(rot, m, m);
}

void buildRotationMatrixY(Mat4x3 m, f32 degrees) {
    f32 sinA;
    f32 cosA;

    sinA = sinf(DEGREE_TO_RADIAN_F(degrees));
    cosA = cosf(DEGREE_TO_RADIAN_F(degrees));
    m[0][2] = sinA;
    m[0][0] = cosA;
    m[2][2] = cosA;
    m[2][0] = -sinA;
    m[1][2] = m[2][1] = m[3][1] = m[3][2] = m[0][1] = m[1][0] = m[3][0] = 0.0f;
    m[1][1] = 1.0f;
}

void rotateMat34Z(Mat4x3 m, f32 degrees) {
    Mat4x3 rot;
    f32 sinA;
    f32 cosA;

    sinA = sinf(DEGREE_TO_RADIAN_F(degrees));
    cosA = cosf(DEGREE_TO_RADIAN_F(degrees));
    rot[1][0] = sinA;
    rot[0][0] = cosA;
    rot[1][1] = cosA;
    rot[0][1] = -sinA;
    rot[2][0] = rot[2][1] = rot[3][1] = rot[3][2] = rot[0][2] = rot[1][2] = rot[3][0] = 0.0f;
    rot[2][2] = 1.0f;
    mat3x4Multiply(rot, m, m);
}

void buildRotationMatrixZ(Mat4x3 m, f32 degrees) {
    f32 sinA;
    f32 cosA;

    sinA = sinf(DEGREE_TO_RADIAN_F(degrees));
    cosA = cosf(DEGREE_TO_RADIAN_F(degrees));
    m[1][0] = sinA;
    m[0][0] = cosA;
    m[1][1] = cosA;
    m[0][1] = -sinA;
    m[2][0] = m[2][1] = m[3][1] = m[3][2] = m[0][2] = m[1][2] = m[3][0] = 0.0f;
    m[2][2] = 1.0f;
}

f32 vec3Length(Vec3f v) {
    return sqrtfAsmMovable((v[0] * v[0]) + (v[1] * v[1]) + (v[2] * v[2]));
}

f32 normalize_vector(Vec3f v) {
    f32 len;

    len = sqrtfAsmMovable(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
    return len;
}

f32 vec3NormalizeInto(Vec3f dst, Vec3f src) {
    f32 len;

    len = sqrtfAsm(src[0] * src[0] + src[1] * src[1] + src[2] * src[2]);
    dst[0] = src[0] / len;
    dst[1] = src[1] / len;
    dst[2] = src[2] / len;
    return len;
}

f32 vec3Dot(Vec3f a, Vec3f b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

f32 vec2Cross2D(Vec3f a, Vec3f b) {
    return (a[0] * b[1]) - (a[1] * b[0]);
}

void quatFromCardinalAxis(Vec4f q, u8 axis, f32 degrees) {
    f32 halfAngle;

    q[1] = q[2] = q[3] = 0.0f;
    halfAngle = degrees * (M_DTOR_F / 2.0f);
    switch (axis) {
    case 0:
        q[1] = 1.0f;
        break;
    case 1:
        q[2] = 1.0f;
        break;
    case 2:
        q[3] = 1.0f;
        break;
    case 3:
        q[1] = -1.0f;
        break;
    case 4:
        q[2] = -1.0f;
        break;
    case 5:
        q[3] = -1.0f;
        break;
    }
    q[0]  = cosf(halfAngle);
    halfAngle = sinf(halfAngle);
    q[1] *= halfAngle;
    q[2] *= halfAngle;
    q[3] *= halfAngle;
}

void quatFromAxisAngleSafe(Vec4f q, Vec3f axis, f32 angle) {
    f32 half;
    f32 len UNUSED;
    f32 sum;

    half = angle * 0.008726646f;
    sum = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    /* dead store: pulls the CSE'd sqrt.s into the first block, straight into $f22 */
    len = sqrtfAsmMovable(sum);
    if ((half != 0.0f) & (sqrtfAsmMovable(sum) != 0.0f)) {
        q[0] = cosf(half);
        half = sinf(half) / sqrtfAsmMovable(sum);
        q[1] = axis[0] * half;
        q[2] = axis[1] * half;
        q[3] = axis[2] * half;
    } else {
        q[3] = 0.0f;
        q[2] = 0.0f;
        q[1] = 0.0f;
        q[0] = 1.0f;
    }
}

void quatFromAxisAngle(Vec4f q, Vec3f axis, f32 degrees) {
    f32 unused UNUSED;
    f32 sinHalf;

    q[0]  = cosf(degrees * (M_DTOR_F / 2.0f));
    sinHalf = sinf(degrees * (M_DTOR_F / 2.0f));
    q[1] = axis[0] * sinHalf;
    q[2] = axis[1] * sinHalf;
    q[3] = axis[2] * sinHalf;
}

void quatMultiply(Vec4f a, Vec4f b, Vec4f out) {
    Vec3f cross;

    out[0] = (a[0] * b[0]) - ((a[1] * b[1]) + (a[2] * b[2]) + (a[3] * b[3]));
    vec3Cross(cross, &a[1], &b[1]);
    out[1] = (a[0] * b[1]) + (b[0] * a[1]) + cross[0];
    out[2] = (a[0] * b[2]) + (b[0] * a[2]) + cross[1];
    out[3] = (a[0] * b[3]) + (b[0] * a[3]) + cross[2];
}

void rotateVec3ByQuat(Vec4f q, Vec3f v, Vec3f out) {
    Vec4f temp;

    temp[0] = -((q[1] * v[0]) + (q[2] * v[1]) + (q[3] * v[2]));
    temp[1] =   (q[0] * v[0]) + (q[2] * v[2]) - (q[3] * v[1]);
    temp[2] =   (q[0] * v[1]) + (q[3] * v[0]) - (q[1] * v[2]);
    temp[3] =   (q[0] * v[2]) + (q[1] * v[1]) - (q[2] * v[0]);
    out[0] =   (q[0] * temp[1]) - (temp[0] * q[1]) + (temp[3] * q[2]) - (temp[2] * q[3]);
    out[1] =   (q[0] * temp[2]) - (temp[0] * q[2]) + (temp[1] * q[3]) - (temp[3] * q[1]);
    out[2] =   (q[0] * temp[3]) - (temp[0] * q[3]) + (temp[2] * q[1]) - (temp[1] * q[2]);
}

void quatToRotationMatrix(Vec4f q, Mat4x3 m) {
    f32 y;
    f32 yz;
    f32 xs;
    f32 wy;
    f32 yy;
    f32 ys;
    f32 xy;
    f32 w;
    f32 wx;
    f32 z;
    f32 zz;
    f32 x;
    f32 xx;
    f32 xz;
    f32 wz;
    f32 s;
    f32 zs;

    x = q[1];
    y = q[2];
    z = q[3];
    w = q[0];
    s = 2.0f / ((x * x) + (y * y) + (z * z) + (w * w));
    xs = x * s;
    ys = y * s;
    zs = z * s;
    wy = w * ys;
    wz = w * zs;
    yy = y * ys;
    zz = z * zs;
    xy = x * ys;
    xz = x * zs;
    xx = x * xs;
    wx = w * xs;
    yz = y * zs;
    m[0][0] = 1.0f - (yy + zz);
    m[1][0] = xy + wz;
    m[2][0] = xz - wy;
    m[0][1] = xy - wz;
    m[1][1] = 1.0f - (xx + zz);
    m[2][1] = yz + wx;
    m[0][2] = xz + wy;
    m[1][2] = yz - wx;
    m[2][2] = 1.0f - (xx + yy);
    m[3][0] = (m[3][1] = (m[3][2] = 0.0f));
}

void convertMat3x4ToQuat(Mat4x3 m, Vec4f out) {
    f32 trace;
    f32 a;
    f32 b;
    f32 c;
    f32 s;
    f32 half;
    u8 i;
    s32 nv;
    u8 j;
    u8 k;
    f32 *outXyz;
    f32 *ri;
    f32 *rj;
    f32 *rk;

    a = m[0][0];
    b = m[1][1];
    c = m[2][2];
    trace = a + b + c;
    if (trace > 0.0f) {
        f32 h = 0.5f;
        s = sqrtfAsmMovable(trace + 1.0f);
        out[0] = s * h;
        s = h / s;
        out[1] = (m[2][1] - m[1][2]) * s;
        out[2] = (m[0][2] - m[2][0]) * s;
        out[3] = (m[1][0] - m[0][1]) * s;
        return;
    }
    i = 0;
    outXyz = out + 1;
    if (a < b) {
        i = 1;
    }
    {
        s32 rr = i * 12 + (s32)m;
        if (*(f32 *)(i * 4 + rr) < c) {
            i = 2;
        }
    }
    j = quatNextAxis[i];
    nv = j * 12;
    k = quatNextAxis[j];
    ri = (f32 *)(i * 12 + (s32)m);
    rj = (f32 *)(nv + (s32)m);
    half = 0.5f;
    s = sqrtfAsmMovable((ri[i] - (rj[j] + (rk = (f32 *)(k * 12 + (s32)m))[k])) + 1.0f);
    outXyz[i] = s * half;
    s = half / s;
    out[0] = (rk[j] - rj[k]) * s;
    outXyz[j] = (rj[i] + ri[j]) * s;
    outXyz[k] = (m[k][i] + ri[k]) * s;
}

void slerpQuaternions(Vec4f from, Vec4f to, f32 t, Vec4f out) {
    f32 fromY;
    f64 cosOmega;
    f64 sinOmega;
    f64 omega;
    f64 scaleTo;
    f64 scaleFrom;

    fromY = from[2];
    cosOmega = (from[1] * to[1]) + (fromY * to[2]) + (from[3] * to[3]) + (from[0] * to[0]);
    if ((cosOmega + 1.0) > 1e-5f) {
        if ((1.0 - cosOmega) > 1e-5f) {
            f64 angleFrom;
            omega = M_HALF_PI_F - asinfApprox(cosOmega);
            angleFrom = (1.0f - t) * omega;
            sinOmega = sqrtfAsm(1.0f - (f32) (cosOmega * cosOmega));
            scaleFrom = sinf(angleFrom) / sinOmega;
            scaleTo = sinf(t * omega) / sinOmega;
        } else {
            scaleTo = t;
            scaleFrom = 1.0f - t;
        }
        out[1] = (f32) ((scaleFrom * (f64) from[1]) + (scaleTo * (f64) to[1]));
        out[2] = (f32) ((scaleFrom * (f64) from[2]) + (scaleTo * (f64) to[2]));
        out[3] = (f32) ((scaleFrom * (f64) from[3]) + (scaleTo * (f64) to[3]));
        out[0] = (f32) ((scaleFrom * (f64) from[0]) + (scaleTo * (f64) to[0]));
    } else {
        out[1] = (f32) -fromY;
        out[2] = (f32) from[1];
        out[3] = (f32) -from[0];
        out[0] = (f32) from[3];
        scaleFrom = (f64) sinf((1.0f - t) * M_HALF_PI_F);
        scaleTo = (f64) sinf(t * M_HALF_PI_F);
        out[1] = (f32) ((scaleFrom * (f64) from[1]) + (scaleTo * (f64) out[1]));
        out[2] = (f32) ((scaleFrom * (f64) from[2]) + (scaleTo * (f64) out[2]));
        out[3] = (f32) ((scaleFrom * (f64) from[3]) + (scaleTo * (f64) out[3]));
    }
}

void rotateMat34ByQuat(Mat4x3 m, Vec4f q) {
    Mat4x3 rot;
    f32 xz;
    f32 xs;
    f32 wy;
    f32 yy;
    f32 w;
    f32 wx;
    f32 z;
    f32 zz;
    f32 x;
    f32 xx;
    f32 y;
    f32 yz;
    f32 wz;
    f32 ys;
    f32 xy;
    f32 s;
    f32 zs;

    x = q[1];
    y = q[2];
    z = q[3];
    w = q[0];
    s = 2.0f / ((x * x) + (y * y) + (z * z) + (w * w));
    xs = x * s;
    ys = y * s;
    zs = z * s;
    wy = w * ys;
    wz = w * zs;
    yy = y * ys;
    zz = z * zs;
    xy = x * ys;
    xz = x * zs;
    xx = x * xs;
    wx = w * xs;
    yz = y * zs;
    rot[3][2] = 0.0f;
    rot[3][1] = 0.0f;
    rot[3][0] = 0.0f;
    rot[0][0] = 1.0f - (yy + zz);
    rot[1][0] = xy + wz;
    rot[2][0] = xz - wy;
    rot[0][1] = xy - wz;
    rot[1][1] = 1.0f - (xx + zz);
    rot[2][1] = yz + wx;
    rot[0][2] = xz + wy;
    rot[1][2] = yz - wx;
    rot[2][2] = 1.0f - (xx + yy);
    mat3x4Multiply((f32 (*)[3]) &rot, m, m);
}

/* The fields of struct SceneViewCamera (main/scene_slots.h) that the visibility test reads. */
typedef struct {
    void *pad0[4];
    s32 width;     /* viewport */
    s32 height;
    u8 pad18[8];
    f32 fov;       /* degrees */
    f32 nearPlane; /* depths in front of it are clamped to it */
    f32 farPlane;
    Mat4x3 viewMtx; /* used when the caller passes no matrix */
} ViewCullCamera;

extern u32 gScreenWidth;
extern f32 gViewAspectScale;

static u8 sphereInViewFrustum(void *camera, void *mat, void *center, f32 radius, f32 *outDepth, f32 wide) {
#define cam ((ViewCullCamera *)camera)
    f32 v[3];
    f32 scaledAxis[3];
    f32 matScale;
    f32 k;
    f32 x, y;
    f32 ax;
    f32 dxn, dyp, dyn;
    f32 *c;

    mat = (mat != NULL) ? mat : (void *)cam->viewMtx;
    transformVec3ByMat34(mat, center, v);
    if (outDepth != NULL) {
        *outDepth = v[2];
    }
    if (radius != 0.0f) {
        rotateVec3ByMat3x3(mat, gUnitDiagonalVec3, scaledAxis);
        matScale = sqrtfAsmMovable(scaledAxis[0] * scaledAxis[0] + scaledAxis[1] * scaledAxis[1] + scaledAxis[2] * scaledAxis[2]);
        radius = radius * matScale;
        if (v[0] - radius < -125.0f) return 0;
        if (v[1] - radius < -125.0f) return 0;
        if (v[2] - radius < -125.0f) return 0;
        if (125.0f < v[0] + radius) return 0;
        if (125.0f < v[1] + radius) return 0;
        if (125.0f < v[2] + radius) return 0;
        if (!(0.0f < v[2] + radius)) return 0;
        if (v[2] < cam->nearPlane) {
            v[2] = cam->nearPlane;
        }
        if (!(v[2] - radius < cam->farPlane)) return 0;
        c = &gCachedFovDegrees;
        if (cam->fov == *c) {
            k = gCachedFovCotangent / v[2];
        } else {
            *c = cam->fov;
            k = cam->fov * 0.008726646f;
            k = cosf(k) / sinf(k);
            gCachedFovCotangent = k;
            k = k / v[2];
        }
        radius = radius * k;
        x = v[0] * k;
        y = v[1] * k;
        ax = (f32)cam->width / (f32)cam->height * ((f32)(u32)gDisplayFullHeight / (f32)gScreenWidth) * gViewAspectScale * wide;
        dyp = 1.0f;
        dyn = -1.0f;
        dyn -= y;
        dyp -= y;
        dxn = -ax;
        ax -= x;
        dxn -= x;
        if (ax < 0.0f) {
            if (dyp < 0.0f) {
                return ax * ax + dyp * dyp < radius * radius;
            } else if (0.0f < dyn) {
                return ax * ax + dyn * dyn < radius * radius;
            } else {
                return fabs(ax) < radius;
            }
        } else if (0.0f < dxn) {
            if (dyp < 0.0f) {
                return dxn * dxn + dyp * dyp < radius * radius;
            } else if (0.0f < dyn) {
                return dxn * dxn + dyn * dyn < radius * radius;
            } else {
                return dxn < radius;
            }
        } else {
            if (dyp < 0.0f) {
                return fabs(dyp) < radius;
            } else if (0.0f < dyn) {
                return dyn < radius;
            } else {
                return 1;
            }
        }
    } else {
        if (v[0] < -125.0f) return 0;
        if (v[1] < -125.0f) return 0;
        if (v[2] < -125.0f) return 0;
        if (125.0f < v[0]) return 0;
        if (125.0f < v[1]) return 0;
        if (125.0f < v[2]) return 0;
        if (!(0.0f < v[2])) return 0;
        if (!(v[2] < cam->farPlane)) return 0;
        c = &gCachedFovDegrees;
        if (cam->fov == *c) {
            k = gCachedFovCotangent / v[2];
        } else {
            *c = cam->fov;
            k = cam->fov * 0.008726646f;
            k = cosf(k) / sinf(k);
            gCachedFovCotangent = k;
            k = k / v[2];
        }
        x = v[0] * k / ((f32)cam->width / (f32)cam->height * ((f32)(u32)gDisplayFullHeight / (f32)gScreenWidth) * gViewAspectScale * wide);
        y = v[1] * k;
        if (((-1.0f < x) & (x < 1.0f)) == 0) return 0;
        return (-1.0f < y) & (y < 1.0f);
    }
}
#undef cam

f32 rs64CameraAspect(void *camera) {
    ViewCullCamera *cam = camera;

    return (f32)cam->width / (f32)cam->height * ((f32)(u32)gDisplayFullHeight / (f32)gScreenWidth) * gViewAspectScale;
}

u8 isSphereInViewFrustum(void *camera, void *mat, void *center, f32 radius, f32 *outDepth) {
    return sphereInViewFrustum(camera, mat, center, radius, outDepth,
                               rs64_camera_wide_scale(camera == (void *)&gSceneViewSlots[0].cam, rs64CameraAspect(camera)));
}

u8 isSphereInViewFrustumN64(void *camera, void *mat, void *center, f32 radius, f32 *outDepth) {
    ViewCullCamera n64 = *(ViewCullCamera *)camera;

    n64.fov = rs64_n64_view(n64.fov, &n64.height);
    n64.farPlane = rs64_n64_far(n64.farPlane);
    if (mat == NULL) {
        mat = (void *)((ViewCullCamera *)camera)->viewMtx;
    }
    return sphereInViewFrustum(&n64, mat, center, radius, outDepth, 1.0f);
}

f32 floatModulo(f32 value, f32 divisor) {
    f32 quotient;

    quotient = value / divisor;
    return (quotient - (s32) quotient) * divisor;
}

/* garbage words in the rodata alignment padding after the last literal */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n.word 0x3A20496C\n.word 0x6C656761\n.section .text");
#endif
