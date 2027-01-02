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

static s32 nested;
static u16 deepest;
static s32 destroyed;

static s32 busyNpc(struct NpcContext *npc, u16 msg, void *arg) {
    (void)npc;
    (void)arg;
    if (msg == 1 && nested < 0xC0) {
        nested++;
        deepest = spawnNpcOfType(busyNpc, NULL, 1, 10);
    }
    return 1;
}

static void freshPool(void) {
    used = 0;
    blockCount = 0;
    initNpcSlotList();
    allocNpcContextArrays();
}

TEST(a_full_pool_with_every_character_busy_makes_no_character) {
    freshPool();
    nested = 0;
    deepest = 0;
    checkf(spawnNpcOfType(busyNpc, NULL, 1, 10) != 0xFFFF, "the first character is made");
    checkf(nested == 0xC0, "%d characters asked for inside one another, want 192", nested);
    checkf(gNpcNextOpenSlot == -1, "the pool's top is %d, want -1", gNpcNextOpenSlot);
    nested = 0xC0;
}

static u16 refused;

static s32 askAtTheBottom(struct NpcContext *npc, u16 msg, void *arg) {
    (void)npc;
    (void)arg;
    if (msg != 1) {
        return 1;
    }
    if (gNpcNextOpenSlot >= 0) {
        spawnNpcOfType(askAtTheBottom, NULL, 1, 10);
    } else {
        refused = spawnNpcOfType(idleNpc, NULL, 1, 10);
        destroyed = spawnNpcWithSubtype(idleNpc, NULL, 1, 10);
    }
    return 1;
}

TEST(a_refused_character_is_reported_as_none) {
    freshPool();
    refused = 0;
    destroyed = 0;
    spawnNpcOfType(askAtTheBottom, NULL, 1, 10);
    checkf(refused == 0xFFFF && destroyed == 0xFFFF, "got slots %X and %X, want none", refused, destroyed);
    checkf(gNpcNextOpenSlot == -1, "the pool's top is %d, want -1", gNpcNextOpenSlot);
}

TEST(no_slot_left_makes_no_character_and_keeps_the_pool) {
    s32 open;

    freshPool();
    while (allocateNpcSlot(NULL) != 0xFFFF) {
    }
    open = gNpcNextOpenSlot;
    check(spawnNpcOfType(idleNpc, NULL, 1, 10) == 0xFFFF, "no character without a slot");
    check(spawnNpcWithSubtype(idleNpc, NULL, 1, 10) == 0xFFFF, "no character of a subtype without a slot");
    checkf(gNpcNextOpenSlot == open, "the pool's top is %d, want %d", gNpcNextOpenSlot, open);
}

TEST(a_character_takes_no_more_than_sixteen_links) {
    static struct NpcContext npc;

    freshPool();
    npc.linkCount = 0x10;
    check(allocateNpcSlot(&npc) == 0xFFFF, "the seventeenth link is refused");
    checkf(npc.linkCount == 0x10, "%d links, want 16", npc.linkCount);
}

TEST(no_slot_has_no_character_and_no_place) {
    freshPool();
    check(getNpcContextByIndex(0xFFFF) == NULL, "no character at no slot");
    check(getNpcFrame(0xFFFF) == NULL, "no place at no slot");
}

static s32 heard;

static s32 listeningNpc(struct NpcContext *npc, u16 msg, void *arg) {
    (void)arg;
    heard++;
    if (msg == 9) {
        destroyNpcSlotByIndex(npc->slot);
    }
    return 1;
}

static void goneForGood(const char *what, u16 slot, s32 open) {
    s32 i;
    s32 j;

    heard = 0;
    slotDispatcherIter(slot, 3, NULL);
    checkf(heard == 0, "%s: a late message is not delivered", what);
    destroyNpcSlotByIndex(slot);
    checkf(gNpcNextOpenSlot == open, "%s: the pool's top is %d, want %d", what, gNpcNextOpenSlot, open);
    for (i = 0; i <= open; i++) {
        for (j = 0; j < i; j++) {
            checkf(gNpcContextArrayPtrs[i] != gNpcContextArrayPtrs[j], "%s: places %d and %d of the pool differ", what, i, j);
        }
    }
}

TEST(a_destroyed_character_goes_back_to_the_pool_once) {
    u16 slot;
    u32 flags;

    for (flags = 0; flags < 2; flags++) {
        freshPool();
        slot = spawnNpcOfType(listeningNpc, NULL, flags, 10);
        slotDispatcherIter(slot, 9, NULL);
        goneForGood("destroyed by its own message", slot, 0xBF);
        freshPool();
        slot = spawnNpcOfType(listeningNpc, NULL, flags, 10);
        destroyNpcSlotByIndex(slot);
        goneForGood("destroyed from outside", slot, 0xBF);
    }
    heard = 0;
    slot = spawnNpcOfType(listeningNpc, NULL, 1, 10);
    slotDispatcherIter(slot, 3, NULL);
    checkf(heard == 2, "a new character in the same place hears its messages, %d of 2", heard);
}
