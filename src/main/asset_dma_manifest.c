// Asset loading from the ROM data blob. initDmaSlots reads the data block header table (gDataBlockHeaders) and
// starts the asset service worker (mainEventQueueWorker). The worker serves requests to open, read (raw or
// zlib-inflated, processAssetLoadStep) and close assets held in gAssetHandles, found through the per-segment
// manifests in gManifestTable. Clients call findAssetAcrossSegments / setupAssetDma / teardownAssetDma.
// The ROM reads go through 8 chunked PI DMA slots (submitDmaSlot, waitDmaSlotComplete, pollDmaSlotStep).
#include "rs64_native.h"
#include "common.h"
#include "main/main_heap.h"
#include "common_variables.h"

#include "main/overlay_loading.h"
#include "main/asset_dma_manifest.h"
#include "main/pi_dma_worker.h"
#include "main/service_workers.h"
#include "main/string_utils.h"
#include "PR/ultratypes.h"
#include "main/boot_threads.h"
#include "game_config.h"
#include "main/rs_heap_blocks.h"
#include "compiler/gcc/string.h"

OSMesg      gPiMgrMesgBuf[8];
OSMesgQueue gPiMgrMesgQueue;
u32 bss_pad0_04080;
OSIoMesg    dmaSlotIoMesg[8];
OSMesg      dmaSlotMesgBuffer[8];
OSMesgQueue dmaSlotMesgQueue[8];
OSMesg      gDmaSlotLockMesg;
u32 bss_pad1_04080;
u32 bss_pad2_04080;
OSMesgQueue gDmaSlotLockQueue;
s32         nextOpenDmaSlot;
s32         dmaSlotsAvailable;
u8         *dmaSlotDestAddr[8];
s32         dmaSlotTotalTxSize[8];
u8         *dmaSlotSrcAddr[8];
s32         dmaSlotTxSoFar[8];
s32         dmaSlotTxRemaning[8];
s32         dmaSlotTxThisStep[8];
volatile u8 dmaSlotMutex; /* set by the asset worker thread, polled by PI DMA request callers (pi_dma_worker.c) */
u8 bss_pad3_04080;
u8 bss_pad4_04080;
u8 bss_pad5_04080;
struct data_block_header_entry *gDataBlockHeaders;
u32 bss_pad6_04080;
u32 bss_pad7_04080;
struct ManifestSegment gManifestTable[4];
struct AssetHandle  gAssetHandles[16];
s32 gDataBlockHeaderCount;
u8 *gDataBlocksRomStart;
s32 gRsHeapSize;
s32 gRsHeapRequestedSize;
u8 *gRsHeapBuffer;
OSId gAssetWorkerId;
u32 bss_pad8_04080;
u32 bss_pad9_04080;
struct AssetRequest gAssetRequestRing[8];
struct ServiceMessage gServiceWorkerMesgBuf[8];
u32 gAssetRequestReadIndex;
s32 gAssetRequestWriteIndex;
s32 gServiceWorkerMesgBufNext;
s32 gAssetRequestFreeCount;
s32 gServiceWorkerMesgBufFree;
u32 dmaSlotMaxTxStepSize;

s32 submitDmaSlot(u8 *src, u8 *dest, s32 size) {
    s32 slot;
    s32 nextSlot;
    s32 stepSize;
    s32 rounded;

    osRecvMesg(&gDmaSlotLockQueue, NULL, 1);
    slot = nextOpenDmaSlot;
    nextSlot = slot + 1;
    rounded = nextSlot;
    if (nextSlot < 0) {
        rounded = slot + 8;
    }
    nextOpenDmaSlot = nextSlot - ((rounded >> 3) * 8);
    dmaSlotDestAddr[slot]    = dest;
    dmaSlotTotalTxSize[slot] = size;
    dmaSlotSrcAddr[slot]     = src;
    dmaSlotTxRemaning[slot]  = size;
    dmaSlotTxSoFar[slot]     = 0;
    if (dmaSlotMaxTxStepSize >= (u32)size) {
        stepSize = size;
    } else {
        stepSize = dmaSlotMaxTxStepSize;
    }
    dmaSlotTxThisStep[slot] = stepSize;
    while (dispatchPendingPiDmaToWorker(0) == 1) {
        yieldThreadRet1(gAssetWorkerId);
    }
    dmaSlotMutex = 0;
    osWritebackDCache(dest, stepSize);
    osPiStartDma(&dmaSlotIoMesg[slot], 0, 0, (u32)src, dest, stepSize, &dmaSlotMesgQueue[slot]);
    dmaSlotMutex = 1;
    dmaSlotsAvailable -= 1;
    osSendMesg(&gDmaSlotLockQueue, (void *)1, 1);
    return slot;
}

void waitDmaSlotComplete(s32 slot) {
    s32 stepSize;
    u8 *dest;
    u8 *src;

    do {
        osRecvMesg(&dmaSlotMesgQueue[slot], NULL, 1);
        osYieldThread();
        osInvalDCache(&dmaSlotDestAddr[slot][dmaSlotTxSoFar[slot]], dmaSlotTxThisStep[slot]);
        dmaSlotTxRemaning[slot] -= dmaSlotTxThisStep[slot];
        dmaSlotTxSoFar[slot] += dmaSlotTxThisStep[slot];
        dmaSlotMutex = 0;
        if (dmaSlotTxRemaning[slot] == 0) break;
        if (dmaSlotMaxTxStepSize >= (u32)dmaSlotTxRemaning[slot]) {
            stepSize = dmaSlotTxRemaning[slot];
        } else {
            stepSize = dmaSlotMaxTxStepSize;
        }
        dmaSlotTxThisStep[slot] = stepSize;
        dest = &dmaSlotDestAddr[slot][dmaSlotTxSoFar[slot]];
        src = &dmaSlotSrcAddr[slot][dmaSlotTxSoFar[slot]];
        while (dispatchPendingPiDmaToWorker(0) == 1) {
            yieldThreadRet1(gAssetWorkerId);
        }
        osWritebackDCache(dest, stepSize);
        osPiStartDma(&dmaSlotIoMesg[slot], 0, 0, (u32)src, dest, stepSize, &dmaSlotMesgQueue[slot]);
        dmaSlotMutex = 1;
    } while(dmaSlotTxRemaning[slot] != 0);
    dmaSlotsAvailable += 1;
    dispatchPendingPiDmaToWorker(1);
}

s32 pollDmaSlotStep(s32 slot) {
    u32 stepSize;
    u8 *dest;
    u8 *src;

    if (osRecvMesg(&dmaSlotMesgQueue[slot], NULL, 1) != -1) {
        osYieldThread();
        osInvalDCache(&dmaSlotDestAddr[slot][dmaSlotTxSoFar[slot]], dmaSlotTxThisStep[slot]);
        dmaSlotTxRemaning[slot] -= dmaSlotTxThisStep[slot];
        dmaSlotTxSoFar[slot] += dmaSlotTxThisStep[slot];
        dmaSlotMutex = 0;
        if (dmaSlotTxRemaning[slot] != 0) {
            if (dmaSlotMaxTxStepSize >= (u32)dmaSlotTxRemaning[slot]) {
                stepSize = dmaSlotTxRemaning[slot];
            } else {
                stepSize = dmaSlotMaxTxStepSize;
            }
            dmaSlotTxThisStep[slot] = stepSize;
            dest = &dmaSlotDestAddr[slot][dmaSlotTxSoFar[slot]];
            src = &dmaSlotSrcAddr[slot][dmaSlotTxSoFar[slot]];
            while (dispatchPendingPiDmaToWorker(0) == 1) {
                yieldThreadRet1(gAssetWorkerId);
            }
            osWritebackDCache(dest, stepSize);
            osPiStartDma(&dmaSlotIoMesg[slot], 0, 0, (u32)src, dest, stepSize, &dmaSlotMesgQueue[slot]);
            dmaSlotMutex = 1;
            return 0;
        } else {
            dmaSlotsAvailable += 1;
            dispatchPendingPiDmaToWorker(1);
            return 1;
        }
    }
    return 0;
}

struct manifest_entry *find_manifest_entry(s32 idx, char *entry_name, u32 unused UNUSED) {
    char path[0x100];
    char component[0x18];
    s32 dirEntries;
    s32 remaining;
    char *cursor;
    char *slash;
    struct manifest_entry *entry;

    // Copy the segment's path prefix to path
    rs_strcpy(path, gManifestTable[idx].pathPrefix);
    // If its non-null and doesn't end with '/'
    if ((path[0] != 0) && (path[strlen(path) - 1] != '/')) {
        // Append '/' to path
        rs_strcat(path, "/");
    }
    // Append `entry_name` to path
    rs_strcat(path, entry_name);
    // Append '/' to path
    rs_strcat(path, "/");
    entry = gManifestTable[idx].manifest;
    remaining = gManifestTable[idx].entry_count;
    // Get the address of the first '/'
    cursor = path;
    slash = strchr(cursor, '/');
    // Copy everything from the start of the string to the first '/' to component
    rs_strncpy(component, cursor, slash - cursor);
    // Append a null-byte to component
    component[slash - cursor] = 0;
    // Point cursor to the byte immediately after the first '/'
    cursor = slash + 1;
    do {
        // If the current entry's name doesn't match component
        if (rs_strncmp(component, entry->name, 0x10) != 0) {
            // If the current entry is a directory
            if ((entry->flags & 0x80) != 0) {
                // Skip the entire directory
                dirEntries = entry->directory_size >> 5;
                entry += dirEntries;
                remaining -= dirEntries;
            } else {
                // Otherwise, the entry is a file
                entry++;
                remaining--;
            }
        } else { // Name matches component
            // Entry is a file
            if (!(entry->flags & 0x80)){
                // Success! Return the entry
                return entry;
            } else {
                // Entry is a directory
                // Set entry count to the directory's size
                remaining = entry->directory_size >> 5;
                // Get the address of the first '/' after the top directory
                slash = strchr(cursor, '/');
                // Copy everything from the start of cursor to the first '/' to component
                rs_strncpy(component, cursor, slash - cursor);
                // Append a null-byte to component
                component[slash - cursor] = 0;
                // Point cursor to the byte immediately after the first '/'
                cursor = slash + 1;
                // Skip the directory entry, we only care about its sub-entries
                entry++;
                remaining--;
            }
        }
    } while (remaining > 0);
    // Failed to find, return NULL
    return NULL;
}

static inline struct manifest_entry *findEntryInSegments(s32 *seg, char *name, u32 flag) {
    u32 i;
    struct manifest_entry *e;

    if (*seg == -1) {
        for (i = 0; i < 4; i++) {
            if (gManifestTable[i].loaded != 0) {
                e = find_manifest_entry(i, name, flag);
                if (e != NULL) {
                    *seg = i;
                    return e;
                }
            }
        }
        return NULL;
    }
    return find_manifest_entry(*seg, name, flag);
}

s32 queueAssetRequest(struct ServiceMessage *msg) {
    s32 slot;
    s32 nextSlot;
    s32 rounded;

    slot = gAssetRequestWriteIndex;
    nextSlot = slot + 1;
    rounded = nextSlot;
    if (nextSlot < 0) {
        rounded = slot + 8;
    }
    gAssetRequestWriteIndex = nextSlot - ((rounded >> 3) * 8);
    gAssetRequestFreeCount -= 1;
    gAssetRequestRing[slot].unk02 = 0;
    gAssetRequestRing[slot].msg = msg;
    gAssetRequestRing[slot].active = 1;
    switch (msg->flagtype.as_struct.type) {
    case 0:
        gAssetRequestRing[slot].type = 0;
        break;
    case 1:
        gAssetRequestRing[slot].type = msg->flagtype.as_struct.type;
        break;
    case 2:
        gAssetRequestRing[slot].type = msg->flagtype.as_struct.type;
        gAssetRequestRing[slot].flags = 0;
        gAssetRequestRing[slot].loadState[0] = 0;
    default:
        break;
    }
    return 1;
}

s32 openAssetHandle(s32 *outHandle) {
    s32 i;

    for (i = 0; i < 0x10; i++) {
        if (gAssetHandles[i].inUse == 0) break;
    }
    if (gAssetHandles[i].inUse == 0) {
        gAssetHandles[i].inUse = 1;
        gAssetHandles[i].manifestEntry = (struct manifest_entry *) gAssetRequestRing[gAssetRequestReadIndex].msg->source;
        gAssetHandles[i].unk0C = gAssetRequestRing[gAssetRequestReadIndex].msg->size;
        gAssetHandles[i].unk08 = 0;
        gAssetHandles[i].segment = gAssetRequestRing[gAssetRequestReadIndex].msg->offset;
        gAssetHandles[i].unk14 = 0;
        *outHandle = i;
    }
    return 1;
}

// The request part of a ServiceMessage message, starting at its 0x18 field
struct asset_req {
    intptr_t handle; /* 0x00 (msg 0x18) index into gAssetHandles */
    u32 offset; /* 0x04 (msg 0x1C) */
    u32 size;   /* 0x08 (msg 0x20) */
    u8 *dest;   /* 0x0C (msg 0x24) */
};

// AssetRequest viewed as an asset load in progress
struct asset_load {
    u8 type;                     /* 0x00 */
    u8 active;                   /* 0x01 */
    u16 pad02;                   /* 0x02 */
    struct ServiceMessage *msg; /* 0x04 */
    u16 flags;                   /* 0x08 */
    u16 pad0A;                   /* 0x0A */
    s32 slot;                    /* 0x0C DMA slot */
    z_stream stream;             /* 0x10 */
    u8 *buf;                     /* 0x48 */
    u32 unk4C;                   /* 0x4C */
    u8 *src;                     /* 0x50 */
    u32 srcOff;                  /* 0x54 */
    u32 srcLeft;                 /* 0x58 */
    u32 chunk;                   /* 0x5C */
    u32 outDone;                 /* 0x60 */
    u32 outChunk;                /* 0x64 */
    u32 lastTotal;               /* 0x68 */
    u32 outLeft;                 /* 0x6C */
    u8 odd;                      /* 0x70 */
};

#define LOAD_REQ(ev) ((struct asset_req *)&(ev)->msg->source)

s32 inflateInit_(z_stream *, const char *, s32);
s32 inflate(z_stream *, s32);
s32 inflateEnd(z_stream *);

// 0x80000474: "f5" and then the bytes "to create" (no terminator) up to the end of this file's rodata.
static const char zlib_version[12] = "f5\0to create";

s32 processAssetLoadStep(u8 *outResult) {
    u32 n;
    struct ManifestSegment *tbl;
    struct asset_load *ev;
    struct asset_req *req;
    struct AssetHandle *sub;
    u32 len;
    u32 r;
    u16 f;

    req = (struct asset_req *)&gAssetRequestRing[gAssetRequestReadIndex].msg->source;
    ev = (struct asset_load *)&gAssetRequestRing[gAssetRequestReadIndex];
    sub = &gAssetHandles[req->handle];
    *outResult = 0;
    if (sub->unk14 != 0) {
        return 0;
    }
    if ((sub->manifestEntry->compressed_size == -1U) || (sub->manifestEntry->flags & 4)) {
        tbl = gManifestTable;
        if (tbl[sub->segment].unk4C != 0) {
            return 0;
        }
        if (ev->flags & 0x8000) {
            if ((u8)pollDmaSlotStep(ev->slot) != 1) {
                return 0;
            }
            if (ev->odd == 0) {
                return 1;
            }
            if (ev->flags & 0x400) {
                memcpy(req->dest, ev->buf, 1);
                rs_free(ev->buf);
                ev->buf = NULL;
                return 1;
            }
            f = (ev->flags & 0x7FFF) | 0x800;
            goto set_flags;
        }
        if (ev->flags & 0x800) {
            ev->buf = rs_malloc(0x10, 9);
            ev->flags |= 0x8400;
            req->offset += req->size - 1;
            req->dest += req->size - 1;
            ev->slot = submitDmaSlot(tbl[sub->segment].data + sub->manifestEntry->data_offset + req->offset, ev->buf, 8);
        } else {
            ev->odd = req->size & 1;
            if (req->size == 1) {
                ev->buf = rs_malloc(0x10, 9);
                ev->flags |= 0x8400;
                ev->slot = submitDmaSlot(tbl[sub->segment].data + sub->manifestEntry->data_offset + req->offset, ev->buf, 8);
            } else {
                ev->flags |= 0x8000;
                ev->slot = submitDmaSlot(tbl[sub->segment].data + sub->manifestEntry->data_offset + req->offset, req->dest, req->size - ev->odd);
            }
        }
        goto done;
    }
    tbl = gManifestTable;
    if (tbl[sub->segment].unk4C != 0) {
        return 0;
    }
    if (!(ev->flags & 0x4000)) {
        ev->flags |= 0x4000;
        ev->buf = rs_malloc(0x1000, 9);
        ev->src = tbl[sub->segment].data + sub->manifestEntry->data_offset;
        ev->srcOff = 0;
        ev->odd = sub->manifestEntry->compressed_size % 2;
        ev->srcLeft = ((sub->manifestEntry->compressed_size + 1) >> 1) << 1;
        ev->chunk = 0;
        ev->outDone = 0;
        ev->lastTotal = 0;
        ev->outLeft = LOAD_REQ(ev)->size;
        if (req->offset != 0) {
            ev->flags |= 0x1000;
        } else {
            ev->flags |= 0x200;
        }
        ev->stream.zalloc = NULL;
        ev->stream.zfree = NULL;
        ev->stream.opaque = NULL;
        inflateInit_(&ev->stream, zlib_version, sizeof(z_stream));
    }
    if (ev->flags & 0x2000) {
        u32 skip = LOAD_REQ(ev)->offset;
        u32 size = LOAD_REQ(ev)->size;

        if (ev->outDone < skip) {
            if (!(ev->flags & 0x800)) {
                n = skip - ev->outDone;
                len = n;
                if (size < n) {
                    len = size;
                }
                ev->outChunk = len;
                if (len > 0x1000) {
                    ev->outChunk = 0x1000;
                }
                ev->stream.next_out = LOAD_REQ(ev)->dest;
                ev->stream.avail_out = ev->outChunk;
            } else {
                ev->flags &= ~0x800;
            }
            if (ev->flags & 0x400) {
                ev->flags &= ~0x400;
                ev->stream.next_out = LOAD_REQ(ev)->dest;
                ev->stream.avail_out = ev->outChunk;
            }
            n = inflate(&ev->stream, 1);
            ev->outDone += ev->stream.total_out - ev->lastTotal;
            ev->lastTotal = ev->stream.total_out;
            if (n < 2) {
                if (ev->stream.avail_in == 0) {
                    if (ev->stream.avail_out != 0) {
                        ev->flags |= 0x800;
                    }
                    ev->flags &= ~0x2000;
                }
                if (ev->stream.avail_out == 0) {
                    ev->stream.next_out = LOAD_REQ(ev)->dest;
                    ev->stream.avail_out = ev->outChunk;
                }
                if (ev->outDone < skip) {
                    return 0;
                }
                f = ev->flags | 0x200;
                goto set_flags;
            }
        } else {
            if (ev->flags & 0x200) {
                ev->flags &= ~0x200;
                ev->stream.next_out = LOAD_REQ(ev)->dest;
            }
            if (ev->stream.avail_out == 0) {
                len = ev->outLeft;
                if (len > 0x1000) {
                    len = 0x1000;
                }
                ev->stream.avail_out = len;
            }
            r = inflate(&ev->stream, 1);
            ev->outLeft -= ev->stream.total_out - ev->lastTotal;
            ev->outDone += ev->stream.total_out - ev->lastTotal;
            ev->lastTotal = ev->stream.total_out;
            if (r < 2) {
                if (ev->stream.avail_in == 0) {
                    ev->flags &= ~0x2000;
                }
                if (r == 0) {
                    return 0;
                }
                inflateEnd(&ev->stream);
                return 1;
            }
        }
    }
    if (!(ev->flags & 0x8000)) {
        ev->flags |= 0x8000;
        if (ev->srcLeft >= 0x1000) {
            ev->chunk = 0x1000;
        } else {
            ev->chunk = ev->srcLeft;
        }
        ev->slot = submitDmaSlot(ev->src + ev->srcOff, ev->buf, ev->chunk);
        ev->srcLeft -= ev->chunk;
        if (ev->srcLeft == 0 && ev->odd) {
            ev->chunk--;
        }
        ev->srcOff += ev->chunk;
        ev->stream.next_in = ev->buf;
        ev->stream.avail_in = ev->chunk;
        goto done;
    }
    if ((u8)pollDmaSlotStep(ev->slot) != 1) {
        return 0;
    }
    n = 0x7FFF; /* needed to match: mask through n */
    f = (ev->flags & n) | 0x2000;
set_flags:
    ev->flags = f;
done:
    return 0;
}

s32 processAssetLoadStep(u8 *);

void mainEventQueueWorker(OSId *workerId) {
    s32 handle;
    u8 loadResult;
    s32 i;
    s32 ret UB_INIT(0);
    u8 busy;
    struct AssetRequest *ev;
    struct ServiceMessage *msg;

    for (i = 7; i >= 0; i--) {
        gAssetRequestRing[i].active = 0;
    }
    busy = 0;
    gAssetRequestWriteIndex = 0;
    gServiceWorkerMesgBufNext = 0;
    gServiceWorkerMesgBufFree = 8;
    gAssetRequestFreeCount = 8;
    gAssetRequestReadIndex = 0;
    while (1) {
        if (!busy) {
            busy = 1;
            queueAssetRequest(recvServiceMessage(*workerId));
            continue;
        }
        msg = tryRecvServiceMessage(*workerId);
        if (msg != NULL) {
            queueAssetRequest(msg);
            busy = 1;
        }
        ev = &gAssetRequestRing[gAssetRequestReadIndex];
        if (ev->active == 1) {
            switch (ev->type) {
            case 0:
                ret = openAssetHandle(&handle);
                if ((u8)ret == 1) {
                    ev->msg->next->result = handle;
                }
                break;
            case 1:
                ret = 1;
                gAssetHandles[(s32)ev->msg->source].inUse = 0;
                break;
            case 2:
                ret = processAssetLoadStep(&loadResult);
                if ((u8)ret == 1) {
                    rs_free((void *)ev->loadState[0]);
                    ev->msg->next->result = loadResult;
                }
                break;
            }
            if ((u8)ret == 1) {
                sendServiceMessage(gAssetWorkerId, ev->msg->senderId, ev->msg->next, 1);
                gAssetRequestRing[gAssetRequestReadIndex].active = 0;
                gAssetRequestReadIndex = ((s32)gAssetRequestReadIndex + 1) % 8;
                gServiceWorkerMesgBufFree += 1;
                gAssetRequestFreeCount += 1;
            }
            if (gAssetRequestRing[gAssetRequestReadIndex].active == 0) {
                busy = 0;
            }
        }
        yieldThreadRet1(gAssetWorkerId);
    }
}

// Size of the data block header table (0x40). In the original this is an absolute linker symbol (the target
// loads it with lui 0 / addiu 0x40), so it is defined in provisional.ld and only its address is used here.
extern u8 dataBlockHeaderSize;
extern u8 D_B0144340[];
extern u8 D_B0144380[];
void mainEventQueueWorker(OSId *);

u8 initDmaSlots(s32 heapSize, s32 (*unusedCallback)(void) UNUSED) {
    s32 i;

    dmaSlotMaxTxStepSize = 0x4000;
    for (i = 0; i < 8; i++) {
        osCreateMesgQueue(&dmaSlotMesgQueue[i], &dmaSlotMesgBuffer[i], 1);
    }
    osCreateMesgQueue(&gDmaSlotLockQueue, &gDmaSlotLockMesg, 1);
    osSendMesg(&gDmaSlotLockQueue, (OSMesg)1, 0);
    osCreatePiManager(0x96, &gPiMgrMesgQueue, gPiMgrMesgBuf, 8);
    for (i = 3; i >= 0; i--) {
        gManifestTable[i].loaded = 0;
    }
    for (i = 0xF; i >= 0; i--) {
        gAssetHandles[i].inUse = 0;
    }
    if (((gBootConfigPtr->memoryConfig.dlPoolSize >> 16) & 0xFF) != 0) {
        gRsHeapRequestedSize = heapSize;
        gRsHeapSize = heapSize;
        if (heapSize != 0) {
            gRsHeapBuffer = rs_malloc(heapSize, 0x81);
        }
    } else {
        gRsHeapRequestedSize = 0;
        gRsHeapSize = 0;
        gRsHeapBuffer = NULL;
    }
    initRsMallocHeap((struct RsHeapBlock *)gRsHeapBuffer, gRsHeapSize);
    i = 0x40;
    nextOpenDmaSlot = 0;
    dmaSlotsAvailable = 8;
    dmaSlotMutex = 0;
    gDataBlockHeaderCount = (u32)i >> 5;
    gDataBlockHeaders = rs_malloc(i, 0x81);
    waitDmaSlotComplete(submitDmaSlot((u8 *)(uintptr_t)0xB0144340, (u8 *)gDataBlockHeaders, i));
    {
        u32 k;
        for (k = 0; k < gDataBlockHeaderCount; k++) {
            rs64_swap32(&gDataBlockHeaders[k].unk10, 4);
        }
    }
    gDataBlocksRomStart = (u8 *)(uintptr_t)0xB0144380;
    initPiDmaWorker();
    gAssetWorkerId = registerServiceWorker(8, 0x2000, 0x20, mainEventQueueWorker);
    return startServiceWorker(gAssetWorkerId);
}

// The header at the start of each data block (docs/data_blob/data_blob.md, block_header)
struct DataBlockHeader {
    u32 manifestOffset;
    u32 manifestSize;
};

s32 loadDataBlockManifest(char *name) {
    u32 manifestSize;
    s32 manifestOffset;
    s32 header;
    s32 segment;
    struct ManifestSegment *seg;
    u32 dataOffset;
    struct DataBlockHeader *blockHeader;

    for (header = 0; header < gDataBlockHeaderCount; header++) {
        if (rs_strcmp(gDataBlockHeaders[header].name, name) == 0) break;
    }
    dataOffset = gDataBlockHeaders[header].data_offset;
    for (segment = 0; segment < 4; segment++) {
        if (gManifestTable[segment].loaded == 0) break;
    }
    blockHeader = (struct DataBlockHeader *)rs_malloc(8, 9U);
    seg = &gManifestTable[segment];
    if (gDataBlockHeaders[header].noManifest == 0) {
        waitDmaSlotComplete(submitDmaSlot(&gDataBlocksRomStart[dataOffset], (u8 *)blockHeader, 8));
        rs64_swap32(blockHeader, 2);
        manifestOffset = blockHeader->manifestOffset;
        manifestSize = blockHeader->manifestSize & 0x7FFFFFFF;
        rs_free(blockHeader);
        seg->manifest = (struct manifest_entry *)rs_malloc(manifestSize, 9U);
        seg->loaded = 1;
        seg->data = &gDataBlocksRomStart[dataOffset];
        seg->unk00[0] = 0;
        seg->pathPrefix[0] = 0;
        seg->entry_count = manifestSize >> 5;
        seg->unk4C = 0;
        waitDmaSlotComplete(submitDmaSlot(gDataBlocksRomStart + dataOffset + manifestOffset, (u8 *)seg->manifest, manifestSize));
        rs64_swap_manifest_entries(seg->manifest, manifestSize >> 5);
    }
    return segment;
}

s32 freeManifestSegmentAssets(s32 segment) {
    u32 handle;
    u32 i;
    struct ManifestSegment *seg;

    if (segment == -1) {
        for (i = 0; i < 4; i++) {
            if (gManifestTable[i].loaded != 1) continue;

            for (handle = 0; handle < 0x10; handle++) {
                if ((gAssetHandles[handle].inUse == 1) && (gAssetHandles[handle].segment == i)) {
                    gAssetHandles[handle].inUse = 0;
                }
            }
            rs_free(gManifestTable[i].manifest);
            gManifestTable[i].loaded = 0;
        }
    } else {
        seg = &gManifestTable[segment];
        for (handle = 0; handle < 0x10; handle++) {
            if ((gAssetHandles[handle].inUse == 1) && (gAssetHandles[handle].segment == (u32)segment)) {
                gAssetHandles[handle].inUse = 0;
            }
        }
        rs_free(seg->manifest);
        seg->loaded = 0;
    }
    return 1;
}

struct svc_reply {
    u16 flag;
    u8 pad[sizeof(struct ServiceMessage) - 2];
};

struct svc_request {
    u16 flag;                     /* 0x00 */
    u16 serial;
    u8 sendFlags;
    OSMesgQueue *replyQueue;
    u32 result;
    struct ServiceMessage *next; /* 0x10 */
    OSId id;                      /* 0x14 */
    void *source;                 /* 0x18 */
    u32 offset;                   /* 0x1C */
    u32 size;                     /* 0x20 */
    void *destination;            /* 0x24 */
};

// gServiceWorkerMesgBuf viewed with a u32 size at 0x20
#define SVC_REQ(i) (((struct svc_request *)gServiceWorkerMesgBuf)[i])

s32 findAssetAcrossSegments(OSId sender, struct ServiceMessage *asyncReply, s32 segment, char *name, u16 size) {
    struct manifest_entry *entry;
    s32 msgIndex;
    struct ServiceMessage *recvMsg;
    struct svc_reply syncReply;

    entry = findEntryInSegments(&segment, name, 0);
    if (entry == NULL) {
        return 0;
    }
    msgIndex = gServiceWorkerMesgBufNext;
    gServiceWorkerMesgBufNext = (gServiceWorkerMesgBufNext + 1) % 8;
    gServiceWorkerMesgBufFree -= 1;
    gServiceWorkerMesgBuf[msgIndex].flagtype.as_short = 0x8000;
    gServiceWorkerMesgBuf[msgIndex].senderId = sender;
    gServiceWorkerMesgBuf[msgIndex].source = entry;
    gServiceWorkerMesgBuf[msgIndex].size = size;
    gServiceWorkerMesgBuf[msgIndex].offset = segment;
    if (asyncReply == NULL) {
        gServiceWorkerMesgBuf[msgIndex].next = (struct ServiceMessage *)&syncReply;
        syncReply.flag = 0x80FF;
        sendServiceMessage(sender, gAssetWorkerId, &gServiceWorkerMesgBuf[msgIndex], 1);
        do {
            recvMsg = recvServiceMessage(sender);
            if (recvMsg->flagtype.as_short == 0x80FF) break;
            postMessageToServiceWorker(sender, recvMsg);
        } while (recvMsg->flagtype.as_short != 0x80FF);
        return recvMsg->result;
    }
    asyncReply->flagtype.as_short = 0xFFFF;
    gServiceWorkerMesgBuf[msgIndex].next = asyncReply;
    sendServiceMessage(sender, gAssetWorkerId, &gServiceWorkerMesgBuf[msgIndex], 1);
    return -1;
}

s32 teardownAssetDma(OSId sender, void *handle) {
    s32 msgIndex;
    struct ServiceMessage *recvMsg;
    struct svc_reply syncReply;

    msgIndex = gServiceWorkerMesgBufNext;
    gServiceWorkerMesgBufNext = (gServiceWorkerMesgBufNext + 1) % 8;
    gServiceWorkerMesgBufFree -= 1;
    gServiceWorkerMesgBuf[msgIndex].flagtype.as_short = 0x8001;
    gServiceWorkerMesgBuf[msgIndex].next = (struct ServiceMessage *)&syncReply;
    gServiceWorkerMesgBuf[msgIndex].senderId = sender;
    gServiceWorkerMesgBuf[msgIndex].source = handle;
    syncReply.flag = 0x80FF;
    sendServiceMessage(sender, gAssetWorkerId, &gServiceWorkerMesgBuf[msgIndex], 1);
    do {
        recvMsg = recvServiceMessage(sender);
        if (recvMsg->flagtype.as_short == 0x80FF) break;
        postMessageToServiceWorker(sender, recvMsg);
    } while (recvMsg->flagtype.as_short != 0x80FF);
    return 1;
}

s32 get_asset_size_extra(s32 segment, char *name) {
    struct manifest_entry *entry;
    s32 extra;

    entry = findEntryInSegments(&segment, name, 0);
    if (entry == NULL) {
        return 0;
    }
    extra = 0;
    if ((gManifestTable[segment].unk4C != 0) && (entry->compressed_size != -1U)) {
        extra = ((entry->flags & 0x44) == 0) << 6;
    }
    if (!(entry->flags & 4)) {
        return entry->decompressed_size + extra;
    } else {
        return entry->compressed_size + extra;
    }
}

u8 setupAssetDma(OSId sender, struct ServiceMessage *asyncReply, void *handle, u32 offset, u32 size, void *dest) {
    s32 msgIndex;
    struct ServiceMessage *recvMsg;
    struct svc_reply syncReply;

    msgIndex = gServiceWorkerMesgBufNext;
    gServiceWorkerMesgBufNext = (gServiceWorkerMesgBufNext + 1) % 8;
    gServiceWorkerMesgBufFree -= 1;
    SVC_REQ(msgIndex).flag = 0x8002;
    SVC_REQ(msgIndex).id = sender;
    SVC_REQ(msgIndex).source = handle;
    SVC_REQ(msgIndex).offset = offset;
    SVC_REQ(msgIndex).size = size;
    SVC_REQ(msgIndex).destination = dest;
    if (asyncReply == NULL) {
        SVC_REQ(msgIndex).next = (struct ServiceMessage *)&syncReply;
        syncReply.flag = 0x80FF;
        sendServiceMessage(sender, gAssetWorkerId, &gServiceWorkerMesgBuf[msgIndex], 1);
        do {
            recvMsg = recvServiceMessage(sender);
            if (recvMsg->flagtype.as_short == 0x80FF) break;
            postMessageToServiceWorker(sender, recvMsg);
        } while (recvMsg->flagtype.as_short != 0x80FF);
        yieldThreadRet1(sender);
        return getServiceMessagePayload(recvMsg);
    }
    asyncReply->flagtype.as_short = 0xFFFF;
    SVC_REQ(msgIndex).next = asyncReply;
    sendServiceMessage(sender, gAssetWorkerId, &gServiceWorkerMesgBuf[msgIndex], 1);
    return 0;
}

void spillArgsNoopHandler(char *fmt UNUSED, ...) {
}

void noopHandler_80004FC8(void) {
}

void noopHandler_80004FD0(void) {
}

s32 teardownAssetManifestService(void) {
    unregisterServiceWorker(gAssetWorkerId);
    if (gRsHeapBuffer != NULL) {
        rs_free(gRsHeapBuffer);
    }
    return 1;
}

s32 setManifestPathPrefix(s32 segment, char *prefix) {
    if (segment == -1) {
        return 0;
    }
    if (prefix != NULL) {
        rs_strcpy(gManifestTable[segment].pathPrefix, prefix);
    } else {
        gManifestTable[segment].pathPrefix[0] = '\0';
    }
    return 1;
}

s32 get_manifest_entry_type(u32 segment, char *entry_name) {
    struct manifest_entry *entry;

    entry = findEntryInSegments((s32 *)&segment, entry_name, 1);
    if (entry == NULL) {
        return 0;
    }
    if ((entry->flags & 0x80) != 0) {
        return 2;
    } else {
        return 1;
    }
}

s32 get_asset_size_simple(s32 segment, char *name) {
    struct manifest_entry *entry;

    entry = findEntryInSegments(&segment, name, 0);
    if (entry == NULL) {
        return 0;
    }
    if (!(entry->flags & 4)) {
        return entry->decompressed_size;
    } else {
        return entry->compressed_size;
    }
}

s32 zlibReturnZeroStub(void) {
    return 0;
}

void synchronousDmaTransfer(u8 *src, u8 *dest, s32 size) {
    waitDmaSlotComplete(submitDmaSlot(src, dest, size));
}

void *mallocWithFallbackStrategy(s32 size) {
    void *ret = rs_malloc(size, 4U);
    if (ret == NULL) {
        ret = rs_malloc(size, 8U);
    }
    return ret;
}

void rs_zcfree(void *ptr) {
    if (ptr != NULL) {
        rs_free(ptr);
    }
}

void *rs_zcalloc(u32 items, u32 size) {
    s32 allocated;
    void *ptr;

    ptr = rs_malloc(items * size, 4);
    if (ptr == NULL) {
        ptr = rs_malloc(items * size, 8);
    }
    allocated = ptr != NULL;
    if (allocated) {
        rs_memset(ptr, 0, items * size);
    }
    return ptr;
}

s32 returnNegativeOneStub(void) {
    return -1;
}

s32 returnZeroStubZlib(void) {
    return 0;
}

u8 *resolveAssetRomAddress(s32 handle) {
    return &gManifestTable[gAssetHandles[handle].segment].data[gAssetHandles[handle].manifestEntry->data_offset];
}

u8 getDmaSlotMutex(void) {
    return dmaSlotMutex;
}

void setDmaWorkerPriority(s32 priority) {
    if (priority <= 0) {
        priority = 0x20;
    }
    setServiceWorkerPriority(gAssetWorkerId, priority);
}

INCLUDE_ASM("asm/nonmatchings/main/asset_dma_manifest", fake_func_8000537C);
