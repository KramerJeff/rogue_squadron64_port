# render_mode_profiler report (breadth pass, worker b01850)

File is pinned to gcc 2.7.2 (-O2). `check_func.py src/main/render_mode_profiler.c` ends in OBJECT MATCH.

## Matched
- `emitMaterialRenderModeDL` (114), `emitMaterialRenderModeDLAlt` (98).

## Draft
- `emitProfilerBarSegment` (250): score 2. The C is identical to the target except that `/` on `u64` makes gcc call
  `__udivdi3`, where the target relocations name `u64DivU64` (both are 0x800074E0). Explicit `u64DivU64(...)` calls
  compile but give a worse schedule (score 23). Fix needed outside the file: rename `u64DivU64` to `__udivdi3` in
  `symbol_files/main_overlay.txt` (and `080E0.c/.h`, `vi_mode_timing.c`, which call it explicitly), then enable the draft.

## Changes and tricks
- `materialRenderModes` / `materialRenderModesAlt` are now `struct RenderModes { u32 c0, c1; }` (8-byte entries, same bytes as
  before). The old u16 pairs could not give the target's per-word `lui at; addu at,at,idx; lw` loads.
- Display list pushes use `g = dl++;` in BOTH branches of the cycle-type `if/else` (a single `g = dl` before the
  `if` puts `dl` in a3). The final entry uses its own `g2 = dl++` in the first function and plain `dl` in the Alt.
- `mask = ~(0x2000 & -(gAlphaCompareOn != 0))` matched where the equivalent `-(x == 0) | ~0x2000` did not
  (constant ends up in `s2` instead of `v1`).
- The `gAntialiasMode` test is a `switch` in the first function and `t = D; if (t < 3) { if (t != 0) ... }`
  with an `s32 t` in the Alt (a `u8` compare gives `sltiu`, the target has `slti`).
- `mode` is a `u32` indexed as `(u8)mode`; the cycle-type branch copies `m2 = (u8)mode` then `mode = m2 | 0x18/0x10`.
- Local `DL_ENSURE(dl)` macro (same as in display_list_builder.c) for "chunk full" checks.

## Owner decisions (2026-12-04)

**emitProfilerBarSegment: MATCH (250).** The owner approved renaming `u64DivU64` (0x800074E0) to `__udivdi3`, its
libgcc name (symbol file, `include/main/080E0.h`, the explicit calls in `vi_mode_timing.c`). The draft's plain `u64 /` now
matches as written.
