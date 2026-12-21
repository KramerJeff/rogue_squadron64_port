// Boot: rs_main (jumped to from the entry point) clears the main BSS and starts the idle thread; that starts the video
// thread (thread3_video_handle), which reads the boot game config (gBootConfigPtr), carves the framebuffers and video
// buffers out of the top of RDRAM (partitionFramebufferMemory -> gVideoBufferAddresses), sets up the heap, services
// and video, then starts mainBootstrapWorker, which loads the code past the first MiB, the periodic callback and
// MusyX and calls the config's entry. Also the pre-NMI thread and applyVideoConfig (a later video mode change).
#include "rs64_native.h"
#include "common.h"

#include "PR/os.h"
#include "PR/sptask.h"

#include "main/boot_threads.h"

struct FaceBuckets {
    void **heads;
    u8 *stamps;
};

struct FramebufferPartition gBootHeapFixedRegion[1];
struct FramebufferPartition gRebuildHeapFixedRegion;
u8 gPreNmiPending;
u8 gSoundInitialized; // set when sndInit succeeded at boot (the name is out of date: soundConfig is the MusyX setup)
OSThread gIdleThread;
u8 D_main_bss_8010D3C8[8];
OSThread gVideoThread;
OSMesgQueue gVideoThreadMesgQueue;
OSMesg gPreNmiMesg;
u16 gFieldScissorCmdCount;
u8 preNmiThreadStack[0x800];
OSThread gPreNmiThread;
void *gFieldScissorCmds[0x20];
OSMesg gVideoThreadMesg;
u16 gMeshCommitCount;
u16 gColorImageCmdCount;
OSMesgQueue gPreNmiMesgQueue;
u8 D_main_bss_8010DFF0[0x18];
OSId gBootWorkerId;
void *gColorImageCmds[0x20];
void *gMeshCommitQueue[0x206];
struct FaceBuckets gMaterialBuckets;
void *gDepthBucketHeads[0x400];
u8 gDepthBucketStamps[0x400];
struct game_config *gBootConfigPtr;
u8 D_main_bss_8010FCB8[0x220];
u8 gIdleThreadStackTop[8];

#include "PR/mbi.h"
#include "PR/ultratypes.h"
#include "main/display_list_builder.h"
#include "main/video_scheduler.h"
#include "game_config.h"
#include "main/main_heap.h"
#include "main/service_workers.h"
#include "main/controller_si_polling.h"
#include "main/overlay_dma_flags.h"
#include "main/asset_dma_manifest.h"

// In entry_point.s (clears a BSS range)
void func_entry_8000040C(void *, void *);

struct PiDmaBatchRequest {
    s32 size;
    u32 devAddr;
    void *vAddr;
}; // same layout as the one in pi_dma_worker.c


// Linker symbol: its address is the size of the main BSS (0x47490).
extern u8 main_bss_BSS_SIZE[];

extern s32 submitDmaRequestBatch(struct PiDmaBatchRequest *, s32, OSMesgQueue *);
extern void installPeriodicCallback(void (*)(void), s32);
extern s32 sndInit(s32, u8, u8, u8, u16, s32);
extern void loadDebugAssets(OSId);
extern void initSiQueue(void);
extern u8 func_entry_80000400[];
extern u8 D_B0101000[];
extern u8 D_80100400[];
void rs64_os_idle(void);
// Prototypes as the assembly uses them (the shared headers declare several of these with the wrong types).
extern void setViModeType(void);
extern s32 reinitMusyXSound(s32, u8, u8, u8, u16, s32);
extern void quitMusyXAfterAudioTask(void);
void preNmiResetThread(void);


u8 isPreNmiPending(void) {
    return gPreNmiPending;
}

s32 returnZeroStub(void) {
    return 0;
}

void mainBootstrapWorker(s32 *self) {
    struct PiDmaBatchRequest req;
    OSMesgQueue mq;
    OSMesg msg;
    s32 size;

    osStopThread(&gVideoThread);
    gBootWorkerId = *self;
    loadDebugAssets(gBootWorkerId);
    initSiQueue();
    if (gBootConfigPtr->periodicCallback != 0) {
        installPeriodicCallback(gBootConfigPtr->periodicCallback, gBootConfigPtr->periodicCallbackMs);
    }
    gSoundInitialized = 0;
    if (gBootConfigPtr->soundConfig.voices != 0 &&
        sndInit(gBootConfigPtr->soundConfig.mixFrq, gBootConfigPtr->soundConfig.voices, gBootConfigPtr->soundConfig.maxMusicVoices,
                       gBootConfigPtr->soundConfig.maxSfxVoices, gBootConfigPtr->soundConfig.mixerParam, gBootConfigPtr->soundConfig.initFlags) == 0) {
        gSoundInitialized = 1;
    }
    gBootConfigPtr->bootWorkerEntry(self);
}

u8 partitionFramebufferMemory(struct FramebufferPartition *region, intptr_t *heapEndOut, s16 width, s16 height, s16 depth, u8 zbuffer) {
    s32 colorSize;
    s32 depthSize;
    u32 matrixBufSize;
    u32 dlPoolSize;
    u32 textureArenaSize;
    u32 outBufSize;
    intptr_t ramTop;
    intptr_t depthBuffer;
    intptr_t spareCursor;
    u32 spareLeft;
    u32 oneMiB; // a named temp for 0x100000 makes gcc give colorSize/depthSize the target's registers
    uintptr_t belowFbCursor;

    if (depth >= 0x18) {
        colorSize = width * height * 4;
    } else {
        colorSize = width * height * 2;
    }
    if (zbuffer != 0) {
        depthSize = width * height * 2;
    } else {
        depthSize = 0;
    }
    depthSize = (depthSize + 0x3F) & ~0x3F;
    colorSize = (colorSize + 0x3F) & ~0x3F;
    matrixBufSize = gBootConfigPtr->memoryConfig.matrixBufferUnits << 6;
    dlPoolSize = (gBootConfigPtr->memoryConfig.dlPoolSize + 0xF) & ~0xF;
    outBufSize = (gBootConfigPtr->memoryConfig.outBufSize + 0xF) & ~0xF;
    textureArenaSize = (gBootConfigPtr->memoryConfig.textureArenaSize + 0xF) & ~0xF;
    if (gBootConfigPtr->memoryConfig.flags & 0x2000) {
        ramTop = (intptr_t)rs64_rdram_base() + 0x400000;
    } else {
        ramTop = (intptr_t)rs64_rdram_end();
    }
    depthBuffer = ramTop - depthSize;
    gVideoBufferAddresses[3] = depthBuffer;
    if (((gBootConfigPtr->memoryConfig.flags >> 10) & 1) | (depthSize == 0)) {
        gVideoBufferAddresses[0] = depthBuffer - colorSize;
        spareLeft = 0;
        spareCursor = 0;
    } else {
        oneMiB = 0x100000;
        gVideoBufferAddresses[0] = ramTop - (colorSize + oneMiB);
        spareLeft = oneMiB - depthSize;
        spareCursor = ramTop - oneMiB;
    }
    gVideoBufferAddresses[1] = gVideoBufferAddresses[0] - colorSize;
    if (gBootConfigPtr->videoMode.tripleBuffer != 0) {
        gVideoBufferAddresses[2] = gVideoBufferAddresses[1] - colorSize;
    } else {
        gVideoBufferAddresses[2] = 0;
    }
    if (gBootConfigPtr->memoryConfig.flags & 0x80) {
        belowFbCursor = gVideoBufferAddresses[0];
    } else {
        belowFbCursor = gVideoBufferAddresses[2];
        if (belowFbCursor == 0) {
            belowFbCursor = gVideoBufferAddresses[1];
        }
    }
    if (matrixBufSize < spareLeft) {
        gVideoBufferAddresses[6] = spareCursor;
        spareCursor += matrixBufSize;
        spareLeft -= matrixBufSize;
    } else {
        belowFbCursor -= matrixBufSize;
        gVideoBufferAddresses[6] = belowFbCursor;
    }
    if (matrixBufSize < spareLeft) {
        gVideoBufferAddresses[7] = spareCursor;
        spareCursor += matrixBufSize;
        spareLeft -= matrixBufSize;
    } else {
        belowFbCursor -= matrixBufSize;
        gVideoBufferAddresses[7] = belowFbCursor;
    }
    if (dlPoolSize < spareLeft) {
        gVideoBufferAddresses[4] = spareCursor;
        spareCursor += dlPoolSize;
        spareLeft -= dlPoolSize;
    } else {
        belowFbCursor -= dlPoolSize;
        gVideoBufferAddresses[4] = belowFbCursor;
    }
    if (textureArenaSize < spareLeft) {
        gVideoBufferAddresses[8] = spareCursor;
        spareCursor += textureArenaSize;
        spareLeft -= textureArenaSize;
    } else {
        belowFbCursor -= textureArenaSize;
        gVideoBufferAddresses[8] = belowFbCursor;
    }
    if (outBufSize < spareLeft) {
        gVideoBufferAddresses[5] = spareCursor;
        spareCursor += outBufSize;
    } else {
        belowFbCursor -= outBufSize;
        gVideoBufferAddresses[5] = belowFbCursor;
    }
    if (spareCursor != 0) {
        region->base = belowFbCursor;
        region->size = spareCursor - belowFbCursor;
        return 1;
    }
    *heapEndOut = belowFbCursor;
    return 0;
}

/* The pre-NMI thread stack: 0x800 bytes before the thread struct gPreNmiThread. */
#define PRE_NMI_STACK_TOP (preNmiThreadStack + sizeof(preNmiThreadStack))

// End of the main BSS (the heap end). Inside an inline gcc 2.7.2 does not CSE the symbol address, so gBootHeapFixedRegion
// is loaded again here as in the target.
static inline u8 *mainBssEnd(void) {
    return rs64_rdram_base();
}

void thread3_video_handle(void *unused UNUSED) {
    intptr_t heapEnd;
    u32 regionCount;
    struct FramebufferPartition *base;
    intptr_t heapTop;
    // original game bug, kept to match: width, height, depth, viTop and viBottom (s1..s5) are read unset when cfg->unk00 != 0
    u16 width UB_INIT(0), height UB_INIT(0), depth UB_INIT(0), viTop UB_INIT(0), viBottom UB_INIT(0);
    struct game_config *cfg;

    osCreateMesgQueue(&gVideoThreadMesgQueue, &gVideoThreadMesg, 1);
    osCreateThread(&gPreNmiThread, 0, (void (*)(void *))preNmiResetThread, NULL, PRE_NMI_STACK_TOP, 0x7F);
    osStartThread(&gPreNmiThread);
    cfg = getGameConfig(0);
    gBootConfigPtr = cfg;
    if (cfg->unk00 == 0) {
        width = cfg->videoMode.width;
        height = cfg->videoMode.height;
        depth = cfg->videoMode.depth;
        viTop = cfg->memoryConfig.viTop;
        viBottom = cfg->memoryConfig.viBottom;
    }
    if ((s16)depth == 0x18) {
        depth = 0x20;
    }
    if (partitionFramebufferMemory(gBootHeapFixedRegion, &heapEnd, width, height, depth, ((cfg->memoryConfig.flags >> 9) ^ 1) & 1)) {
        regionCount = 1;
        base = gBootHeapFixedRegion;
        heapTop = gVideoBufferAddresses[3];
    } else {
        regionCount = 0;
        base = NULL;
        heapTop = heapEnd;
    }
    initMainHeap(regionCount, (struct HeapFixedRegion *)base, (struct heapBlockHeader *)mainBssEnd(), (struct heapBlockHeader *)heapTop);
    if (!(u8)initServiceRegistry()) {
        while (1) {}
    }
    if (!initDmaSlots(0, returnZeroStub)) {
        while (1) {}
    }
    if (!setVideoReadyFlag()) {
        while (1) {}
    }
    setViModeType();
    initVideoBootWrapper(width, height, viTop, viBottom, depth, (uintptr_t)&gVideoBufferAddresses[0], gVideoBufferAddresses[3],
                         gVideoBufferAddresses[4], (gBootConfigPtr->memoryConfig.dlPoolSize + 0xF) & ~0xF,
                         (uintptr_t)&gVideoBufferAddresses[6], gVideoBufferAddresses[8],
                         (gBootConfigPtr->memoryConfig.textureArenaSize + 0xF) & ~0xF, gVideoBufferAddresses[5],
                         (gBootConfigPtr->memoryConfig.outBufSize + 0xF) & ~0xF, gBootConfigPtr->memoryConfig.flags,
                         gBootConfigPtr->videoMode.minRetraces, gBootConfigPtr->memoryConfig.materialCount,
                         gBootConfigPtr->memoryConfig.lutSize);
    if (gBootConfigPtr->bootWorkerEntry != NULL) {
        startServiceWorker(registerServiceWorker(8, 0x2000, 0xA, (void (*)(s32 *))mainBootstrapWorker));
    }
    for (;;) {
        rs64_os_idle();
    }
}

s32 applyVideoConfig(struct game_config_0x10 *videoMode, struct game_config_0x2C *memConfig, struct game_config_0x1C *sound) {
    intptr_t heapEnd;
    u16 width, height, depth, viTop, viBottom;
    s32 ret;

    quitMusyXAfterAudioTask();
    depth = videoMode->depth;
    width = videoMode->width;
    height = videoMode->height;
    viTop = memConfig->viTop;
    viBottom = memConfig->viBottom;
    if (videoMode->depth == 0x18) {
        depth = 0x20;
    }
    if (partitionFramebufferMemory(&gRebuildHeapFixedRegion, &heapEnd, width, height, depth, ((memConfig->flags >> 9) ^ 1) & 1)) {
        rebuildMainHeap(1, (struct HeapFixedRegion *)&gRebuildHeapFixedRegion,
                               (struct heapBlockHeader *)rs64_rdram_base(),
                               (struct heapBlockHeader *)gVideoBufferAddresses[3]);
    } else {
        rebuildMainHeap(0, NULL, (struct heapBlockHeader *)rs64_rdram_base(),
                               (struct heapBlockHeader *)heapEnd);
    }
    if (advanceVideoFrame(width, height, viTop, viBottom, depth, (uintptr_t)&gVideoBufferAddresses[0], gVideoBufferAddresses[3],
                          gVideoBufferAddresses[4], (memConfig->dlPoolSize + 0xF) & ~0xF, (uintptr_t)&gVideoBufferAddresses[6],
                          gVideoBufferAddresses[8], (memConfig->textureArenaSize + 0xF) & ~0xF, gVideoBufferAddresses[5],
                          (memConfig->outBufSize + 0xF) & ~0xF, memConfig->flags, videoMode->minRetraces, memConfig->materialCount, memConfig->lutSize)) {
        if (gSoundInitialized != 0 && sound->voices != 0) {
            if (reinitMusyXSound(sound->mixFrq, sound->voices, sound->maxMusicVoices, sound->maxSfxVoices, sound->mixerParam, sound->initFlags) != 0) {
                return 0;
            }
            ret = 1;
            gBootConfigPtr->videoMode = *videoMode;
            gBootConfigPtr->memoryConfig = *memConfig;
            gBootConfigPtr->soundConfig = *sound;
            return ret;
        }
        return 1;
    }
    return 0;
}

// 0x238C2: a size symbol of unknown origin (ignored in symbol_files/ignored_symbols.txt, so the target has a literal).
extern u8 D_238C2[];

// The two BSS clears are inline helpers: inside an inline gcc 2.7.2 does not CSE the start address into s0.
static inline void clearMainBss(void) {
    func_entry_8000040C(gBootHeapFixedRegion, main_bss_BSS_SIZE);
}

static inline void clearBootBss(void) {
    func_entry_8000040C(gBootHeapFixedRegion, D_238C2);
}

void rs_main(void) {
    osInitialize();
    osCreateThread(&gIdleThread, 0, (void (*)(void *))idle_thread_handle, NULL, gIdleThreadStackTop, 10);
    osStartThread(&gIdleThread);
}

void preNmiResetThread(void) {
    osCreateMesgQueue(&gPreNmiMesgQueue, &gPreNmiMesg, 1);
    osSetEventMesg(0xEU, &gPreNmiMesgQueue, NULL);
    osRecvMesg(&gPreNmiMesgQueue, NULL, 1);
    gPreNmiPending = 1;
    switch (osTvType) {                             /* irregular */
    case OS_TV_PAL:
        osViSetMode(&osViModeTable[OS_VI_PAL_LPN1]);
        break;
    case OS_TV_NTSC:
        osViSetMode(&osViModeTable[OS_VI_NTSC_LPN1]);
        break;
    case OS_TV_MPAL:
        osViSetMode(&osViModeTable[OS_VI_MPAL_LPN1]);
        break;
    }
    osViBlack(1U);
    noopHandler_80004FD0();
    disableRumbleAndStopMotors();
    for (;;) {
        rs64_os_idle();
    }
}

void idle_thread_handle(void) {
    osCreateViManager(0xFE);
    osViBlack(1U);
    osCreateThread(&gVideoThread, 0, thread3_video_handle, NULL, (u8 *)&gVideoThreadStack + sizeof(gVideoThreadStack), 9);
    osStartThread(&gVideoThread);
    osSetThreadPri(NULL, 0);
    for (;;) {
        rs64_os_idle();
    }
}
