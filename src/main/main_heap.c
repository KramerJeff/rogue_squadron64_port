// The game heap (rs_malloc / rs_free), guarded by the one-message queue gHeapLockQueue. Three block lists of
// struct heapBlockHeader: gMainHeap (main BSS end to the heap top, with fixed framebuffer regions carved out),
// gOverlayGapHeap (unused overlay space, see scene_bss_clear.c) and gFramebufferHeap (a free framebuffer, rs_malloc
// flag 4). Entry points: initMainHeap and rebuildMainHeap (boot_threads.c), rs_malloc, rs_free,
// setOverlayGapHeap, discardFramebufferHeap, getTotalFreeHeapSize, findLargestFreeHeapChunk.
#include "common.h"
#include "game_config.h"
#include "PR/ultratypes.h"
#include "main/boot_threads.h"

#include "PR/os.h"
#include "main/main_heap.h"
#include "main/video_scheduler.h"
#include "PR/mbi.h"
#include "PR/sptask.h"
#include "main/display_list_builder.h"


OSMesgQueue gHeapLockQueue;
OSMesg gHeapLockMesg;
struct heapBlockHeader *gFramebufferHeap;
struct heapBlockHeader *gOverlayGapHeap;
u32 bss_pad_02420;
struct HeapFixedRegion *gMainHeapFixedRegions;
u32 gMainHeapFixedRegionCount;
struct heapBlockHeader *gMainHeapStart;
struct heapBlockHeader *gMainHeapEnd;
struct heapBlockHeader *gMainHeap;

s32 setOverlayGapHeap(struct heapBlockHeader *start, s32 size) {
    if ((start != 0) & (size != 0)) {
        buildHeapFreeList(&gOverlayGapHeap, 0, NULL, start, (struct heapBlockHeader *)((uintptr_t)start + size), 1);
    } else {
        gOverlayGapHeap = NULL;
    }
    return 1;
}

void discardFramebufferHeap(void) {
    gFramebufferHeap = NULL;
}

void ensureFramebufferHeap(void) {
    struct heapBlockHeader *base;
    struct HeapFixedRegion region;

    if (gFramebufferHeap == NULL && gFrameRenderState.sched.frameInProgress == 0 && !(gBootConfigPtr->memoryConfig.flags & 0x80)) {
        base = (struct heapBlockHeader *)acquireFreeBufferSlot();
        if (gBootConfigPtr->memoryConfig.flags & 0x200) {
            buildHeapFreeList(&gFramebufferHeap, 0, NULL, base, (struct heapBlockHeader *)((uintptr_t)base + computeFramebufferByteSize()), 1);
        } else {
            u32 *end; // matching artifact: reading the global directly changes the code

            region.dataAddress = (uintptr_t)base + computeFramebufferByteSize();
            end = (u32 *)&gVideoBufferAddresses[3];
            region.dataSize = *end - region.dataAddress;
            if (region.dataSize == 0) {
                buildHeapFreeList(&gFramebufferHeap, 0, NULL, base, (struct heapBlockHeader *)((uintptr_t)base + computeFramebufferByteSize()), 1);
            } else {
                buildHeapFreeList(&gFramebufferHeap, 1, &region, base, (struct heapBlockHeader *)(*end + computeFramebufferByteSize()), 1);
            }
        }
    }
}

u32 getTotalFreeHeapSize(void) {
    u32 total;
    struct heapBlockHeader *block;
    u32 heapIndex;

    block = gMainHeap;
    total = 0;
    heapIndex = 0;
    while ((heapIndex < 2) & (block != NULL)) {
        while (!(block->state & 8)) {
            if (block->state & 1) total += block->size;
            block = (struct heapBlockHeader*)((uintptr_t)block + block->size + sizeof(struct heapBlockHeader));
        }
        block = gOverlayGapHeap;
        heapIndex++;
    }
    return total;
}

u32 findLargestFreeHeapChunk(void) {
    s32 largest;
    struct heapBlockHeader *block;
    u32 heapIndex;

    block = gMainHeap;
    largest = 0;
    heapIndex = 0;
    while ((heapIndex < 2) & (block != NULL)) {
        while (!(block->state & 8)) {
            if ((block->state & 1) && ((uintptr_t)largest < block->size)) largest = block->size;
            block = (struct heapBlockHeader*)((uintptr_t)block + block->size + sizeof(struct heapBlockHeader));
        }
        block = gOverlayGapHeap;
        heapIndex++;
    }
    return largest;
}

void *rs_malloc(u32 size, u16 flags) {
    struct heapBlockHeader *heaps[2];
    struct heapBlockHeader *block;
    struct heapBlockHeader *found;
    struct heapBlockHeader *result;
    u32 blockSize;
    u32 heapIndex;
    u32 heapCount;
    struct heapBlockHeader *rest;

    result = NULL;
    if (size != 0) {
        osRecvMesg(&gHeapLockQueue, NULL, 1);
        blockSize = (size + 0xF) & ~0xF;
        if (flags & 4) {
            ensureFramebufferHeap();
            heapCount = 1;
            if (gFramebufferHeap == NULL) goto unlock;
            heaps[0] = gFramebufferHeap;
        } else {
            if (gOverlayGapHeap != NULL) {
                if (flags & 0x10) {
                    heaps[0] = gOverlayGapHeap;
                    heaps[1] = gMainHeap;
                } else {
                    heaps[0] = gMainHeap;
                    heaps[1] = gOverlayGapHeap;
                }
                heapCount = 2;
            } else {
                heapCount = 1;
                heaps[0] = gMainHeap;
            }
        }
        found = NULL;
        for (heapIndex = 0; heapIndex < heapCount; heapIndex++) {
            block = heaps[heapIndex];
            while(!(block->state & 8)) {
                // I hate this, but I can't get it to match any other way...
                if ((block->state & 1) && (block->size >= blockSize) && (found = block, ((flags & 0x88) != 8))) break;
                block = (struct heapBlockHeader *)((uintptr_t)block + block->size + sizeof(struct heapBlockHeader));
            }
            if (found == NULL) continue;
            result = found + 1;
            found->state = 2;
            found->flags = flags;
            if (blockSize != found->size) {
                rest = (struct heapBlockHeader *)((uintptr_t)result + blockSize);
                if ((uintptr_t) (found->size - blockSize) >= 0x20U) {
                    rest->state = 1;
                    rest->size = (s32) ((found->size - blockSize) - 0x10);
                    found->size = blockSize;
                }
            }
            break;
        }
unlock:
        osSendMesg(&gHeapLockQueue, NULL, 0);
    }
    return result;
}

static inline u8 freeBlockInHeap(struct heapBlockHeader *block, struct heapBlockHeader *target) {
    struct heapBlockHeader *prev;
    struct heapBlockHeader *next;

    prev = NULL;
    while (!(block->state & 8)) {
        next = (struct heapBlockHeader *)((uintptr_t)block + block->size + sizeof(struct heapBlockHeader));
        if (block->state & 2) {
            if (target == block) {
                u8 ok = !(block->state & 4); // matching artifact: a plain bit test gives shorter code
                if (!ok) {
                    return 0;
                }
                target->state = 1;
                if ((next->state & 1) && !(next->state & 4)) {
                    target->size += sizeof(struct heapBlockHeader) + next->size;
                }
                if (prev != NULL) {
                    if ((prev->state & 1) && !(prev->state & 4)) {
                        prev->size += sizeof(struct heapBlockHeader) + block->size;
                    }
                }
                return 1;
            }
        }
        prev = block;
        block = next;
    }
    return 0;
}

void rs_free(void *ptr) {
    struct heapBlockHeader *target;

    if (ptr != NULL) {
        osRecvMesg(&gHeapLockQueue, NULL, 1);
        target = (struct heapBlockHeader *)ptr - 1;
        if (!freeBlockInHeap(gMainHeap, target)) {
            if (gOverlayGapHeap == NULL || !freeBlockInHeap(gOverlayGapHeap, target)) {
                if (gFramebufferHeap != NULL) {
                    freeBlockInHeap(gFramebufferHeap, target);
                }
            }
        }
        osSendMesg(&gHeapLockQueue, NULL, 0);
    }
}

static inline void initHeapLock(void) {
    osCreateMesgQueue(&gHeapLockQueue, &gHeapLockMesg, 1);
    osSendMesg(&gHeapLockQueue, NULL, 0);
}

inline void buildHeapFreeList(struct heapBlockHeader **listHead, u32 regionCount, struct HeapFixedRegion *regions, struct heapBlockHeader *start, struct heapBlockHeader *end, u8 isNewList) {
    struct heapBlockHeader *block;
    struct heapBlockHeader *target;
    struct heapBlockHeader *next;
    struct HeapFixedRegion *region;
    s32 size;
    s32 avail;
    u32 idx;

    initHeapLock();
    if (isNewList != 0) {
        *listHead = start;
        start->state = 1;
        (*listHead)->flags = 0;
        (*listHead)->size = (uintptr_t)end - (uintptr_t)start - 0x20;
    } else {
        block = start;
        do {
            target = block;
            block = (struct heapBlockHeader *)((u8 *)block + block->size + 0x10);
        } while (!(block->state & 8));
        target->size = (uintptr_t)end - (uintptr_t)target - 0x20;
    }
    end[-1].state = 8;
    end[-1].flags = 0;
    end[-1].size = 0;
    for (idx = 0; idx < regionCount; idx++) {
        region = &regions[idx];
        block = *listHead;
        target = (struct heapBlockHeader *)(region->dataAddress - 0x10);
        size = (region->dataSize + 0xF) & ~0xF;
        while (!(block->state & 8)) {
            next = (struct heapBlockHeader *)((uintptr_t)block + block->size) + 1;
            if (((uintptr_t)target >= (uintptr_t)block) & ((uintptr_t)target < (uintptr_t)next)) {
                target->state = 6;
                target->flags = 0;
                if (target != block) {
                    block->size = (uintptr_t)target - (uintptr_t)block - 0x10;
                }
                avail = (uintptr_t)next - (uintptr_t)target - 0x10;
                if (avail != size) {
                    if ((uintptr_t)(avail - size) >= 0x21) {
                        struct heapBlockHeader *n = (struct heapBlockHeader *)((u8 *)target + size);
                        n[1].state = 1;
                        n[1].flags = 0;
                        n[1].size = avail - size - 0x10;
                    } else {
                        size = avail;
                    }
                }
                target->size = size;
                break;
            }
            block = next;
        }
    }
}

void initMainHeap(u32 regionCount, struct HeapFixedRegion *regions, struct heapBlockHeader *start, struct heapBlockHeader *end) {
    u32 pad[2] UNUSED; // unused; the target frame has these 8 bytes

    gMainHeapFixedRegions = regions;
    gMainHeapFixedRegionCount = regionCount;
    gMainHeapStart = start;
    gMainHeapEnd = end;
    buildHeapFreeList(&gMainHeap, regionCount, regions, start, end, 1);
    gOverlayGapHeap = NULL;
    gFramebufferHeap = NULL;
}

static inline void releaseFixedBlock(struct heapBlockHeader *block, struct heapBlockHeader *target) {
    struct heapBlockHeader *prev;
    struct heapBlockHeader *next;

    prev = NULL;
    while (!(block->state & 8)) {
        next = (struct heapBlockHeader *)((uintptr_t)block + block->size + sizeof(struct heapBlockHeader));
        if (block->state & 2) {
            if (target == block) {
                target->state = 1;
                if ((next->state & 1) && !(next->state & 4)) {
                    target->size += sizeof(struct heapBlockHeader) + next->size;
                }
                if (prev != NULL) {
                    if ((prev->state & 1) && !(prev->state & 4)) {
                        prev->size += sizeof(struct heapBlockHeader) + block->size;
                    }
                }
                return;
            }
        }
        prev = block;
        block = next;
    }
}

void rebuildMainHeap(u32 regionCount, struct HeapFixedRegion *regions, struct heapBlockHeader *start, struct heapBlockHeader *end) {
    struct heapBlockHeader *block;
    u32 pad[2] UNUSED; // unused; the target frame has these 8 bytes

    gMainHeapFixedRegions = regions;
    gMainHeapFixedRegionCount = regionCount;
    gMainHeapStart = start;
    gMainHeapEnd = end;
    block = gMainHeap;
    // matching artifact: the scalar (non-struct) access keeps this load below the global stores in gcc 2.7.2
    while (!(*(u16 *)block & 8)) {
        if ((block->state & 6) && !(block->flags & 0x80)) {
            releaseFixedBlock(gMainHeap, block);
        }
        block = (struct heapBlockHeader *)((uintptr_t)block + block->size + sizeof(struct heapBlockHeader));
    }
    buildHeapFreeList(&gMainHeap, regionCount, regions, start, end, 0);
    gOverlayGapHeap = NULL;
    gFramebufferHeap = NULL;
}
