# src/main/asset_dma_manifest.c report

Final state: `31 matched in C, 2 still asm (processAssetLoadStep + fake_func padding), 0 not matching`, `OBJECT MATCH`.
Compiler: default (gcc 2.8.1 -O2), no override.

## Matched (10)
get_manifest_entry_type (45), get_asset_size_simple (49), teardownAssetDma (59), get_asset_size_extra (69),
setupAssetDma (80), loadDataBlockManifest (104), find_manifest_entry (112), findAssetAcrossSegments (113),
initDmaSlots (131), mainEventQueueWorker (162).

Old `#if 0 ... #else INCLUDE_ASM #endif` drafts for find_manifest_entry, loadDataBlockManifest, teardownAssetDma,
get_asset_size_extra, setupAssetDma and get_manifest_entry_type were replaced by the matching C.

## Draft (1)
processAssetLoadStep (383) score 17. Only remaining diff: in the `flags & 0x2000` / `outDone < skip` path the target
computes `skip - outDone` into v0 and copies it to v1 (`subu v0,s1,a1; move v1,v0`) before the min against `size`;
mine computes straight into v1. Everything else is identical. The copy appeared in one variant where the temp shared a
variable with both inflate() results, but that variant broke regalloc in the second inflate block. Tried: if/else,
ternaries in both orders, an inline min helper (param reassign and local result), function-scope versus block-local temps.

## Key findings / reusable tricks
- `find_manifest_entry` takes a third, unused `u32` arg (header prototype `(s32, u8*, u32)` is right). The `"/"` string
  is `D_main_80000470` in the separate 01070 rodata segment: used `extern char D_main_80000470[];`. The second buffer is
  `u8 sp110[0x18]`, not 0x20 (the stack frame shows it). The path cursor `var_s5 = sp10` has to exist before the first strchr.
- get_manifest_entry_type / get_asset_size_simple / get_asset_size_extra / findAssetAcrossSegments all inline the same
  helper `static inline findEntryInSegments(s32 *seg, u8 *name, u32 flag)` (scan the 4 segments if `*seg == -1`, writing
  the found index back through the pointer: that is the `addiu s3,sp,0x28` + `sw a0,0x28(sp)` signature).
  `if (!(flags & 4)) return decompressed; else return compressed;` gives the branch sense the target uses.
- The service-message reply struct on the stack is 0x18 bytes, not a full `ServiceMessage` (0x28): local
  `struct svc_reply { u16 flag; u8 pad[0x16]; }`. That fixed the "stack diffs" in the old teardown/setup drafts.
- setupAssetDma stores a u32 at msg+0x20 (the header declares `u16 size`): used a view struct `svc_request` and
  `#define SVC_REQ(i) (((struct svc_request *)gServiceWorkerMesgBuf)[i])`. Plain indexed stores match; a cached
  `msg` pointer does not.
- loadDataBlockManifest: `temp_s3->data = &D44[off]` must come right after `one = 1` (before the byte stores), and the
  second DMA source is `gDataBlocksRomStart + temp_s5 + temp_s2_2` (fresh reload, not `temp_s3->data`).
- mainEventQueueWorker: `ret` must be `s32` compared as `(u8)ret == 1` (this gives the `sllv` by the constant-1 register).
  processAssetLoadStep has to be prototyped as returning `s32`. The ring index uses `((s32)gAssetRequestReadIndex + 1) % 8`
  (gAssetRequestReadIndex is `u32`).
- initDmaSlots: the target loads 0x40 with `lui v0,0 / addiu s0,v0,0x40` and no relocation, which means an absolute
  (linker-style) symbol. Reproduced with a file-scope `asm(".set dataBlockHeaderSize, 0x40");` plus
  `extern u8 dataBlockHeaderSize;`. The value lands in the loop counter variable `i` (`i = (s32)&dataBlockHeaderSize;`);
  using a separate local put the hi part in s0, not v0.
- processAssetLoadStep draft: local view structs `asset_req` (the msg fields from 0x18) and `asset_load` (the
  D_80110D60 entry as a z_stream loader), plus local prototypes for inflateInit_/inflate/inflateEnd/memcpy and
  `extern char zlib_version[]`. Useful details: `% 2` (not `& 1`) for `odd` keeps the `lw` instead of `lbu`; each raw-path
  branch calls submitDmaSlot itself (cross-jumped tails); flag updates share one `set_flags:` tail via goto; `tbl =
  gManifestTable` local gives s3.

## Local declarations added (file-local, not in headers)
`findEntryInSegments` (static inline), `struct svc_reply`, `struct svc_request` + `SVC_REQ`, `struct asset_req`,
`struct asset_load` + `LOAD_REQ`, `extern char D_main_80000470[]`, `extern u8 *gBootConfigPtr`,
`extern u8 D_B0144340[], D_B0144380[]`, `initRsMallocHeap(void *, s32)`, `mainEventQueueWorker(OSId *)` prototype,
`dataBlockHeaderSize` (.set absolute), zlib prototypes, `memcpy`, `s32 processAssetLoadStep(u8 *)`.

## Header notes
- `ServiceMessage.size` (0x20) is used as a u32 by setupAssetDma but as a u16 by findAssetAcrossSegments; kept the header
  as is and used a view struct.
- `AssetRequest` really is an asset-load state (z_stream at 0x10, buffers/counters at 0x48..0x70); see `asset_load`.
- `include/main/asset_dma_manifest.h` lacks prototypes for initDmaSlots, mainEventQueueWorker, processAssetLoadStep.

## For the orchestrator
- The `.set dataBlockHeaderSize, 0x40` asm statement is unusual: it works for the object compare (no relocation, local
  absolute symbol). Check that the full build/link is happy with it. A linker-script absolute symbol would be the
  cleaner alternative, but it would emit HI16/LO16 relocations, which the reference object (built from asm with
  literal values) does not have.

## Legitimacy fixes

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Phase 4 trick cleanup, 2026-12-06

- The `__asm__` block that defined `D_main_80000470` ("/") in `.rodata` and the `extern char D_main_80000470[]` are
  gone. `find_manifest_entry` now passes the literal `"/"` to both `rs_strcat` calls: gcc 2.8 pools the two equal
  strings into one word-aligned constant, emitted before `zlib_version`, so `.rodata` is unchanged (OBJECT MATCH).
  No relocation override was needed: the reference compare accepts the `.rodata`-relative reloc.
- `dmaSlotMutex` keeps `volatile` (it is polled through `getDmaSlotMutex` by the PI DMA request code in
  `pi_dma_worker.c`); a comment now says so.
- `asm(".set dataBlockHeaderSize, 0x40")` was left for the orchestrator (linker-script symbol).
