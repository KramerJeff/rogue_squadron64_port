#include <stdlib.h>
#include <string.h>

#include "PR/ultratypes.h"
#include "../src/audio/resample.h"

#include "rs64_test.h"

static s16 mem[RS64_DMEM_HALVES];
static u32 seed = 12345;

static u32 next(void) {
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static s16 any16(void) {
    static const s16 edges[] = {-32768, -32767, -1, 0, 1, 32767, 0x4000, -0x4000};
    u32 r = next();
    if ((r & 7) == 0) {
        return edges[(r >> 3) & 7];
    }
    return (s16)(r >> 4);
}

static s16 clamp16(s64 x) {
    return x > 32767 ? 32767 : x < -32768 ? -32768 : (s16)x;
}

static s16 vmulf(s16 a, s16 b) {
    return clamp16(((s64)a * b * 2 + 0x8000) >> 16);
}

static s16 reference_resample(u16 sample, u16 filter) {
    s16 p[4];
    int k;
    for (k = 0; k < 4; k++) {
        p[k] = vmulf(mem[((sample >> 1) + k) & 0x7FF], mem[((filter >> 1) + k) & 0x7FF]);
    }
    return clamp16((s32)clamp16((s32)p[0] + p[1]) + clamp16((s32)p[2] + p[3]));
}

static s16 reference_mix(s16 *bus, s16 in, s16 vol) {
    s64 acc = (s64)in * vol * 2 + 0x8000;
    s16 product = clamp16(acc >> 16);
    acc += (s64)*bus << 16;
    *bus = clamp16(acc >> 16);
    return product;
}

static void fill(void) {
    int i;
    for (i = 0; i < RS64_DMEM_HALVES; i++) {
        mem[i] = any16();
    }
}

static u16 any_addr(void) {
    u32 r = next();
    if ((r & 3) == 0) {
        return (u16)(0xFF8 + ((r >> 2) & 7) * 2);
    }
    return (u16)((r >> 2) & 0xFFFE);
}

TEST(resample_matches_reference) {
    int round;
    int bad_scalar = 0;
    int bad_fast = 0;
    for (round = 0; round < 20000; round++) {
        u16 sample[8];
        u16 filter[8];
        s16 want[8];
        s16 scalar[8];
        s16 fast[8];
        int l;
        if (round % 500 == 0) {
            fill();
        }
        for (l = 0; l < 8; l++) {
            sample[l] = any_addr();
            filter[l] = any_addr();
            want[l] = reference_resample(sample[l], filter[l]);
        }
        rs64_resample_scalar(mem, sample, filter, scalar);
        rs64_resample(mem, sample, filter, fast);
        bad_scalar += memcmp(want, scalar, sizeof(want)) != 0;
        bad_fast += memcmp(want, fast, sizeof(want)) != 0;
    }
    CHECK(bad_scalar == 0);
    CHECK(bad_fast == 0);
}

TEST(mix_matches_reference) {
    int round;
    int bad_scalar = 0;
    int bad_fast = 0;
    for (round = 0; round < 20000; round++) {
        s16 in[8];
        s16 vol[8];
        s16 want[8];
        s16 scalar[8];
        s16 fast[8];
        s16 want_product = 0;
        s16 scalar_product;
        s16 fast_product;
        int l;
        for (l = 0; l < 8; l++) {
            in[l] = any16();
            vol[l] = any16();
            want[l] = any16();
        }
        memcpy(scalar, want, sizeof(want));
        memcpy(fast, want, sizeof(want));
        for (l = 0; l < 8; l++) {
            want_product = reference_mix(&want[l], in[l], vol[l]);
        }
        scalar_product = rs64_mix_scalar(scalar, in, vol);
        fast_product = rs64_mix(fast, in, vol);
        bad_scalar += memcmp(want, scalar, sizeof(want)) != 0 || scalar_product != want_product;
        bad_fast += memcmp(want, fast, sizeof(want)) != 0 || fast_product != want_product;
    }
    CHECK(bad_scalar == 0);
    CHECK(bad_fast == 0);
}

TEST(extremes_saturate_the_same_way) {
    u16 sample[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    u16 filter[8] = {8, 8, 8, 8, 8, 8, 8, 8};
    s16 scalar[8];
    s16 fast[8];
    s16 in[8];
    s16 vol[8];
    s16 bus_a[8];
    s16 bus_b[8];
    int i;
    for (i = 0; i < 8; i++) {
        mem[i] = -32768;
        in[i] = -32768;
        vol[i] = -32768;
        bus_a[i] = 32767;
        bus_b[i] = 32767;
    }
    rs64_resample_scalar(mem, sample, filter, scalar);
    rs64_resample(mem, sample, filter, fast);
    CHECK(scalar[0] == 32767);
    CHECK(memcmp(scalar, fast, sizeof(fast)) == 0);
    CHECK(rs64_mix_scalar(bus_a, in, vol) == 32767);
    CHECK(rs64_mix(bus_b, in, vol) == 32767);
    CHECK(bus_a[0] == 32767 && memcmp(bus_a, bus_b, sizeof(bus_a)) == 0);
}
