#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "mixer.h"
#include "../os/os_internal.h"
#include "../perf.h"
#include "../rdram.h"

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "the mixer assumes a little-endian host"
#endif

#define DMEM_SIZE 0x1000
#define DMEM_MASK 0xFFF
#define BLOCK_SIZE 0xA10
#define BLOCK_HEADER 0x10
#define BLOCK_RECORDS 32
#define RECORD_SIZE 0x50
#define STATE_SIZE 0x298
#define ECHO_SIZE 0x48
#define MAX_TAPS 8
#define MAX_REGIONS 16

#define D_HEADER 0x340
#define D_ECHO_POS 0x342
#define D_MASK 0x344
#define D_STATE 0x348
#define D_ECHO 0x34C
#define D_RECORD_A 0x350
#define D_RECORD_B 0x3A0
#define D_LEFT 0x3F0
#define D_RIGHT 0x570
#define D_CHANNELS 0x6F0
#define D_OUTPUT 0x6F0
#define D_ECHO_STATE 0x6F0
#define D_SECOND 0x6F0
#define D_TAPS 0x740
#define D_TAP_READ 0x8C0
#define D_DECODE_END 0xAF0
#define D_HISTORY 0xC30
#define D_MIXER 0xCB0
#define D_SURROUND 0xCC0
#define D_ECHO_FILTER 0xE40
#define D_ECHO_SEND 0xE50
#define D_VOICE_COUNT 0xE48
#define D_RECORD_SLOT 0xE49
#define D_DECODE_START 0xE4A
#define D_BLOCK 0xE4C
#define D_TASK 0xFC0
#define D_LANE_INDEX 0x10
#define D_FILTER 0x20
#define D_CODEBOOK 0x220
#define D_ADDRESSES 0x320

#define SECOND_INDEX 0x378
#define FOLD_DECAY 0xF850

enum { REGION_HALVES, REGION_BLOCKS, REGION_ECHO };

typedef struct Region {
    u32 start;
    u32 size;
    int kind;
} Region;

typedef struct Field {
    u8 offset;
    u8 width;
} Field;

static const Field header_fields[] = {{0x00, 2}, {0x02, 2}, {0x04, 4}, {0x08, 4}, {0x0C, 4}};

static const Field record_fields[] = {
    {0x00, 4}, {0x04, 4}, {0x08, 4}, {0x0C, 4}, {0x10, 4}, {0x14, 4}, {0x18, 4}, {0x1C, 4},
    {0x20, 2}, {0x22, 2}, {0x24, 4}, {0x28, 4}, {0x2C, 2}, {0x2E, 2}, {0x30, 4}, {0x34, 4},
    {0x38, 2}, {0x3A, 2}, {0x44, 4}, {0x48, 2}, {0x4A, 2}, {0x4C, 2}, {0x4E, 2},
};

static const Field echo_fields[] = {
    {0x00, 4}, {0x04, 4}, {0x08, 2}, {0x0A, 2}, {0x0C, 4}, {0x10, 4}, {0x14, 4}, {0x18, 4},
    {0x1C, 4}, {0x20, 4}, {0x24, 4}, {0x28, 4}, {0x2C, 2}, {0x2E, 2}, {0x30, 2}, {0x32, 2},
    {0x34, 2}, {0x36, 2}, {0x38, 2}, {0x3A, 2}, {0x3C, 2}, {0x3E, 2}, {0x40, 2}, {0x42, 2},
    {0x44, 2}, {0x46, 2},
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

int rs64_image_bounds(uintptr_t *first, uintptr_t *last);

static u8 dmem[DMEM_SIZE];
static u8 ucode_data[RS64_MIXER_DATA_SIZE];
static int have_data;
static Region regions[MAX_REGIONS];
static int region_count;
static int reported;
static void (*write_hook)(u32 addr, u32 size);
static void (*previous_hook)(OSTask *task);

static s16 clamp16(s64 x) {
    return x > 32767 ? 32767 : x < -32768 ? -32768 : (s16)x;
}

static s64 sext48(s64 x) {
    return (s64)((u64)x << 16) >> 16;
}

static u16 sat_low(s64 acc) {
    s64 h = acc >> 16;
    return h < -32768 ? 0 : h > 32767 ? 0xFFFF : (u16)acc;
}

static s16 vmulf(s16 a, s16 b) {
    return clamp16(((s64)a * b * 2 + 0x8000) >> 16);
}

static s16 clamp_word(u16 hi, u16 lo) {
    return clamp16((s32)(((u32)hi << 16) | lo));
}

static u8 rd8(u32 a) {
    return dmem[a & DMEM_MASK];
}

static u16 rd16(u32 a) {
    return (u16)((dmem[a & DMEM_MASK] << 8) | dmem[(a + 1) & DMEM_MASK]);
}

static s16 rds(u32 a) {
    return (s16)rd16(a);
}

static u32 rd32(u32 a) {
    return ((u32)rd16(a) << 16) | rd16(a + 2);
}

static void wr16(u32 a, u16 v) {
    dmem[a & DMEM_MASK] = (u8)(v >> 8);
    dmem[(a + 1) & DMEM_MASK] = (u8)v;
}

static void wr32(u32 a, u32 v) {
    wr16(a, (u16)(v >> 16));
    wr16(a + 2, (u16)v);
}

static void report(const char *what, u32 addr, u32 size) {
    if (reported) {
        return;
    }
    reported = 1;
    fprintf(stderr, "audio mixer: %s %08X+%X; that part of the task is silent\n", what, addr, size);
}

static u8 *host(u32 addr, u32 size) {
    uintptr_t base = (uintptr_t)rs64_rdram_base();
    uintptr_t end = (uintptr_t)rs64_rdram_end();
    uintptr_t image;
    uintptr_t first;
    uintptr_t last;
    if ((u64)addr + size > 0x100000000ULL) {
        return NULL;
    }
    if (addr >= base && (uintptr_t)addr + size <= end) {
        return (u8 *)(uintptr_t)addr;
    }
    if (rs64_image_bounds(&first, &last) != 0) {
        return NULL;
    }
    image = (first >> 16 >> 16 << 16 << 16) | addr;
    if (image >= first && image + size <= last + 1) {
        return (u8 *)image;
    }
    return NULL;
}

static u32 field_byte(const Field *fields, u32 count, u32 off) {
    u32 i;
    for (i = 0; i < count; i++) {
        u32 s = fields[i].offset;
        u32 w = fields[i].width;
        if (off >= s && off < s + w) {
            return s + (w - 1 - (off - s));
        }
    }
    return off;
}

static u32 block_byte(u32 start, u32 off) {
    u32 b = off % BLOCK_SIZE;
    u32 block = start + off - b;
    u32 ro;
    u32 record;
    if (b < BLOCK_HEADER) {
        return block + field_byte(header_fields, COUNT(header_fields), b);
    }
    ro = (b - BLOCK_HEADER) % RECORD_SIZE;
    record = block + b - ro;
    if (ro >= 0x40 && ro < 0x44) {
        if (*host(record + 0x3C, 1) != 0) {
            return record + 0x40 + (3 - (ro - 0x40));
        }
        return record + (ro ^ 1);
    }
    return record + field_byte(record_fields, COUNT(record_fields), ro);
}

static u8 *native_byte(u32 addr) {
    int i;
    for (i = 0; i < region_count; i++) {
        const Region *r = &regions[i];
        u32 off = addr - r->start;
        if (off >= r->size) {
            continue;
        }
        switch (r->kind) {
        case REGION_HALVES:
            return host(r->start + (off ^ 1), 1);
        case REGION_BLOCKS:
            return host(block_byte(r->start, off), 1);
        case REGION_ECHO:
            return host(r->start + field_byte(echo_fields, COUNT(echo_fields), off), 1);
        }
    }
    return host(addr, 1);
}

static void add_region(u32 start, u32 size, int kind) {
    int i;
    if (host(start, size) == NULL) {
        report("task state outside memory at", start, size);
        return;
    }
    for (i = 0; i < region_count; i++) {
        if (regions[i].start == start) {
            return;
        }
    }
    if (region_count < MAX_REGIONS) {
        regions[region_count].start = start;
        regions[region_count].size = size;
        regions[region_count].kind = kind;
        region_count++;
    }
}

static u32 native32(u32 addr) {
    u32 v;
    memcpy(&v, host(addr, 4), 4);
    return v;
}

static int collect_regions(u32 data_ptr, u32 blocks) {
    u64 total = (u64)blocks * BLOCK_SIZE;
    u32 b;
    region_count = 0;
    if (total > 0xFFFFFFFFULL || host(data_ptr, (u32)total) == NULL) {
        report("task data outside memory at", data_ptr, (u32)total);
        return -1;
    }
    add_region(data_ptr, (u32)total, REGION_BLOCKS);
    for (b = 0; b < blocks; b++) {
        u32 header = data_ptr + b * BLOCK_SIZE;
        u32 state = native32(header + 8);
        u32 echo = native32(header + 12);
        if (state != 0) {
            add_region(state, STATE_SIZE, REGION_HALVES);
        }
        if (echo != 0 && host(echo, ECHO_SIZE) != NULL) {
            u32 ring = native32(echo);
            u32 len = native32(echo + 4);
            add_region(echo, ECHO_SIZE, REGION_ECHO);
            if (ring != 0 && len < 0x80000000u) {
                add_region(ring, len * 2, REGION_HALVES);
            }
        }
    }
    return 0;
}

static u32 dma_size(u32 len) {
    u32 n = len + 1;
    return n > DMEM_SIZE ? DMEM_SIZE : n;
}

static void dmem_zero(u32 mem, u32 n) {
    u32 i;
    for (i = 0; i < n; i++) {
        dmem[(mem + i) & DMEM_MASK] = 0;
    }
}

static void dma_read(u32 mem, u32 dram, u32 len) {
    u32 n = dma_size(len);
    u32 a = dram & ~7u;
    u32 i;
    if (n == 0) {
        return;
    }
    if (host(a, n) == NULL) {
        report("read outside memory at", a, n);
        dmem_zero(mem, n);
        return;
    }
    for (i = 0; i < n; i++) {
        dmem[(mem + i) & DMEM_MASK] = *native_byte(a + i);
    }
}

static void dma_write(u32 mem, u32 dram, u32 len) {
    u32 n = dma_size(len);
    u32 a = dram & ~7u;
    u32 i;
    if (host(a, n) == NULL) {
        report("write outside memory at", a, n);
        return;
    }
    for (i = 0; i < n; i++) {
        *native_byte(a + i) = dmem[(mem + i) & DMEM_MASK];
    }
    if (write_hook != NULL) {
        write_hook(a, n);
    }
}

static void fold_finished_voices(void) {
    u32 mask;
    int lane;
    dma_read(D_CHANNELS, rd32(D_STATE), 0xFF);
    mask = rd32(D_MASK);
    for (lane = 0; lane < 4; lane++) {
        s64 acc = rd16(D_MIXER + 8 + lane * 2) + ((s64)rds(D_MIXER + lane * 2) << 16);
        int c;
        u16 mid;
        u16 low;
        for (c = 0; c < 32; c++) {
            if (mask & (1u << c)) {
                acc = sext48(acc + rds(D_CHANNELS + c * 8 + lane * 2));
            }
        }
        mid = (u16)(acc >> 16);
        low = (u16)acc;
        acc = ((u32)low * FOLD_DECAY) >> 16;
        acc = sext48(acc + (s64)(s16)mid * FOLD_DECAY);
        wr16(D_MIXER + lane * 2, (u16)clamp16(acc >> 16));
        wr16(D_MIXER + 8 + lane * 2, sat_low(acc));
    }
}

static void seed_echo_send(void) {
    s16 c = clamp_word(rd16(D_MIXER + 6), rd16(D_MIXER + 0xE));
    int i;
    for (i = 0; i < 192; i++) {
        wr16(D_ECHO_SEND + i * 2, (u16)c);
    }
}

static void fold_surround_bus(void) {
    s16 c = clamp_word(rd16(D_MIXER + 4), rd16(D_MIXER + 0xC));
    int i;
    for (i = 0; i < 192; i++) {
        s16 e = rds(D_SURROUND + i * 2);
        wr16(D_SURROUND + i * 2, 0);
        wr16(D_LEFT + i * 2, (u16)clamp16((s32)e + c));
        wr16(D_RIGHT + i * 2, (u16)clamp16(-(s32)e - c));
    }
}

static void interleave(void) {
    s16 cl = clamp_word(rd16(D_MIXER + 0), rd16(D_MIXER + 8));
    s16 cr = clamp_word(rd16(D_MIXER + 2), rd16(D_MIXER + 0xA));
    int i;
    for (i = 0; i < 192; i++) {
        wr16(D_OUTPUT + i * 4, (u16)clamp16((s32)rds(D_LEFT + i * 2) + cl));
        wr16(D_OUTPUT + i * 4 + 2, (u16)clamp16((s32)rds(D_RIGHT + i * 2) + cr));
    }
}

static s16 adpcm_out(s64 sum) {
    s32 s = (s32)(u32)(u64)sum;
    return clamp16(((s64)s * 32) >> 16);
}

static void decode_frame(u32 data, u32 hist, u32 out) {
    u8 hdr = rd8(data);
    u32 book = D_CODEBOOK + ((u32)(hdr & 0xF0) << 1);
    s32 shift = (s32)(hdr & 0xF) - 1;
    u16 scale = (u16)(0x8000u >> (shift & 31));
    s16 x[32];
    s16 c1[8];
    s16 c2[8];
    s16 o[32];
    s16 h0 = rds(hist);
    s16 h1 = rds(hist + 2);
    int i;
    int j;
    int g;
    for (i = 0; i < 32; i++) {
        u8 byte = rd8(data + i / 2);
        u8 nib = (i & 1) ? byte & 0xF : byte >> 4;
        x[i] = (s16)(u16)(nib << 12);
        if (shift >= 0) {
            x[i] = (s16)(((s32)x[i] * (s32)scale) >> 16);
        }
    }
    for (i = 0; i < 8; i++) {
        c1[i] = rds(book + i * 2);
        c2[i] = rds(book + 16 + i * 2);
    }
    o[0] = adpcm_out(2048 * (s64)h0);
    o[1] = adpcm_out(2048 * (s64)h1);
    for (i = 2; i < 8; i++) {
        s64 sum = (s64)c1[i - 2] * h0 + (s64)c2[i - 2] * h1 + 2048 * (s64)x[i];
        for (j = 2; j < i; j++) {
            sum += (s64)c2[i - 1 - j] * x[j];
        }
        o[i] = adpcm_out(sum);
    }
    for (g = 1; g < 4; g++) {
        s16 p6 = o[g * 8 - 2];
        s16 p7 = o[g * 8 - 1];
        const s16 *y = x + g * 8;
        for (i = 0; i < 8; i++) {
            s64 sum = (s64)c1[i] * p6 + (s64)c2[i] * p7 + 2048 * (s64)y[i];
            for (j = 0; j < i; j++) {
                sum += (s64)c2[i - 1 - j] * y[j];
            }
            o[g * 8 + i] = adpcm_out(sum);
        }
    }
    for (i = 0; i < 32; i++) {
        wr16(out + i * 2, (u16)o[i]);
    }
}

static void decode_adpcm(u32 skip, u32 frames, u32 in, u32 out) {
    u32 data = in + 8;
    u32 hist = in;
    int odd = 0;
    if (skip != 0) {
        data += 0x10;
        hist += 4;
        odd = 1;
    }
    while (frames-- != 0) {
        decode_frame(data, hist, out);
        odd ^= 1;
        if (!odd) {
            data += 8;
            hist += 0x20;
        }
        data += 0x10;
        hist += 4;
        out += 0x40;
    }
}

static void ramp(u32 start, u32 step, u16 *lo, s16 *hi) {
    u16 step_lo = (u16)step;
    s16 step_hi = (s16)(step >> 16);
    int l;
    for (l = 0; l < 8; l++) {
        s16 idx = rds(D_LANE_INDEX + l * 2);
        s64 acc = (s32)((s32)step_lo * idx);
        u16 low = (u16)acc;
        s16 high;
        u32 sum;
        acc = sext48(acc + ((s64)(step_hi * idx) << 16));
        high = clamp16(acc >> 16);
        sum = (u32)low + (u16)start;
        lo[l] = (u16)sum;
        hi[l] = clamp16((s32)high + (s16)(start >> 16) + (s32)(sum >> 16));
    }
}

static s16 wrap(s16 pos, s16 end, s16 loop) {
    s16 d = clamp16((s32)pos - end);
    d = clamp16((s32)d + loop);
    return pos < end ? pos : d;
}

static void addresses(const s16 *pos, const u16 *frac, u16 *sample, u16 *filter) {
    int l;
    for (l = 0; l < 8; l++) {
        u32 phase = ((u32)frac[l] * 0x40) >> 16;
        sample[l] = (u16)((u16)pos[l] * 2);
        filter[l] = (u16)(D_FILTER + phase * 8);
        wr16(D_ADDRESSES + l * 2, sample[l]);
        wr16(D_ADDRESSES + 0x10 + l * 2, filter[l]);
    }
}

static s16 resample(u16 sample, u16 filter) {
    s16 p[4];
    int k;
    for (k = 0; k < 4; k++) {
        p[k] = vmulf(rds(sample + k * 2), rds(filter + k * 2));
    }
    return clamp16((s32)clamp16((s32)p[0] + p[1]) + clamp16((s32)p[2] + p[3]));
}

static s16 mix(u32 addr, s16 sample, s16 vol) {
    s64 acc = (s64)sample * vol * 2 + 0x8000;
    s16 product = clamp16(acc >> 16);
    acc += (s64)rds(addr) << 16;
    wr16(addr, (u16)clamp16(acc >> 16));
    return product;
}

static void resample_and_mix(u32 r, u32 offset) {
    static const u32 buses[4] = {D_LEFT, D_RIGHT, D_SURROUND, D_ECHO_SEND};
    u32 half = rd16(D_DECODE_START) >> 1;
    u32 step = (u32)rd16(r + 0x22) << 4;
    u32 start = ((rd16(r + 0x4E) + offset + half) << 16) | rd16(r + 0x20);
    u16 jump = rd16(r + 0x4A);
    s16 end = (s16)(u16)(rd16(r + 0x48) + half);
    s16 loop = (s16)(u16)((jump & 0x7FFF) + ((jump & 0x8000) ? SECOND_INDEX : half));
    u16 advance_lo = (u16)(step << 3);
    s16 advance_hi = (s16)(u16)((step << 3) >> 16);
    u16 frac[8];
    s16 pos[8];
    u16 sample[8];
    u16 filter[8];
    u16 vol_lo[4][8];
    s16 vol_hi[4][8];
    u16 delta_lo[4];
    s16 delta_hi[4];
    s16 product[4] = {0, 0, 0, 0};
    u32 slot;
    int b;
    int l;
    int t;
    ramp(start, step, frac, pos);
    for (l = 0; l < 8; l++) {
        pos[l] = wrap(pos[l], end, loop);
    }
    addresses(pos, frac, sample, filter);
    for (b = 0; b < 4; b++) {
        u32 delta = rd32(r + 0x10 + b * 4) << 3;
        ramp(rd32(r + b * 4), rd32(r + 0x10 + b * 4), vol_lo[b], vol_hi[b]);
        delta_lo[b] = (u16)delta;
        delta_hi[b] = (s16)(u16)(delta >> 16);
    }
    for (t = 0; t < 24; t++) {
        s16 in[8];
        for (l = 0; l < 8; l++) {
            in[l] = resample(sample[l], filter[l]);
        }
        for (l = 0; l < 8; l++) {
            u32 sum = (u32)frac[l] + advance_lo;
            frac[l] = (u16)sum;
            pos[l] = wrap(clamp16((s32)pos[l] + advance_hi + (s32)(sum >> 16)), end, loop);
        }
        addresses(pos, frac, sample, filter);
        for (l = 0; l < 8; l++) {
            for (b = 3; b >= 0; b--) {
                product[b] = mix(buses[b] + t * 16 + l * 2, in[l], vol_hi[b][l]);
            }
        }
        for (l = 0; l < 8; l++) {
            vol_lo[3][l] = (u16)clamp16((s32)(s16)vol_lo[3][l] + (s16)delta_lo[3]);
            vol_hi[3][l] = (s16)(u16)((u16)vol_hi[3][l] + (u16)delta_hi[3]);
            for (b = 0; b < 3; b++) {
                u32 sum = (u32)vol_lo[b][l] + delta_lo[b];
                vol_lo[b][l] = (u16)sum;
                vol_hi[b][l] = clamp16((s32)vol_hi[b][l] + delta_hi[b] + (s32)(sum >> 16));
            }
        }
    }
    slot = D_HISTORY + (((u32)rd8(D_VOICE_COUNT) - 1) & 0xF) * 8;
    for (b = 0; b < 4; b++) {
        wr16(slot + b * 2, (u16)product[b]);
    }
}

static void silent_history(void) {
    u32 slot = D_HISTORY + (((u32)rd8(D_VOICE_COUNT) - 1) & 0xF) * 8;
    int b;
    for (b = 0; b < 4; b++) {
        wr16(slot + b * 2, 0);
    }
}

static int range_bad(u32 addr, u32 len) {
    if (len == 0 || host(addr & ~7u, len) != NULL) {
        return 0;
    }
    report("voice reads outside memory at", addr & ~7u, len);
    return 1;
}

static int source_bad(u32 src) {
    u32 len2 = rd16(src + 0xA);
    return range_bad(rd32(src), rd16(src + 8)) || (len2 != 0 && range_bad(rd32(src + 4), len2));
}

static int voice_bad(u32 r) {
    if (rd8(r + 0x3C) == 0) {
        return source_bad(r + 0x24) || (rd16(r + 0x42) != 0 && source_bad(r + 0x30));
    }
    return range_bad(rd32(r + 0x40), 0x100) || source_bad(r + 0x24) || (rd8(r + 0x3D) != 0 && source_bad(r + 0x30));
}

static void fetch_source(u32 src, u32 mem, int bad) {
    u32 len1 = rd16(src + 8);
    u32 len2 = rd16(src + 0xA);
    if (bad) {
        dmem_zero(mem, dma_size(len1 - 1));
        if (len2 != 0) {
            dmem_zero(mem + len1, dma_size(len2 - 1));
        }
        return;
    }
    dma_read(mem, rd32(src), len1 - 1);
    if (len2 != 0) {
        dma_read(mem + len1, rd32(src + 4), len2 - 1);
    }
}

static void fetch_codebook(u32 r) {
    dma_read(D_CODEBOOK, rd32(r + 0x40), 0xFF);
}

static u32 fetch_voice(u32 r, u32 other, u32 next, int bad) {
    if (rd8(r + 0x3C) == 0) {
        u32 bytes = ((rd16(r + 0x40) + rd8(r + 0x3E) + 3) & 0xFFFC) << 1;
        u32 start = D_DECODE_END - bytes;
        wr16(D_DECODE_START, (u16)start);
        fetch_source(r + 0x24, start, bad);
        dma_read(other, next, RECORD_SIZE - 1);
        if (rd16(r + 0x42) != 0) {
            fetch_source(r + 0x30, D_SECOND, bad);
        }
        return rd8(r + 0x3E);
    }
    fetch_source(r + 0x24, D_DECODE_END, bad);
    dma_read(other, next, RECORD_SIZE - 1);
    wr16(D_DECODE_START, (u16)(D_DECODE_END - ((u32)rd8(r + 0x3C) << 6)));
    decode_adpcm(rd8(r + 0x3E) >> 5, rd8(r + 0x3C), D_DECODE_END, D_DECODE_END - ((u32)rd8(r + 0x3C) << 6));
    if (rd8(r + 0x3D) != 0) {
        fetch_source(r + 0x30, D_DECODE_END, bad);
        decode_adpcm(rd8(r + 0x3F) >> 5, rd8(r + 0x3D), D_DECODE_END, D_SECOND);
    }
    return rd8(r + 0x3E) & 0x1F;
}

static void count_voice(void) {
    u32 n = rd8(D_VOICE_COUNT);
    dmem[D_VOICE_COUNT] = (u8)(n + 1);
    if (n != 0 && (n & 0xF) == 0) {
        dma_write(D_HISTORY, rd32(D_STATE) + (((n & 0xF0) - 0x10) << 3), 0x7F);
    }
}

static void flush_history(void) {
    u32 n = rd8(D_VOICE_COUNT);
    u32 count = n & 0xF;
    u32 group = n & 0xF0;
    if (count == 0) {
        count = 0x10;
        group -= 0x10;
    }
    dma_write(D_HISTORY, rd32(D_STATE) + (group << 3), (count << 3) - 1);
}

static u32 mix_voices(u32 rec) {
    u32 cur = D_RECORD_A;
    int voices = 0;
    if (rd8(cur + 0x3C) != 0) {
        fetch_codebook(cur);
    }
    for (;;) {
        u32 other = cur == D_RECORD_A ? D_RECORD_B : D_RECORD_A;
        int bad = voice_bad(cur);
        u32 offset;
        rec += RECORD_SIZE;
        offset = fetch_voice(cur, other, rec, bad);
        count_voice();
        if (rd32(cur + 0x44) == 0 && rd8(other + 0x3C) != 0) {
            fetch_codebook(other);
        }
        if (bad) {
            silent_history();
        } else {
            resample_and_mix(cur, offset);
        }
        if (rd32(cur + 0x44) != 0) {
            flush_history();
            return cur;
        }
        dmem[D_RECORD_SLOT] ^= 1;
        cur = dmem[D_RECORD_SLOT] != 0 ? D_RECORD_B : D_RECORD_A;
        if (++voices >= BLOCK_RECORDS) {
            report("no output record in the block at", rd32(D_BLOCK), BLOCK_SIZE);
            return 0;
        }
    }
}

static void accumulate_tap(s16 level) {
    int i;
    for (i = 0; i < 192; i++) {
        s64 acc = (s64)rds(D_TAP_READ + i * 2) * level * 2 + 0x8000;
        acc += (s64)rds(D_TAPS + i * 2) << 16;
        wr16(D_TAPS + i * 2, (u16)clamp16(acc >> 16));
    }
}

static void filter_feedback(s16 feedback) {
    s16 coef[4];
    int k;
    int n;
    for (k = 0; k < 4; k++) {
        coef[k] = vmulf(rds(D_ECHO_STATE + 0x40 + k * 2), feedback);
        wr16(D_TAPS - 8 + k * 2, rd16(D_ECHO_FILTER + k * 2));
    }
    for (k = 0; k < 4; k++) {
        wr16(D_ECHO_FILTER + k * 2, rd16(D_TAPS + 0x178 + k * 2));
    }
    for (n = 0; n < 192; n++) {
        s16 p[4];
        s16 d;
        for (k = 0; k < 4; k++) {
            p[k] = vmulf(rds(D_TAPS - 6 + n * 2 + k * 2), coef[k]);
        }
        d = clamp16((s32)clamp16((s32)p[0] + p[1]) + clamp16((s32)p[2] + p[3]));
        wr16(D_ECHO_SEND + n * 2, (u16)clamp16((s32)rds(D_ECHO_SEND + n * 2) + d));
    }
}

static void run_echo(void) {
    u32 echo = rd32(D_ECHO);
    u32 len;
    u32 pos;
    u32 ring;
    u32 taps;
    u32 t;
    int i;
    if (echo == 0) {
        return;
    }
    dma_read(D_ECHO_STATE, echo, ECHO_SIZE - 1);
    len = rd32(D_ECHO_STATE + 4);
    pos = (u32)rd16(D_ECHO_POS) * 192;
    ring = rd32(D_ECHO_STATE);
    dmem_zero(D_TAPS, 0x180);
    taps = rd16(D_ECHO_STATE + 8);
    if (taps == 0 || taps > MAX_TAPS) {
        report("echo tap count out of range at", echo, taps);
        taps = taps == 0 ? 0 : MAX_TAPS;
    }
    for (t = 0; t < taps; t++) {
        s32 back = (s32)(pos - rd32(D_ECHO_STATE + 0xC + t * 4));
        s32 over;
        u32 length = 0x17F;
        if (back < 0) {
            back = (s32)((u32)back + len);
        }
        over = (s32)((u32)back + 0xC0 - len);
        if (over > 0) {
            u32 split = (len - (u32)back) << 1;
            dma_read(D_TAP_READ + split, ring, ((u32)over << 1) - 1);
            length = split - 1;
        }
        dma_read(D_TAP_READ, ((u32)back << 1) + ring, length);
        accumulate_tap(rds(D_ECHO_STATE + 0x2C + t * 2));
    }
    filter_feedback(rds(D_ECHO_STATE + 0xA));
    dma_write(D_ECHO_SEND, (pos << 1) + ring, 0x17F);
    for (i = 0; i < 192; i++) {
        s16 w = rds(D_TAPS + i * 2);
        wr16(D_LEFT + i * 2, (u16)clamp16((s32)rds(D_LEFT + i * 2) + w));
        wr16(D_RIGHT + i * 2, (u16)clamp16((s32)rds(D_RIGHT + i * 2) + w));
    }
}

static void run_block(u32 block, int first) {
    u32 cur = D_RECORD_A;
    dma_read(D_HEADER, block, BLOCK_HEADER - 1);
    if (first) {
        dma_read(D_MIXER, rd32(D_STATE) + 0x100, 0x197);
    }
    wr32(D_BLOCK, block);
    fold_finished_voices();
    seed_echo_send();
    dmem[D_VOICE_COUNT] = 0;
    dmem[D_RECORD_SLOT] = 0;
    dma_read(D_RECORD_A, block + BLOCK_HEADER, RECORD_SIZE - 1);
    fold_surround_bus();
    if (rd16(cur + 0x2C) != 0) {
        cur = mix_voices(block + BLOCK_HEADER);
    }
    run_echo();
    interleave();
    if (cur != 0) {
        dma_write(D_OUTPUT, rd32(cur + 0x44), 0x2FF);
    }
}

static int load_data(void) {
    size_t len;
    const u8 *rom;
    if (have_data) {
        return 1;
    }
    rom = rs64_rom_data(&len);
    if (rom == NULL || len < RS64_MIXER_DATA_ROM + RS64_MIXER_DATA_SIZE) {
        return 0;
    }
    rs64_mixer_set_data(rom + RS64_MIXER_DATA_ROM);
    return 1;
}

static void put_task(const OSTask *task) {
    const u32 words[16] = {
        task->t.type,
        task->t.flags,
        (u32)(uintptr_t)task->t.ucode_boot,
        task->t.ucode_boot_size,
        (u32)(uintptr_t)task->t.ucode,
        task->t.ucode_size,
        (u32)(uintptr_t)task->t.ucode_data,
        task->t.ucode_data_size,
        (u32)(uintptr_t)task->t.dram_stack,
        task->t.dram_stack_size,
        (u32)(uintptr_t)task->t.output_buff,
        (u32)(uintptr_t)task->t.output_buff_size,
        (u32)(uintptr_t)task->t.data_ptr,
        task->t.data_size,
        (u32)(uintptr_t)task->t.yield_data_ptr,
        task->t.yield_data_size,
    };
    int i;
    for (i = 0; i < 16; i++) {
        wr32(D_TASK + i * 4, words[i]);
    }
}

int rs64_mixer_run(const OSTask *task) {
    u32 data_ptr = (u32)(uintptr_t)task->t.data_ptr;
    u32 blocks = task->t.data_size;
    u32 b;
    reported = 0;
    if (!load_data()) {
        report("no microcode data in the ROM at", RS64_MIXER_DATA_ROM, RS64_MIXER_DATA_SIZE);
        return reported;
    }
    memset(dmem, 0, sizeof(dmem));
    memcpy(dmem, ucode_data, sizeof(ucode_data));
    put_task(task);
    if (blocks == 0 || collect_regions(data_ptr, blocks) != 0) {
        return reported;
    }
    for (b = 0; b < blocks; b++) {
        run_block(data_ptr + b * BLOCK_SIZE, b == 0);
    }
    dma_write(D_MIXER, rd32(D_STATE) + 0x100, 0x197);
    return reported;
}

void rs64_mixer_set_data(const u8 *data) {
    memcpy(ucode_data, data, sizeof(ucode_data));
    have_data = 1;
}

void rs64_mixer_set_write_hook(void (*hook)(u32 addr, u32 size)) {
    write_hook = hook;
}

static void mixer_hook(OSTask *task) {
    rs64_perf_begin(RS64_PERF_AUDIO);
    rs64_mixer_run(task);
    rs64_perf_end(RS64_PERF_AUDIO);
    if (previous_hook != NULL) {
        previous_hook(task);
    }
}

void rs64_mixer_install(void) {
    if (rs64_audio_task_hook == mixer_hook) {
        return;
    }
    previous_hook = rs64_audio_task_hook;
    rs64_audio_task_hook = mixer_hook;
}
