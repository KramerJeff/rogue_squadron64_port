#ifndef MAIN_ASSET_DMA_MANIFEST_H
#define MAIN_ASSET_DMA_MANIFEST_H

#include "rs64_native.h"
#include "PR/ultratypes.h"
#include "PR/os.h"

#include "zlib/zlib.h"

struct data_block_header_entry {
    char name[16];   /* 0x00 */
    u32 unk10;       /* 0x10 */
    u32 unk14;       /* 0x14 */
    u32 noManifest;  /* 0x18 If this is nonzero then this data block's manifest won't get DMA'd. I don't get why that would ever be useful */
    u32 data_offset; /* 0x1C offset after data block header to the data block for this entry */
}; // size 0x20

struct ManifestSegment {
    u8 unk00[0x20];                  /* 0x00 */
    char pathPrefix[0x20];           /* 0x20 directory prepended to every name looked up in this segment */
    struct manifest_entry *manifest; /* 0x40 */
    u8 *data;                        /* 0x44 pointer to the data block that the manifest refers to. Is a ROM pointer as well, weirdly */
    u32 entry_count;                 /* 0x48 number of entries in the manifest/number of files in the data block (same thing really) */
    u16 unk4C;                       /* 0x4C */
    u8  loaded;                      /* 0x4E 1 while the manifest is loaded */
    u8  unk4F;                       /* 0x4F */
}; // size 0x50

struct AssetHandle {
    u8 inUse;                        /* 0x00 */
    struct manifest_entry *manifestEntry; /* 0x04 */
    u32 unk08;                       /* 0x08 */
    u16 unk0C;                       /* 0x0C */
    u16 pad0E;                       /* 0x0E */
    u32 segment;                     /* 0x10 index into gManifestTable */
    u32 unk14;                       /* 0x14 */
}; // size = 0x18

struct ServiceMessage {
    union {
        struct {
            u8 type;
            u8 flag;
        } as_struct;
        u16 as_short;             /* 0x00 */
    } flagtype;                   /* 0x00 */
    u16 serial;                   /* 0x02 matched against gServiceMessageSerial by sendServiceMessageAwaitReply */
    u8  sendFlags;                /* 0x04 */
    OSMesgQueue *replyQueue;      /* 0x08 */
    u32 result;                   /* 0x0C */
    struct ServiceMessage *next; /* 0x10 */
    OSId senderId;                /* 0x14 */
    void *source;                 /* 0x18 */
    u32 offset;                   /* 0x1C */
    u16 size;                     /* 0x20 */
    u16 unk22;                    /* 0x22 */
    void *destination;            /* 0x24 */
}; // size = 0x28

struct AssetRequest {
    u8       type;                 /* 0x00 0 open, 1 close, 2 read */
    u8       active;               /* 0x01 */
    u16      unk02;                /* 0x02 */
    struct ServiceMessage *msg;   /* 0x04 */
    u16      flags;                /* 0x08 */
    u16      unk0A;                /* 0x0A */
    u32      dmaSlot;              /* 0x0C */
    z_stream stream;               /* 0x10 */
    uintptr_t loadState[11];       /* 0x48 buffers and counters of a read, see struct asset_load */
}; // size = 0x74

s32   submitDmaSlot(u8*, u8*, s32);
void  waitDmaSlotComplete(s32);
s32   pollDmaSlotStep(s32);
struct manifest_entry *find_manifest_entry(s32, char *, u32);
s32   queueAssetRequest(struct ServiceMessage*);
s32   openAssetHandle(s32*);
s32   loadDataBlockManifest(char*);
s32   freeManifestSegmentAssets(s32);
s32   findAssetAcrossSegments(OSId, struct ServiceMessage*, s32, char *, u16);
s32   teardownAssetDma(OSId, void*);
s32   get_asset_size_extra(s32, char*);
u8    setupAssetDma(OSId, struct ServiceMessage*, void*, u32, u32, void*);
void  noopHandler_80004FC8(void);
void  noopHandler_80004FD0(void);
s32   setManifestPathPrefix(s32, char *);
s32   get_manifest_entry_type(u32, char *);
s32   get_asset_size_simple(s32, char*);
s32   zlibReturnZeroStub(void);
void  synchronousDmaTransfer(u8*, u8*, s32);
void *mallocWithFallbackStrategy(s32);
void  rs_zcfree(void*);
void *rs_zcalloc(u32, u32);
s32   returnNegativeOneStub(void);
s32   returnZeroStubZlib(void);
u8   *resolveAssetRomAddress(s32);
u8    getDmaSlotMutex(void);
void  setDmaWorkerPriority(s32);

// We have to extern everything, otherwise GCC does some wacky variable reordering
// In reality, all I want extern'd is `dmaSlotMaxTxStepSize`
extern OSMesg      gPiMgrMesgBuf[8];
extern OSMesgQueue gPiMgrMesgQueue;
extern u32 bss_pad0_04080;
extern OSIoMesg    dmaSlotIoMesg[8];
extern OSMesg      dmaSlotMesgBuffer[8];
extern OSMesgQueue dmaSlotMesgQueue[8];
extern OSMesg      gDmaSlotLockMesg;
extern u32 bss_pad1_04080;
extern u32 bss_pad2_04080;
extern OSMesgQueue gDmaSlotLockQueue;
extern s32         nextOpenDmaSlot;
extern s32         dmaSlotsAvailable;
extern u8         *dmaSlotDestAddr[8];
extern s32         dmaSlotTotalTxSize[8];
extern u8         *dmaSlotSrcAddr[8];
extern s32         dmaSlotTxSoFar[8];
extern s32         dmaSlotTxRemaning[8];
extern s32         dmaSlotTxThisStep[8];
extern volatile u8 dmaSlotMutex;
extern u8 bss_pad3_04080;
extern u8 bss_pad4_04080;
extern u8 bss_pad5_04080;
extern struct data_block_header_entry *gDataBlockHeaders;
extern u32 bss_pad6_04080;
extern u32 bss_pad7_04080;
extern struct ManifestSegment gManifestTable[4]; // The name of this variable is wonky because otherwise it gets placed in the BSS section incorrectly
extern struct AssetHandle  gAssetHandles[16];
extern s32 gDataBlockHeaderCount;
extern u8 *gDataBlocksRomStart;
extern s32 gRsHeapSize;
extern s32 gRsHeapRequestedSize;
extern u8 *gRsHeapBuffer;
extern OSId gAssetWorkerId;
extern u32 bss_pad8_04080;
extern u32 bss_pad9_04080;
extern struct AssetRequest gAssetRequestRing[8];
extern struct ServiceMessage gServiceWorkerMesgBuf[8];
extern u32 gAssetRequestReadIndex;
extern s32 gAssetRequestWriteIndex;
extern s32 gServiceWorkerMesgBufNext;
extern s32 gAssetRequestFreeCount;
extern s32 gServiceWorkerMesgBufFree;
extern u32 dmaSlotMaxTxStepSize;

u8 initDmaSlots(s32, s32 (*)(void));

#endif
