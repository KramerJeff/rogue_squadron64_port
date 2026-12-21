#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <PR/mbi.h>
#include <PR/sptask.h>
#include "../src/audio/mixer.h"
#include "../src/audio/musyx_frame.h"
#include "../src/os/os_internal.h"
#include "../src/rdram.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static u8 table[RS64_MIXER_DATA_SIZE];
static u8 *base;
static RS64TaskBlock *block;
static u16 *state;
static u8 *ai;
static u8 *samples;
static u8 *book;
static RS64Echo *echo;
static s16 *ring;
static OSTask task;

static u32 addr_of(const void *p) {
    return (u32)(uintptr_t)p;
}

static void put16(u8 *p, u16 v) {
    p[0] = (u8)(v >> 8);
    p[1] = (u8)v;
}

static s16 be16s(const u8 *p) {
    return (s16)((p[0] << 8) | p[1]);
}

static s16 left(int n) {
    return be16s(ai + n * 4);
}

static s16 right(int n) {
    return be16s(ai + n * 4 + 2);
}

static s16 clamp16(s32 x) {
    return x > 32767 ? 32767 : x < -32768 ? -32768 : (s16)x;
}

static void make_table(void) {
    static const u16 masks[8] = {0xF000, 0x0F00, 0x00F0, 0x000F, 0x0001, 0x0010, 0x0100, 0x1000};
    int i;
    memset(table, 0, sizeof(table));
    for (i = 0; i < 8; i++) {
        put16(table + i * 2, masks[i]);
        put16(table + 0x10 + i * 2, (u16)i);
    }
    for (i = 0; i < 64; i++) {
        put16(table + 0x20 + i * 8 + 2, 0x7FFF);
    }
}

static void reset(void) {
    memset(base + 0x1000, 0, 0x20000);
    block = (RS64TaskBlock *)(base + 0x1000);
    state = (u16 *)(base + 0x3000);
    ai = base + 0x4000;
    samples = base + 0x5000;
    book = base + 0x7000;
    echo = (RS64Echo *)(base + 0x7800);
    ring = (s16 *)(base + 0x8000);
    block->state = addr_of(state);
    memset(ai, 0x55, 0x300);
    memset(&task, 0, sizeof(task));
    task.t.type = M_AUDTASK;
    task.t.data_ptr = (u64 *)block;
    task.t.data_size = 1;
}

static void pcm_voice(RS64VoiceRecord *r, u32 addr, u16 count, u16 pitch) {
    r->pitch = pitch;
    r->rangeA.addr0 = addr;
    r->rangeA.len0 = (u16)(((count + 3) & ~3) * 2);
    r->source.len[0] = count;
    r->source.len[1] = 0;
    r->loopPoint = 0x4000;
    r->vol[0] = 0x40000000;
    r->vol[1] = 0x7FFF0000;
}

static int all_bytes(const u8 *p, u32 n, u8 v) {
    u32 i;
    for (i = 0; i < n; i++) {
        if (p[i] != v) {
            return 0;
        }
    }
    return 1;
}

TEST(test_silence) {
    reset();
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    CHECK(all_bytes(ai, 0x300, 0));
}

TEST(test_dc_offset_decays) {
    int n;
    int ok = 1;
    reset();
    state[0x108 / 2] = 0x1000;
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == 0x0F85 && right(n) == 0;
    }
    CHECK(ok);
    CHECK(state[0x100 / 2] == 0);
    CHECK(state[0x108 / 2] == 0x0F85);
}

TEST(test_pcm_voice) {
    int n;
    int ok = 1;
    reset();
    for (n = 0; n < 400; n++) {
        put16(samples + n * 2, 1000);
    }
    pcm_voice(&block->records[0], addr_of(samples), 400, 0x1000);
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == 500 && right(n) == 1000;
    }
    CHECK(ok);
    CHECK(state[0] == 500 && state[1] == 1000 && state[2] == 0 && state[3] == 0);
}

TEST(test_pitch_2x) {
    int n;
    int ok = 1;
    reset();
    for (n = 0; n < 400; n++) {
        put16(samples + n * 2, (u16)n);
    }
    pcm_voice(&block->records[0], addr_of(samples), 400, 0x2000);
    block->records[0].vol[0] = 0x7FFF0000;
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == 2 * n + 1;
    }
    CHECK(ok);
}

static int wrapped(int n) {
    return n < 40 ? n : 8 + (n - 40) % 32;
}

TEST(test_loop) {
    int n;
    int ok = 1;
    reset();
    for (n = 0; n < 48; n++) {
        put16(samples + n * 2, (u16)(n * 10));
    }
    pcm_voice(&block->records[0], addr_of(samples), 48, 0x1000);
    block->records[0].vol[0] = 0x7FFF0000;
    block->records[0].loopPoint = 40;
    block->records[0].loopJump = 8;
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == (wrapped(n) + 1) * 10;
    }
    CHECK(ok);
}

TEST(test_zero_length_loop_at_top_pitch) {
    int n;
    reset();
    for (n = 0; n < 16; n++) {
        put16(samples + n * 2, 0x1111);
    }
    pcm_voice(&block->records[0], addr_of(samples), 16, 0xFFFF);
    block->records[0].loopPoint = 10;
    block->records[0].loopJump = 10;
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    CHECK(!all_bytes(ai, 0x300, 0x55));
}

static s8 nibble_value(int f, int i) {
    int v = (f * 7 + i * 3) % 16;
    return (s8)(v >= 8 ? v - 16 : v);
}

static void adpcm_frames(int frames, u8 hdr) {
    int f;
    int i;
    for (f = 0; f < frames; f++) {
        u8 *pair = samples + (f / 2) * 40;
        u8 *hist = pair + (f & 1) * 4;
        u8 *data = pair + 8 + (f & 1) * 16;
        put16(hist, (u16)(f * 100 + 1));
        put16(hist + 2, (u16)-(f * 100 + 2));
        data[0] = hdr;
        for (i = 2; i < 32; i++) {
            u8 nib = (u8)(nibble_value(f, i) & 0xF);
            if (i & 1) {
                data[i / 2] |= nib;
            } else {
                data[i / 2] = (u8)(nib << 4);
            }
        }
    }
}

static void adpcm_reference(int frames, u8 hdr, const s16 *c1, const s16 *c2, s16 *out) {
    int f;
    int g;
    int i;
    int j;
    int shift = hdr & 0xF;
    for (f = 0; f < frames; f++) {
        s16 x[32];
        s16 *o = out + f * 32;
        for (i = 0; i < 32; i++) {
            s16 v = (s16)(((i < 2 ? (i == 0 ? hdr >> 4 : hdr & 0xF) : nibble_value(f, i)) & 0xF) << 12);
            if (shift != 0) {
                v = (s16)(((s32)v * (s32)(0x8000 >> (shift - 1))) >> 16);
            }
            x[i] = v;
        }
        o[0] = (s16)(f * 100 + 1);
        o[1] = (s16)-(f * 100 + 2);
        for (i = 2; i < 8; i++) {
            s32 s = c1[i - 2] * o[0] + c2[i - 2] * o[1] + 2048 * x[i];
            for (j = 2; j < i; j++) {
                s += c2[i - 1 - j] * x[j];
            }
            o[i] = clamp16(s >> 11);
        }
        for (g = 1; g < 4; g++) {
            s16 p6 = o[g * 8 - 2];
            s16 p7 = o[g * 8 - 1];
            for (i = 0; i < 8; i++) {
                s32 s = c1[i] * p6 + c2[i] * p7 + 2048 * x[g * 8 + i];
                for (j = 0; j < i; j++) {
                    s += c2[i - 1 - j] * x[g * 8 + j];
                }
                o[g * 8 + i] = clamp16(s >> 11);
            }
        }
    }
}

static void run_adpcm(const s16 *c1, const s16 *c2, u8 hdr) {
    s16 expect[7 * 32];
    RS64VoiceRecord *r;
    int n;
    int ok = 1;
    reset();
    for (n = 0; n < 8; n++) {
        put16(book + n * 2, (u16)c1[n]);
        put16(book + 16 + n * 2, (u16)c2[n]);
    }
    adpcm_frames(7, hdr);
    adpcm_reference(7, hdr, c1, c2, expect);
    r = &block->records[0];
    r->pitch = 0x1000;
    r->rangeA.addr0 = addr_of(samples);
    r->rangeA.len0 = 160;
    r->blocksA = 7;
    r->source.addr = addr_of(book);
    r->loopPoint = 0x4000;
    r->vol[0] = 0x7FFF0000;
    r->out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == expect[n + 1];
    }
    CHECK(ok);
}

TEST(test_adpcm_flat_codebook) {
    static const s16 zero[8] = {0};
    run_adpcm(zero, zero, 0x0C);
}

TEST(test_adpcm_predictor) {
    static const s16 c1[8] = {-0x100, 0x80, 0x40, 0, -0x40, 0x20, 0, 0x10};
    static const s16 c2[8] = {0x600, -0x200, 0x100, 0x80, 0, -0x80, 0x40, 0};
    run_adpcm(c1, c2, 0x0B);
}

TEST(test_echo_wraps_the_ring) {
    int n;
    int ok = 1;
    int ok_ring = 1;
    s16 x[192];
    reset();
    for (n = 0; n < 768; n++) {
        ring[n] = (s16)(n % 50 - 25);
    }
    for (n = 0; n < 192; n++) {
        x[n] = ring[(668 + n) % 768];
    }
    echo->buf = addr_of(ring);
    echo->size = 768;
    echo->taps = 1;
    echo->feedback = 0x4000;
    echo->delay[0] = 100;
    echo->gain[0] = 0x7FFF;
    echo->filter[3] = 0x7FFF;
    block->echo = addr_of(echo);
    block->echoPos = 0;
    block->records[0].out = addr_of(ai);
    CHECK(rs64_mixer_run(&task) == 0);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == x[n] && right(n) == x[n];
        ok_ring &= ring[n] == (s16)((x[n] + 1) >> 1);
    }
    CHECK(ok);
    CHECK(ok_ring);
    CHECK(ring[192] == (s16)(192 % 50 - 25));
    CHECK((s16)state[0x290 / 2] == x[188] && (s16)state[0x296 / 2] == x[191]);
}

static int stderr_lines(int (*fn)(void), int *result) {
    FILE *t = tmpfile();
    int saved = dup(2);
    int lines = 0;
    int c;
    fflush(stderr);
    dup2(fileno(t), 2);
    *result = fn();
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    rewind(t);
    while ((c = fgetc(t)) != EOF) {
        lines += c == '\n';
    }
    fclose(t);
    return lines;
}

static int run_task(void) {
    return rs64_mixer_run(&task);
}

TEST(test_bad_address_silences_the_voice) {
    int n;
    int ok = 1;
    int result;
    reset();
    for (n = 0; n < 400; n++) {
        put16(samples + n * 2, 1000);
    }
    pcm_voice(&block->records[0], 0x00001000, 400, 0x1000);
    block->records[0].vol[0] = 0x7FFF0000;
    pcm_voice(&block->records[1], addr_of(samples), 400, 0x1000);
    block->records[1].out = addr_of(ai);
    CHECK(stderr_lines(run_task, &result) == 1);
    CHECK(result == 1);
    for (n = 0; n < 192; n++) {
        ok &= left(n) == 500 && right(n) == 1000;
    }
    CHECK(ok);
    CHECK(state[0] == 0 && state[1] == 0);
    CHECK(state[4] == 500 && state[5] == 1000);
}

TEST(test_two_bad_voices_report_once) {
    int result;
    reset();
    pcm_voice(&block->records[0], 0x00001000, 400, 0x1000);
    pcm_voice(&block->records[1], 0xFFFFF000, 400, 0x1000);
    block->records[1].out = addr_of(ai);
    CHECK(stderr_lines(run_task, &result) == 1);
    CHECK(result == 1);
    CHECK(all_bytes(ai, 0x300, 0));
}

TEST(test_full_block_without_output_skips_the_ai_write) {
    RS64TaskBlock *next;
    u8 *victim = base + 0x6000;
    int n;
    int result;
    reset();
    for (n = 0; n < 400; n++) {
        put16(samples + n * 2, 1000);
    }
    for (n = 0; n < RS64_TASK_BLOCK_RECORDS; n++) {
        pcm_voice(&block->records[n], addr_of(samples), 400, 0x1000);
    }
    next = (RS64TaskBlock *)((u8 *)block + RS64_TASK_BLOCK_SIZE);
    next->state = addr_of(state);
    next->records[0].out = addr_of(ai);
    next->records[0].rangeB.addr1 = addr_of(victim);
    memset(victim, 0x77, 0x300);
    task.t.data_size = 2;
    CHECK(stderr_lines(run_task, &result) == 1);
    CHECK(result == 1);
    CHECK(all_bytes(victim, 0x300, 0x77));
    CHECK(!all_bytes(ai, 0x300, 0x55));
}

static u32 writes_seen;
static u32 ai_written;

static void count_write(u32 addr, u32 size) {
    writes_seen++;
    if (addr == addr_of(ai) && size == 0x300) {
        ai_written++;
    }
}

TEST(test_install_runs_audio_tasks) {
    int n;
    reset();
    for (n = 0; n < 400; n++) {
        put16(samples + n * 2, 1000);
    }
    pcm_voice(&block->records[0], addr_of(samples), 400, 0x1000);
    block->records[0].out = addr_of(ai);
    rs64_audio_task_hook = NULL;
    rs64_mixer_install();
    CHECK(rs64_audio_task_hook != NULL);
    rs64_mixer_set_write_hook(count_write);
    if (rs64_audio_task_hook != NULL) {
        rs64_audio_task_hook(&task);
    }
    rs64_mixer_set_write_hook(NULL);
    CHECK(left(0) == 500 && right(191) == 1000);
    CHECK(ai_written == 1);
    CHECK(writes_seen >= 3);
}

int main(void) {
    base = rs64_rdram_base();
    make_table();
    rs64_mixer_set_data(table);
    return rs64_test_run();
}
