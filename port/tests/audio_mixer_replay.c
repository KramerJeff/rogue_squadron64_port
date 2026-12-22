#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/mbi.h>
#include <PR/sptask.h>
#include "../src/audio/mixer.h"
#include "../src/rdram.h"
#include "fixtures.h"

enum { KIND_RAW, KIND_HALVES, KIND_BLOCKS, KIND_ECHO };

typedef struct Typed {
    u32 start;
    u32 size;
    int kind;
    u8 *snapshot;
} Typed;

typedef struct Range {
    u32 start;
    u32 size;
} Range;

static const u8 header_fields[][2] = {{0x00, 2}, {0x02, 2}, {0x04, 4}, {0x08, 4}, {0x0C, 4}};
static const u8 record_fields[][2] = {
    {0x00, 4}, {0x04, 4}, {0x08, 4}, {0x0C, 4}, {0x10, 4}, {0x14, 4}, {0x18, 4}, {0x1C, 4},
    {0x20, 2}, {0x22, 2}, {0x24, 4}, {0x28, 4}, {0x2C, 2}, {0x2E, 2}, {0x30, 4}, {0x34, 4},
    {0x38, 2}, {0x3A, 2}, {0x44, 4}, {0x48, 2}, {0x4A, 2}, {0x4C, 2}, {0x4E, 2},
};
static const u8 echo_fields[][2] = {
    {0x00, 4}, {0x04, 4}, {0x08, 2}, {0x0A, 2}, {0x0C, 4}, {0x10, 4}, {0x14, 4}, {0x18, 4},
    {0x1C, 4}, {0x20, 4}, {0x24, 4}, {0x28, 4}, {0x2C, 2}, {0x2E, 2}, {0x30, 2}, {0x32, 2},
    {0x34, 2}, {0x36, 2}, {0x38, 2}, {0x3A, 2}, {0x3C, 2}, {0x3E, 2}, {0x40, 2}, {0x42, 2},
    {0x44, 2}, {0x46, 2},
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static Typed typed[8];
static int typed_count;
static Range writes[4096];
static int write_count;

static void put_be32(FILE *f, u32 v) {
    u8 b[4] = {(u8)(v >> 24), (u8)(v >> 16), (u8)(v >> 8), (u8)v};
    fwrite(b, 1, 4, f);
}

static void flip(u8 *p, u32 width) {
    u32 i;
    for (i = 0; i < width / 2; i++) {
        u8 t = p[i];
        p[i] = p[width - 1 - i];
        p[width - 1 - i] = t;
    }
}

static void flip_fields(u8 *p, u32 size, const u8 (*fields)[2], u32 count) {
    u32 i;
    for (i = 0; i < count; i++) {
        if (fields[i][0] + (u32)fields[i][1] <= size) {
            flip(p + fields[i][0], fields[i][1]);
        }
    }
}

static void flip_blocks(u8 *p, u32 size) {
    u32 at;
    for (at = 0; at < size; at += 0xA10) {
        u32 left = size - at < 0xA10 ? size - at : 0xA10;
        u32 r;
        flip_fields(p + at, left, header_fields, COUNT(header_fields));
        for (r = 0; r < 32; r++) {
            u32 off = 0x10 + r * 0x50;
            u8 *rec = p + at + off;
            if (off + 0x50 > left) {
                break;
            }
            flip_fields(rec, 0x50, record_fields, COUNT(record_fields));
            if (rec[0x3C] != 0) {
                flip(rec + 0x40, 4);
            } else {
                flip(rec + 0x40, 2);
                flip(rec + 0x42, 2);
            }
        }
    }
}

static void flip_kind(u8 *p, u32 size, int kind) {
    u32 i;
    switch (kind) {
    case KIND_HALVES:
        for (i = 0; i + 2 <= size; i += 2) {
            flip(p + i, 2);
        }
        break;
    case KIND_BLOCKS:
        flip_blocks(p, size);
        break;
    case KIND_ECHO:
        flip_fields(p, size < 0x48 ? size : 0x48, echo_fields, COUNT(echo_fields));
        break;
    }
}

static u8 *at(u32 addr) {
    return (u8 *)(uintptr_t)addr;
}

static void add_typed(u32 start, u32 size, int kind) {
    int i;
    for (i = 0; i < typed_count; i++) {
        if (typed[i].start == start) {
            return;
        }
    }
    if (typed_count < (int)COUNT(typed)) {
        typed[typed_count].start = start;
        typed[typed_count].size = size;
        typed[typed_count].kind = kind;
        typed[typed_count].snapshot = NULL;
        typed_count++;
        flip_kind(at(start), size, kind);
    }
}

static void on_write(u32 addr, u32 size) {
    if (write_count < (int)COUNT(writes)) {
        writes[write_count].start = addr;
        writes[write_count].size = size;
        write_count++;
    }
}

static int by_start(const void *a, const void *b) {
    const Range *x = a;
    const Range *y = b;
    if (x->start != y->start) {
        return x->start < y->start ? -1 : 1;
    }
    return x->size < y->size ? -1 : x->size > y->size;
}

static int load_ucode_data(const char *rom_path) {
    long size;
    u8 *rom = slurp(rom_path, &size);
    if (rom == NULL || size < RS64_MIXER_DATA_ROM + RS64_MIXER_DATA_SIZE) {
        free(rom);
        return -1;
    }
    rs64_mixer_set_data(rom + RS64_MIXER_DATA_ROM);
    free(rom);
    return 0;
}

static void type_regions(u32 data_ptr, u32 blocks) {
    u32 b;
    add_typed(data_ptr, blocks * 0xA10, KIND_BLOCKS);
    for (b = 0; b < blocks; b++) {
        u8 *h = at(data_ptr + b * 0xA10);
        u32 state;
        u32 echo;
        memcpy(&state, h + 8, 4);
        memcpy(&echo, h + 12, 4);
        if (state != 0) {
            add_typed(state, 0x298, KIND_HALVES);
        }
        if (echo != 0) {
            u32 ring;
            u32 len;
            add_typed(echo, 0x48, KIND_ECHO);
            memcpy(&ring, at(echo), 4);
            memcpy(&len, at(echo + 4), 4);
            add_typed(ring, len * 2, KIND_HALVES);
        }
    }
}

static u8 be_byte(u32 addr) {
    int i;
    for (i = 0; i < typed_count; i++) {
        Typed *t = &typed[i];
        if (addr >= t->start && addr - t->start < t->size) {
            if (t->snapshot == NULL) {
                t->snapshot = malloc(t->size);
                memcpy(t->snapshot, at(t->start), t->size);
                flip_kind(t->snapshot, t->size, t->kind);
            }
            return t->snapshot[addr - t->start];
        }
    }
    return *at(addr);
}

int main(int argc, char **argv) {
    long size;
    u8 *cap;
    u8 *base;
    u8 *end;
    u32 count;
    long pos = 76;
    u32 r;
    int merged = 0;
    int i;
    OSTask task;
    FILE *out;
    if (argc != 4) {
        fprintf(stderr, "usage: audio_mixer_replay <rom> <capture> <out>\n");
        return 2;
    }
    if (load_ucode_data(argv[1]) != 0) {
        fprintf(stderr, "audio_mixer_replay: cannot read the ROM\n");
        return 2;
    }
    cap = slurp(argv[2], &size);
    if (cap == NULL || size < 76 || memcmp(cap, "RS64AUD1", 8) != 0) {
        fprintf(stderr, "audio_mixer_replay: %s is not an RS64AUD1 capture\n", argv[2]);
        return 2;
    }
    base = rs64_rdram_base();
    end = rs64_rdram_end();
    count = be32(cap + 72);
    for (r = 0; r < count; r++) {
        u32 addr;
        u32 len;
        if (pos + 8 > size) {
            fprintf(stderr, "audio_mixer_replay: capture is cut short\n");
            return 2;
        }
        addr = be32(cap + pos);
        len = be32(cap + pos + 4);
        if (pos + 8 + (long)len > size || at(addr) < base || at(addr) + len > end) {
            fprintf(stderr, "audio_mixer_replay: region %08X+%X does not fit\n", addr, len);
            return 2;
        }
        memcpy(at(addr), cap + pos + 8, len);
        pos += 8 + len;
    }
    type_regions(be32(cap + 8 + 12 * 4), be32(cap + 8 + 13 * 4));
    memset(&task, 0, sizeof(task));
    task.t.type = be32(cap + 8);
    task.t.flags = be32(cap + 8 + 1 * 4);
    task.t.ucode_boot = (u64 *)(uintptr_t)be32(cap + 8 + 2 * 4);
    task.t.ucode_boot_size = be32(cap + 8 + 3 * 4);
    task.t.ucode = (u64 *)(uintptr_t)be32(cap + 8 + 4 * 4);
    task.t.ucode_size = be32(cap + 8 + 5 * 4);
    task.t.ucode_data = (u64 *)(uintptr_t)be32(cap + 8 + 6 * 4);
    task.t.ucode_data_size = be32(cap + 8 + 7 * 4);
    task.t.dram_stack = (u64 *)(uintptr_t)be32(cap + 8 + 8 * 4);
    task.t.dram_stack_size = be32(cap + 8 + 9 * 4);
    task.t.output_buff = (u64 *)(uintptr_t)be32(cap + 8 + 10 * 4);
    task.t.output_buff_size = (u64 *)(uintptr_t)be32(cap + 8 + 11 * 4);
    task.t.data_ptr = (u64 *)(uintptr_t)be32(cap + 8 + 12 * 4);
    task.t.data_size = be32(cap + 8 + 13 * 4);
    task.t.yield_data_ptr = (u64 *)(uintptr_t)be32(cap + 8 + 14 * 4);
    task.t.yield_data_size = be32(cap + 8 + 15 * 4);
    rs64_mixer_set_write_hook(on_write);
    rs64_mixer_run(&task);
    qsort(writes, (size_t)write_count, sizeof(Range), by_start);
    for (i = 0; i < write_count; i++) {
        if (merged > 0 && writes[i].start <= writes[merged - 1].start + writes[merged - 1].size) {
            u32 e0 = writes[merged - 1].start + writes[merged - 1].size;
            u32 e1 = writes[i].start + writes[i].size;
            writes[merged - 1].size = (e0 > e1 ? e0 : e1) - writes[merged - 1].start;
        } else {
            writes[merged++] = writes[i];
        }
    }
    out = fopen(argv[3], "wb");
    if (out == NULL) {
        fprintf(stderr, "audio_mixer_replay: cannot write %s\n", argv[3]);
        return 2;
    }
    fwrite("RS64RPL1", 1, 8, out);
    put_be32(out, (u32)merged);
    for (i = 0; i < merged; i++) {
        u32 k;
        put_be32(out, writes[i].start);
        put_be32(out, writes[i].size);
        for (k = 0; k < writes[i].size; k++) {
            fputc(be_byte(writes[i].start + k), out);
        }
    }
    fclose(out);
    return 0;
}
