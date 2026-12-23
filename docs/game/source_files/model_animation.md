# src/main/model_animation.c report

Final: `OBJECT MATCH`, 14 matched in C (4 were already C, 10 new), 2 drafts, plus the fake_func pad.

## Matched this pass
clearModelAnimChannelEntry (30), setModelAnimChannelEntryDuration (31), markModelAnimChannelEntryActive (34),
getModelAnimChannelEntryDuration (34), flattenAnimTreeAndAllocateSlot (52), seekModelAnimChannelToTime (60),
releaseModelAnimSlot (71), model_animation_offset_convert (75), seekAllModelAnimChannelsInSlotToTime (83),
sampleModelAnimKeyframeVec3 (84), allocateModelAnimSlot (114).

## Drafts
- findModelAnimKeyframeByPhase (116): score 15, same length. Only register allocation is off: the s16 `frame`
  lands in t2 and the two loop-invariant entry offsets ((slot-1)*20, idx*16) in t4/t3. The target has frame in t4
  and the offsets in t3/t2. Things that helped get it here: a `times` local for the binary search (the later reads
  go through `key->times` again), `if (track->keys[j].count != 0) { key = &track->keys[j]; ...; lo = 1; hi = key->count; }`.
  Tried without luck: moving frame before or after track, s32 frame with an (s16) cast, a `u32 s = slot - 1` local,
  swapping the comparison operands, if/else instead of the goto, and reordering declarations (2.7.2 ignores that here).
- applyModelAnimSlotToNodes (496): score 99, same length (496). The structure and stack layout are right
  (m at sp10, qr sp40, qa sp50, qb sp60). What is left: float register allocation (D_main_8003DB24 should live in
  $f14/fa1 and be spilled around the calls, not in a callee-saved register; the px/py/pz callee-saved order differs),
  plus some scheduling in the inner-loop prologue (target computes j*8 early into a2). A permuter run may help.

## Local declarations added (all in model_animation.c)
- The slot table at 0x8013A990 (stride 0x14) is referenced in asm through per-field symbols:
  gActiveModelAnimSlots (+0 buffer), gModelAnimSlotNodeCounts (+4 count), gModelAnimSlotHeaders (+8 header),
  gModelAnimSlotChannels (+0xC entries), gModelAnimSlotActiveFlags (+0x10 active), gModelAnimSlotOwnsBuffer (+0x11 owns-buffer).
  check_func compares external relocations by symbol name, so each field needs its own "view" struct
  (UnkAnimSlotViewA994/A99C/A9A0/A9A1, each 0x14 bytes with the field at offset 0) and its own extern.
  The older C function setModelAnimSlotCycleDuration (its reference was built from C) still uses
  gModelAnimSlotHeaders[].unk4 and the old isAnimSlotActiveInline. Those were left as they were because they match.
  Every new function uses `isAnimSlotActive` (on gModelAnimSlotActiveFlags).
- Structs: UnkAnimKeyState {s32 key index; f32 frac}, UnkAnimSlotEntry {f32 phase; f32 duration; u8 flags; KeyState *},
  UnkAnimKey / UnkAnimKeyFull (0x1C: count, flags, s16 *times, s16 pos[][3], scl[][3], rot[][4], piv[][3]),
  UnkAnimTrack (0x10: keys, flags, s16 vec[3], u16 nkeys), UnkAnimHeader {count, tracks}, and UnkAnimFile*
  (the on-disk offset form used by model_animation_offset_convert).
- Prototypes: rs_malloc(u32, u16), rs_free(void *), quatToRotationMatrix / slerpQuaternions (matching
  include/main/math_vec_trig.h), plus `#include "common_types.h"` for Vec4f/Mat4x3.
- The float constants live in another segment's rodata (asm/data/main/3E710.rodata.s), so they are externs:
  D_main_8003DB14 (4096), DB18, DB1C (1.0), DB20, DB24, DB28, DB2C.

## Reusable tricks
- A float constant hoisted out of a loop into a callee-saved register (loaded after the loop guard): declare the
  extern `const f32`. gcc then treats it as invariant and hoists it, as in allocateModelAnimSlot. A plain extern is
  reloaded inside the loop, and a local assigned before the loop is loaded before the guard.
- Strength-reduced byte offset added first (`addu off, base`):
  `(T *)(j * sizeof(T) + (u8 *)base)` matched where `&base[j]` and `j + base` did not (model_animation_offset_convert).
- `u32 idx = handle & 0xFFFF;` (not `u16 idx = handle;`) gives the single early `andi`.
- For `return a ? x : default` with the default block at the end, use `f32 ret; if (...) ret = x; else ret = D; return ret;`.

## Header issues
include/main/model_animation.h has the include guard MAIN_83A20_H (cosmetic). No header declarations were wrong for this work.

## Second pass (findModelAnimKeyframeByPhase)
File is pinned to gcc 2.7.2 (GCC272SN0001). Draft stays at score 15 (only $t2/$t3/$t4 swapped). Enabling it in C needs
`phase * 4096.0f` as a literal (not the extern D_main_8003DB14), otherwise .rodata is 4 bytes short because the
4096.0 word lives in the function's asm rodata. Permuter (900 s, -j 2) found nothing better than base. Also tried:
frame computed inside the loop (score 32), `s32 frame = (s16)(s32)(...)` (31), `s32 frame = (s16)(...)` (31).
Hypothesis: gcc allocates idx-offset, slot-offset, then frame (priority order); frame currently wins priority.

## Permuter batch (2026-12-01)

`findModelAnimKeyframeByPhase`: **MATCH**. The candidate wraps the else arm (both stores, with the `zero:` label inside)
in `do { } while (0)`; wrapping one store is not enough. It scored 0 in the permuter but 2 in `check_func.py` until
`D_main_8003DB14` became the literal `4096.0f` (the word belongs to this function's own rodata).

## Depth pass (2026-12-03)

`applyModelAnimSlotToNodes` (496): **MATCH** (draft score 99). The file is now `OBJECT MATCH` with 16 functions in C;
only the `fake_func_80083C28` pad is left in assembly.

- Ported the build-check fork's shape (`~/rs64_work/build-check-fork/src/main/model_animation.c`), mapped to this tree's types
  (`UnkAnimKeyFull`, the per-field slot views, `gActiveModelAnimSlots[].unk00` as the output-matrix table). The
  fork's `register u32 o8 asm("$6") = j * 8` pin was replaced by plain C. That alone went 99 -> 7.
- The float constants are literals now (`0.00390625f`, `0.000244140625f`, `1.0f`): DB24/DB28/DB2C belong to this
  function's own rodata, so the old `extern` declarations for them were removed.
- The remaining 7 was `j * 8` (state offset) landing in v0 and computed late, where the target has it in a2 right
  after the two slot-table loads. The `.sched` dump showed why: sched1 scheduled the `sll` into the load-delay stall
  in front of `addu state`, giving it a 3-insn life, so local-alloc gave it v0 before the `keys` load. In the target
  it is born early (long life, lower priority, so it gets a2 once v0..a1 are taken).
- Fix: the loop-body prologue statement order. A script compiled all 90 orders of {block form} x {t, u, out, k0, k1}
  (dependencies kept); exactly one matched: `key = ...; state = &...unkC[j]; out = ...; k0 = state->unk0;
  k1 = ...; t = state->unk4; u = 1.0f - t;`. With the fork's `o8` block instead of `&unkC[j]` the same order
  scores 2.
- Needed and commented: the fork's per-row output blocks (`a0, e0, a1, e1, a2` temporaries); the chained
  `out[n] = a = ...` form does not match. Not needed and removed: the fork's `do { } while (0)` around `py`.

## Phase 4 trick cleanup, 2026-12-06

- The three `__asm__` `.rodata` blocks (`D_main_8003DB18` = 1.0f, `D_main_8003DB1C` = 1.0f, `D_main_8003DB20` =
  1/256) and their externs are gone. `allocateModelAnimSlot` writes `1.0f`, `getModelAnimChannelEntryDuration`
  returns `1.0f` and `sampleModelAnimKeyframeVec3` multiplies by `(1.0f / 256.0f)`. Each function emits its own
  pool word at its end, giving the original order DB18, DB1C, DB20. OBJECT MATCH.
- `findModelAnimKeyframeByPhase`'s `do { } while (0)` (the `zero:` goto target) stays; its comment now records that
  without it gcc 2.7.2 swaps t2/t3/t4 (score 15, rechecked today).

## Data and bss

Defined (80139990 0x1000-0x1290): `struct UnkModelAnimSlot gActiveModelAnimSlots[32]` (0x14 each: nodeMatrices, nodeCount, header, channels, active, ownsBuffer) and `u8 **gModelAnimFlattenCursor`. The five per-field view structs and externs are gone; every access is a field of the one array and the file still matches.

## Aliases

- `gModelAnimSlotNodeCounts` = `gActiveModelAnimSlots[0].nodeCount`
- `gModelAnimSlotHeaders` = `gActiveModelAnimSlots[0].header`
- `gModelAnimSlotChannels` = `gActiveModelAnimSlots[0].channels`
- `gModelAnimSlotActiveFlags` = `gActiveModelAnimSlots[0].active`
- `gModelAnimSlotOwnsBuffer` = `gActiveModelAnimSlots[0].ownsBuffer`

check_func: OBJECT MATCH.
