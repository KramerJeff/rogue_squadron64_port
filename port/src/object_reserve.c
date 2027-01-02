#include "main/main_heap.h"

#define BLOCKS 0xC0

void *rs64_low_alloc(unsigned int size);

static u8 *store;
static u32 block_size;
static u8 taken[BLOCKS];

void *rs64_object_block(u32 size) {
    void *p = rs_malloc(size, 1);
    int i;

    if (p != NULL) {
        return p;
    }
    if (store == NULL) {
        block_size = (size + 15) & ~15u;
        store = rs64_low_alloc(BLOCKS * block_size);
    }
    for (i = 0; i < BLOCKS && size <= block_size; i++) {
        if (!taken[i]) {
            taken[i] = 1;
            return store + i * block_size;
        }
    }
    return NULL;
}

void rs64_object_block_free(void *p) {
    u8 *at = p;

    if (store != NULL && at >= store && at < store + BLOCKS * block_size) {
        taken[(at - store) / block_size] = 0;
        return;
    }
    rs_free(p);
}
