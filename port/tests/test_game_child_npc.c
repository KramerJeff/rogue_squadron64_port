#include "main/npc_slots.c"

#include "rs64_test.h"

u16 gNpcCategoryHeads[0x20];

static s32 readIndex;

void zmemcpy(void *d, void *s, u32 n) {
    __builtin_memcpy(d, s, n);
}

void *rs_malloc(u32 size, u16 tag) {
    static u8 heap[0x40000] __attribute__((aligned(16)));
    static u32 used;
    void *p = &heap[used];

    used += (size + 15) & ~15u;
    checkf(used <= sizeof(heap), "the test heap is full");
    return p;
}

s32 computeNamedAttachPointTransform(struct MeshInstance *inst, u8 *name, s32 idx, s32 *entryIndex, f32 *out, Mat4x3 nodeMtx,
                                     s32 useNodeMtx) {
    if (name != NULL) {
        __builtin_memset(out, 0, sizeof(Mat4x3));
        *entryIndex = 5;
    } else {
        readIndex = *entryIndex;
    }
    return 1;
}

TEST(attached_children_follow_their_own_attach_point) {
    static Mat4x3 frame;
    u16 parent;

    initNpcSlotList();
    allocNpcContextArrays();
    parent = spawnNpcOfType(spawnChildNpcWithTransform, &(struct InheritedSpawnMsg){ .type = 3, .parentSlot = -1 }, 1, 10);
    getNpcContextByIndex(parent)->frame = (void *)frame;
    spawnInheritedNpcVariantC(parent, "sh", NULL);
    checkf(readIndex == 5, "the child follows attach point %d, want 5", readIndex);
}
