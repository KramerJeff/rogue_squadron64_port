#include <string.h>

#include "swap.h"

#define BLOCK_SIZE 0xA10
#define BLOCK_HEADER 0x10
#define RECORD_SIZE 0x50
#define RECORD_SOURCE 0x40
#define RECORD_BLOCKS 0x3C
#define DMEM_MASK (RS64_DMEM_BYTES - 1)

static const char header_plan[] = "HWWW";
static const char record_plan[] = "WWWWWWWWHWWHWWHRSWHH";
static const char echo_plan[] = "WWHWWWWWWWWHHHHHHH";

static int plan_op(char c) {
    return c == 'W' ? RS64_WORD_WORD : c == 'H' ? RS64_WORD_HALVES : RS64_WORD_RAW;
}

int rs64_swap_word(int kind, const u8 *region, u32 off) {
    u32 b;
    u32 ro;
    switch (kind) {
    case RS64_SWAP_HALVES:
        return RS64_WORD_HALVES;
    case RS64_SWAP_ECHO:
        off >>= 2;
        return off < sizeof(echo_plan) - 1 ? plan_op(echo_plan[off]) : RS64_WORD_RAW;
    case RS64_SWAP_BLOCKS:
        b = off % BLOCK_SIZE;
        if (b < BLOCK_HEADER) {
            return plan_op(header_plan[b >> 2]);
        }
        ro = (b - BLOCK_HEADER) % RECORD_SIZE;
        if ((ro & ~3u) == RECORD_SOURCE) {
            return region[off - ro + RECORD_BLOCKS] != 0 ? RS64_WORD_WORD : RS64_WORD_HALVES;
        }
        return plan_op(record_plan[ro >> 2]);
    }
    return RS64_WORD_RAW;
}

u32 rs64_swap_byte(int kind, const u8 *region, u32 size, u32 off) {
    u32 to = off;
    switch (rs64_swap_word(kind, region, off)) {
    case RS64_WORD_HALVES:
        to = off ^ 1;
        break;
    case RS64_WORD_WORD:
        to = off ^ 3;
        break;
    }
    return to < size ? to : off;
}

static u16 load16(const u8 *p) {
    u16 v;
    memcpy(&v, p, 2);
    return v;
}

static void store16(u8 *p, u16 v) {
    memcpy(p, &v, 2);
}

static int whole_word(u32 off, u32 i, u32 n, u32 size) {
    return (off & 3) == 0 && i + 4 <= n && off + 4 <= size;
}

void rs64_swap_to_be(u8 *dst, const u8 *region, u32 size, int kind) {
    u32 off = 0;
    if (kind == RS64_SWAP_RAW) {
        memcpy(dst, region, size);
        return;
    }
    while (off < size) {
        if (whole_word(off, off, size, size)) {
            u32 v;
            memcpy(&v, region + off, 4);
            switch (rs64_swap_word(kind, region, off)) {
            case RS64_WORD_HALVES:
                v = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu);
                break;
            case RS64_WORD_WORD:
                v = __builtin_bswap32(v);
                break;
            }
            memcpy(dst + off, &v, 4);
            off += 4;
        } else {
            dst[off] = region[rs64_swap_byte(kind, region, size, off)];
            off++;
        }
    }
}

static u8 *dmem_byte(u16 *dmem, u32 a) {
    return (u8 *)dmem + ((a & DMEM_MASK) ^ 1);
}

static u32 dmem_run(u32 mem, u32 i, u32 n) {
    u32 run = RS64_DMEM_BYTES - ((mem + i) & DMEM_MASK);
    return run > n - i ? (n - i) & ~1u : run;
}

static u32 bulk_to_dmem(u16 *dmem, u32 mem, const u8 *src, u32 n, int swap) {
    u32 i = 0;
    while (i + 2 <= n) {
        u32 run = dmem_run(mem, i, n);
        u16 *d = dmem + (((mem + i) & DMEM_MASK) >> 1);
        u32 k;
        if (swap) {
            for (k = 0; k < run / 2; k++) {
                d[k] = __builtin_bswap16(load16(src + i + k * 2));
            }
        } else {
            memcpy(d, src + i, run);
        }
        i += run;
    }
    return i;
}

static u32 bulk_from_dmem(u8 *dst, const u16 *dmem, u32 mem, u32 n, int swap) {
    u32 i = 0;
    while (i + 2 <= n) {
        u32 run = dmem_run(mem, i, n);
        const u16 *d = dmem + (((mem + i) & DMEM_MASK) >> 1);
        u32 k;
        if (swap) {
            for (k = 0; k < run / 2; k++) {
                store16(dst + i + k * 2, __builtin_bswap16(d[k]));
            }
        } else {
            memcpy(dst + i, d, run);
        }
        i += run;
    }
    return i;
}

static u32 bulk_size(int kind, u32 size, u32 off, u32 mem, u32 n) {
    if ((mem & 1) != 0) {
        return 0;
    }
    if (kind == RS64_SWAP_RAW) {
        return n;
    }
    if (kind == RS64_SWAP_HALVES && (off & 1) == 0) {
        return off + n > (size & ~1u) ? (size & ~1u) - off : n;
    }
    return 0;
}

void rs64_swap_to_dmem(u16 *dmem, u32 mem, const u8 *region, u32 size, u32 off, u32 n, int kind) {
    u32 i = bulk_to_dmem(dmem, mem, region + off, bulk_size(kind, size, off, mem, n), kind == RS64_SWAP_RAW);
    while (i < n) {
        u32 o = off + i;
        if (((mem + i) & 1) == 0 && whole_word(o, i, n, size)) {
            u16 *d0 = dmem + (((mem + i) & DMEM_MASK) >> 1);
            u16 *d1 = dmem + (((mem + i + 2) & DMEM_MASK) >> 1);
            u16 lo = load16(region + o);
            u16 hi = load16(region + o + 2);
            switch (rs64_swap_word(kind, region, o)) {
            case RS64_WORD_HALVES:
                *d0 = lo;
                *d1 = hi;
                break;
            case RS64_WORD_WORD:
                *d0 = hi;
                *d1 = lo;
                break;
            default:
                *d0 = __builtin_bswap16(lo);
                *d1 = __builtin_bswap16(hi);
                break;
            }
            i += 4;
        } else {
            *dmem_byte(dmem, mem + i) = region[rs64_swap_byte(kind, region, size, o)];
            i++;
        }
    }
}

void rs64_swap_from_dmem(u8 *region, u32 size, u32 off, const u16 *dmem, u32 mem, u32 n, int kind) {
    u32 i = bulk_from_dmem(region + off, dmem, mem, bulk_size(kind, size, off, mem, n), kind == RS64_SWAP_RAW);
    while (i < n) {
        u32 o = off + i;
        if (((mem + i) & 1) == 0 && whole_word(o, i, n, size)) {
            u16 d0 = dmem[((mem + i) & DMEM_MASK) >> 1];
            u16 d1 = dmem[((mem + i + 2) & DMEM_MASK) >> 1];
            switch (rs64_swap_word(kind, region, o)) {
            case RS64_WORD_HALVES:
                store16(region + o, d0);
                store16(region + o + 2, d1);
                break;
            case RS64_WORD_WORD:
                store16(region + o, d1);
                store16(region + o + 2, d0);
                break;
            default:
                store16(region + o, __builtin_bswap16(d0));
                store16(region + o + 2, __builtin_bswap16(d1));
                break;
            }
            i += 4;
        } else {
            region[rs64_swap_byte(kind, region, size, o)] = *dmem_byte((u16 *)dmem, mem + i);
            i++;
        }
    }
}
