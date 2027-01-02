// Service workers: game threads that each own a message queue (struct ServiceWorker, linked in gServiceWorkerList).
// registerServiceWorker allocates the record, queue buffer and stack in one heap block and creates the thread;
// workers are then addressed by id: startServiceWorker, recvServiceMessage, sendServiceMessage(AwaitReply),
// postMessageToServiceWorker, stopServiceWorker / restartServiceWorker and unregisterServiceWorker.
#include "common.h"

#include "main/overlay_loading.h"
#include "main/service_workers.h"
#include "main/main_heap.h"

extern OSMesgQueue gHeapLockQueue;

struct ServiceWorker *gServiceWorkerList;
u32 gServiceWorkerNextId;
u16 gServiceMessageSerial;

s32 initServiceRegistry(void) {
    gServiceWorkerList = NULL;
    gServiceWorkerNextId = 0;
    gServiceMessageSerial = 0;
    return 1;
}

s32 returnTrueServiceStub(void) {
    return 1;
}

OSId registerServiceWorker(u16 mesgCount, s32 stackSize, u8 priority, void (*entry)(OSId *)) {
    s32 size;
    struct ServiceWorker *w;
    struct ServiceWorker *p;
    u32 *guard;

    /* size is built in two steps through t: needed for the target's instruction order */
    {
        s32 t = ((u32)(stackSize + 0x20) >> 3) * 8;
        size = mesgCount * (s32)sizeof(OSMesg);
        t += (s32)sizeof(struct ServiceWorker);
        size += t;
    }
    w = rs_malloc(size, 0x81);
    w->state = 1;
    w->stackSize = ((u32)(stackSize + 7) >> 3) * 8;
    w->stackTop = (u32 *)(((uintptr_t)((u8 *)w + size - 8) >> 3) * 8);
    w->mesgBuf = (OSMesg *)((u8 *)w + sizeof(struct ServiceWorker));
    w->next = NULL;
    w->entry = (void (*)(void *))entry;
    w->mesgCount = mesgCount;
    w->threadId = ++gServiceWorkerNextId;
    w->stackBottom = guard = (u32 *)((u8 *)w->stackTop - w->stackSize);
    w->threadPrio = priority;
    *guard = 0xCDCDCDCD;
    w->stackBottom[1] = 0xCDCDCDCD;
    if (w->mesgCount != 0) {
        osCreateMesgQueue(&w->mq, w->mesgBuf, w->mesgCount);
    }
    osCreateThread(&w->thread, w->threadId, w->entry, w, w->stackTop, w->threadPrio);
    if (gServiceWorkerList == NULL) {
        gServiceWorkerList = w;
    } else {
        p = gServiceWorkerList;
        while (p->next != NULL) {
            p = p->next;
        }
        p->next = w;
    }
    return w->threadId;
}

s32 startServiceWorker(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    w->state = 2;
    osStartThread(&w->thread);
    return 1;
}

s32 checkServiceWorkerStackGuard(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    if ((w->stackBottom[0] != 0xCDCDCDCD) || (w->stackBottom[1] != 0xCDCDCDCD)) {
        return 0;
    } else {
        return 1;
    }
}

s32 peekServiceMessage(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    if (osRecvMesg(&w->mq, w->recvBuf, 0) == 0) {
        osJamMesg(&w->mq, w->recvBuf, 0);
        return 1;
    } else {
        return 0;
    }
}

OSMesg tryRecvServiceMessage(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    if (osRecvMesg(&w->mq, w->recvBuf, 0) != -1) {
        return w->recvBuf[0];
    } else {
        return NULL;
    }
}

OSMesg recvServiceMessage(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    osRecvMesg(&w->mq, w->recvBuf, 1);
    return w->recvBuf[0];
}

s32 sendServiceMessage(OSId from, OSId to, struct ServiceMessage *msg, s32 block) {
    struct ServiceWorker *src;
    struct ServiceWorker *dst;

    dst = gServiceWorkerList;
    while (dst != NULL) {
        if (dst->threadId == to) break;
        dst = dst->next;
    }
    src = gServiceWorkerList;
    while (src != NULL) {
        if (src->threadId == from) break;
        src = src->next;
    }
    msg->sendFlags = 0;
    msg->replyQueue = &src->mq;
    msg->serial = gServiceMessageSerial++;
    while (1) {
        if (osSendMesg(&dst->mq, msg, 0) != -1) break;
        if (!(block & 1)) return 0;
    }
    return 1;
}

struct ServiceStopMessage {
    u32 unk0;
    u8  flags;
    OSMesgQueue *replyQueue;
};

// This function appears to be unused, so for matching purposes the argument type
// is mostly immaterial
// Howerver, I would assume its type is whatever `gServiceWorkerMesgBuf` is
s32 signalServiceWorkerStop(struct ServiceStopMessage *msg) {
    msg->flags |= 0x40;
    osJamMesg(msg->replyQueue, msg, 1);
    return 1;
}

s32 postMessageToServiceWorker(OSId id, OSMesg mesg) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    osSendMesg(&w->mq, mesg, 1);
    return 1;
}

s32 unregisterServiceWorker(OSId id) {
    struct ServiceWorker *w;
    struct ServiceWorker *prev;

    w = gServiceWorkerList;
    prev = w;
    while (w != NULL) {
        if (w->threadId == id) break;
        prev = w;
        w = w->next;
    }
    w->state = 0;
    osRecvMesg(&gHeapLockQueue, NULL, 1);
    osDestroyThread(&w->thread);
    osSendMesg(&gHeapLockQueue, NULL, 0);
    if (w == gServiceWorkerList) {
        gServiceWorkerList = w->next;
    } else {
        prev->next = w->next;
    }
    rs_free(w);
    return 1;
}

s32 sendServiceMessageAwaitReply(OSId from, OSId to, struct ServiceMessage *msg, s32 block) {
    struct ServiceWorker *dst;
    struct ServiceWorker *src;

    dst = gServiceWorkerList;
    while (dst != NULL) {
        if (dst->threadId == to) break;
        dst = dst->next;
    }
    src = gServiceWorkerList;
    while (src != NULL) {
        if (src->threadId == from) break;
        src = src->next;
    }
    msg->sendFlags = 0x80;
    msg->replyQueue = &src->mq;
    msg->serial = gServiceMessageSerial++;
loop_send:
    if (osSendMesg(&dst->mq, msg, 0) == -1) {
        if (block & 1) {
            goto loop_send;
        }
        return 0;
    }
    while (1) {
        osRecvMesg(&src->mq, src->recvBuf, 1);
        if (((struct ServiceMessage *)src->recvBuf[0])->serial == msg->serial) break;
        osSendMesg(&src->mq, src->recvBuf, 1);
    }
    return 1;
}

s32 setServiceWorkerPriority(OSId id, u8 priority) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    w->threadPrio = priority;
    osSetThreadPri(&w->thread, priority);
    return 1;
}

s32 yieldThreadRet1(OSId unused UNUSED) {
    osYieldThread();
    return 1;
}

s32 stopServiceWorker(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    w->state = 4;
    osStopThread(&w->thread);
    return 1;
}

s32 restartServiceWorker(OSId id) {
    struct ServiceWorker *w;

    w = gServiceWorkerList;
    while (w != NULL) {
        if (w->threadId == id) break;
        w = w->next;
    }
    w->state = 2;
    osStartThread(&w->thread);
    return 1;
}

u32 getServiceMessagePayload(struct ServiceMessage *msg) {
    return msg->result;
}

INCLUDE_ASM("asm/nonmatchings/main/service_workers", fake_func_80007378);
