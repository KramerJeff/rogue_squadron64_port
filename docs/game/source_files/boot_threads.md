# boot_threads report (breadth pass, worker b01850)

File is pinned to gcc 2.7.2 (-O2). `check_func.py src/main/boot_threads.c` ends in OBJECT MATCH.

## Matched
- `mainBootstrapWorker` (91). Needed `gSoundInitialized` declared as a scalar `u8` (the old `[7]` array
  declaration made gcc cache its address in s0). Local views added: `struct BootConfigView` (the block that
  `gBootConfigPtr` points to; only the fields used), `struct PiDmaBatchRequest` (copy of the one in pi_dma_worker.c) and
  prototypes for the callees (the shared headers have `setVideoReadyFlag`, `initDmaSlots` etc. with wrong types).

## Drafts (all still INCLUDE_ASM, drafts compile when enabled)
- `rs_main` (36), score 10. The two size arguments to `func_entry_8000040C` (0x238C2, 0x47490) are `lui+addiu` in the
  target (relocations against linker symbols in the original), and the two calls use different start symbols (so no
  caching of `gBootHeapFixedRegion` in s0). Not expressible without linker symbols.
- `partitionFramebufferMemory` (173), score 56. The target reads `gVideoBufferAddresses` via the base register of
  `D_main_bss_801163DC` (`lw -4(a3)`, `sw 4(a3)`): they are one array in the original, separate symbols here.
- `thread3_video_handle` (179), score 47 and `applyVideoConfig` (178), score 126. Same array problem: the target
  passes `&gVideoBufferAddresses` and `&gVideoBufferAddresses + 0x18` (= 801163F0) from a single `addiu`. The original
  `thread3_video_handle` also reads `s1..s5` uninitialised when `gBootConfig.unk00 != 0` (the draft zero-initialises).

## Needs outside the file
- Make `gVideoBufferAddresses..801163F8` one array symbol (drop the per-address names 801163DC/E0/E4/E8/EC/F0/F4/F8
  from the symbol files so splat emits `gVideoBufferAddresses + N`), then the three drafts above can be re-tried with
  array indexing.
- Header declarations wrong for this file's callees: `setVideoReadyFlag` returns `u8` (asm tests `andi 0xFF`),
  `initDmaSlots(s32, s32 (*)(void))` returns `u8` and takes two args, `getGameConfig` takes one arg.

## Permuter pass (2026-11-29)

- `partitionFramebufferMemory`: MATCH. The permuter found that holding `0x100000` in a named `u32` temp (assigned
  in the `else` branch and used for all three subtractions) gives `aligned_color` / `aligned_z` the target's t0/t1.
- `thread3_video_handle` (permuter 3055 -> 2515) and `applyVideoConfig` (6785 -> 5375) improved but are far off.

## Depth pass (2026-11-30)

Both drafts are now blocked only by things outside the file (and, for `thread3_video_handle`, by the original's
uninitialised reads). `check_func.py` ends in `OBJECT MATCH`.

File-level changes (all matched functions still match):
- `struct BootConfigView` now nests three sub-structs that mirror `gBootConfig`: `BootVideoMode` at 0x10 (10 bytes,
  2-byte aligned: `u16 unk0; s16 width, height, depth; u8 unk8, unk9;`), `BootDisplayMode` at 0x1C and
  `BootFramebuffer` at 0x2C (flags at +0x18). `mainBootstrapWorker` and `partitionFramebufferMemory` use the nested
  names. The 10-byte size is what makes `applyVideoConfig`'s struct copy come out as lwl/lwr + lh/sh.
- `partitionFramebufferMemory` returns `u8` (both callers `andi 0xFF` the result; the body is unchanged).
- Local prototypes: `advanceVideoFrame` returns `u8` and takes `(..., u32, u8, u16, u16)` for its last args;
  `getGameConfig` returns `struct BootConfigView *` (overlay_loading.h is included through overlay_dma_flags.h, so that include is wrapped
  in `#define getGameConfig getGameConfig_hdr` / `#undef`). `D_main_8010D208` was a wrong extern name: the asm and
  the map use `gRebuildHeapFixedRegion`. `gBootHeapFixedRegion` is declared as `struct FramebufferPartition[]` (the
  heap region pair; `thread3_video_handle` passes it to `partitionFramebufferMemory`).

- `applyVideoConfig`: score 91 -> 7. The arguments are `(struct BootVideoMode *, struct BootFramebuffer *,
  struct BootDisplayMode *)` and the tail is three struct assignments (`cfg->unk10 = *mode;` etc.). The depth test
  re-reads the field (`if (mode->depth == 0x18)`, `lh`). Control flow: `if (advanceVideoFrame(...)) { if (D211 &&
  disp->unk04) { if (reapply(...)) return 0; ret = 1; copies; return ret; } return 1; } return 0;` (the `ret`
  set before the copies keeps v0 out of the copy registers). The only difference left is
  `gBootHeapFixedRegion + 0x47490`: the target builds 0x47490 with its own lui/addiu and an `addu`, i.e. a linker
  symbol. With `extern u8 D_47490[];` and `(u8 *)gBootHeapFixedRegion + (u32)D_47490` it matches except for that
  relocation (verified, score 2 = the reloc names).
- `thread3_video_handle`: score 33 -> 28 (16 with the five locals left unset like the original). Rewritten on the
  structs (no byte-offset reads). Blocked by four things: the original reads width/height/depth/sx/sy (s1..s5)
  unset when `cfg->unk00 != 0`; the same `D_47490` size symbol; the heap-end base is a different symbol from the
  `gBootHeapFixedRegion` partition pointer (the target does not reuse s0; with one symbol gcc CSEs them, checked
  with the D_47490 experiment); and the `osCreateThread` stack top is a different symbol from
  `gPreNmiThread` (target reloads it; it is the end of the 0x804-byte stack `gFieldScissorCmdCount`, which ends at
  0x8010DDA0).

Needs outside the file:
- Un-ignore `D_47490` (0x47490, `symbol_files/ignored_symbols.txt`) as a real linker symbol (probably the main BSS
  size; `rs_main` uses it and `D_238C2` the same way), so the asm references `%hi/%lo(D_47490)`; then
  `applyVideoConfig` matches with the change above.
- `thread3_video_handle` additionally needs separate symbols for the heap-end base (vs `gBootHeapFixedRegion`) and
  for the video stack top (`gFieldScissorCmdCount + 0x804` instead of `gPreNmiThread`, a `reloc_addrs.txt` entry),
  and the owner's call on the uninitialised reads.
- `include/game_config.h`: `struct game_config_0x10` is 10 bytes, `{u16 unk0, unk2, unk4, unk6; u8 unk8, unk9;}`
  (byte read at +8, struct copy of 10 bytes), not six u16s; with that fixed this file could use `struct
  game_config` directly instead of its view.

Orchestrator follow-up (2026-11-30): the `BootConfigView` / `BootVideoMode` / `BootDisplayMode` / `BootFramebuffer`
view structs and the `#define getGameConfig` include workaround are gone: `game_config.h` now has the right layouts
and boot_threads uses `struct game_config` directly. `0x47490` is the linker symbol `main_bss_BSS_SIZE` (in
`symbol_files/ignored_symbols.txt`, no longer ignored), and `applyVideoConfig` matches with it. Still open:
`thread3_video_handle` (uninitialised reads, two symbol splits) and `rs_main` (`0x238C2`, not yet identified).

## Depth pass (wave 16, 2026-12-03)

Both drafts are now down to relocation names only (score 2 each); the code is byte-identical. `check_func.py` ends in
`OBJECT MATCH` with both still `INCLUDE_ASM`.

- `thread3_video_handle`: 28 -> 2.
  - Original game bug, kept: the target never sets s1..s5 (width, height, depth, sx, sy) when `cfg->unk00 != 0`
    (`bnez v0` at 0x1D14 skips the five `lhu`s, and the delay slot `sll v0,s1,16` and every later use read them), so
    the locals have no initialisers and carry the `// original game bug, kept to match:` comment. Not yet listed in
    `docs/ISSUES.md` section 4 (this worker may edit only the .c and this report).
  - The fork's shape fixed the heap call: `n`/`base`/`heapTop` set in each arm and one `initMainHeap` call after the
    join (the per-arm calls cost two extra instructions).
  - Heap end: `static inline u8 *mainBssEnd(void)` with `start = gBootHeapFixedRegion` and the size read inside a
    `do { } while (0)` (the fork's block). In an inline gcc 2.7.2 does not CSE the symbol address, so it is
    reloaded instead of reusing s0. Without the `do { }` the size load is scheduled first or the `addu` operands come
    out swapped (seven forms tried: integer sums both ways, a size local, `&p[size]`).
  - Left: the `osCreateThread` stack top. It is the end of a 0x800-byte stack at 0x8010D5A0 (0x8010D59C is a `u16`,
    see display_list_builder.c), which ends where the thread struct `gPreNmiThread` starts. The C uses
    `D_main_bss_8010D5A0 + sizeof(D_main_bss_8010D5A0)`; the target's relocation names `gPreNmiThread`.
- `rs_main`: 10 -> 2. Both clears go through `static inline` helpers (`clearBootBss`, `clearMainBss`), so neither
  start address is CSE'd into s0 (only the second in an inline is not enough). The second size is
  `main_bss_BSS_SIZE`. Left: the first size `D_238C2` is a symbol in the C but `ignore:true` in
  `ignored_symbols.txt`, so the target has `lui a1,0x2 / addiu a1,a1,(0x238C2 & 0xFFFF)` with no relocation. Its
  origin is unknown (an odd value); 0x238C2 appears nowhere else in `asm/`.

Needs outside the file (then enable both drafts; each should match at once):
- `symbol_files/main_overlay.txt`: add `D_main_bss_8010D5A0 = 0x8010D5A0; // size:0x800` (the pre-NMI thread stack).
  `reloc_addrs.txt`:
  `rom:0x1CDC reloc:MIPS_HI16 symbol:D_main_bss_8010D5A0 addend:+0x800`
  `rom:0x1CE0 reloc:MIPS_LO16 symbol:D_main_bss_8010D5A0 addend:+0x800`
- `symbol_files/ignored_symbols.txt`: drop `// ignore:true` from `D_238C2 = 0x238C2;` and define it for the link
  (`D_238C2 = 0x238C2;` in `provisional.ld`, as `main_bss_BSS_SIZE` is), so `rs_main.s` gets `%hi/%lo(D_238C2)`.
- `docs/ISSUES.md` section 4: `thread3_video_handle` (main/boot_threads), width/height/depth/sx/sy read unset
  when `cfg->unk00 != 0`.

## Wave 16 gate (orchestrator)

Both drafts enabled and matching. `rs_main`: `D_238C2` un-ignored and defined in `provisional.ld` as planned.
`thread3_video_handle`: a new `D_main_bss_8010D5A0` symbol got no `dlabel` (splat labels a bss address only when
something references it directly, even with a size on the counter before it), so the stack top is written as the
enclosing `gFieldScissorCmdCount` + 0x4 + 0x800 (commented integer address arithmetic, `PRE_NMI_STACK_TOP`), with reloc
lines `gFieldScissorCmdCount addend:+0x804` at rom 0x1CDC/0x1CE0. File all C.

## Data and bss

Defined the whole 0x8010D200 range (24 labels plus `preNmiThreadStack`) in address order. Fillers: `D_main_bss_8010D3C8` (8 bytes after `gIdleThread`), `D_main_bss_8010DFF0` (0x18 after `gPreNmiMesgQueue`), `D_main_bss_8010FCB8` (0x220, the idle thread stack below `gIdleThreadStackTop`). `gMeshCommitQueue` is 0x206 pointers, `gDepthBucketHeads` 0x400 pointers (display_list_builder.c declares 0x200; the splat gap and the 0x400-entry stamps array say 0x400).

- `gMaterialBuckets` is a local `struct FaceBuckets` (heads, stamps) of 8 bytes.
- `gBootHeapFixedRegion` is defined as `[1]`, `gRebuildHeapFixedRegion` separately (no array alias).
- `gBootConfigPtr` is last in the target. Its `extern` moved from `boot_threads.h` to `game_config.h`, and the file defines its bss right after `#include "main/boot_threads.h"` (which declares only `gBootHeapFixedRegion`, the first symbol) and includes the other headers after the definitions. Reordering the header alone cannot work: every symbol between the first and `gBootConfigPtr` would have to be declared before it.

## Aliases
- `gMaterialBucketsStamps` = `gMaterialBuckets.stamps` (+4).

Remaining diff: `thread3_video_handle` loads `preNmiThreadStack+0x800` in the target and `gPreNmiThread` in mine. Both are the same address (the stack ends where the thread struct starts); `check_func.py` names the in-object offset after the symbol that starts there. Not a code difference: the Task 8 flip build matched the ROM hash, and after the snapshot `check_func.py` prints OBJECT MATCH.
