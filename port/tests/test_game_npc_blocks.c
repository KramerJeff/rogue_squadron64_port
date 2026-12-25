#include "main/npc_slots.c"

#include "rs64_test.h"

u16 gNpcCategoryHeads[0x20];

static u8 heap[0x40000] __attribute__((aligned(16)));
static u32 used;
static void *blocks[4];
static s32 blockCount;
static s32 blocksFreed;

void *rs_malloc(u32 size, u16 tag) {
    void *p = &heap[used];

    used += (size + 15) & ~15u;
    checkf(used <= sizeof(heap), "the test heap is full");
    if (size == RS64_NPC_HDR + 0x4000) {
        blocks[blockCount++] = p;
    }
    return p;
}

void rs_free(void *p) {
    s32 i;

    for (i = 0; i < blockCount; i++) {
        blocksFreed += blocks[i] == p;
    }
}

static s32 idleNpc(struct NpcContext *npc, u16 msg, void *arg) {
    return 1;
}

static void freeAfterFillingTwoBlocks(u32 flags, s32 perBlock) {
    u16 first;
    s32 i;

    used = 0;
    blockCount = 0;
    blocksFreed = 0;
    initNpcSlotList();
    allocNpcContextArrays();
    first = spawnNpcOfType(idleNpc, NULL, flags, 10);
    for (i = 0; i < perBlock; i++) {
        spawnNpcOfType(idleNpc, NULL, flags, 10);
    }
    destroyNpcSlotByIndex(first);
    destroyNpcContextArrays();
    checkf(blockCount == 2 && blocksFreed == 2, "%d blocks allocated and %d freed, want 2 and 2", blockCount, blocksFreed);
}

TEST(mission_end_frees_every_large_block) {
    freeAfterFillingTwoBlocks(0, 0x20);
}

TEST(mission_end_frees_every_small_block) {
    freeAfterFillingTwoBlocks(1, 0x40);
}
