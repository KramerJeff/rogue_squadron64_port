// Euler-angle and small vector helpers for the mission overlay (angles in degrees).
// buildOrientationFromPosAndAngles / extractPosAndAnglesFromTransform convert between a Mat4x3 and pos + angles,
// stepAngleTowardTarget interpolates three angles with wrap-around, build*MatrixFromEulerAngles build a rotation
// (or a rotation with zero translation), and normalize/scale/add-scaled work on Vec3f. Callers: effect_objects.c,
// player_craft_physics.c, player_xwing.c.
#include "common.h"

#include "PR/gu.h"

#include "rs_math.h"
#include "main/math_vec_trig.h"
#include "mission_overlay/vector_angle_helpers.h"

#include "fp_asm_helpers.h"

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/vector_angle_helpers", D_mission_overlay_800A5130);

void extractPosAndAnglesFromTransform(Mat4x3 m, Vec3f pos, Vec3f ang) {
    Vec3f c2;
    Vec3f c1;
    Vec3f c0;
    Vec3f flat;
    Vec3f flatPerp;
    f32 flatLen;
    f32 d;
    f32 zero;
    f32 perpLen;

    pos[0] = m[3][0];
    pos[1] = m[3][1];
    pos[2] = m[3][2];
    c2[0] = m[0][2];
    c2[1] = m[1][2];
    c2[2] = m[2][2];
    c1[0] = m[0][1];
    c1[1] = m[1][1];
    c1[2] = m[2][1];
    c0[0] = m[0][0];
    c0[1] = m[1][0];
    c0[2] = m[2][0];
    flat[0] = c2[0];
    flat[1] = 0.0f;
    flat[2] = c2[2];
    flatLen = vec3Length(flat);
    if (flatLen < 0.001f) {
        d = 90.0f - asinfApprox(-c0[0]) * 57.29578f;
        if ((0.0f < c0[2]) == (0.0f < c2[1])) {
            d = -d;
        }
        ang[2] = d;
        ang[0] = 0.0f;
    } else {
        d = 90.0f - asinfApprox(flat[2] / flatLen) * 57.29578f;
        if (0.0f < c2[0]) {
            d = -d;
        }
        ang[0] = d;
    }
    if (flatLen < 0.001f) {
        ang[1] = 90.0f;
    } else {
        d = vec3Dot(flat, c2) / flatLen;
        if (d >= 1.0f) {
            ang[1] = 0.0f;
        } else {
            d = 90.0f - asinfApprox(d) * 57.29578f;
            ang[1] = d;
        }
    }
    if (c2[1] < 0.0f) {
        ang[1] = -ang[1];
    }
    flatPerp[0] = flat[2];
    flatPerp[1] = zero = 0.0f;
    flatPerp[2] = -flat[0];
    perpLen = vec3Length(flatPerp);
    if (flatLen >= 0.001) {
        d = vec3Dot(flatPerp, c0) / perpLen;
        if (d >= 1.0f) {
            ang[2] = zero;
        } else if (d <= -1.0f) {
            ang[2] = 180.0f;
        } else {
            ang[2] = 90.0f - asinfApprox(d) * 57.29578f;
        }
        if (0.0f < c0[1]) {
            ang[2] = -ang[2];
        }
    }
}

void buildOrientationFromPosAndAngles(Mat4x3 m, Vec3f pos, Vec3f ang) {
    f32 t[6];
    f32 a, b, c;
    f32 p1, p2, p3, p4;
    f32 sx, cx, sy, cy, sz, cz;
    m[3][0] = pos[0];
    m[3][1] = pos[1];
    m[3][2] = pos[2];
    a = ang[0] * 0.017453292f;
    b = ang[1] * 0.017453292f;
    c = ang[2];
    t[1] = cosf(a);
    t[0] = sinf(a);
    t[3] = cosf(b);
    t[2] = sinf(b);
    t[5] = cosf(c * 0.017453292f);
    t[4] = sinf(c * 0.017453292f);
    cx = t[1];
    cz = t[5];
    p1 = cx * cz;
    sz = t[4];
    p2 = cx * sz;
    cy = t[3];
    sx = t[0];
    p3 = sx * cz;
    sy = t[2];
    p4 = sx * sz;
    m[0][0] = p1 - p4 * sy;
    m[1][0] = -sz * cy;
    m[2][0] = p3 + p2 * sy;
    m[1][2] = sy;
    m[0][2] = -sx * cy;
    m[2][2] = cx * cy;
    m[0][1] = p2 + p3 * sy;
    m[1][1] = cz * cy;
    m[2][1] = p4 - p1 * sy;
}

void stepAngleTowardTarget(f32 *cur, f32 *tgt, f32 t, f32 *out) {
    f32 a;
    f32 b;
    f32 sum, r, d;

    a = cur[0];
    b = tgt[0];
    if ((a >= 0.0f && b >= 0.0f) || (a <= 0.0f && b <= 0.0f)) {
        a += 180.0f;
        b += 180.0f;
        r = (a + (b - a) * t) - 180.0f;
    } else {
        sum = fabsfAsm(a) + fabsfAsm(b);
        if (sum < 180.0f) {
            d = sum * t;
        } else {
            d = (360.0f - sum) * t;
        }
        if (a > 0.0f) {
            if (sum <= 180.0f) {
                r = a - d;
            } else {
                r = a + d;
            }
        } else if (sum <= 180.0f) {
            r = a + d;
        } else {
            r = a - d;
        }
    }
    /* result discarded in the original; floatModulo is still called */
    floatModulo(r, 180.0f);
    out[0] = r;
    a = cur[1];
    b = tgt[1];
    if ((a >= 0.0f && b >= 0.0f) || (a <= 0.0f && b <= 0.0f)) {
        a += 180.0f;
        b += 180.0f;
        r = (a + (b - a) * t) - 180.0f;
    } else {
        sum = fabsfAsm(a) + fabsfAsm(b);
        if (sum < 180.0f) {
            d = sum * t;
        } else {
            d = (360.0f - sum) * t;
        }
        if (a > 0.0f) {
            if (sum <= 180.0f) {
                r = a - d;
            } else {
                r = a + d;
            }
        } else if (sum <= 180.0f) {
            r = a + d;
        } else {
            r = a - d;
        }
    }
    floatModulo(r, 180.0f);
    out[1] = r;
    a = cur[2];
    b = tgt[2];
    if ((a >= 0.0f && b >= 0.0f) || (a <= 0.0f && b <= 0.0f)) {
        a += 180.0f;
        b += 180.0f;
        r = (a + (b - a) * t) - 180.0f;
    } else {
        sum = fabsfAsm(a) + fabsfAsm(b);
        if (sum < 180.0f) {
            d = sum * t;
        } else {
            d = (360.0f - sum) * t;
        }
        if (a > 0.0f) {
            if (sum <= 180.0f) {
                r = a - d;
            } else {
                r = a + d;
            }
        } else if (sum <= 180.0f) {
            r = a + d;
        } else {
            r = a - d;
        }
    }
    floatModulo(r, 180.0f);
    out[2] = r;
}

void normalizeVec3IfNonZero(Vec3f v) {
    f32 len;

    len = vec3Length(v);
    if (len >= 0.0001f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    }
}

void scaleVec3ByScalar(Vec3f out, f32 scale, Vec3f v) {
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
    out[2] = v[2] * scale;
}

void addScaledVec3ToVec3(Vec3f out, Vec3f base, f32 scale, Vec3f v) {
    out[0] = base[0] + (v[0] * scale);
    out[1] = base[1] + (v[1] * scale);
    out[2] = base[2] + (v[2] * scale);
}

void buildRotationMatrixFromEulerAngles(f32 (*m)[3], f32 angleX, f32 angleY, f32 angleZ) {
    f32 v[6];
    f32 t1;
    f32 t2;
    f32 t3;
    f32 s1, c1, s2, c2, s3, c3;
    f32 a, b, c, d;

    t1 = angleX * 0.017453292f;
    v[1] = cosf(t1);
    v[0] = sinf(t1);
    t2 = angleY * 0.017453292f;
    v[3] = cosf(t2);
    v[2] = sinf(t2);
    t3 = angleZ * 0.017453292f;
    v[5] = cosf(t3);
    v[4] = sinf(t3);
    c1 = v[1];
    s3 = v[4];
    c2 = v[3];
    s2 = v[2];
    s1 = v[0];
    c3 = v[5];
    b = c1 * c3;
    c = c1 * s3;
    d = s1 * c3;
    a = s1 * s3;
    m[0][0] = b - (a * s2);
    m[1][0] = -s3 * c2;
    m[2][0] = d + (c * s2);
    m[0][2] = -s1 * c2;
    m[2][2] = c1 * c2;
    m[1][2] = s2;
    m[0][1] = c + (d * s2);
    m[1][1] = c3 * c2;
    m[2][1] = a - (b * s2);
}

void buildTransformMatrixFromEulerAngles(f32 (*m)[3], f32 angleX, f32 angleY, f32 angleZ) {
    f32 v[6];
    f32 t1;
    f32 t2;
    f32 t3;
    f32 s1, c1, s2, c2, s3, c3;
    f32 a, b, c, d;

    m[3][0] = 0.0f;
    m[3][1] = 0.0f;
    m[3][2] = 0.0f;
    t1 = angleX * 0.017453292f;
    v[1] = cosf(t1);
    v[0] = sinf(t1);
    t2 = angleY * 0.017453292f;
    v[3] = cosf(t2);
    v[2] = sinf(t2);
    t3 = angleZ * 0.017453292f;
    v[5] = cosf(t3);
    v[4] = sinf(t3);
    c1 = v[1];
    s3 = v[4];
    c2 = v[3];
    s2 = v[2];
    s1 = v[0];
    c3 = v[5];
    b = c1 * c3;
    c = c1 * s3;
    d = s1 * c3;
    a = s1 * s3;
    m[0][0] = b - (a * s2);
    m[1][0] = -s3 * c2;
    m[2][0] = d + (c * s2);
    m[0][2] = -s1 * c2;
    m[2][2] = c1 * c2;
    m[1][2] = s2;
    m[0][1] = c + (d * s2);
    m[1][1] = c3 * c2;
    m[2][1] = a - (b * s2);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/vector_angle_helpers", fake_func_800AA6C8);

INCLUDE_ASM("asm/nonmatchings/mission_overlay/vector_angle_helpers", fake_func_800AA6CC);

const u32 D_mission_overlay_800A51DC = 0x8FC20038;
