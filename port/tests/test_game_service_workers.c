#include "main/service_workers.c"

OSMesgQueue gHeapLockQueue;

#include "rs64_test.h"

static _Alignas(16) u8 block[0x2000];
static int worker_in_heap;
static int lock_taken;
static int destroyed;
static int freed;

void *rs_malloc(u32 size, u16 flags) {
    (void)flags;
    check(size <= sizeof(block), "the worker fits");
    return block;
}

void rs_free(void *p) {
    check(p == block && destroyed == 1, "the worker's memory is freed after its thread ended");
    check(!lock_taken, "the heap lock is free when the worker's memory is given back");
    freed++;
}

void osCreateMesgQueue(OSMesgQueue *q, OSMesg *buf, s32 count) {
    (void)q;
    (void)buf;
    (void)count;
}

void osCreateThread(OSThread *t, OSId id, void (*entry)(void *), void *arg, void *sp, OSPri pri) {
    (void)t;
    (void)id;
    (void)entry;
    (void)arg;
    (void)sp;
    (void)pri;
}

s32 osRecvMesg(OSMesgQueue *q, OSMesg *msg, s32 flag) {
    (void)msg;
    check(q == &gHeapLockQueue && flag == OS_MESG_BLOCK, "only the heap lock is waited for");
    check(!lock_taken, "the heap lock is taken once");
    worker_in_heap = 0;
    lock_taken = 1;
    return 0;
}

s32 osSendMesg(OSMesgQueue *q, OSMesg msg, s32 flag) {
    (void)msg;
    (void)flag;
    check(q == &gHeapLockQueue && lock_taken, "the heap lock is given back by its holder");
    lock_taken = 0;
    return 0;
}

void osDestroyThread(OSThread *t) {
    check(t == &((struct ServiceWorker *)block)->thread, "the worker's own thread ends");
    check(!worker_in_heap, "a worker is not ended while it holds the heap lock");
    destroyed++;
}

static void entry(OSId *id) {
    (void)id;
}

TEST(ending_a_worker_waits_until_it_is_out_of_the_heap) {
    OSId id;

    initServiceRegistry();
    id = registerServiceWorker(4, 0x800, 5, entry);
    worker_in_heap = 1;
    unregisterServiceWorker(id);
    check(destroyed == 1 && freed == 1, "the worker is gone");
    check(!lock_taken, "the heap lock is free afterwards");
    check(gServiceWorkerList == NULL, "no worker is listed");
}
