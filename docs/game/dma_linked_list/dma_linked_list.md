# DMA Linked List

`gServiceWorkerList` is the head of a linked list of service workers (`src/main/service_workers.c`): game threads
that each own a message queue. They are separate from the [DMA slots](../dma_slots/dma_slots.md). The asset loader
is one of them (`gAssetWorkerId`, thread `mainEventQueueWorker`); others are the PI DMA worker, the terrain texture
loader, the save worker, the boot worker (`mainBootstrapWorker`) and the main game loop.

```cpp
struct ServiceWorker {
    /* 0x000 */ OSId threadId;        // also the worker id the API takes
    /* 0x004 */ u8   threadPrio;
    /* 0x005 */ u8   state;           // 1 registered, 2 running, 4 stopped, 0 unregistered
    /* 0x006 */ u16  mesgCount;
    /* 0x008 */ u32 *stackTop;
    /* 0x00C */ u32 *stackBottom;     // the two 0xCDCDCDCD guard words
    /* 0x010 */ u32  stackSize;
    /* 0x014 */ void (*entry)(void*); // called with the record; its first word is the worker id
    /* 0x018 */ struct ServiceWorker *next;
    /* 0x01C */ OSMesg *mesgBuf;      // the queue buffer, right after the record
    /* 0x020 */ OSThread thread;
    /* 0x1D0 */ OSMesgQueue mq;
    /* 0x1E8 */ OSMesg recvBuf[2];
}; // size = 0x1F0
// The message buffer (mesgCount entries) follows, then the stack

struct ServiceWorker *gServiceWorkerList;
u32 gServiceWorkerNextId;  // gives each worker a unique thread id
u16 gServiceMessageSerial; // stamped into each sent ServiceMessage (serial); sendServiceMessageAwaitReply waits for a reply with the same serial
```

`registerServiceWorker` allocates the record, message buffer and stack in one heap block and creates the thread;
`startServiceWorker` starts it. The two words at the bottom of the stack are filled with `0xCDCDCDCD`, which
`checkServiceWorkerStackGuard` tests for an overflow. Messages go out through `sendServiceMessage`,
`sendServiceMessageAwaitReply` and `postMessageToServiceWorker`, and are read with `recvServiceMessage` and
`tryRecvServiceMessage`.

The messages themselves are `gServiceWorkerMesgBuf` (8 `ServiceMessage` entries, taken round-robin through `gServiceWorkerMesgBufNext`): `findAssetAcrossSegments` sends an open request (type 0, answered with an index into `gAssetHandles`), `setupAssetDma` (`func_80004E70`) a read (type 2) and `teardownAssetDma` (`func_80004C70`) a close (type 1). The asset worker `mainEventQueueWorker` queues them in `gAssetRequestRing` and replies through each message's `next` field.
