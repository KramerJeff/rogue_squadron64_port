# mission_overlay/tow_cable

## Port from build-check

Matched: `renderTowCable`, `countTowCableLaps`, `loadTowCableSegments`
(all on the first try after moving to our struct types). `updateTowCable` is tier D.

- The two strings keep their `INCLUDE_RODATA` lines and are used through `extern`: they come before the rodata of
  `updateTowCable`, which is still asm, so literals would be emitted out of order.
- `countTowCableLaps`: their `char i` with `(u8)` casts was simplified to `u8 i` (still matches).
  `idx` is read unset if all four distances are >= 1000 and `maxDist` >= 1000; the target never sets it either.
- `renderTowCable` passes `(u8 *)inst + 0x68` (offset 0x28 in `unk40`, inside `meshdef0`) as a
  matrix. Local views: `gSceneViewSlots` (`cam` pointer at +4), and local prototypes for
  `submitMeshInstanceIfVisible` and `setMeshInstanceFlags`.

## Legitimacy fixes

- `countTowCableLaps` went back to `INCLUDE_ASM`; the draft below it starts `idx` at 0 (score 8, 132
  instructions against 131).
- The bug is in the original: `$s1` (`idx`) is written only by `addu $s1, $s0, $zero` at 800ADFD4, in the
  `len < best` arm. It is read by `andi $v0, $s1, 0xFF` at 800AE000, and before that the function only saves it.
- The one caller (`playerSnowSpeederUpdateWeapons`) passes `maxDist` = 3.2f, so the game returns before the read.
- Forms tried: initialiser, assignment before the loop, `for` comma and chained forms, `s32`/`u32` types, and guards
  on `best >= 1000.0f`. All add at least one instruction.

## Worker pass (depth)

- `countTowCableLaps`: confirmed that the draft matches ONLY with `idx` left unset (drop the `idx = 0`
  initialiser: `for (i = 0; i < 4; i++)`): `check_func` printed MATCH, 131 insns. Every legal form adds the extra
  `move s1,s0`, so the file keeps the score-8 draft (idx = 0). The match depends on reading `idx` unset when all four
  points are >= 1000 away and maxDist >= 1000 (original bug; the only caller passes 3.2f). Owner decision.
- `updateTowCable`: new draft, score 60 (593 vs 592 insns, same frame 0xF0 and saved registers).
  Structure: `switch` on `unk00` (cases 1, 2 -> falls into 3, 4; default returns), then a shared tail loop that
  rebuilds the matrices. Case 3 returns if `arg1 == NULL`; cases 3/4 set `i` (1/0) and `flag` (0/1) for the tail.
  The matrix build (4 copies) is a `static inline buildTrackedPointMatrix` (a non-static inline leaves an extra
  out-of-line function). 12-byte copies are `CamV3` struct assignments (lw/sw). `unk4C` is read as an f32.
  What helped: `struct ... *st = &gTowCableState` as a local (fixed the prologue and s5/s6 roles),
  separate locals per loop (`c`, `idx3`, `idx4`) instead of reusing `j`/`idx`, `arg1[c][0][k]` indexing instead of a
  walking pointer, `scaled = dt * 0.42f` before the `if`.
  Still differs: register names of idx/offset/pointer in the case 4 loop and tail loop, the `li s3,1` branch-likely
  delay slot in case 3, `addu` operand order, `div` temp.
- Header fix needed outside: none required (locals declared in the draft).

## Original-bug reproduction (2026-12-01)

`countTowCableLaps`: **MATCH**. `idx` starts unset (the `idx = 0` is gone); the original leaves it unset when all four points are 1000 or more away.

## Depth pass (2026-12-03)

`updateTowCable` (593 insns): **MATCH**, from score 60, no permuter and no RTL dumps needed. The
file is `OBJECT MATCH`; only the `fake_func` padding is left in assembly. The build-check fork has this function as
`INCLUDE_ASM` too, so there was no fork lead. What decided it, in order (score after each step):

- **Case 4, `unk0C` loaded twice** (the missing instruction): write `cur->unk00[1] += cur->unk0C * dt;` and then
  `cur->unk0C += dt * 0.22f;`. The store to `unk00[1]` between them stops CSE reusing the first load, and sched
  moves the store down again. The draft's `y = ...; unk0C += ...; unk00[1] = y;` loaded it once. The `st->unk44` /
  `unk4C` block after the loop already had this shape. (593 insns, 60 -> 91 with the next item wrong.)
- **Case 1 tail:** `unk0C = 0.0f` before `unkF5 = 0`, all through `gTowCableSegments->`. The byte store
  to `unkF5` forces the reload of the pointer before `unkF4`; `unk0C` must be stored before it to use the old copy
  (`swc1 $f20,12(v1)`). A block-local pointer copy made it worse. (-> 50)
- **Offset-first `addu` for `&D[idx]`.** `p = &D[idx]` expands as `base + offset` (base first). The target has
  `offset + base` everywhere, which comes from a **memory** address: write the test as `D[idx].unkF4` and then take
  `cur = &D[idx]` in a **block-local** pointer inside the `if` (cse reuses the address pseudo, with no `move`). With
  the function-wide `inst` shared by several cases, a `move sN` appeared. The same shape is in the matched
  `renderTowCable`. Applied in cases 2 and 4.
- **One index variable `idx` for all three loops** (case 3, case 4, tail): the target keeps it in `s1` throughout,
  even in case 4 where it dies before the call. (-> 22)
- **Tail loop:** no pointer local at all; every access is `D[idx].field` (address in a temporary `a0`), and
  `d[2] = ... - D[idx].unk00[2];` is written in **both** arms of the `if (i != 0)` instead of a shared `z` after the
  join (jump2 cross-jumps the identical tails). (-> 8)
- `j = st->unk01 - (i - 1);` gives `addiu v0,v1,1; subu v1,v0,s3`; both `st->unk01 + 1 - i` and `1 + st->unk01 - i`
  fold to `subu v1,v1,(i - 1)`.
- Passing `&D[idx]` (and `D[idx].unk00`) straight to the `static inline` gives `addu s0,off,base`; a local
  `cur = &D[idx]` passed to it gives base first. Inline arguments are expanded with `EXPAND_SUM`. (-> MATCH)
- The unused locals `y` and `inst` were removed afterwards; still MATCH.

## Vec3f cleanup, 2026-12-06

No change; the only region warning is submitMeshInstanceIfVisible 48 in 12 (line 270), left for the orchestrator.

## Naming wave 7 (2026-12-07)

The file is the snowspeeder tow cable, not a camera (the name stays). Structs `TowCableSegment` (was
`D_mission_overlay_8010B6E0_type`) and `TowCableState` (was `D_mission_overlay_8010B6E8_type`) in the file's header got
field names; `TowCableState.endPos` is at 0x40 (the old `unk44` name was off by 4). OBJECT MATCH.

## Data and bss in C (pilot, 2026-12-12)

The file now defines its data and bss; `asm/data/mission_overlay/tow_cable.{data,bss}.s` are gone from the build.

- `.data` (0x10): `gTowCableUpAxis` `{ 0.0f, 1.0f, 0.0f }`, then `D_mission_overlay_8010967C = 0x0C00A467`. splat
  calls that word an unreferenced pad, but it is not zero, so it has to be defined.
- `.bss` (0x60): `gTowCableSegments` +0 and `gTowCableState` +8 (0x54 bytes, ending at 0x5C), both globals, in that
  order. gas pads the section to 0x60.
- `gTowCableAttachId` (0x8010B738) was a splat label for `gTowCableState.attachId` at +0x50, not a variable.
  `fireTowCable` and `dropTowCableOnAtAtFall` reach it through the state's base register
  (`addiu a2,a1,%lo(gTowCableState); lw v0,80(a2)`). It is not defined in C: all accesses use the field, and the
  name was deleted from `symbol_files/mission_overlay.txt` (owner ruling 9, 2026-12-12). A first try shrank the
  struct to 0x50, defined `gTowCableAttachId` after it and read it through a byte-offset cast. That matched but
  misdescribed the layout, and it was reverted.
- `fireTowCable` keeps its older `*(s32 *)(s + 0x50) += 1` through `u8 *s`. `gTowCableState.attachId += 1` there
  makes the function 4 instructions longer.
- The two strings still use `INCLUDE_RODATA` and `extern`; no data points at them, so they were left alone.

## Aliases

- `gTowCableAttachId` = `gTowCableState.attachId` (deleted from the symbol files at the flip).
