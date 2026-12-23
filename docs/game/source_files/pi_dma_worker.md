# pi_dma_worker

## Port from build-check

Source: fork MikeSemicolonD/rogue_squadron64, branch build-check (b470215). File ends in OBJECT MATCH.

- Matched: piDmaWorker (75), submitDmaRequestBatch (109).
- Local types: `struct PiDmaRingEntry` (0x14, ring `gPiDmaRing[256]`), `struct PiDmaBatchRequest` (0xC). Added `#include "main/service_workers.h"`.
- `gPiDmaWorkerBusy` stays `volatile` everywhere. Their non-volatile symbol alias for it was not needed.
- `submitDmaRequestBatch` needs a `static inline` copy of `dispatchPendingPiDmaToWorker` (`dispatchPendingPiDmaInline`):
  the out-of-line function comes later in the file, so gcc cannot inline it. Its `msg[0x18]` buffer is passed
  uninitialised to `sendServiceMessage`, as in the already-matched out-of-line function.

## Data and bss

Defined `gPiDmaWorkerIoMesg`, `gPiDmaWorkerMesgBuf[2]`, `gPiDmaWorkerMesgQueue`, `gPiDmaRing[256]`, `gPiDmaRingReadIndex`, `gPiDmaRingWriteIndex`, `gPiDmaWorkerBusy`, `gPiDmaWorkerId`. Filler: `D_main_bss_801112A8` (8 bytes after the message queue, before the 8-aligned ring in the target at +0x40).

## Aliases
- `D_main_bss_8011141C` = `gPiDmaRing[0x13]` interior (the 0x1294 bytes are the rest of the 256-entry ring); not defined.

`check_func.py`: OBJECT MATCH.
