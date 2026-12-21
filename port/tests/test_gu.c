#include "PR/ultratypes.h"
#include "PR/gbi.h"
#include "PR/gu.h"
#include <math.h>
#include <stdio.h>

#include "rs64_test.h"

static float elem(Mtx *m, int i, int j) {
    u32 *w = (u32 *)m;
    u32 hi = (u32)w[i * 2 + j / 2];
    u32 lo = (u32)w[8 + i * 2 + j / 2];
    u32 v = (j & 1) ? ((hi << 16) | (lo & 0xFFFF)) : ((hi & 0xFFFF0000) | (lo >> 16));
    return (s32)v / 65536.0f;
}

static int near_eq(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

TEST(scale_concat_and_perspective) {
    Mtx a, b, c;
    u16 norm = 0;
    int i, j;

    check(sizeof(Mtx) == 64, "Mtx is 64 bytes");
    guScale(&a, 2.0f, 3.0f, -0.5f);
    check(((u32 *)&a)[0] == 0x00020000u, "scale packs the integer halves");
    check(((u32 *)&a)[13] == 0x80000000u, "scale packs the fraction halves");
    check(near_eq(elem(&a, 0, 0), 2.0f) && near_eq(elem(&a, 1, 1), 3.0f), "scale x and y");
    check(near_eq(elem(&a, 2, 2), -0.5f) && near_eq(elem(&a, 3, 3), 1.0f), "scale z and w");
    check(near_eq(elem(&a, 0, 1), 0.0f) && near_eq(elem(&a, 3, 0), 0.0f), "scale off-diagonal zero");

    guScale(&b, 0.5f, 2.0f, 4.0f);
    guMtxCatL(&a, &b, &c);
    check(near_eq(elem(&c, 0, 0), 1.0f) && near_eq(elem(&c, 1, 1), 6.0f), "cat x and y");
    check(near_eq(elem(&c, 2, 2), -2.0f) && near_eq(elem(&c, 3, 3), 1.0f), "cat z and w");

    guPerspective(&a, &norm, 90.0f, 1.0f, 1.0f, 3.0f, 1.0f);
    check(near_eq(elem(&a, 0, 0), 1.0f) && near_eq(elem(&a, 1, 1), 1.0f), "perspective focal terms");
    check(near_eq(elem(&a, 2, 2), -2.0f) && near_eq(elem(&a, 2, 3), -1.0f), "perspective depth terms");
    check(near_eq(elem(&a, 3, 2), -3.0f) && near_eq(elem(&a, 3, 3), 0.0f), "perspective w terms");
    check(norm == 32768, "perspective normal");

    guPerspective(&a, &norm, 90.0f, 2.0f, 0.5f, 1.0f, 2.0f);
    check(near_eq(elem(&a, 0, 0), 1.0f) && near_eq(elem(&a, 1, 1), 2.0f), "perspective aspect and scale");
    check(norm == 65535, "perspective normal for a near far sum of 2 or less");

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            if (!((i == 0 && j == 0) || (i == 1 && j == 1) || (i == 2 && j >= 2) || (i == 3 && j == 2))) {
                check(near_eq(elem(&a, i, j), 0.0f), "perspective zero terms");
            }
        }
    }
}
