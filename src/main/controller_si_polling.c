// Serial-interface thread: siServiceThread polls the four controller ports (osContStartQuery / osContStartReadData)
// whenever the SI callback wakes it, and steps the Rumble Pak motors of every port (updateRumbleMotors).
// Main structs: gRumblePakSlots (struct RumblePakSlot per port) and the RumblePattern tables they play.
// Entry points: initSiQueue, copyPolledControllerPads (copies the pads into the bound buffer), startRumbleEffect /
// stopRumbleEffect, waitForSerialIdle / releaseSerialLock (taken by the save code around EEPROM and Pak access).
#include "common.h"

#include "PR/os.h"

#include "main/vi_mode_timing.h"
#include "main/controller_si_polling.h"
#include "main/080E0.h"
#include "main/display_list_builder.h"

OSContPad    gControllerPads[4];
OSMesg       gSIEventMesgBuf;
OSMesgQueue  gSiThreadWakeQueue;
OSMesg       gSiThreadWakeMesgBuf;
/* Not referenced: the 4 bytes at 0x8010FF6C between gSiThreadWakeMesgBuf and the thread, declared so the objects
   after it keep their original addresses. */
u32          bss_padding;
OSThread     gSiThread;
u8           gSiThreadStack[0x400];
struct RumblePakSlot gRumblePakSlots[4];
/* Serial-bus state flags, volatile because the SI thread (siServiceThread) and its callers run concurrently:
   gSiPollInProgress (set and cleared by siServiceThread, busy-waited on by waitForSerialIdle),
   gSerialLockHeld, serial bus held by another user (set by waitForSerialIdle, cleared by releaseSerialLock, read by
   wakeSerialThreadOnSi), gRumbleSuspended, rumble off while nonzero (disableRumbleAndStopMotors/setRumbleSuspended/
   initSiQueue write it, startRumbleEffect/stopRumbleEffect do nothing while it is set; no cross-thread access to it
   is proven, it is declared like its neighbours). */
volatile u8  gRumbleSuspended;
volatile u8  gSiPollInProgress;
volatile u8  gSerialLockHeld;
u8           D_main_bss_80110743;
u32          gNextRumbleEffectId;
OSContPad   *gBoundControllerPads;
OSMesgQueue  gSiMutexQueue;
OSMesg       gSiMutexMesgBuf;
OSMesgQueue  gSIEventMesgQueue;
OSContStatus gControllerStatuses[4];
u8           gControllerBits[8];

/* A rumble effect: the motor alternates on and off phases whose lengths (on[], off[], n samples) are
   interpolated over the effect's total length len. */
typedef struct {
    u16 len;
    u16 n;
    u16 *on;
    u16 *off;
} RumblePattern;

void updateRumbleMotors(void) {
    struct RumblePakSlot *slot;
    OSContStatus *status;
    s32 port;
    RumblePattern *pattern;
    f32 t;
    f32 len;
    f32 inv;
    s32 index;
    s32 lastIndex;
    u8 slotFlags;

    port = 0;
    slot = gRumblePakSlots;
    status = gControllerStatuses;
loop:
        if (slot->active != 0) {
            t = slot->elapsed;
            len = ((RumblePattern *)slot->pattern)->len;
            if (t < len && !(slot->flags & 2)) {
                t = t / len;
                t = t * ((RumblePattern *)slot->pattern)->n;
                index = floatToInt(t);
                pattern = (RumblePattern *)slot->pattern;
                lastIndex = pattern->n - 1;
                t = t - index;
                if (index >= lastIndex) {
                    slot->onTime = pattern->on[lastIndex];
                    slot->offTime = ((RumblePattern *)slot->pattern)->off[lastIndex];
                } else {
                    inv = 1.0f; inv = inv - t;
                    slot->onTime = pattern->on[index] * inv + pattern->on[index + 1] * t;
                    slot->offTime = ((RumblePattern *)slot->pattern)->off[index] * inv + ((RumblePattern *)slot->pattern)->off[index + 1] * t;
                }
                slot->elapsed += getViModePeriod();
            } else {
                slot->active = 0;
                slot->effectId = -1;
                if (status->errno != 8 && status->errno != 4 && slot->motorPresent != 0) {
                    if (osMotorInit(&gSIEventMesgQueue, &slot->pfs, port) == 0) {
                        osMotorStop(&slot->pfs);
                        slot->motorOn = 0;
                    } else {
                        slot->motorPresent = 0;
                        slot->motorOn = 0;
                    }
                }
            }
        }
        if (status->errno != 8 && status->errno != 4) {
            if (slot->motorPresent == 0) {
                if (slot->motorProbed == 0) {
                if ((slot->motorPresent = (osMotorInit(&gSIEventMesgQueue, &slot->pfs, port) == 0))) {
                    slot->motorOn = 0;
                    slot->phaseTimer = 0.0f;
                }
                slot->motorProbed = 1;
            }
            }
            if (slot->active != 0 && slot->motorPresent != 0) {
                if (slot->phaseTimer <= 0.0f) {
                    slotFlags = slot->flags;
                    if ((slotFlags & 1) && (slot->flags = slotFlags & 0xFE, slot->motorOn != 0)) {
                        goto on;
                    }
                    if (slot->motorOn == 0) {
                        if (osMotorStart(&slot->pfs) == 0) {
                        on:
                            slot->motorOn = 1;
                            slot->phaseTimer = slot->onTime;
                        } else {
                            goto fail;
                        }
                    } else if (osMotorStop(&slot->pfs) == 0) {
                        slot->motorOn = 0;
                        slot->phaseTimer = slot->offTime;
                    } else {
                    fail:
                        slot->flags |= 2;
                    }
                }
                slot->phaseTimer -= getViModePeriod();
            }
        } else {
            slot->motorProbed = 0;
        }
        slot++;
        port++;
        status++;
    if (port < 4) {
        goto loop;
    }
}

u32 startRumbleEffect(u8 port, UNIDENTIFIED_TYPE *pattern) {
    if (gRumbleSuspended == 0) {
        osRecvMesg(&gSiMutexQueue, NULL, 1);
        gRumblePakSlots[port].active = 1;
        gRumblePakSlots[port].flags = 1;
        gRumblePakSlots[port].pattern = pattern;
        gRumblePakSlots[port].phaseTimer = 0.0f;
        gRumblePakSlots[port].elapsed = 0.0f;
        gRumblePakSlots[port].effectId = gNextRumbleEffectId++;
        if (gNextRumbleEffectId == -1U) {
            gNextRumbleEffectId = 0;
        }
        osSendMesg(&gSiMutexQueue, NULL, 0);
        return gRumblePakSlots[port].effectId;
    }
    return -1U;
}

s32 stopRumbleEffect(s32 effectId) {
    s32 port;

    if (gRumbleSuspended == 0) {
        osRecvMesg(&gSiMutexQueue, NULL, 1);
        for (port = 0; port < 4; port++) {
            if ((gRumblePakSlots[port].active != 0) && ((u32)effectId == gRumblePakSlots[port].effectId)) {
                gRumblePakSlots[port].flags |= 2;
                osSendMesg(&gSiMutexQueue, NULL, 0);
                return 1;
            }
        }
        osSendMesg(&gSiMutexQueue, NULL, 0);
    }
    return 0;
}

void disableRumbleAndStopMotors(void) {
    s32 port;

    gRumbleSuspended = 1;
    for (port = 0; port < 4; port++) {

        gRumblePakSlots[port].active = 0;
        gRumblePakSlots[port].effectId = -1U;
        if ((gControllerStatuses[port].errno == CONT_NO_RESPONSE_ERROR) ||
            (gControllerStatuses[port].errno == CONT_OVERRUN_ERROR) ||
            (gRumblePakSlots[port].motorPresent == 0)) continue;

        osMotorInit(&gSIEventMesgQueue, &gRumblePakSlots[port].pfs, port);
        osMotorStop(&gRumblePakSlots[port].pfs);
    }
}

/* motorOn is cleared once after the if/else. The store after the join label recomputes the element address (cse
   stops at the label), which keeps the loop large enough that loop.c leaves the constant 4 and &gSIEventMesgQueue
   inside it; reorg then copies the store into the delay slot of the then-arm's jump, giving the two stores of the
   target. */
void stopAllRumbleEffects(void) {
    s32 port;

    osRecvMesg(&gSiMutexQueue, NULL, 1);
    for (port = 0; port < 4; port++) {
        gRumblePakSlots[port].active = 0;
        gRumblePakSlots[port].effectId = -1U;
        if ((gControllerStatuses[port].errno == CONT_NO_RESPONSE_ERROR) ||
            (gControllerStatuses[port].errno == CONT_OVERRUN_ERROR) ||
            (gRumblePakSlots[port].motorPresent == 0)) continue;

        if (osMotorInit(&gSIEventMesgQueue, &gRumblePakSlots[port].pfs, port) == 0) {
            osMotorStop(&gRumblePakSlots[port].pfs);
        } else {
            gRumblePakSlots[port].motorPresent = 0;
        }
        gRumblePakSlots[port].motorOn = 0;
    }
    osSendMesg(&gSiMutexQueue, NULL, 0);
}

void siServiceThread(void *arg UNUSED) {
    osCreateMesgQueue(&gSIEventMesgQueue, &gSIEventMesgBuf, 1);
    osSetEventMesg(5U, &gSIEventMesgQueue, NULL);
    osContInit(&gSIEventMesgQueue, gControllerBits, gControllerStatuses);
    osCreateMesgQueue(&gSiThreadWakeQueue, &gSiThreadWakeMesgBuf, 1);

    while (1) {
        osRecvMesg(&gSiThreadWakeQueue, NULL, 1);
        osYieldThread();
        osRecvMesg(&gSiMutexQueue, NULL, 1);
        gSiPollInProgress = 1;
        osContStartQuery(&gSIEventMesgQueue);
        osRecvMesg(&gSIEventMesgQueue, NULL, 1);
        osYieldThread();
        osContGetQuery(gControllerStatuses);
        osContStartReadData(&gSIEventMesgQueue);
        osRecvMesg(&gSIEventMesgQueue, NULL, 1);
        osYieldThread();
        osContGetReadData(gControllerPads);
        updateRumbleMotors();
        gSiPollInProgress = 0;
        osSendMesg(&gSiMutexQueue, NULL, 0);
    }
}

void startSiPollingThread(void) {
    s32 port;

    for (port = 0; port < 4; port++) {
        gControllerPads[port].errno = 8;
        gRumblePakSlots[port].motorProbed = 0;
        gRumblePakSlots[port].motorPresent = 0;
        gRumblePakSlots[port].active = 0;
    }
    gSiPollInProgress = 0;
    osCreateThread(&gSiThread, 0, siServiceThread, NULL, (u8 *)gSiThreadStack + sizeof(gSiThreadStack), 0x76);
    osStartThread(&gSiThread);
    registerSiCallback(wakeSerialThreadOnSi);
}

/* Copies the last polled pads into gBoundControllerPads: errno 1 for a connected standard controller, 0 otherwise. */
s32 copyPolledControllerPads(void) {
    s32 port;
    OSContPad *out;
    OSContPad *dst;

    if (gBoundControllerPads != NULL) {
        osRecvMesg(&gSiMutexQueue, NULL, 1);
        rs64_cont_fresh(&gControllerPads[0]);
        for (port = 0; port < 4; port++) {
            if ((gControllerStatuses[port].errno != CONT_NO_RESPONSE_ERROR) &&
                (gControllerStatuses[port].errno != CONT_OVERRUN_ERROR) &&
                (gControllerStatuses[port].type & 1) &&
                (gControllerPads[port].errno != CONT_NO_RESPONSE_ERROR) &&
                (gControllerPads[port].errno != CONT_OVERRUN_ERROR)) {
                    dst = &gBoundControllerPads[port];
                    dst->button  = gControllerPads[port].button;
                    dst->stick_x = gControllerPads[port].stick_x;
                    out = &gBoundControllerPads[port];
                    out->stick_y = gControllerPads[port].stick_y;
                    out = &gBoundControllerPads[port];
                    out->errno   = 1;
                } else {
                    out = &gBoundControllerPads[port];
                    out->errno = 0;
                }

        }
        rs64_cont_consumed();
        osSendMesg(&gSiMutexQueue, NULL, 0);
    }
    return 1;
}

s32 bindControllerPadBuffer(u8 enable, OSContPad *pads) {
    s32 port;
    OSContPad *pad;

    if (enable == 1) {
        gBoundControllerPads = pads;
        for (port = 0; port < 4; port++) {
            pad = &gBoundControllerPads[port];
            pad->errno = 0;
        }
        return 1;
    } else {
        return 0;
    }
}

u8 isRumbleSlotActive(u8 port) {
    if (port >= 4) {
        return 0;
    } else {
        return gRumblePakSlots[port].active;
    }
}

/* Forgets the port's Rumble Pak so that updateRumbleMotors probes it again. */
s32 clearControllerPakPresence(u8 port) {
    if (port >= 4U) {
        return 0;
    }
    if (gRumblePakSlots[port].motorProbed != 0) {
        gRumblePakSlots[port].motorProbed = 0;
        gRumblePakSlots[port].motorPresent = 0;
    }
    return 1;
}

s32 setRumbleSuspended(u8 suspend) {
    s32 port;

    if ((gRumbleSuspended == 0) && (suspend)) {
        for (port = 0; port < 4; port++) {
            if (gRumblePakSlots[port].active != 0) stopRumbleEffect(gRumblePakSlots[port].effectId);
        }
    }
    gRumbleSuspended = suspend;
    return 1;
}

void wakeSerialThreadOnSi(void) {
    if (gSerialLockHeld == 0) {
        osSendMesg(&gSiThreadWakeQueue, NULL, 0);
    }
}

void waitForSerialIdle(void) {
    while (gSiPollInProgress != 0) {
        osYieldThread();
    }
    gSerialLockHeld = 1;
    osStopThread(&gSiThread);
}

void releaseSerialLock(void) {
    gSerialLockHeld = 0;
    osStartThread(&gSiThread);
}

void initSiQueue(void) {
    gSerialLockHeld = 0;
    gBoundControllerPads = NULL;
    gNextRumbleEffectId = 0;
    gRumbleSuspended = 0;
    osCreateMesgQueue(&gSiMutexQueue, &gSiMutexMesgBuf, 1);
    osSendMesg(&gSiMutexQueue, NULL, 0);
    startSiPollingThread();
}

INCLUDE_ASM("asm/nonmatchings/main/controller_si_polling", fake_func_8000337C);

/* Words that follow the 1.0f literal in this file's rodata. */
const u32 D_main_80000464[3] = { 0x80003318, 0, 0 };
