#include "resample.h"

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define RS64_NEON 1
#endif

#define HALF_MASK (RS64_DMEM_HALVES - 1)

static s16 clamp16(s32 x) {
    return x > 32767 ? 32767 : x < -32768 ? -32768 : (s16)x;
}

static s16 vmulf(s16 a, s16 b) {
    return clamp16((s32)(((s64)a * b * 2 + 0x8000) >> 16));
}

void rs64_resample_scalar(const s16 *mem, const u16 *sample, const u16 *filter, s16 *out) {
    int l;
    for (l = 0; l < 8; l++) {
        u32 s = sample[l] >> 1;
        u32 f = filter[l] >> 1;
        s16 p[4];
        int k;
        for (k = 0; k < 4; k++) {
            p[k] = vmulf(mem[(s + k) & HALF_MASK], mem[(f + k) & HALF_MASK]);
        }
        out[l] = clamp16((s32)clamp16((s32)p[0] + p[1]) + clamp16((s32)p[2] + p[3]));
    }
}

s16 rs64_mix_scalar(s16 *bus, const s16 *in, const s16 *vol) {
    s16 product = 0;
    int l;
    for (l = 0; l < 8; l++) {
        s32 r = ((s32)in[l] * vol[l] + 0x4000) >> 15;
        product = clamp16(r);
        bus[l] = clamp16(bus[l] + r);
    }
    return product;
}

#ifdef RS64_NEON
static int in_range(const u16 *a) {
    int l;
    for (l = 0; l < 8; l++) {
        if ((a[l] >> 1) + 3 > HALF_MASK) {
            return 0;
        }
    }
    return 1;
}

static int16x8_t pair(const s16 *mem, const u16 *sample, const u16 *filter) {
    int16x8_t s = vcombine_s16(vld1_s16(mem + (sample[0] >> 1)), vld1_s16(mem + (sample[1] >> 1)));
    int16x8_t f = vcombine_s16(vld1_s16(mem + (filter[0] >> 1)), vld1_s16(mem + (filter[1] >> 1)));
    return vqrdmulhq_s16(s, f);
}

void rs64_resample(const s16 *mem, const u16 *sample, const u16 *filter, s16 *out) {
    int16x8_t q0;
    int16x8_t q1;
    int16x8_t q2;
    int16x8_t q3;
    int16x8_t a;
    int16x8_t b;
    if (!in_range(sample) || !in_range(filter)) {
        rs64_resample_scalar(mem, sample, filter, out);
        return;
    }
    q0 = pair(mem, sample, filter);
    q1 = pair(mem, sample + 2, filter + 2);
    q2 = pair(mem, sample + 4, filter + 4);
    q3 = pair(mem, sample + 6, filter + 6);
    a = vqaddq_s16(vuzp1q_s16(q0, q1), vuzp2q_s16(q0, q1));
    b = vqaddq_s16(vuzp1q_s16(q2, q3), vuzp2q_s16(q2, q3));
    vst1q_s16(out, vqaddq_s16(vuzp1q_s16(a, b), vuzp2q_s16(a, b)));
}

s16 rs64_mix(s16 *bus, const s16 *in, const s16 *vol) {
    int16x8_t d = vld1q_s16(bus);
    int16x8_t x = vld1q_s16(in);
    int16x8_t v = vld1q_s16(vol);
    int32x4_t lo = vrshrq_n_s32(vmull_s16(vget_low_s16(x), vget_low_s16(v)), 15);
    int32x4_t hi = vrshrq_n_s32(vmull_high_s16(x, v), 15);
    vst1q_s16(bus, vcombine_s16(vqmovn_s32(vaddw_s16(lo, vget_low_s16(d))), vqmovn_s32(vaddw_high_s16(hi, d))));
    return vget_lane_s16(vqmovn_s32(hi), 3);
}
#else
void rs64_resample(const s16 *mem, const u16 *sample, const u16 *filter, s16 *out) {
    rs64_resample_scalar(mem, sample, filter, out);
}

s16 rs64_mix(s16 *bus, const s16 *in, const s16 *vol) {
    return rs64_mix_scalar(bus, in, vol);
}
#endif
