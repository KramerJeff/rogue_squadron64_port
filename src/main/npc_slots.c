// The NPC slot system. gNpcSlotList is a pool of 0x800 doubly linked slot nodes: an NPC context (struct
// NpcContext, 0xC0 in gNpcContextArray) owns its own slot and is linked by priority into category chains
// (gNpcCategoryHeads) and reference chains (createNpcReference). slotDispatcherIter sends a message to every NPC
// of a chain through its update_func. Entry points: spawnNpcOfType, destroyNpcSlotByIndex, linkNpcIntoChain,
// slotDispatcherIter, the chain iterators (findActiveNpcInSlotChain, revalidateNpcSlotIterator), and the pooled
// per-NPC data blocks (allocNpcDataBlock / freeNpcDataBlock).
#include "common.h"

#include "common_types.h"

#include "main/overlay_loading.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/matrix_frame_math.h"
#include "main/mesh_objects.h"


struct NpcSlotLink *gNpcSlotList;
u16 gNpcSlotListTail;
u16 pad; // necessary for matching, for some reason. Without this pointers beneath it end up misaligned which makes no sense to me
struct NpcContext *gNpcContextArray;
struct NpcContext **gNpcContextArrayPtrs;
UNIDENTIFIED_TYPE *gNpcSmallDataBlocks;
UNIDENTIFIED_TYPE *gNpcLargeDataBlocks;
s32   gNpcNextOpenSlot;

/* Header of the pooled per-NPC data blocks. idx[] is a stack of free entry numbers, cnt its signed top. */
struct NpcDataBlock {
    s8 cnt;
    s8 idx[0x40];
    struct NpcDataBlock *prev;
    struct NpcDataBlock *next;
};

#define RS64_NPC_HDR ((sizeof(struct NpcDataBlock) + 15) & ~(size_t)15)

void initNpcSlotList(void) {
    s32 i;

    gNpcSlotList = rs_malloc(sizeof(struct NpcSlotLink) * 0x800, 0U);
    for (i = 0; i < 0x800; i++) {
        gNpcSlotList[i].npc = NULL;
        gNpcSlotList[i].prev_idx = i - 1 ;
        gNpcSlotList[i].next_idx = i + 1;
    }
    gNpcSlotListTail = 2;
    gNpcSlotList[0].prev_idx = 0xFFFF;
    gNpcSlotList[0].next_idx = 1;
    gNpcSlotList[1].prev_idx = 0;
    gNpcSlotList[1].next_idx = 0xFFFF;
    gNpcSlotList[1].prev_idx = 0xFFFF;
    gNpcSlotList[2].prev_idx = 0xFFFF;
    gNpcSlotList[0x7FF].next_idx = 0xFFFF;
}

s32 allocateNpcSlot(struct NpcContext *npc) {
    u16 tail;

    tail = gNpcSlotListTail;
    if (tail == 0xFFFF || (npc != NULL && npc->linkCount >= 0x10)) {
        return 0xFFFF;
    }
    gNpcSlotListTail = gNpcSlotList[tail].next_idx;
    if (gNpcSlotListTail != 0xFFFF) {
        gNpcSlotList[gNpcSlotListTail].prev_idx = 0xFFFF;
    }
    gNpcSlotList[tail].prev_idx = 0xFFFF;
    gNpcSlotList[tail].next_idx = 0xFFFF;
    gNpcSlotList[tail].npc = NULL;
    if (npc != NULL) {
        npc->linkSlots[npc->linkCount++] = tail;
    }
    return tail;
}

/* Priority of an NPC context, 0 for none. Needed to match as an inline written in this order: the
   int-typed `return 0` becomes a subreg store, so the first jump pass does not turn the if/else into
   `t2 = 0; if (p) t2 = ...`; that is what lets the first null test of linkNpcIntoChain branch past
   both tests with `move t2,zero` in its delay slot, as in the target. */
static inline u8 npcPriorityOf(struct NpcContext *p) {
    if (p == NULL) return 0;
    return p->priority;
}

u16 linkNpcIntoChain(u16 after, struct NpcContext *npc) {
    u8 priority;
    u16 node;
    u16 tail;
    struct NpcContext *ctx;
    s32 ffff;

    if (npc != NULL && npc->linkCount >= 0x10) return 0xFFFF;
    ctx = npc; // needed to match: keeps the second null test from being folded into the first by cse
    priority = npcPriorityOf(ctx);
    tail = gNpcSlotListTail;
    ffff = 0xFFFF; // needed to match: gives the 0xFFFF constant a3 and the tail's %hi a2
    if (tail == 0xFFFF) return 0xFFFF;
    gNpcSlotListTail = gNpcSlotList[tail].next_idx;
    if (gNpcSlotListTail != 0xFFFF) {
        gNpcSlotList[gNpcSlotListTail].prev_idx = ffff;
    }
    for (node = after; node != 0xFFFF; node = gNpcSlotList[node].next_idx) {
        if (gNpcSlotList[node].npc == NULL) continue;
        if (priority >= gNpcSlotList[node].npc->priority) break;
        after = node;
    }
    gNpcSlotList[tail].next_idx = gNpcSlotList[after].next_idx;
    if (gNpcSlotList[tail].next_idx != 0xFFFF) {
        gNpcSlotList[gNpcSlotList[tail].next_idx].prev_idx = tail;
    }
    gNpcSlotList[tail].prev_idx = after;
    gNpcSlotList[after].next_idx = tail;
    gNpcSlotList[tail].npc = npc;
    if (npc != NULL) {
        npc->linkSlots[npc->linkCount++] = tail;
    }
    return tail;
}

void unregisterAndFreeNpcSlot(u16 slot, struct NpcContext *npc) {
    s32 i;

    for (i = npc->linkCount - 1; i >= 0; i--) {
        if (npc->linkSlots[i] != slot) continue;

        npc->linkCount--;
        for (; i < npc->linkCount; i++) {
            npc->linkSlots[i] = npc->linkSlots[i + 1];
        }
        if (gNpcSlotList[slot].next_idx != 0xFFFF) {
            gNpcSlotList[gNpcSlotList[slot].next_idx].prev_idx =gNpcSlotList[slot].prev_idx;
        }
        if (gNpcSlotList[slot].prev_idx != 0xFFFF) {
            gNpcSlotList[gNpcSlotList[slot].prev_idx].next_idx = gNpcSlotList[slot].next_idx;
        }
        gNpcSlotList[slot].next_idx = gNpcSlotListTail;
        if (gNpcSlotListTail != 0xFFFF) {
            gNpcSlotList[gNpcSlotListTail].prev_idx = slot;
        }
        gNpcSlotListTail = slot;
        gNpcSlotList[slot].prev_idx = 0xFFFF;
        break;
    }
}

s32 slotDispatcherIter(u16 slot, s32 msgId, UNIDENTIFIED_TYPE *msg) {
    u16 prevBefore;
    u16 next;
    struct NpcContext *npc;

    while (slot != 0xFFFF) {
        if (gNpcSlotList[slot].npc != NULL) {
            npc = gNpcSlotList[slot].npc;
            npc->dispatchDepth++;
            if (!(npc->flags & 8)) {
                next = gNpcSlotList[slot].next_idx;
                prevBefore = gNpcSlotList[slot].prev_idx;
                if (npc->update_func(npc, msgId, msg) != 0) {
                    if (gNpcSlotList[slot].prev_idx == prevBefore) {
                        next = gNpcSlotList[slot].next_idx;
                    } else if ((next != 0xFFFF) && (gNpcSlotList[next].prev_idx != prevBefore)) {
                        next = 0xFFFF;
                    }
                } else {
                    next = 0xFFFF;
                }
            } else {
                next = gNpcSlotList[slot].next_idx;
            }
            npc->dispatchDepth--;
            if (!npc->dispatchDepth && (npc->flags & 8)) {
                destroyNpcSlotByIndex(slot);
            }
        } else {
            next = gNpcSlotList[slot].next_idx;
        }
        slot = next;
    }
    return 1;
}

void allocNpcDataBlock(struct NpcContext *npc) {
    struct NpcDataBlock **head;
    struct NpcDataBlock *b;
    struct NpcDataBlock *n;
    struct NpcDataBlock *x;
    s32 i;
    s8 *q;
    s32 off;
    s8 c;

    if (npc->flags & 4) return;
    if (npc->flags & 1) {
        head = (struct NpcDataBlock **)&gNpcSmallDataBlocks;
    } else {
        head = (struct NpcDataBlock **)&gNpcLargeDataBlocks;
    }
    b = *head;
    if (b == NULL) {
        b = rs_malloc(RS64_NPC_HDR + 0x4000, 0);
        i = 0x3F;
        q = b->idx + 0x3E;
        b->prev = NULL;
        b->next = NULL;
        do {
            q[1] = i;
            i--;
            q--;
        } while (i >= 0);
        c = 0x1F;
        if (npc->flags & 1) c = 0x3F;
        b->cnt = c;
        *head = b;
    }
    npc->dataBlockIndex = b->idx[b->cnt];
    if (npc->flags & 1) {
        off = b->idx[b->cnt--] << 8;
    } else {
        off = b->idx[b->cnt--] << 9;
    }
    npc->ctx = (u8 *)b + (off + RS64_NPC_HDR);
    c = b->cnt;
    if (c < 0) {
        if (b->prev != NULL) {
            b->prev->next = b->next;
        } else {
            *head = b->next;
        }
        if (b->next != NULL) {
            b->next->prev = b->prev;
        }
        b->prev = NULL;
        b->next = NULL;
        return;
    }
    if (b->prev != NULL && c < b->prev->cnt) {
        n = b->next;
        if (n != NULL) n->prev = b->prev;
        b->prev->next = b->next;
        x = b->prev;
        b->next = x;
        n = b->prev->prev;
        if (n != NULL) {
            n->next = b;
        } else {
            *head = b;
        }
        b->prev = b->prev->prev;
        b->next->prev = b;
    }
}

void freeNpcDataBlock(struct NpcContext *npc) {
    struct NpcDataBlock **head;
    struct NpcDataBlock *b;
    struct NpcDataBlock *n;
    struct NpcDataBlock *x;
    u8 *base;
    u8 t;

    if (npc->flags & 4) {
        if (npc->ctx != NULL) {
            rs_free(npc->ctx);
        }
        return;
    }
    if (npc->flags & 1) {
        head = (struct NpcDataBlock **)&gNpcSmallDataBlocks;
    } else {
        head = (struct NpcDataBlock **)&gNpcLargeDataBlocks;
    }
    /* Matching artifact: ctx is reloaded in each branch, so the base assignment is repeated. */
    if (npc->flags & 1) {
        base = (u8 *)npc->ctx - RS64_NPC_HDR;
        b = (struct NpcDataBlock *)(base - (npc->dataBlockIndex << 8));
    } else {
        base = (u8 *)npc->ctx - RS64_NPC_HDR;
        b = (struct NpcDataBlock *)(base - (npc->dataBlockIndex << 9));
    }
    /* Matching artifact: u8 temporary with an (s8) cast on the index. */
    t = b->cnt + 1;
    b->cnt = t;
    b->idx[(s8)t] = npc->dataBlockIndex;
    if (b->next == NULL && b->prev == NULL && b->cnt == 0) {
        struct NpcDataBlock *h = *head;
        b->next = h;
        if (h != NULL) {
            h->prev = b;
        }
        *head = b;
    } else if (b->next != NULL) {
        n = b->next;
        if (n->cnt < b->cnt) {
            if (b->prev != NULL) {
                b->prev->next = n;
            } else {
                *head = n;
            }
            b->next->prev = b->prev;
            if (b->next->next != NULL) {
                b->next->next->prev = b;
            }
            x = b->next;
            b->prev = x;
            b->next = x->next;
            b->prev->next = b;
        }
    }
    npc->ctx = NULL;
    // original game bug, kept to match: only bits 0-1 are cleared; bit 8 (deferred destroy) survives the free, so a
    // stale send to this context would run destroyNpcSlotByIndex on it again (ISSUES.md P10, not reached)
    npc->flags &= 0xFFFC;
}

void destroyNpcSlotByIndex(u16 slot) {
    s32 i;
    struct NpcContext *npc;

    npc = gNpcSlotList[slot].npc;
    if (npc == NULL) return;
    if (npc->dispatchDepth != 0) {
        npc->flags |= 8;
    } else {
        npc->frame = NULL;
        npc->dispatchDepth++;
        if (npc->update_func != NULL) npc->update_func(npc, 2, NULL);
        npc->dispatchDepth--;
        freeNpcDataBlock(npc);
        for (i = npc->linkCount - 1; i >= 0; i--) {
            if (gNpcSlotList[npc->linkSlots[i]].next_idx != 0xFFFF) {
                gNpcSlotList[gNpcSlotList[npc->linkSlots[i]].next_idx].prev_idx = gNpcSlotList[npc->linkSlots[i]].prev_idx;
            }
            if (gNpcSlotList[npc->linkSlots[i]].prev_idx != 0xFFFF) {
                gNpcSlotList[gNpcSlotList[npc->linkSlots[i]].prev_idx].next_idx = gNpcSlotList[npc->linkSlots[i]].next_idx;
            }
            gNpcSlotList[npc->linkSlots[i]].next_idx = gNpcSlotListTail;
            if (gNpcSlotListTail != 0xFFFF) {
                gNpcSlotList[gNpcSlotListTail].prev_idx = npc->linkSlots[i];
            }
            gNpcSlotList[npc->linkSlots[i]].prev_idx = 0xFFFF;
            gNpcSlotListTail = npc->linkSlots[i];
        }
        gNpcNextOpenSlot++;
        gNpcContextArrayPtrs[gNpcNextOpenSlot] = npc;
    }
}

u16 revalidateNpcSlotIterator(struct findActiveNpcInSlotChain_arg1 *iter) {
    u16 idx;

    idx = iter->next;
    if (idx != gNpcSlotList[iter->cur].next_idx &&
        (idx == 0xFFFF || iter->nextNext != gNpcSlotList[idx].next_idx ||
         (iter->nextNext != 0xFFFF && idx != gNpcSlotList[iter->nextNext].prev_idx))) {
        return 0xFFFF;
    }
    while (idx != 0xFFFF) {
        if (gNpcSlotList[idx].npc != NULL) {
            iter->cur = idx;
            iter->next = gNpcSlotList[idx].next_idx;
            if (iter->next != 0xFFFF) {
                iter->nextNext = gNpcSlotList[iter->next].next_idx;
            } else {
                iter->nextNext = 0xFFFF;
            }
            return gNpcSlotList[idx].npc->slot;
        }
        idx = gNpcSlotList[idx].next_idx;
    }
    return 0xFFFF;
}

void *findNextNpcFrameInSlotChain(struct findActiveNpcInSlotChain_arg1 *iter) {
    struct NpcContext *ctx;
    u16 idx;

    idx = iter->next;
    if (idx != gNpcSlotList[iter->cur].next_idx &&
        (idx == 0xFFFF || iter->nextNext != gNpcSlotList[idx].next_idx ||
         (iter->nextNext != 0xFFFF && idx != gNpcSlotList[iter->nextNext].prev_idx))) {
        return NULL;
    }
    while (idx != 0xFFFF) {
        ctx = gNpcSlotList[idx].npc;
        if (ctx != NULL && ctx->frame != NULL) {
            iter->cur = idx;
            iter->next = gNpcSlotList[idx].next_idx;
            if (iter->next != 0xFFFF) {
                iter->nextNext = gNpcSlotList[iter->next].next_idx;
            } else {
                iter->nextNext = 0xFFFF;
            }
            return ctx->frame;
        }
        idx = gNpcSlotList[idx].next_idx;
    }
    return NULL;
}

void destroyNpcSlotChain(u16 slot) {
    u16 next;

    while (slot != 0xFFFF) {
        next = gNpcSlotList[slot].next_idx;
        if (gNpcSlotList[slot].npc != NULL) {
            unregisterAndFreeNpcSlot(slot, gNpcSlotList[slot].npc);
        } else {
            if (next != 0xFFFF) {
                gNpcSlotList[gNpcSlotList[slot].next_idx].prev_idx = gNpcSlotList[slot].prev_idx;
            }
            if (gNpcSlotList[slot].prev_idx != 0xFFFF) {
                gNpcSlotList[gNpcSlotList[slot].prev_idx].next_idx = gNpcSlotList[slot].next_idx;
            }
            gNpcSlotList[slot].next_idx = gNpcSlotListTail;
            if (gNpcSlotListTail != 0xFFFF) {
                gNpcSlotList[gNpcSlotListTail].prev_idx = slot;
            }
            gNpcSlotListTail = slot;
            gNpcSlotList[slot].prev_idx = 0xFFFF;
        }
        slot = next;
    }
}

/* Transform matrix (frame) of the NPC in slot idx, NULL if the slot is empty. A macro: as a static inline the
   result lands in a1 and is copied to s1 (score 39). */
#define PARENT_MTX(par, idx) { struct NpcContext *n_ = gNpcSlotList[idx].npc; par = NULL; if (n_ != NULL) par = (void *)n_->frame; }

/* Per-NPC data block of an NPC spawned by spawnChildNpcWithTransform (self->ctx). */
struct ChildNpcData {
    Mat4x3 mtx;        /* 0x00 rows: position, then three axes (0x24 = last row) */
    Mat4x3 localMtx;   /* 0x30 transform relative to the parent */
    Vec3f offset;      /* 0x60 */
    u16 parentSlot;    /* 0x6C */
    u16 linkSlot;      /* 0x6E */
    s32 attachModel;   /* 0x70 */
    s16 attachIndex;   /* 0x74 */
    s16 type;          /* 0x76 */
    u16 flags;         /* 0x78 */
};

/* View of struct InheritedSpawnMsg as the handler reads it. On message 1 the handler
   copies model and attach for every type; spawnInheritedNpcVariantA and B never set them (original game bug,
   reproduced and documented at those callers). */
struct ChildSpawnMsgView {
    u16 type;        /* 0x00 */
    u16 parentSlot;  /* 0x02 */
    u8 *mtx;         /* 0x04 */
    Vec3f *offset;   /* 0x08 */
    s32 model;       /* 0x0C */
    s32 attach;      /* 0x10 */
    u16 flags;       /* 0x14 */
};

typedef struct { f32 x, y, z; } ChildVec3;

/* Same body as getNextNpcIndexInChain. */
static inline u16 nextNpcIndexInChainInline(u16 slot) {
    if ((slot == 0xFFFF) || (gNpcSlotList[slot].next_idx == 0xFFFF)) {
        return 0xFFFF;
    } else {
        return gNpcSlotList[gNpcSlotList[slot].next_idx].npc->slot;
    }
}


s32 spawnChildNpcWithTransform(struct NpcContext *self, u16 msgId, void *msgData) {
    struct ChildNpcData *buf;
    s32 msg;
    u16 slot;
    f32 (*parentFrame)[3];
    Mat4x3 parentMtx;
    Mat4x3 parentInv;
    Vec3f delta;
    Mat4x3 localFrame;
    Mat4x3 parentMtx2;
    Mat4x3 worldMtx;
    s32 attachIndex;
    f32 zero;
    f32 one;
    struct ChildSpawnMsgView *view;

    msg = msgId;
    buf = (struct ChildNpcData *)self->ctx;
    switch (msg) {
    case 1: {
        // TODO(revisit): identical-arms branch on the spawn type, approved by the owner 2026-12-04; replace it if the original source shape turns up.
        /* No-op branch on the spawn type (identical arms, merged by cross-jumping). The join it leaves until jump2
           stops cse (both passes) from following the copy into the uses of view, so view stays a separate register (s0)
           from msgData (s5, read again for type 2). A plain `view = msgData;` is merged into msgData (score 54). The == 2
           compare reuses the constant-2 register of the outer switch; a test without it (NULL, flags, type 0/1)
           raises msgData's allocation priority over that constant's and swaps s4/s5 (score 8). */
        if (((struct ChildSpawnMsgView *)msgData)->type == 2) {
            view = msgData;
        } else {
            view = msgData;
        }
        if (view->mtx != NULL) {
            zmemcpy(buf, view->mtx, 0x30);
        }
        zero = 0.0f;
        buf->mtx[3][2] = zero;
        buf->mtx[3][1] = zero;
        buf->mtx[3][0] = zero;
        self->frame = (void *)buf;
        self->mesh = 0;
        linkNpcIntoChain(gNpcCategoryHeads[0x1F], self);
        buf->flags = view->flags;
        buf->type = view->type;
        buf->attachModel = view->model;
        buf->attachIndex = view->attach;
        buf->parentSlot = view->parentSlot;
        switch (buf->type) {
        case 0:
            PARENT_MTX(parentFrame, view->parentSlot);
            one = 1.0f;
            buildMat34FromFrame(parentMtx, parentFrame, one);
            parentMtx[3][2] = zero;
            parentMtx[3][1] = zero;
            parentMtx[3][0] = zero;
            mat3x3InverseInto(parentInv, parentMtx);
            delta[0] = buf->mtx[0][0] - parentFrame[0][0];
            delta[1] = buf->mtx[0][1] - parentFrame[0][1];
            delta[2] = buf->mtx[0][2] - parentFrame[0][2];
            transformVec3ByMat34(parentInv, delta, localFrame[0]);
            transformVec3ByMat34(parentInv, buf->mtx[1], localFrame[1]);
            transformVec3ByMat34(parentInv, buf->mtx[2], localFrame[2]);
            buildMat34FromFrame(buf->localMtx, localFrame, one);
            break;
        case 1:
            if (buf->flags & 1) {
                *(ChildVec3 *)buf->offset = *(ChildVec3 *)view->offset;
            }
            break;
        case 2:
            PARENT_MTX(parentFrame, view->parentSlot);
            zmemcpy(buf, parentFrame, 0x30);
            *(ChildVec3 *)buf->offset = *(ChildVec3 *)((struct ChildSpawnMsgView *)msgData)->offset; /* msgData, not view: s5 */
            break;
        }
        slot = 0xFFFF;
        {
            u16 idx = buf->parentSlot;
            if (idx != 0xFFFF) {
                if (gNpcSlotList[idx].npc != NULL) {
                    slot = allocateNpcSlot(NULL);
                    if (slot != 0xFFFF) {
                        linkNpcIntoChain(slot, gNpcSlotList[idx].npc);
                    }
                }
            }
        }
        buf->linkSlot = slot;
        return 1;
    }
    case 2:
        if (buf->linkSlot != 0xFFFF) {
            destroyNpcSlotChain(buf->linkSlot);
        }
        return 1;
    case 3:
        break;
    default:
        return 1;
    }
    {
        u16 linked = buf->linkSlot;
        if (linked != 0xFFFF) {
            linked = nextNpcIndexInChainInline(linked); /* the inline puts the entry address in v1, as in the target */
            if (linked == buf->parentSlot) {
                switch (buf->type) {
                case 0:
                    PARENT_MTX(parentFrame, linked);
                    buildMat34FromFrame(parentMtx2, parentFrame, 1.0f);
                    mat3x4Multiply(parentMtx2, buf->localMtx, worldMtx);
                    extractFrameFromMat34(buf->mtx, worldMtx);
                tail:
                    *(ChildVec3 *)buf->mtx[3] = *(ChildVec3 *)parentFrame[3];
                    return 1;
                case 1:
                    attachIndex = buf->attachIndex;
                    computeNamedAttachPointTransform((void *)buf->attachModel, 0, 0, &attachIndex, (f32 *)buf, 0, 0);
                    if (buf->flags & 1) {
                        buf->mtx[0][0] = buf->mtx[0][0] + buf->mtx[1][0] * buf->offset[0];
                        buf->mtx[0][1] = buf->mtx[0][1] + buf->mtx[1][1] * buf->offset[1];
                        buf->mtx[0][2] = buf->mtx[0][2] + buf->mtx[1][2] * buf->offset[2];
                    }
                    PARENT_MTX(parentFrame, buf->parentSlot);
                    break;
                case 2:
                    PARENT_MTX(parentFrame, linked);
                    buildMat34FromFrame(parentMtx2, parentFrame, 1.0f);
                    transformVec3ByMat34(parentMtx2, buf->offset, buf->mtx[0]);
                    *(ChildVec3 *)buf->mtx[1] = *(ChildVec3 *)parentFrame[1];
                    *(ChildVec3 *)buf->mtx[2] = *(ChildVec3 *)parentFrame[2];
                    break;
                default:
                    return 1;
                }
                goto tail;
            }
        }
    }
    destroyNpcSlotByIndex(self->slot);
    return 1;
}

/* Message passed to spawnChildNpcWithTransform. On message 1 the handler always reads model and the low half of attach;
 * it reads offset for type 2, and for type 1 when bit 0 of flags is set. */
struct InheritedSpawnMsg {
    s16 type;       /* 0x00 */
    s16 parentSlot; /* 0x02 */
    void *mtx;      /* 0x04 */
    f32 *offset;    /* 0x08 position */
    u32 model;      /* 0x0C */
    s32 attach;     /* 0x10 */
    s16 flags;      /* 0x14 */
};

s32 spawnChildNpcWithTransform(struct NpcContext *self, u16 msgId, void *msgData);

/* Same body as spawnNpcOfType, inlined into the spawnInheritedNpcVariant* functions. */
static inline u16 spawnNpcOfTypeInline(npc_update handler, void *initMsg, u32 flags, u8 priority) {
    u16 slot;
    struct NpcContext *npc;

    if (gNpcNextOpenSlot < 0) {
        for (slot = gNpcSlotList[1].prev_idx; slot != 0xFFFF; slot = gNpcSlotList[slot].prev_idx) {
            if ((gNpcSlotList[slot].npc != NULL) && (gNpcSlotList[slot].npc->dispatchDepth == 0)) {
                destroyNpcSlotByIndex(slot);
                break;
            }
        }
        if (gNpcNextOpenSlot < 0) {
            return 0xFFFF;
        }
    }
    npc = gNpcContextArrayPtrs[gNpcNextOpenSlot--];
    npc->ctx = NULL;
    npc->frame = NULL;
    npc->mesh = 0;
    npc->update_func = handler;
    npc->object = 0;
    npc->flags = flags;
    npc->linkCount = 0;
    npc->dispatchDepth = 0;
    npc->priority = priority;
    npc->slot = allocateNpcSlot(npc);
    if (npc->slot == 0xFFFF) {
        gNpcNextOpenSlot++;
        return 0xFFFF;
    }
    gNpcSlotList[npc->slot].npc = npc;
    linkNpcIntoChain(0U, npc);
    allocNpcDataBlock(npc);
    slotDispatcherIter(npc->slot, 1, initMsg);
    return npc->slot;
}

/* Original bug: the target never sets msg.model or msg.attach, but spawnChildNpcWithTransform copies both
 * (lw 0xC at 0x8003F28C, lhu 0x12 at 0x8003F298) on message 1 for every type. */
u16 spawnInheritedNpcVariantA(u16 parentSlot, f32 *pos) {
    struct InheritedSpawnMsg msg;
    f32 dt;
    u16 ret;

    msg.parentSlot = parentSlot;
    msg.type = 2;
    msg.offset = pos;
    msg.flags = 0;
    msg.mtx = NULL;
    ret = spawnNpcOfTypeInline(spawnChildNpcWithTransform, &msg, 1, gNpcSlotList[(u16)parentSlot].npc->priority + 1);
    if (ret != 0xFFFF) {
        dt = 0.033333335f;
        slotDispatcherIter(ret, 3, &dt);
    }
    return ret;
}

/* Original bug: the target never sets msg.model or msg.attach (nor msg.offset, presumably read only when
 * flags is set), but spawnChildNpcWithTransform copies both
 * (lw 0xC at 0x8003F28C, lhu 0x12 at 0x8003F298) on message 1 for every type. */
u16 spawnInheritedNpcVariantB(u16 parentSlot, void *transform) {
    struct InheritedSpawnMsg msg;
    f32 dt;
    u16 ret;

    msg.parentSlot = parentSlot;
    msg.type = 0;
    msg.mtx = transform;
    msg.flags = 0;
    ret = spawnNpcOfTypeInline(spawnChildNpcWithTransform, &msg, 1, gNpcSlotList[(u16)parentSlot].npc->priority + 1);
    if (ret != 0xFFFF) {
        dt = 0.033333335f;
        slotDispatcherIter(ret, 3, &dt);
    }
    return ret;
}

/* Original bug: the target ignores the result of computeNamedAttachPointTransform ($v0 is overwritten at 0x8003FA78).
 * On failure that function writes neither output, so the unset mtx and attach go into the spawn message, which
 * spawnChildNpcWithTransform copies (msg+0x4 matrix at 0x8003F240, lhu 0x12 at 0x8003F298). This version
 * keeps that behaviour. See docs/matching/reports/3F160.md. */
u16 spawnInheritedNpcVariantC(u16 parentSlot, char *attachName, f32 *pos) {
    struct InheritedSpawnMsg msg;
    f32 mtx[12];
    s32 attach;
    f32 dt;
    struct NpcContext *parent;
    u16 ret;

    parent = gNpcSlotList[(u16)parentSlot].npc;
    // original game bug, kept to match: the result is ignored. On failure mtx and attach stay unset and are
    // copied into the spawn message.
    computeNamedAttachPointTransform((void *)parent->mesh, (u8 *)attachName, 0, &attach, mtx, 0, 0);
    msg.type = 1;
    msg.parentSlot = parentSlot;
    msg.model = parent->mesh;
    msg.mtx = mtx;
    msg.attach = attach;
    if (pos != NULL) {
        msg.flags = 1;
        msg.offset = pos;
    } else {
        msg.flags = 0;
    }
    ret = spawnNpcOfTypeInline(spawnChildNpcWithTransform, &msg, 1, parent->priority + 1);
    if (ret != 0xFFFF) {
        dt = 0.033333335f;
        slotDispatcherIter(ret, 3, &dt);
    }
    return ret;
}

void freeNpcSlotArray(void) {
    rs_free(gNpcSlotList);
    gNpcSlotList = NULL;
}

u16 findActiveNpcInSlotChain(u16 slot, struct findActiveNpcInSlotChain_arg1 *iter) {
    while (slot != 0xFFFF) {
        if (gNpcSlotList[slot].npc != NULL) {
            if (iter != NULL) {
                iter->cur = slot;
                iter->next = gNpcSlotList[slot].next_idx;
                if (iter->next != 0xFFFF) {
                    iter->nextNext = gNpcSlotList[iter->next].next_idx;
                } else {
                    iter->nextNext = 0xFFFF;
                }
            }
            return gNpcSlotList[slot].npc->slot;
        }
        slot = gNpcSlotList[slot].next_idx;
    }
    return 0xFFFF;
}

void *findFirstNpcFrameInSlotChain(u16 slot, struct findActiveNpcInSlotChain_arg1 *iter) {
    struct NpcContext *ctx;

    while (slot != 0xFFFF) {
        ctx = gNpcSlotList[slot].npc;
        if (ctx != NULL && ctx->frame != NULL) {
            if (iter != NULL) {
                iter->cur = slot;
                iter->next = gNpcSlotList[slot].next_idx;
                if (iter->next != 0xFFFF) {
                    iter->nextNext = gNpcSlotList[iter->next].next_idx;
                } else {
                    iter->nextNext = 0xFFFF;
                }
            }
            return ctx->frame;
        }
        slot = gNpcSlotList[slot].next_idx;
    }
    return NULL;
}

void allocNpcContextArrays(void) {
    s32 i;

    gNpcContextArray     = rs_malloc(sizeof(struct NpcContext)  * 0xC0, 0U);
    gNpcContextArrayPtrs = rs_malloc(sizeof(struct NpcContext*) * 0xC0, 0U);
    for (i = 0xBF; i >= 0; i--) {
        gNpcContextArrayPtrs[i] = &gNpcContextArray[i];
    }
    gNpcNextOpenSlot = 0xBF;
    gNpcLargeDataBlocks = NULL;
    gNpcSmallDataBlocks = NULL;
}

void destroyNpcContextArrays(void) {
    UNIDENTIFIED_TYPE *node;

    while (gNpcNextOpenSlot < 191) {
        destroyTransientNpcSlots();
    }
    node = gNpcSmallDataBlocks;
    while (node != NULL) {
        gNpcSmallDataBlocks = ((struct NpcDataBlock *)node)->next;
        rs_free(node);
        node = gNpcSmallDataBlocks;
    }
    node = gNpcLargeDataBlocks;
    while (node != NULL) {
        gNpcLargeDataBlocks = ((struct NpcDataBlock *)node)->next;
        rs_free(node);
        node = gNpcLargeDataBlocks;
    }
    rs_free(gNpcContextArrayPtrs);
    rs_free(gNpcContextArray);
    gNpcContextArrayPtrs = NULL;
    gNpcContextArray = NULL;
}

u16 spawnNpcWithSubtype(npc_update handler, void *initMsg, u32 flags, u8 priority) {
    u16 slot;
    struct NpcContext *npc;

    if (gNpcNextOpenSlot < 0) {
        for (slot = gNpcSlotList[1].prev_idx; slot != 0xFFFF; slot = gNpcSlotList[slot].prev_idx) {
            if ((gNpcSlotList[slot].npc != NULL) && (gNpcSlotList[slot].npc->dispatchDepth == 0)) {
                destroyNpcSlotByIndex(slot);
                break;
            }
        }
        if (gNpcNextOpenSlot < 0) {
            return 0xFFFF;
        }
    }
    npc = gNpcContextArrayPtrs[gNpcNextOpenSlot--];
    npc->ctx = NULL;
    npc->frame = NULL;
    npc->mesh = 0;
    npc->update_func = handler;
    npc->object = 0;
    npc->flags = flags;
    npc->linkCount = 0;
    npc->dispatchDepth = 0;
    npc->priority = priority;
    npc->slot = allocateNpcSlot(npc);
    if (npc->slot == 0xFFFF) {
        gNpcNextOpenSlot++;
        return 0xFFFF;
    }
    gNpcSlotList[npc->slot].npc = npc;
    linkNpcIntoChain(0U, npc);
    allocNpcDataBlock(npc);
    slotDispatcherIter(npc->slot, 8, initMsg);
    return npc->slot;
}

u16 spawnNpcOfType(npc_update handler, void *initMsg, u32 flags, u8 priority) {
    u16 slot;
    struct NpcContext *npc;

    if (gNpcNextOpenSlot < 0) {
        for (slot = gNpcSlotList[1].prev_idx; slot != 0xFFFF; slot = gNpcSlotList[slot].prev_idx) {
            if ((gNpcSlotList[slot].npc != NULL) && (gNpcSlotList[slot].npc->dispatchDepth == 0)) {
                destroyNpcSlotByIndex(slot);
                break;
            }
        }
        if (gNpcNextOpenSlot < 0) {
            return 0xFFFF;
        }
    }
    npc = gNpcContextArrayPtrs[gNpcNextOpenSlot--];
    npc->ctx = NULL;
    npc->frame = NULL;
    npc->mesh = 0;
    npc->update_func = handler;
    npc->object = 0;
    npc->flags = flags;
    npc->linkCount = 0;
    npc->dispatchDepth = 0;
    npc->priority = priority;
    npc->slot = allocateNpcSlot(npc);
    if (npc->slot == 0xFFFF) {
        gNpcNextOpenSlot++;
        return 0xFFFF;
    }
    gNpcSlotList[npc->slot].npc = npc;
    linkNpcIntoChain(0U, npc);
    allocNpcDataBlock(npc);
    slotDispatcherIter(npc->slot, 1, initMsg);
    return npc->slot;
}

struct NpcContext *getNpcContextByIndex(u16 slot) {
    return slot != 0xFFFF ? gNpcSlotList[slot].npc : NULL;
}

void *getNpcFrame(u16 slot) {
    if (slot != 0xFFFF && gNpcSlotList[slot].npc != NULL) {
        return gNpcSlotList[slot].npc->frame;
    } else {
        return NULL;
    }
}

u16 createNpcReference(u16 unusedHead UNUSED, u16 npcSlot) {
    u16 ref;

    ref = 0xFFFF;
    if (npcSlot != 0xFFFF) {
        if (gNpcSlotList[npcSlot].npc != NULL) {
            ref = allocateNpcSlot(NULL);
            if (ref != 0xFFFF) {
                linkNpcIntoChain(ref, gNpcSlotList[npcSlot].npc);
            }
        }
    }
    return ref;
}

u16 getNextNpcIndexInChain(u16 slot) {
    if ((slot == 0xFFFF) || (gNpcSlotList[slot].next_idx == 0xFFFF)) {
        return 0xFFFF;
    } else {
        return gNpcSlotList[gNpcSlotList[slot].next_idx].npc->slot;
    }
}

u16 getNpcNextSlotIndex(u16 slot) {
    u16 ret;
    if (slot != 0xFFFF) {
        ret = gNpcSlotList[slot].next_idx;
    } else {
        ret = 0xFFFF;
    }
    return ret;
}

void destroyTransientNpcSlots(void) {
    u16 slot;

    for (slot = gNpcSlotList[1].prev_idx; slot != 0xFFFF; slot = gNpcSlotList[slot].prev_idx) {
        if ((gNpcSlotList[slot].npc != NULL) && (gNpcSlotList[slot].npc->dispatchDepth == 0)) {
            destroyNpcSlotByIndex(slot);
            break;
        }
    }
}

INCLUDE_ASM("asm/nonmatchings/main/npc_slots", fake_func_80040304);
