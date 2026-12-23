# DMA Slots

I don't actually think the word "slot" is the best word to be using, but my vocabulary is failing me so I'll be using it for now.

The game appears to have 8 possible DMA slots it can use, so that it can do 8 DMA's in "parallel".
I say in "parallel" but the N64 can only do one DMA at a time so these 8 slots aren't really acting in a parallel fashion.
Its more of a "round robin" thing.
Although even that is overstating it because I don't think the game ever actually leverages this ability, so it ends up feeling a little over-designed.

The game doesn't DMA a block (be it data, code, or whatever) in a single go.
Rather it DMA's it in smaller chunks (0x4000 bytes at the biggest) and in theory, after any given chunk is DMA'd a different DMA slot could jump in and do its own DMA'ing.
Again, this never happens in practice but the ability is there.

The code is in `src/main/asset_dma_manifest.c` (the `.c` files in this folder are early drafts, named by address).

`initDmaSlots` ([func_800045E8.c](func_800045E8.c)) is where all DMA related variables get initialized.

`submitDmaSlot` ([func_80003480.c](func_80003480.c)) takes the next slot and starts its first chunk.
`waitDmaSlotComplete` ([func_80003638.c](func_80003638.c)) blocks until the slot's whole transfer is done, starting each next chunk.
`pollDmaSlotStep` ([func_80003824.c](func_80003824.c)) does one chunk step without blocking (the asset worker's reads use it).
Before each chunk they wait while the PI DMA worker (`src/main/pi_dma_worker.c`) still has queued requests.

`setDmaSlotMaxTxStepSize` ([func_80005938.c](func_80005938.c)) can be used to set the value of `dmaSlotMaxTxStepSize`, although that never happens in practice.

```cpp
s32         dmaSlotMaxTxStepSize; // Maximum DMA amount, hard-coded to 0x4000 in initDmaSlots
OSMesg      gPiMgrMesgBuf[8]; // PI Manager message buffer
OSMesgQueue gPiMgrMesgQueue; // PI Manager queue
OSIoMesg    dmaSlotIoMesg[8]; // io message of each slot's osPiStartDma
OSMesg      dmaSlotMesgBuffer[8]; // message """buffer""" for each message queue (only 1 message long though)
OSMesgQueue dmaSlotMesgQueue[8]; // message queue for that slot
OSMesg      gDmaSlotLockMesg;
OSMesgQueue gDmaSlotLockQueue; // one-message lock around taking a slot in submitDmaSlot
s32         nextOpenDmaSlot; // is the index of the next open slot, I think?
s32         dmaSlotsAvailable; // seems like it tracks how many DMA "slots" are open, but nothing ever references it so what's the point?
u8         *dmaSlotDestAddr[8]; // destination addresses (treated as unsigned bytes for pointer arithmetic reasons)
s32         dmaSlotTotalTxSize[8]; // "total amount to be DMA'd", set but never referenced
u8         *dmaSlotSrcAddr[8]; // source addresses (treated as unsigned bytes for pointer arithmetic reasons)
s32         dmaSlotTxSoFar[8]; // "amount DMA'd so far"
s32         dmaSlotTxRemaning[8]; // "amount left to DMA"
s32         dmaSlotTxThisStep[8]; // "amount DMA'd this step"
u8          dmaSlotMutex; // Almost looks like a mutex around the actual OS DMA calls
struct AssetHandle gAssetHandles[16]; // open assets of the asset worker, not part of the slots
```
