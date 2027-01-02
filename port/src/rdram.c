#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "rdram.h"
#include "host_memory.h"

#define RDRAM_SIZE RS64_ARENA_SIZE
#define RDRAM_ADDRESS RS64_ARENA_ADDRESS
#define LOW_BLOCK_ADDRESS 0x0F000000ULL
#define LOW_BLOCK_SIZE (1024 * 1024)

static u8 *arena;
static u8 *low_block;
static unsigned int low_used;

int rs64_rdram_try_map(void) {
    void *p;
    if (arena != NULL) {
        return 0;
    }
    p = rs64_host_map(RDRAM_ADDRESS, RDRAM_SIZE);
    if (p == NULL) {
        return -1;
    }
    low_block = rs64_host_map(LOW_BLOCK_ADDRESS, LOW_BLOCK_SIZE);
    if (low_block == NULL) {
        rs64_host_unmap(p, RDRAM_SIZE);
        return -1;
    }
    arena = p;
    return 0;
}

static void make_arena(void) {
    if (rs64_rdram_try_map() != 0) {
        fprintf(stderr, "rs64: cannot map the RDRAM arena or the low block\n");
        abort();
    }
}

u8 *rs64_rdram_base(void) {
    make_arena();
    return arena;
}

u8 *rs64_rdram_end(void) {
    make_arena();
    return arena + RDRAM_SIZE;
}

void *rs64_low_alloc(unsigned int size) {
    u8 *p;
    make_arena();
    if (size > LOW_BLOCK_SIZE - 15 || ((size + 15) & ~15u) > LOW_BLOCK_SIZE - low_used) {
        fprintf(stderr, "rs64: low block full\n");
        abort();
    }
    p = low_block + low_used;
    low_used += (size + 15) & ~15u;
    return p;
}

void rs64_warn_if_aliased(unsigned long long lo, unsigned long long hi) {
    if (rs64_range_aliases(lo, hi)) {
        fprintf(stderr,
                "rs64: warning: %llx-%llx cut to 32 bits lands in the game arena; a truncated pointer there "
                "corrupts game memory instead of faulting\n",
                lo, hi);
    }
}

static int overlaps(unsigned long long a, unsigned long long b, unsigned long long c, unsigned long long d) {
    return a < d && c < b;
}

int rs64_range_aliases(unsigned long long lo, unsigned long long hi) {
    unsigned long long cut, end;
    if (hi <= lo) {
        return 0;
    }
    if (hi - lo >= RS64_LOW_END) {
        return 1;
    }
    cut = lo & 0xFFFFFFFFULL;
    end = cut + (hi - lo);
    return overlaps(cut, end, RDRAM_ADDRESS, RDRAM_ADDRESS + RDRAM_SIZE) ||
           overlaps(cut, end, RDRAM_ADDRESS + RS64_LOW_END, RDRAM_ADDRESS + RDRAM_SIZE + RS64_LOW_END);
}
