// Video and RSP scheduling: the VI retrace thread (frame buffer arbiter, pending VI mode changes, swap), the SP task
// scheduler thread (gfx tasks from postSwapRdpReset, MusyX audio tasks from submitAudioTask, gfx yield for audio)
// and the DP interrupt thread (RDP timing). gFbArbiter (main/video_types.h) tracks up to three framebuffers.
// Entry points: initVideoSubsystem, bufferArbiterAllocSlot / MarkSlotReady / ProducerMark, waitOnVideoQueue,
// requestViFlagsSet / requestViFlagsClear (VI flags to set / clear at the next retrace), setPostSwapPendingFlags.
#include "common.h"

#include "PR/sptask.h"
#include "main/video_types.h"

RsSpMsg gSpTaskDoneMsg;
u32 gGfxTaskRspStartTime;
RsSpMsg gAudioTaskMsg;
u8 D_main_bss_80128C88[8];
ViModeCopy gCurrentViMode;
RsSpMsg gRdpResetTaskMsg;
u8 D_main_bss_80128CE8[8];
OSMesgQueue gRetraceWaitMesgQueue;
OSMesg gRetraceWaitMesgBuf;
OSMesgQueue gFbArbiterLockMesgQueue;
OSMesg gFbArbiterLockMesgBuf;
volatile u8 gViCurrentField;
u32 gGfxTaskDpStartTime;
u32 gGfxTaskDpTime;
OSTask *gCurGfxTask;
OSTask *gQueuedGfxTask;
OSTask *gPendingAudioTask;
u8 gGfxTaskRunning;
u8 D_main_bss_80128D48[8];
OSViMode gViModes[4];
s32 gPendingViSetFlags;
s32 gPendingViClearFlags;
FbArbiter gFbArbiter;
s32 gLastRetraceTime;
u32 gDpDoneTime;
u32 gRspGfxTime;

#include "PR/os.h"
#include "PR/mbi.h"
#include "PR/ultratypes.h"
#include "main/display_list_builder.h"
#include "main/video_scheduler.h"

extern u8 gspF3DEXTextStart[];
extern u8 gspF3DEXDataStart[];

#ifdef TARGET_NATIVE
s32 gGfxUcodeText;
s32 gGfxUcodeData;
#else
s32 gGfxUcodeText = (s32)gspF3DEXTextStart;
s32 gGfxUcodeData = (s32)gspF3DEXDataStart;
#endif
OSTask gspTask = { { 1, 0, 0, 0, 0, 0x1000, 0, 0x800, 0, 0x400 } };
volatile s8 gRetraceWaitActive = 0;
u8 viModeIndexLan1[4] = { 0x02, 0x10, 0x1E, 0x00 };
u8 viModeIndexLpn1[4] = { 0x00, 0x0E, 0x1C, 0x00 };
u8 viModeIndexLan2[4] = { 0x06, 0x14, 0x22, 0x00 };
u8 viModeIndexLpn2[4] = { 0x04, 0x12, 0x20, 0x00 };
u8 viModeIndexHaf1[4] = { 0x0B, 0x19, 0x27, 0x00 };
u8 viModeIndexHpf1[4] = { 0x09, 0x17, 0x25, 0x00 };
u8 viModeIndexHan1[4] = { 0x0A, 0x18, 0x26, 0x00 };
u8 viModeIndexHpn1[4] = { 0x08, 0x16, 0x24, 0x00 };
u8 viModeIndexHpf2[4] = { 0x0D, 0x1B, 0x29, 0x00 };
u8 viModeIndexHpn2[16] = { 0x0C, 0x1A, 0x28, 0x21, 0xC9, 0xC5, 0x08, 0x00, 0xCB, 0x25, 0x01, 0x80, 0xCB, 0x25, 0x02, 0x81 };


/* FbArbiter, SpSchedFlags, PostSwapFlags and ViModeCopy are in main/video_types.h. */

extern OSMesgQueue gDpEventMesgQueue;
extern OSMesg gDpEventMesgBuf;
extern OSMesgQueue gDpDoneMesgQueue;
extern OSMesg gDpDoneMesgBuf;
extern u64 *gFrameDLStart;
extern u8 rspbootTextStart[];
extern u8 rspbootTextEnd[]; // end of rspboot .text (splat labels it from name_end in symbol_files/main_overlay.txt)
void discardFramebufferHeap(void);
u32 getTimeSinceLastFrame(void);
void patchFrameBufferCommands(u32 framebuffer, u8 field);

void lockFbArbiter(void) {
    osRecvMesg(&gFbArbiterLockMesgQueue, NULL, 1);
}

void unlockFbArbiter(void) {
    osSendMesg(&gFbArbiterLockMesgQueue, NULL, 0);
}

extern OSMesgQueue gViRetraceMesgQueue;
extern OSMesg gViRetraceMesgBuf;

void viRetraceHandlerThread(void) {
    s32 i;
    s32 j;
    s32 best;
    u32 now;
    u16 age;
    void (**cb)(void);

    osCreateMesgQueue(&gViRetraceMesgQueue, &gViRetraceMesgBuf, 1);
    osViSetEvent(&gViRetraceMesgQueue, NULL, 1);
    osCreateMesgQueue(&gRetraceWaitMesgQueue, &gRetraceWaitMesgBuf, 1);
    while (1) {
        osRecvMesg(&gViRetraceMesgQueue, NULL, 1);
        gViCurrentField = osViGetCurrentField();
        now = osGetTime();
        applyPendingViChanges();
        osRecvMesg(&gFbArbiterLockMesgQueue, NULL, 1);
        gLastRetraceTime = now;
        gFbArbiter.shownRetraces++;
        for (i = 0; i < gFbArbiter.count; i++) {
            if (gFbArbiter.state[i] == 4) {
                for (j = 0; j < gFbArbiter.count; j++) {
                    if (gFbArbiter.state[j] == 5) {
                        gFbArbiter.state[j] = 0;
                        gFbArbiter.lastShownTime = (u32)osGetTime() - gFbArbiter.shownStart;
                        gFbArbiter.lastFrameId = gFbArbiter.frameId[i];
                        gFbArbiter.lastDpTime = gFbArbiter.dpTime[i];
                        break;
                    }
                }
                gFbArbiter.state[i] = 5;
                gFbArbiter.shownRetraces = 0;
                gFbArbiter.shownStart = osGetTime();
            }
        }
        best = -1;
        for (i = 0; i < gFbArbiter.count; i++) {
            if (gFbArbiter.state[i] == 3) {
                age = ++gFbArbiter.age[i];
                if (best == -1 || gFbArbiter.age[best] < age) {
                    best = i;
                }
            }
        }
        if (best != -1) {
            for (j = 0; j < gFbArbiter.count; j++) {
                if (gFbArbiter.state[j] == 5) {
                    if (gFbArbiter.shownRetraces < gFbArbiter.minRetraces - 1) {
                        goto skip;
                    }
                    break;
                }
            }
            gFbArbiter.state[best] = 4;
            osViSwapBuffer((void *)gFbArbiter.fb[best]);
        }
    skip:
        postSwapRdpReset();
        osSendMesg(&gFbArbiterLockMesgQueue, NULL, 0);
        if ((u8)gRetraceWaitActive != 0) {
            osSendMesg(&gRetraceWaitMesgQueue, NULL, 1);
        }
        osYieldThread();
        cb = gFrameRenderState.siCallbacks;
        for (i = 0; i < 4; i++) {
            if (*cb != NULL) {
                (*cb)();
            }
            cb++;
        }
    }
}

void yieldCurrentThread(void) {
    osYieldThread();
}

s32 getInactiveBufferIndex(void) {
    return gViCurrentField ^ 1;
}

extern OSMesg gSpSchedMesgBuf[8];
extern OSMesg gGfxTaskDoneMesgBuf;
extern OSMesg gAudioTaskDoneMesgBuf;
u32 getTimeLow32(void);
void osSpTaskLoad(OSTask *tp);
void osSpTaskStartGo(OSTask *tp);
void osSpTaskYield(void);
u32 osSpTaskYielded(OSTask *tp);
void spTaskSchedulerThread(void) {
    RsSpMsg *msg;
    u8 *doneMsg;
    u32 yieldResult;

    doneMsg = &gSpTaskDoneMsg.type;
    *doneMsg = 0x81;
    osCreateMesgQueue(&gSpSchedMesgQueue, gSpSchedMesgBuf, 8);
    osSetEventMesg(OS_EVENT_SP, &gSpSchedMesgQueue, (OSMesg)doneMsg);
    osCreateMesgQueue(&gGfxTaskDoneMesgQueue, &gGfxTaskDoneMesgBuf, 1);
    osCreateMesgQueue(&gAudioTaskDoneMesgQueue, &gAudioTaskDoneMesgBuf, 1);
    gQueuedGfxTask = NULL;
    gGfxTaskRunning = 0;
    gPendingAudioTask = NULL;
    gFrameRenderState.sched.sched.audioActive = 0;
    gGfxTaskDpTime = -1;
    while (1) {
        osRecvMesg(&gSpSchedMesgQueue, (OSMesg *)&msg, 1);
        switch (msg->type) {
            case 1:
                if (gFrameRenderState.sched.sched.rspBusy == 0 && gFrameRenderState.sched.sched.audioActive == 0) {
                    gGfxTaskRunning = 1;
                    gCurGfxTask = msg->task;
                    gFrameRenderState.sched.sched.rspBusy = 1;
                    gGfxTaskRspStartTime = getTimeLow32();
                    osSpTaskLoad(gCurGfxTask);
                    osSpTaskStartGo(gCurGfxTask);
                    gGfxTaskDpStartTime = osGetTime();
                } else {
                    gQueuedGfxTask = msg->task;
                }
                break;
            case 2:
                if (gFrameRenderState.sched.sched.audioActive == 0) {
                    gFrameRenderState.sched.sched.audioActive = 1;
                    if (gFrameRenderState.sched.sched.rspBusy != 0) {
                        osSpTaskYield();
                        gPendingAudioTask = msg->task;
                    } else {
                        gFrameRenderState.sched.sched.yieldState = 2;
                        gFrameRenderState.sched.sched.rspBusy = 1;
                        osSpTaskLoad(msg->task);
                        osSpTaskStartGo(msg->task);
                    }
                }
                break;
            case 0x81:
                if (gPendingAudioTask != NULL) {
                    do {
                        yieldResult = osSpTaskYielded(&gspTask);
                    } while (yieldResult >= 2);
                    osSpTaskLoad(gPendingAudioTask);
                    osSpTaskStartGo(gPendingAudioTask);
                    gPendingAudioTask = NULL;
                    if (yieldResult == 0) {
                        gFrameRenderState.sched.sched.yieldState = 0;
                    } else {
                        gFrameRenderState.sched.sched.yieldState = 1;
                    }
                    break;
                }
                if (gFrameRenderState.sched.sched.yieldState == 1) {
                    gFrameRenderState.sched.sched.audioActive = 0;
                    osSendMesg(&gAudioTaskDoneMesgQueue, NULL, 1);
                    osSpTaskLoad(gCurGfxTask);
                    osSpTaskStartGo(gCurGfxTask);
                    gFrameRenderState.sched.sched.yieldState = 0;
                    break;
                }
                if (gFrameRenderState.sched.sched.yieldState == 0) {
                    if (gGfxTaskRunning != 0) {
                        gRspGfxTime = getTimeLow32() - gGfxTaskRspStartTime;
                        gGfxTaskRunning = 0;
                        osSendMesg(&gGfxTaskDoneMesgQueue, NULL, 0);
                    }
                    if (gFrameRenderState.sched.sched.audioActive != 0) {
                        gFrameRenderState.sched.sched.audioActive = 0;
                        osSendMesg(&gAudioTaskDoneMesgQueue, NULL, 0);
                    }
                } else {
                    gFrameRenderState.sched.sched.audioActive = 0;
                    osSendMesg(&gAudioTaskDoneMesgQueue, NULL, 0);
                    gFrameRenderState.sched.sched.yieldState = 0;
                }
                if (gQueuedGfxTask != NULL) {
                    gCurGfxTask = gQueuedGfxTask;
                    gQueuedGfxTask = NULL;
                    gGfxTaskRspStartTime = getTimeLow32();
                    osSpTaskLoad(gCurGfxTask);
                    osSpTaskStartGo(gCurGfxTask);
                    gGfxTaskRunning = 1;
                    gGfxTaskDpStartTime = osGetTime();
                } else {
                    gFrameRenderState.sched.sched.rspBusy = 0;
                }
                break;
        }
    }
}

void yieldFromSpThread(void) {
    osYieldThread();
}

void yieldFromGfxFrame(void) {
    osYieldThread();
}


void submitAudioTask(s32 task) {
    u8 *msg = &gAudioTaskMsg.type;

    *msg = 2;
    gAudioTaskMsg.task = (OSTask *)task;
    osSendMesg(&gSpSchedMesgQueue, (OSMesg)msg, 1);
}

extern OSViMode osViModeTable[];
/* per-TV-type (getViModeType) indices into osViModeTable */
extern OSThread gViRetraceThread; /* VI retrace thread */
extern OSThread gDpInterruptThread; /* DP interrupt thread */
extern OSThread gSpTaskSchedThread; /* SP task scheduler thread */
#define VI_RETRACE_STACK_TOP (viRetraceThreadStack + sizeof(viRetraceThreadStack))
extern u8 dpInterruptThreadStack[0x400];  /* DP interrupt thread stack */
u8 getViModeType(void);
void rs_memset(u8 *, u8, u32);

/* needed to match: inlined, so the two &gFbArbiterLockMesgQueue are not cse'd into one saved register */
static inline void initFrameSyncQueue(void) {
    osCreateMesgQueue(&gFbArbiterLockMesgQueue, &gFbArbiterLockMesgBuf, 1);
    osSendMesg(&gFbArbiterLockMesgQueue, NULL, 0);
}

/* initVideoSubsystem: antialias, ditherFilter, divot, gamma, interlace, sharedFramebuffer and fieldModes are bits
   2..8 of the callers' (advanceVideoFrame, initVideoBootWrapper) flags word; initRenderSubsystem keeps
   them in gVideoFlags: [2] antialias, [6] dither, [7] divot, [8] gamma, [3] interlace, [4] shared, [5] field */
void initVideoSubsystem(s16 width, s16 height, u16 top, u16 bottom, s16 bpp, u8 antialias, u8 ditherFilter, u8 divot,
                        u8 gamma, u8 interlace, u8 sharedFramebuffer, u8 fieldModes, u8 is32bit, u32 *fbs, u8 minRetraces,
                        u8 noThreads) {
    OSViMode modes[4];
    u32 fb;
    s32 shift;
    f32 yScaleMul;
    f32 scale;
    u16 bot;
    u16 i;
    u16 *vs; /* vStart as two halves: [0] first line, [1] last line */
    OSViMode *mode;

    gFbArbiter.state[0] = 0;
    gFbArbiter.state[1] = 0;
    gFbArbiter.state[2] = 0;
    gFbArbiter.fb[0] = fbs[0];
    gFbArbiter.fb[1] = sharedFramebuffer ? fbs[0] : fbs[1];
    gFbArbiter.fb[2] = fbs[2];
    if (gFbArbiter.fb[2] != 0) {
        gFbArbiter.count = 3;
    } else {
        gFbArbiter.count = 2;
    }
    gFbArbiter.minRetraces = minRetraces;
    gFbArbiter.lastShownTime = -1;
    initFrameSyncQueue();
    if (!noThreads) {
        clearSiCallbacks();
        osCreateThread(&gViRetraceThread, 0, (void (*)(void *))viRetraceHandlerThread, NULL,
                       VI_RETRACE_STACK_TOP, 0x75);
        osStartThread(&gViRetraceThread);
        osCreateThread(&gSpTaskSchedThread, 0, (void (*)(void *))spTaskSchedulerThread, NULL, (u8 *)gRenderPassBuckets,
                       0x7A);
        osStartThread(&gSpTaskSchedThread);
        osCreateThread(&gDpInterruptThread, 0, (void (*)(void *))dpInterruptHandlerThread, NULL,
                       dpInterruptThreadStack + sizeof(dpInterruptThreadStack), 0x7A);
        osStartThread(&gDpInterruptThread);
    }
    fb = bufferArbiterAllocSlot(0);
    /* needed to match: the size written out in each arm (no shared variable) */
    if (bpp < 24) {
        rs_memset((u8 *)fb, 0, width * height * 2);
        osWritebackDCache((void *)fb, width * height * 2);
    } else {
        rs_memset((u8 *)fb, 0, width * height * 4);
        osWritebackDCache((void *)fb, width * height * 4);
    }
    bufferArbiterMarkSlotReady();
    bufferArbiterProducerMark();
    if (getViModeType() == 1) {
        yScaleMul = 0.84f;
        scale = 1.1904762f;
        shift = 0x17;
        bot = bottom;
        if (bottom != 0) {
            bot = bottom + 2;
        }
    } else {
        shift = 0;
        yScaleMul = 1.0f;
        bot = bottom;
        scale = 1.0f;
    }
    if (is32bit) {
        if (interlace) {
            modes[1] = osViModeTable[viModeIndexHpn2[getViModeType()]];
            modes[3] = osViModeTable[viModeIndexHpf2[getViModeType()]];
            modes[0] = modes[1];
            modes[2] = modes[3];
            for (i = 0; i < 4; i++) {
                vs = (u16 *)&modes[i].fldRegs[0].vStart;
                vs[VI_VSTART_FIRST] += (u32)(top * scale);
                vs[VI_VSTART_LAST] -= (u32)(bot * scale);
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                vs = (u16 *)&modes[i].fldRegs[1].vStart;
                vs[VI_VSTART_FIRST] += (u32)(top * scale);
                vs[VI_VSTART_LAST] -= (u32)(bot * scale);
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                modes[i].fldRegs[0].origin = width * 4;
                modes[i].fldRegs[1].origin = width * 8;
                modes[i].comRegs.xScale = (width << 10) / 640;
                modes[i].fldRegs[0].yScale &= 0xFFFF0000;
                modes[i].fldRegs[1].yScale &= 0xFFFF0000;
                if (sharedFramebuffer) {
                    modes[i].comRegs.width = width * 2;
                    modes[i].fldRegs[0].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 9) / (0xF0 - ((top + bottom) >> 1))));
                    modes[i].fldRegs[1].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 9) / (0xF0 - ((top + bottom) >> 1))));
                } else {
                    modes[i].comRegs.width = width;
                    modes[i].fldRegs[0].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 10) / (0xF0 - ((top + bottom) >> 1))));
                    modes[i].fldRegs[1].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 10) / (0xF0 - ((top + bottom) >> 1))));
                }
            }
        } else {
            modes[1] = osViModeTable[viModeIndexLpn2[getViModeType()]];
            modes[3] = modes[1];
            modes[0] = osViModeTable[viModeIndexLan2[getViModeType()]];
            modes[2] = modes[0];
            for (i = 0; i < 4; i++) {
                vs = (u16 *)&modes[i].fldRegs[0].vStart;
                vs[VI_VSTART_FIRST] += (u16)(u32)(top * scale) * 2;
                vs[VI_VSTART_LAST] -= (u16)(u32)(bot * scale) * 2;
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                vs = (u16 *)&modes[i].fldRegs[1].vStart;
                vs[VI_VSTART_FIRST] += (u16)(u32)(top * scale) * 2;
                vs[VI_VSTART_LAST] -= (u16)(u32)(bot * scale) * 2;
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                /* needed to match: the chained ternary store (each arm stores, then the field is reloaded) */
                modes[i].fldRegs[1].origin = modes[i].fldRegs[0].origin = (top != 0) ? width * 4 : 0;
                modes[i].comRegs.width = width;
                modes[i].comRegs.xScale = (width << 10) / 640;
                modes[i].fldRegs[1].yScale = modes[i].fldRegs[0].yScale =
                    (u16)(u32)(yScaleMul * ((height << 10) / (0xF0 - (top + bottom))));
            }
            if (width > 320) {
                modes[0].comRegs.ctrl &= ~0x100;
                modes[2].comRegs.ctrl &= ~0x100;
            }
        }
    } else {
        if (interlace) {
            modes[1] = osViModeTable[viModeIndexHpn1[getViModeType()]];
            modes[0] = osViModeTable[viModeIndexHan1[getViModeType()]];
            modes[3] = osViModeTable[viModeIndexHpf1[getViModeType()]];
            modes[2] = osViModeTable[viModeIndexHaf1[getViModeType()]];
            for (i = 0; i < 4; i++) {
                vs = (u16 *)&modes[i].fldRegs[0].vStart;
                vs[VI_VSTART_FIRST] += (u32)(top * scale);
                vs[VI_VSTART_LAST] -= (u32)(bot * scale);
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                vs = (u16 *)&modes[i].fldRegs[1].vStart;
                vs[VI_VSTART_FIRST] += (u32)(top * scale);
                vs[VI_VSTART_LAST] -= (u32)(bot * scale);
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                modes[i].fldRegs[0].origin = width * 2;
                modes[i].fldRegs[1].origin = width * 4;
                modes[i].comRegs.xScale = (width << 10) / 640;
                modes[i].fldRegs[0].yScale &= 0xFFFF0000;
                modes[i].fldRegs[1].yScale &= 0xFFFF0000;
                if (sharedFramebuffer) {
                    modes[i].comRegs.width = width * 2;
                    modes[i].fldRegs[0].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 9) / (0xF0 - ((top + bottom) >> 1))));
                    modes[i].fldRegs[1].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 9) / (0xF0 - ((top + bottom) >> 1))));
                } else {
                    modes[i].comRegs.width = width;
                    modes[i].fldRegs[0].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 10) / (0xF0 - ((top + bottom) >> 1))));
                    modes[i].fldRegs[1].yScale |=
                        (u16)(u32)(yScaleMul * ((height << 10) / (0xF0 - ((top + bottom) >> 1))));
                }
            }
        } else {
            modes[1] = osViModeTable[viModeIndexLpn1[getViModeType()]];
            modes[3] = modes[1];
            modes[0] = osViModeTable[viModeIndexLan1[getViModeType()]];
            modes[2] = modes[0];
            for (i = 0; i < 4; i++) {
                vs = (u16 *)&modes[i].fldRegs[0].vStart;
                vs[VI_VSTART_FIRST] += (u16)(u32)(top * scale) * 2;
                vs[VI_VSTART_LAST] -= (u16)(u32)(bot * scale) * 2;
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                vs = (u16 *)&modes[i].fldRegs[1].vStart;
                vs[VI_VSTART_FIRST] += (u16)(u32)(top * scale) * 2;
                vs[VI_VSTART_LAST] -= (u16)(u32)(bot * scale) * 2;
                vs[VI_VSTART_FIRST] -= shift * 2;
                vs[VI_VSTART_LAST] += shift * 2;
                modes[i].fldRegs[1].origin = modes[i].fldRegs[0].origin = (top != 0) ? width * 2 : 0;
                modes[i].comRegs.width = width;
                modes[i].comRegs.xScale = (width << 10) / 640;
                modes[i].fldRegs[1].yScale = modes[i].fldRegs[0].yScale =
                    (u16)(u32)(yScaleMul * ((height << 10) / (0xF0 - (top + bottom))));
            }
            if (width > 320) {
                modes[0].comRegs.ctrl &= ~0x100;
                modes[2].comRegs.ctrl &= ~0x100;
            }
        }
    }
    waitOnVideoQueue();
    for (i = 0; i < 4; i++) {
        gViModes[i] = modes[i];
    }
    /* same choice as swapBufferWithViMode, with antialias/sharedFramebuffer/fieldModes in place of gVideoFlags[2]/[4]/[5] */
    if (!fieldModes || sharedFramebuffer) {
        mode = &gViModes[0];
        if (!antialias) {
            mode++;
        }
    } else {
        mode = &gViModes[3];
        if (antialias) {
            mode--;
        }
    }
    osViSetMode(mode);
    if (!is32bit) {
        osViSetSpecialFeatures(ditherFilter ? OS_VI_DITHER_FILTER_ON : OS_VI_DITHER_FILTER_OFF);
    }
    osViSetSpecialFeatures(divot ? OS_VI_DIVOT_ON : OS_VI_DIVOT_OFF);
    osViSetSpecialFeatures(gamma ? OS_VI_GAMMA_ON : OS_VI_GAMMA_OFF);
}

s32 requestViFlagsSet(s32 flags) {
    gPendingViSetFlags = flags;
    return 1;
}

s32 requestViFlagsClear(s32 flags) {
    gPendingViClearFlags = flags;
    return 1;
}

void clearPendingViChanges(void) {
    gPendingViSetFlags = 0;
    gPendingViClearFlags = 0;
}

void applyPendingViChanges(void) {
    OSViMode *mode;

    if (gPendingViClearFlags & 1) {
        gVideoFlags[2] = 0;
    }
    if (gPendingViClearFlags & 8) {
        gVideoFlags[5] = 0;
    }
    if (gPendingViSetFlags & 1) {
        gVideoFlags[2] = 1;
    }
    if (gPendingViSetFlags & 8) {
        gVideoFlags[5] = 1;
    }
    if ((gPendingViClearFlags | gPendingViSetFlags) & 9) {
        if ((gVideoFlags[5] == 0) || (gVideoFlags[4] != 0)) {
            if (gVideoFlags[2] == 0) {
                mode = &gViModes[1];
            } else {
                mode = &gViModes[0];
            }
        } else {
            if (gVideoFlags[2] != 0) {
                mode = &gViModes[2];
            } else {
                mode = &gViModes[3];
            }
        }
        osViSetMode(mode);
        if (!((gPendingViSetFlags | gPendingViClearFlags) & 2)) {
            if (gVideoFlags[8] != 0) {
                osViSetSpecialFeatures(OS_VI_GAMMA_ON);
            } else {
                osViSetSpecialFeatures(OS_VI_GAMMA_OFF);
            }
        }
        if (!((gPendingViSetFlags | gPendingViClearFlags) & 4)) {
            if (gVideoFlags[6] != 0) {
                osViSetSpecialFeatures(OS_VI_DITHER_FILTER_ON);
            } else {
                osViSetSpecialFeatures(OS_VI_DITHER_FILTER_OFF);
            }
        }
        if (!((gPendingViSetFlags | gPendingViClearFlags) & 0x10)) {
            if (gVideoFlags[7] != 0) {
                osViSetSpecialFeatures(OS_VI_DIVOT_ON);
            } else {
                osViSetSpecialFeatures(OS_VI_DIVOT_OFF);
            }
        }
    }
    if (gPendingViClearFlags & 2) {
        osViSetSpecialFeatures(OS_VI_GAMMA_OFF);
        gVideoFlags[8] = 0;
    }
    if (gPendingViClearFlags & 4) {
        osViSetSpecialFeatures(OS_VI_DITHER_FILTER_OFF);
        gVideoFlags[6] = 0;
    }
    if (gPendingViClearFlags & 0x10) {
        osViSetSpecialFeatures(OS_VI_DIVOT_OFF);
        gVideoFlags[7] = 0;
    }
    if (gPendingViSetFlags & 2) {
        osViSetSpecialFeatures(OS_VI_GAMMA_ON);
        gVideoFlags[8] = 1;
    }
    if (gPendingViSetFlags & 4) {
        osViSetSpecialFeatures(OS_VI_DITHER_FILTER_ON);
        gVideoFlags[6] = 1;
    }
    if (gPendingViSetFlags & 0x10) {
        osViSetSpecialFeatures(OS_VI_DIVOT_ON);
        gVideoFlags[7] = 1;
    }
    gPendingViClearFlags = 0;
    gPendingViSetFlags = 0;
}

void swapBufferWithViMode(void) {
    OSViMode *mode = gViModes;
    u16 *vs;

    if ((gVideoFlags[5] == 0) || (gVideoFlags[4] != 0)) {
        if (gVideoFlags[2] == 0) {
            mode += 1;
        }
    } else if (gVideoFlags[2] != 0) {
        mode += 2;
    } else {
        mode += 3;
    }
    gCurrentViMode.mode = *mode;
    /* both fields: low half of vStart = high half (vs walks one OSViFieldRegs at a time) */
#ifdef TARGET_NATIVE
    vs = (u16 *)&gCurrentViMode.mode.fldRegs[0].vStart;
    vs[VI_VSTART_LAST] = vs[VI_VSTART_FIRST];
    vs = (u16 *)&gCurrentViMode.mode.fldRegs[1].vStart;
    vs[VI_VSTART_LAST] = vs[VI_VSTART_FIRST];
#else
    vs = gCurrentViMode.half + VI_VSTART0_HI;
    vs[1] = vs[0];
    vs += VI_FLDREGS_HALVES;
    vs[1] = vs[0];
#endif
    osViSetMode(&gCurrentViMode.mode);
}

void selectAndApplyViMode(void) {
    OSViMode *mode = gViModes;
    OSViMode *vm = &gCurrentViMode.mode; /* needed to match: taken before the branches, so cse
                                                 does not rebuild it from a vStart field address */

    if ((gVideoFlags[5] == 0) || (gVideoFlags[4] != 0)) {
        if (gVideoFlags[2] == 0) {
            mode += 1;
        }
    } else if (gVideoFlags[2] != 0) {
        mode += 2;
    } else {
        mode += 3;
    }
    gCurrentViMode.mode = *mode;
    gCurrentViMode.half[VI_VSTART0_LO] = gCurrentViMode.half[VI_VSTART0_HI];
    gCurrentViMode.half[VI_VSTART1_LO] = gCurrentViMode.half[VI_VSTART1_HI];
    osViSetMode(vm);
    waitOnVideoQueue();
}

s32 computeFramebufferByteSize(void) {
    s32 ret;
    if (gFramebufferBpp < 0x18) {
        ret = gScreenWidth * gScreenHeight * 2;
    } else {
        ret = gScreenWidth * gScreenHeight * 4;
    }
    return ret;
}

void getLastFrameTimes(s32 *frameId, s32 *shownTime, s32 *dpTime) {
    if (gFbArbiter.lastShownTime == -1) {
        *frameId = 0;
        *shownTime = 0;
        *dpTime = 0;
    } else {
        *shownTime = gFbArbiter.lastShownTime;
        *dpTime = gFbArbiter.lastDpTime;
        *frameId = gFbArbiter.lastFrameId;
    }
}

void bufferArbiterProducerMark(void) {
    s32 i;
    s32 j;
    u32 t;

    osRecvMesg(&gFbArbiterLockMesgQueue, NULL, 1);
    for (i = 0; i < gFbArbiter.count; i++) {
        if (gFbArbiter.state[i] == 2) {
            /* needed to match: gGfxTaskDpTime read twice, so the store-flag form is made after cse */
            t = (gGfxTaskDpTime == (u32)-1) ? 0 : gGfxTaskDpTime;
            gFbArbiter.dpTime[i] = t;
            for (j = 0; j < gFbArbiter.count; j++) {
                if (gFbArbiter.state[j] == 4) {
                    gFbArbiter.state[i] = 3;
                    gFbArbiter.age[i] = 0;
                    goto end;
                }
            }
            for (j = 0; j < gFbArbiter.count; j++) {
                if (gFbArbiter.state[j] == 5) {
                    if (gFbArbiter.shownRetraces < gFbArbiter.minRetraces - 1) {
                        gFbArbiter.state[i] = 3;
                        gFbArbiter.age[i] = 0;
                        goto end;
                    }
                    break;
                }
            }
            osViSwapBuffer((void *)gFbArbiter.fb[i]);
            gFbArbiter.state[i] = 4;
            break;
        }
    }
end:
    osSendMesg(&gFbArbiterLockMesgQueue, NULL, 0);
}

inline void waitOnVideoQueue(void) {
    gRetraceWaitActive = 1;
    osRecvMesg(&gRetraceWaitMesgQueue, NULL, 1);
    gRetraceWaitActive = 0;
    osYieldThread();
}

void bufferArbiterMarkSlotReady(void) {
    s32 i;

    for (i = 0; i < gFbArbiter.count; i++) {
        if (gFbArbiter.state[i] == 1) {
            gFbArbiter.state[i] = 2;
            return;
        }
    }
}

s32 bufferArbiterAllocSlot(u8 mode) {
    s32 i;
    u8 first = 1;
    s32 ret;

    while (1) {
        for (i = 0; i < gFbArbiter.count; i++) {
            if (gFbArbiter.state[i] == 0) {
                gFbArbiter.state[i] = 1;
                gFbArbiter.frameId[i] = gFrameRenderState.frameCounter;
                discardFramebufferHeap();
                ret = gFbArbiter.fb[i];
                goto out;
            }
        }
        if (mode == 1) {
            ret = 0;
            goto out;
        }
        switch (mode) {
            case 0:
                waitOnVideoQueue();
                break;
            case 2:
                if (!first) {
                    gRetraceWaitActive = 0;
                    osYieldThread();
                }
                gRetraceWaitActive = 1;
                osRecvMesg(&gRetraceWaitMesgQueue, NULL, 1);
                break;
        }
        first = 0;
    }
out:
    return ret;
}

s32 acquireFreeBufferSlot(void) {
    s32 i;

    while (1) {
        for (i = 0; i < gFbArbiter.count; i++) {
            if (gFbArbiter.state[i] == 0) {
                return gFbArbiter.fb[i];
            }
        }
        waitOnVideoQueue();
    }
}

/* needed to match: the data_ptr store must come first so cse derives &gspTask as (&data_ptr - 0x30). */
void postSwapRdpReset(void) {
    volatile u8 *flag = &gPostSwapFlags.rdpResetPending;
    s32 slot;
    u8 *msg;

    if (*flag != 0) {
        slot = bufferArbiterAllocSlot(1);
        if (slot != 0) {
            *flag = 0;
            patchFrameBufferCommands(slot, gViCurrentField ^ 1);
            computeFrameDeltaTime();
            osWritebackDCacheAll();
            gspTask.t.data_ptr = gFrameDLStart - 1;
            gspTask.t.data_size = 0;
            gspTask.t.ucode_boot = (u64 *)rspbootTextStart;
            gspTask.t.ucode_boot_size = rspbootTextEnd - rspbootTextStart;
            gspTask.t.ucode = (u64 *)gGfxUcodeText;
            gspTask.t.ucode_data = (u64 *)gGfxUcodeData;
            osDpSetStatus(0x1C0);
            msg = &gRdpResetTaskMsg.type;
            gFrameRenderState.sched.sched.gfxSent = 1;
            gFrameRenderState.sched.sched.dpNotify = 1;
            *msg = 1;
            gRdpResetTaskMsg.task = &gspTask;
            osSendMesg(&gSpSchedMesgQueue, (OSMesg)msg, 0);
        }
    }
}

void setPostSwapPendingFlags(void) {
    gPostSwapFlags.rdpResetPending = 1;
    gPostSwapFlags.ackPending = 1;
}

void waitForPostSwapAck(void) {
    if (gPostSwapFlags.ackPending != 0) {
        if (gPostSwapFlags.rdpResetPending != 0) {
            do {
                waitOnVideoQueue();
            } while (*(volatile u8 *)&gPostSwapFlags.rdpResetPending != 0);
        }
        gPostSwapFlags.ackPending = 0;
    }
}

void clearPostSwapPendingFlags(void) {
    gPostSwapFlags.rdpResetPending = 0;
    gPostSwapFlags.ackPending = 0;
}

void setGfxUcode(s32 ucodeText, s32 ucodeData) {
    gGfxUcodeText = ucodeText;
    gGfxUcodeData = ucodeData;
}

void dpInterruptHandlerThread(void) {
    osCreateMesgQueue(&gDpEventMesgQueue, &gDpEventMesgBuf, 1);
    osSetEventMesg(OS_EVENT_DP, &gDpEventMesgQueue, NULL);
    osCreateMesgQueue(&gDpDoneMesgQueue, &gDpDoneMesgBuf, 1);
    while (1) {
        osRecvMesg(&gDpEventMesgQueue, NULL, 1);
        gGfxTaskDpTime = (u32)osGetTime() - gGfxTaskDpStartTime;
        gDpDoneTime = getTimeSinceLastFrame();
        if (gFrameRenderState.sched.sched.dpNotify != 0) {
            osSendMesg(&gDpDoneMesgQueue, NULL, 0);
        }
        gFrameRenderState.sched.sched.dpDone = 0;
    }
}


INCLUDE_ASM("asm/nonmatchings/main/video_scheduler", fake_func_8001C3FC);

/* Garbage word in the rodata alignment padding after the last literal. */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n.word 0x22257322\n.section .text\n");
#endif
