// Pooled object allocator for mission objects (scripted actors, turrets, wingmen...): 0x6C0-byte PoolBlocks of four
// 0x1AC-byte PoolSlots, kept on two lists (gObjectPoolOpenBlocks, gObjectPoolFullBlocks). A pooled object is one or
// more consecutive slots; its payload starts at +0x1AC. Entry points: createAndInitObject (alloc + common init for an
// NPC), unlinkAndFreeChildNpcNode (free), resetObjectContextPool / freeAllObjectContextPoolNodes (per level),
// clearPendingAndDestroyChildNpc and destroyObjectOwnedNpcSlot (NPC destroy helpers).
#include "common.h"
#include "PR/ultratypes.h"
#include "main/npc_slots.h"
#include "mission_overlay/npc_ground_transport.h"
#include "mission_overlay/npc_at_pt.h"
#include "main/world_devastator.h"

#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/npc_actor_helpers.h"

void *rs64_object_block(u32);
void rs64_object_block_free(void *);


struct PoolBlock {
    u8 free;
    u8 slotFree[4];
    u8 pad5[3];
    struct PoolBlock *prev;
    struct PoolBlock *next;
};

struct PoolSlot {
    struct PoolBlock *block;
    u8 count;
    u8 index;
    u8 pad6[2 * 0x1AC - sizeof(struct PoolBlock *) - 2];
};

#define POOL_BLOCK_SIZE (sizeof(struct PoolBlock) + 4 * sizeof(struct PoolSlot))

struct PoolBlock *gObjectPoolOpenBlocks;
struct PoolBlock *gObjectPoolFullBlocks;

struct PoolSlot *allocObjectPoolNode(u32 size) {
    struct PoolBlock *blk;
    struct PoolBlock *last;
    struct PoolSlot *slot;
    s32 i;
    s32 j;
    s32 n;
    s32 end;
    s32 freeCount;
    s32 k;
    u8 one;
    u8 *p;

    if (gObjectPoolOpenBlocks == NULL) {
        gObjectPoolOpenBlocks = rs64_object_block(POOL_BLOCK_SIZE);
        if (gObjectPoolOpenBlocks == NULL) {
            return NULL;
        }
        gObjectPoolOpenBlocks->prev = NULL;
        gObjectPoolOpenBlocks->next = NULL;
        gObjectPoolOpenBlocks->free = 4;
        for (n = 0; n < 4; n++) {
            gObjectPoolOpenBlocks->slotFree[n] = 1;
        }
    }
    n = (size + 0x1AB) / 0x1AC;
    blk = gObjectPoolOpenBlocks;
    last = NULL;
    while (blk != NULL) {
        if (blk->free < n) {
            last = blk;
        } else {
            // original game bug, kept to match: i < 4 - n skips the last start slot, so slot 3 is never used and a
            // block never fills (gObjectPoolFullBlocks stays empty)
            for (i = 0; i < 4 - n; i++) {
                if (blk->slotFree[i] != 0) {

                    for (j = i, freeCount = 0; j < i + n; j++) {
                        if (blk->slotFree[j] == 1) {
                            freeCount++;
                        }
                    }
                    if (freeCount == n) {
                        goto found;
                    }
                }
            }
            last = blk;
        }
        blk = blk->next;
    }
    blk = rs64_object_block(POOL_BLOCK_SIZE);
    if (blk == NULL) {
        return NULL;
    }
    blk->free = 4;
    one = 1; /* matching trick: a named constant makes the 1 load come before the loop counter setup */
    k = 3;
    p = (u8 *)blk + k;
    for (; k >= 0; k--) {
        p[1] = one;
        p--;
    }
    blk->next = NULL;
    blk->prev = last;
    last->next = blk;
    i = 0;
found:
    end = i + n;
    for (j = i; j < end; j++) {
        blk->slotFree[j] = 0;
    }
    blk->free -= n;
    if (blk->free == 0) {
        if (blk->prev != NULL) {
            blk->prev->next = blk->next;
        }
        if (blk->next != NULL) {
            blk->next->prev = blk->prev;
        }
        if (blk == gObjectPoolOpenBlocks) {
            gObjectPoolOpenBlocks = blk->next;
        }
        blk->prev = NULL;
        if (gObjectPoolFullBlocks != NULL) {
            blk->next = gObjectPoolFullBlocks;
            gObjectPoolFullBlocks->prev = blk;
        } else {
            blk->next = NULL;
        }
        gObjectPoolFullBlocks = blk;
    }
    slot = &((struct PoolSlot *)((u8 *)blk + sizeof(struct PoolBlock)))[i];
    slot->block = blk;
    slot->count = n;
    slot->index = i;
    return slot;
}

void unlinkAndFreeChildNpcNode(struct PoolSlot *slot) {
    struct PoolBlock *blk = slot->block;
    s32 i;
    u8 wasFull;
    struct PoolBlock **list;

    if (blk->free + slot->count == 4) {
        if (blk->free == 0) {
            list = &gObjectPoolFullBlocks;
        } else {
            list = &gObjectPoolOpenBlocks;
        }
        if (blk->prev != NULL) {
            blk->prev->next = blk->next;
        }
        if (blk->next != NULL) {
            blk->next->prev = blk->prev;
        }
        if (blk == *list) {
            *list = blk->next;
        }
        rs64_object_block_free(blk);
    } else {
        wasFull = (blk->free == 0);
        for (i = 0; i < slot->count; i++) {
            blk->slotFree[slot->index + i] = 1;
        }
        blk->free += slot->count;
        if (wasFull == 1) {
            if (blk->prev != NULL) {
                blk->prev->next = blk->next;
            }
            if (blk->next != NULL) {
                blk->next->prev = blk->prev;
            }
            if (blk == gObjectPoolFullBlocks) {
                gObjectPoolFullBlocks = blk->next;
            }
            blk->prev = NULL;
            if (gObjectPoolOpenBlocks != NULL) {
                blk->next = gObjectPoolOpenBlocks;
                gObjectPoolOpenBlocks->prev = blk;
                gObjectPoolOpenBlocks = blk;
            } else {
                gObjectPoolOpenBlocks = blk;
                blk->next = NULL;
            }
        }
    }
}

void resetObjectContextPool(void) {
    gObjectPoolOpenBlocks = 0;
    gObjectPoolFullBlocks = 0;
    gObjectPoolOpenBlocks = 0;
    resetGroundTransportSpeechTimer();
    resetAtPtHitSpeechCooldown();
    resetVacuumTextureAnimsRegistered();
}


void freeAllObjectContextPoolNodes(void) {
    struct PoolBlock *node;

    while (gObjectPoolOpenBlocks != 0) {
        node = gObjectPoolOpenBlocks;
        gObjectPoolOpenBlocks = node->next;
        rs64_object_block_free(node);
    }
    while (gObjectPoolFullBlocks != 0) {
        node = gObjectPoolFullBlocks;
        gObjectPoolFullBlocks = node->next;
        rs64_object_block_free(node);
    }
}


struct UnkObjectSpawnData {
    void *pad00[4];
    s32 *destroyedCountPtr;
    s32 *liveCountPtr;
};


s32 createAndInitObject(struct ActorObject **out, s32 extra, struct NpcContext *npc,
                        void (*init)(struct NpcContext *, void *, struct UnkObjectSpawnData *),
                        struct UnkObjectSpawnData *spawn) {
    struct ActorObject *obj = (struct ActorObject *)allocObjectPoolNode(extra + 0x1AC);

    if (obj != NULL) {
        *out = obj;
        obj->npcSlot = npc->slot;
        obj->status.b.finished = 0;
        obj->status.b.unk2 = 0;
        obj->status.b.unk1 = 0;
        obj->detailLevel = 3;
        if (spawn == NULL) {
            obj->status.b.hasSpawnData = 0;
        } else {
            obj->status.b.hasSpawnData = 1;
            obj->liveCountPtr = spawn->liveCountPtr;
            obj->destroyedCountPtr = spawn->destroyedCountPtr;
        }
        obj->moveType = 0;
        obj->actorFlags = 0;
        obj->targeting.hasTarget = 0;
        obj->targeting.enabled = 0;
        obj->targeting.forcedTargetName = NULL;
        obj->targeting.modeOverride = 6;
        obj->targeting.altModeOverride = 6;
        obj->targeting.targetChain = allocateNpcSlot(npc);
        obj->guns[0].fireCallback = NULL;
        obj->guns[1].fireCallback = NULL;
        npc->object = (u32)obj;
        obj->payload = obj->data;
        if (init != NULL) {
            init(npc, obj->data, spawn);
        }
        return 1;
    }
    return 0;
}


s32 clearPendingAndDestroyChildNpc(void **nodePtr) {
    clearPendingChildNpc(*nodePtr);
    unlinkAndFreeChildNpcNode(*nodePtr);
    return 1;
}

void destroyObjectOwnedNpcSlot(struct ActorObject *obj) {
    if (obj->status.b.finished != 0) {
        destroyNpcSlotByIndex(obj->npcSlot);
    }
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/object_context_pool", fake_func_800EC6EC);
