#ifndef MAIN_DISPLAY_LIST_BUILDER_H
#define MAIN_DISPLAY_LIST_BUILDER_H

#include "rs64_native.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "PR/mbi.h"

#include "hob.h"

#include "main/video_types.h"

extern struct gMaterialSlots *gMaterialSlots;

extern struct FrameRenderState gFrameRenderState;
extern u8          gVideoThreadStack[0x2000 / 4 * sizeof(void *)]; // video thread stack
extern s32         gVideoBufferAddresses[9];      // framebuffer partition addresses (partitionFramebufferMemory)
extern OSMesgQueue gSpSchedMesgQueue;
extern u8         *gTlutArenaLow;
extern u8         *gTextureArenaNext;
extern OSMesgQueue gAudioTaskDoneMesgQueue;
extern OSMesgQueue gGfxTaskDoneMesgQueue;
extern u32         gScreenWidth;
extern u32         gScreenHeight;
extern s16         gFramebufferBpp;
extern u8         *gTextureArenaStart;
extern u8         *gTextureArenaEnd;
extern u8          gVideoFlags[];
extern PostSwapFlags gPostSwapFlags;
extern s32         gPrevFrameRetraceTime;
extern s32         gFrameRetraceDelta;
extern u16         gViewportY1;
extern u32         gCpuFrameTime;
extern u32         D_main_bss_8011A918;
extern u32         gDpBufBusyTime;
extern u32         gDpTmemBusyTime;
extern Gfx        *gFrameDLChunkLink;
extern u32         gDpPipeBusyTime;
extern Gfx        *gDisplayListHead;

extern s32 gDisplayFullHeight;

extern void *gMaterialNames;
extern void *gMaterialParamsTable;
extern u8 viRetraceThreadStack[0x2000];
extern struct RenderPassBuckets gRenderPassBuckets[4]; /* top of it is the SP task scheduler thread stack */

s32  registerSiCallback(void (*)(void));
void unregisterSiCallback(void (*)(void));
void clearSiCallbacks(void);
void heapFreeListInsert(struct DisplayListBuffer*);
void releaseFrameDLChunks(void);
s32  countFreeDLChunkBytes(void);
struct DisplayListBuffer *reclaimDisplayListChunk(void);
Gfx *allocateDisplayListBuffer(void);
Gfx *allocVtxChunk(void);
Gfx *allocColChunk(void);
Gfx *allocFaceRefChunk(void);
Gfx *allocPatchChunk(void);
void drainMeshReleaseQueue(void);
s32  enqueueMeshForDeferredRelease(struct meshdef1*);
void recordDLPatch(Gfx*, s32, u32);
Gfx *openVtxLoad(Gfx*, u32);
void emitScreenOverlayFill(void);
s32  disableScreenColorOverlay(void);
s32  frameStartReset(void);
s32  resetMeshFrameStamp(struct meshdef1*);
s32  waitForPrevFrameDone(void);
s32  beginFrameDLChunk(void);
s32  initRenderStateArrays(void);
s32  drawFrameProfilerBars(void);
void computeFrameDeltaTime(void);
s32  timeSnapshotFiller(struct timeSnapshotFiller_arg0*);
void bufferArbiterProducerScanWait(void);
s32  submitGfxFrame(void);
Gfx *openColLoad(Gfx*, u32);
s32  selectRenderPresetByIndex(u8);
s32  selectSecondaryPresetByIndex(u8);
s32  setFogEnabled(s8);
s32  resetMaterialPoolWrapper(void);
s32  freeRenderSubsystemResources(void);
s32  setClearRectList(void *);
s32  setScreenColorOverlay(s32, s32, s32, s32, u16, u8, u8, u8);
struct SceneRenderCtx;
s32  processMeshdef1ForLod(struct meshdef1 *, f32 (*)[3], struct SceneRenderCtx *);
s32  setClearColor(s32, s32, s32);
s32  setClearEnabled(s32);
s32  setClearDepth(s32);
s32  setClearColorEnabled(s32);
s32  setFogParams(s32, s32, s32, f32, f32);
s32  setFogColor(s32, s32, s32);
void setViewAspectScale(f32);

s32 initVideoBootWrapper(s16, s16, u16, u16, s16, uintptr_t, s32, s32, s32, uintptr_t, s32, s32, s32, s32, u32, s32, s32, s32);
u8 advanceVideoFrame(s16, s16, u16, u16, s16, uintptr_t, s32, s32, s32, uintptr_t, s32, s32, s32, s32, u32, u8, u16, u16);
struct CameraSetup;
s32 setupCameraMatrices(struct CameraSetup *);

#endif
