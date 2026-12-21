#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/audio/musyx_cpu_mix.h"

u16 D_main_800A1790[256];
s32 D_main_800A1990[1424];

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

#define LOW_BASE 0x30000000u

static s16 *src16;
static u8 *src8;
static u16 *out;

static u32 addr(const void *p) {
    return (u32)(uintptr_t)p;
}

static int same(const u16 *got, const u16 *want, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            fprintf(stderr, "  index %d: got %d, want %d\n", i, (s16)got[i], (s16)want[i]);
            return 0;
        }
    }
    return 1;
}

static void job_init(RS64MixJob *job, const void *src, u32 count, u32 step, s32 scale, u32 end, u32 loop) {
    memset(job, 0, sizeof(*job));
    job->src = addr(src);
    job->dst = addr(out);
    job->count = count;
    job->step = step;
    job->scale = scale;
    job->end = end;
    job->loop = loop;
    memset(out, 0x5A, 40 * sizeof(u16));
}

TEST(test_zero) {
    memset(out, 0x5A, 40 * sizeof(u16));
    zeroAudioBufferWords(out, 8);
    CHECK(out[0] == 0 && out[15] == 0);
    CHECK(out[16] == 0x5A5A);
}

TEST(test_copy_s16) {
    RS64MixJob job;
    static const u16 looped[8] = {1, 2, 3, 4, 5, 2, 3, 4};
    static const u16 held[8] = {1, 2, 3, 4, 5, 5, 5, 5};
    int i;
    for (i = 0; i < 5; i++) {
        src16[i] = (s16)(i + 1);
    }
    job_init(&job, src16, 8, 0, 0, addr(&src16[5]), addr(&src16[1]));
    copyVoiceSamplesS16(&job);
    CHECK(same(out, looped, 8));
    CHECK(out[8] == 0x5A5A);
    job_init(&job, src16, 8, 0, 0, addr(&src16[5]), 0);
    copyVoiceSamplesS16(&job);
    CHECK(same(out, held, 8));
}

TEST(test_copy_lut) {
    RS64MixJob job;
    static const u16 looped[8] = {10, 20, 30, 20, 30, 20, 30, 20};
    int i;
    for (i = 0; i < 3; i++) {
        src8[i] = (u8)(i + 1);
    }
    job_init(&job, src8, 8, 0, 0, addr(&src8[3]), addr(&src8[1]));
    copyVoiceSamplesLut(&job);
    CHECK(same(out, looped, 8));
}

static void ramp16(void) {
    int i;
    for (i = 0; i < 64; i++) {
        src16[i] = (s16)(i * 100);
    }
}

static void ramp8(void) {
    int i;
    for (i = 0; i < 64; i++) {
        src8[i] = (u8)i;
    }
}

TEST(test_point_table) {
    RS64MixJob job;
    RS64MixState st;
    static const u16 ramp[8] = {0, 50, 100, 150, 200, 250, 300, 350};
    static const u16 ended[16] = {0, 50, 100, 150, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    static const u16 looped[8] = {0, 50, 100, 150, 200, 150, 100, 150};
    ramp16();
    memset(&st, 0, sizeof(st));
    st.first = 1;
    job_init(&job, src16, 8, 0x80000000u, 0x4000, addr(&src16[40]), 0);
    resampleVoicePointTableSamples(&job, &st);
    CHECK(same(out, ramp, 8));
    CHECK(st.acc == (400 << 15));
    CHECK(st.delta == 100 * 0x4000);
    CHECK(st.next == 500);
    CHECK(st.frac == 0);
    CHECK(out[8] == 0x5A5A);
    job_init(&job, src16, 8, 0x80000000u, 0x4000, addr(&src16[40]), 0);
    st.first = 0;
    resampleVoicePointTableSamples(&job, &st);
    CHECK(out[0] == 400 && out[1] == 450);
    memset(&st, 0, sizeof(st));
    st.first = 1;
    job_init(&job, src16, 16, 0x80000000u, 0x4000, addr(&src16[2]) + 1, 0);
    resampleVoicePointTableSamples(&job, &st);
    CHECK(same(out, ended, 16));
    CHECK(out[16] == 0x5A5A);
    memset(&st, 0, sizeof(st));
    st.first = 1;
    job_init(&job, src16, 8, 0x80000000u, 0x4000, addr(&src16[2]) + 1, addr(&src16[1]));
    resampleVoicePointTableSamples(&job, &st);
    CHECK(same(out, looped, 8));
}

TEST(test_lut) {
    RS64MixJob job;
    RS64MixState st;
    static const u16 ended[16] = {10, 15, 20, 25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    src8[0] = 1;
    src8[1] = 2;
    src8[2] = 3;
    memset(&st, 0, sizeof(st));
    job_init(&job, src8, 16, 0x80000000u, 0x4000, addr(&src8[3]), 0);
    resampleVoiceLutSamples(&job, &st, 1);
    CHECK(same(out, ended, 16));
    CHECK(out[16] == 0x5A5A);
    CHECK(st.acc == (30 << 15));
    CHECK(st.delta == 10 * 0x4000);
    CHECK(st.next == 30);
    CHECK(st.frac == 0);
}

TEST(test_constant) {
    RS64MixJob job;
    RS64MixState st;
    static const u16 ramp[8] = {0, 50, 100, 150, 200, 250, 300, 350};
    static const u16 ended[8] = {0, 50, 100, 75, 0, 0, 0, 0};
    ramp16();
    memset(&st, 0, sizeof(st));
    job_init(&job, src16, 8, 0x80000000u, 0, addr(&src16[40]), 0);
    resampleVoiceConstantSamples(&job, &st, 1);
    CHECK(same(out, ramp, 8));
    CHECK(st.frac == 0);
    job_init(&job, src16, 8, 0x80000000u, 0, addr(&src16[2]), 0);
    resampleVoiceConstantSamples(&job, &st, 1);
    CHECK(same(out, ended, 8));
}

TEST(test_packed) {
    RS64MixJob job;
    RS64MixState st;
    static const u16 ramp[8] = {0, 5, 10, 15, 20, 25, 30, 35};
    static const u16 ended[8] = {0, 5, 10, 15, 0, 0, 0, 0};
    ramp8();
    memset(&st, 0, sizeof(st));
    job_init(&job, src8, 8, 0x80000000u, 0, addr(&src8[40]), 0);
    resampleVoiceLutSamplesPacked(&job, &st, 1);
    CHECK(same(out, ramp, 8));
    job_init(&job, src8, 8, 0x80000000u, 0, addr(&src8[2]), 0);
    resampleVoiceLutSamplesPacked(&job, &st, 1);
    CHECK(same(out, ended, 8));
}

int main(void) {
    int i;
    u8 *low = mmap((void *)(uintptr_t)LOW_BASE, 0x1000, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (low != (u8 *)(uintptr_t)LOW_BASE) {
        fprintf(stderr, "SKIP: cannot map low memory\n");
        return 77;
    }
    src16 = (s16 *)low;
    src8 = low + 0x100;
    out = (u16 *)(low + 0x200);
    for (i = 0; i < 256; i++) {
        D_main_800A1790[i] = (u16)(i * 10);
    }
    return rs64_test_run();
}
