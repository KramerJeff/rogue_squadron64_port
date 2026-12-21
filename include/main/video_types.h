#ifndef MAIN_VIDEO_TYPES_H
#define MAIN_VIDEO_TYPES_H

#include "PR/os.h"
#include "PR/ultratypes.h"
#include "PR/mbi.h"
#include "PR/sptask.h"
#include "common_types.h"

/* RSP/RDP scheduler flags, 0x8011A89B..0x8011A8A0.  One struct in the original (the asm derives the
   field addresses from one register); they are shared between threads and volatile: the target never
   fills a delay slot across an access and reloads them after each test. */
typedef struct {
    /* 0x0 */ volatile u8 dpDone;      /* cleared by the DP interrupt */
    /* 0x1 */ volatile u8 rspBusy;     /* a task is running on the RSP */
    /* 0x2 */ volatile u8 dpNotify;    /* signal gDpDoneMesgQueue on the next DP interrupt */
    /* 0x3 */ volatile u8 gfxSent;     /* set when postSwapRdpReset sends the gfx task */
    /* 0x4 */ volatile u8 yieldState;  /* 0 gfx done, 1 gfx yielded, 2 audio ran alone */
    /* 0x5 */ volatile u8 audioActive; /* an audio task is pending or running */
} SpSchedFlags;

/* 0x8011A89A: one byte followed by the scheduler flags, one struct in the original.
   initRenderSubsystem stores dpDone with a direct `sb %lo(sym+1)`, which gcc 2.7.2 only emits for a
   volatile field at a nonzero offset (at offset 0 of a symbol it forces the address into a register). */
typedef struct {
    /* 0x0 */ u8 frameInProgress; /* set by waitForPrevFrameDone, cleared by bufferArbiterProducerScanWait */
    /* 0x1 */ SpSchedFlags sched;
} SpSchedState;

struct FogRgb {
    u8 r, g, b;
};

/* The frame render state, 0x8011A870..0x8011A8BB: one object in the original. The target reaches some fields as
   offsets from another field's address (the fog colour as 8B8 - 0x45), which only happens within one symbol. */
struct FrameRenderState {
    /* 0x00 */ u8 clearEnabled;        /* setClearEnabled; also read as a word with 01..03 */
    /* 0x01 */ u8 clearDepth;          /* setClearDepth: emitFrameClearDl clearDepth */
    /* 0x02 */ u8 clearColorEnabled;   /* setClearColorEnabled: emitFrameClearDl clearColor */
    /* 0x03 */ struct FogRgb fog;      /* fog colour */
    /* 0x06 */ u8 pad06[2];
    /* 0x08 */ f32 fogNear;            /* fog start distance */
    /* 0x0C */ f32 fogFar;             /* fog end distance */
    /* 0x10 */ u16 overlayX0;          /* setScreenColorOverlay window */
    /* 0x12 */ u16 overlayY0;
    /* 0x14 */ u16 overlayX1;
    /* 0x16 */ u16 overlayY1;
    /* 0x18 */ u8 overlayR;            /* overlay colour */
    /* 0x19 */ u8 overlayG;
    /* 0x1A */ u8 overlayB;
    /* 0x1B */ u8 pad1B;
    /* 0x1C */ u8 overlayOn;
    /* 0x1D */ u8 overlayMode;
    /* 0x1E */ u8 overlayFrames;
    /* 0x1F */ u8 pad1F;
    /* 0x20 */ u32 frameCounter;       /* 8011A890: frames submitted */
    /* 0x24 */ s32 renderFrame;        /* 8011A894: stamp of the frame being built, never 0 */
    /* 0x28 */ u8 fogEnabled;          /* 8011A898: setFogEnabled */
    /* 0x29 */ u8 frameIndex;          /* 8011A899: which of the two display list sets is built */
    /* 0x2A */ SpSchedState sched;     /* 8011A89A */
    /* 0x31 */ u8 pad31[3];
    /* 0x34 */ void (*siCallbacks[4])(void); /* 8011A8A4: registerSiCallback table */
    /* 0x44 */ u16 nMats;              /* 8011A8B4: material table size */
    /* 0x46 */ u8 pad46[2];
    /* 0x48 */ u32 bucketCount;        /* 8011A8B8: face depth buckets, (nMats + 1) * 2 */
}; // size 0x4C

/* Post-swap flags, 0x8011A8C8, set together by setPostSwapPendingFlags.  The VI thread clears
   rdpResetPending, so the two functions that wait on it read it with a volatile access; the plain
   set/clear stores show the field itself is not volatile. */
typedef struct {
    /* 0x0 */ u8 rdpResetPending; /* postSwapRdpReset still has to send the gfx task */
    /* 0x1 */ u8 ackPending;      /* waitForPostSwapAck still has to wait for it */
} PostSwapFlags;

struct DisplayListBuffer {
    struct DisplayListBuffer *prev;
    struct DisplayListBuffer *next;
    Gfx displayList[0x20];
};
_Static_assert(__builtin_offsetof(struct DisplayListBuffer, displayList) - __builtin_offsetof(struct DisplayListBuffer, next) == sizeof(Gfx),
               "the next-chunk pointer is the header slot before the commands"); // size 0x108

struct gMaterialSlots {
    /* 0x0 */ u16 material_type;
    /* 0x2 */ u16 textureSlot;
}; // size 0x4

struct timeSnapshotFiller_arg0 {
    u32 frameCounter;     /* 0x00 */
    u32 prevFrameCounter; /* 0x04 */
    u32 swapState;        /* 0x08 */
    f32 swapTimeA;        /* 0x0C */
    f32 swapTimeB;        /* 0x10 */
    f32 swapTimeAvgA;     /* 0x14 */
    f32 swapTimeAvgB;     /* 0x18 */
    f32 viPeriodSec;      /* 0x1C */
    f32 frameDeltaSec;    /* 0x20 */
    f32 snapshotDeltaSec; /* 0x24 */
}; // size 0x28

struct DepthDrawEntry {
    struct DepthDrawEntry *next; /* 0x00 */
    Gfx  *dl;                                     /* 0x04 */
    Mtx  *mtx;                                    /* 0x08 */
    UNIDENTIFIED_TYPE *node;                      /* 0x0C scene node that produced dl */
    u8    depthOnly;                              /* 0x10 1 when the mesh has no ordered-draw part */
    u8    pad11[3];                               /* 0x11 I do not trust the compiler to put this padding here */
}; // size 0x14

struct RenderPassBuckets {
    struct DepthDrawEntry *meshBuckets[0x40]; /* 0x000 depth buckets of gDepthDrawEntries */
    struct DepthDrawEntry *textBuckets[0x20]; /* 0x100 depth buckets of text DL refs (TextDlRef) */
}; // size 0x180

/* The frame buffer arbiter, 0x80128E98..0x80128ED7.  One struct in the original: the asm reaches its
   fields as offsets from one register.  In gcc 2.7.2 a constant-offset field access goes through
   memory_address, so its address gets a pseudo of its own that loop.c can hoist and cse can derive the
   other field addresses from (use_related_value); a variable-index field access stays sym+reg. */
typedef struct {
    /* 0x00 */ u32 fb[3];          /* framebuffer address of each slot */
    /* 0x0C */ u16 age[3];         /* retraces a queued slot has waited */
    /* 0x12 */ u8 state[3];        /* 0 free, 1 drawing, 2 drawn, 3 queued, 4 swap requested, 5 on screen */
    /* 0x15 */ u8 count;           /* number of slots in use */
    /* 0x16 */ u8 shownRetraces;   /* retraces the frame on screen has been shown for */
    /* 0x17 */ u8 minRetraces;     /* retraces a frame stays on screen before the next one may replace it */
    /* 0x18 */ u32 shownStart;     /* osGetTime when the frame on screen was first shown */
    /* 0x1C */ s32 lastShownTime;  /* time the previous frame was on screen, -1 before the first one */
    /* 0x20 */ s32 lastDpTime;     /* its RDP time */
    /* 0x24 */ s32 lastFrameId;    /* its frame counter */
    /* 0x28 */ u32 frameId[3];     /* gFrameRenderState.frameCounter when the slot was allocated */
    /* 0x34 */ u32 dpTime[3];      /* RDP time (gGfxTaskDpTime) of the frame drawn into the slot */
} FbArbiter;

/* The current VI mode, 0x80128C90.  The game also writes the two vStart words by halves (high half
   = first active line, low half = last), so it is a union with a halfword view. */
typedef union {
    OSViMode mode;
    u16 half[sizeof(OSViMode) / 2];
} ViModeCopy;
#ifdef TARGET_NATIVE
#define VI_VSTART0_HI 0x19
#define VI_VSTART0_LO 0x18
#define VI_VSTART1_HI 0x23
#define VI_VSTART1_LO 0x22
#define VI_VSTART_FIRST 1
#define VI_VSTART_LAST 0
_Static_assert(__builtin_offsetof(OSViMode, fldRegs[0].vStart) == (VI_VSTART0_LO * 2), "fldRegs[0].vStart halves");
_Static_assert(__builtin_offsetof(OSViMode, fldRegs[1].vStart) == (VI_VSTART1_LO * 2), "fldRegs[1].vStart halves");
#else
#define VI_VSTART0_HI 0x18 /* half index of fldRegs[0].vStart, high half */
#define VI_VSTART0_LO 0x19
#define VI_VSTART1_HI 0x22 /* fldRegs[1].vStart */
#define VI_VSTART1_LO 0x23
#define VI_VSTART_FIRST 0
#define VI_VSTART_LAST 1
#endif
#define VI_FLDREGS_HALVES (sizeof(OSViFieldRegs) / 2)

typedef struct {
    u8 type;
    OSTask *task;
} RsSpMsg;

#endif
