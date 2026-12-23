
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `checkDatTriggerZoneCrossings` (104): matched; removed an extra brace block and an unused local. The reuse of
  `d` and `s` as temporaries is kept for FP register allocation. The double literal must be written
  `0.0100000000000000019` (`0.01` differs in the last bit).
- All INCLUDE_RODATA lines are gone; the padding after the double is
  `const u32 D_mission_overlay_800A51E8[] = {0x3484FE00, 0x00641024}`.
- Callers in other files declare it `void`; it returns s32 (always 0).

## Worker pass (depth)

- `parseDatEventTriggers`: draft, score 54 (instruction count and structure identical, 155 insns). Only the
  registers of the object pointer and the string cursor are swapped (target: object s1, cursor s0). Layout needed a
  `switch` (cases 0x18, 0x19, 0x3A in that order), the object pointer reused as the delimiter-scan cursor, and
  index-loops with the index incremented before the store. Permuter (900 s) found nothing usable (best candidates
  changed semantics). `getDatItemSpawnMode` is called with a second argument (`gMissionDifficulty`,
  `lw a1`) that `include/main/dat_npc_setup.h` and `src/main/dat_npc_setup.c` omit; the draft casts the function pointer.
  Header fix: `s32 getDatItemSpawnMode(u8 *arg0, s32 arg1);` in `include/main/dat_npc_setup.h` (and the definition).

## Drain pass 2 (2026-11-29)

`getDatItemSpawnMode` is now `s32 (u8 *, s32)` in `include/main/dat_npc_setup.h` and its definition (the second
argument is unused), so the draft's call no longer needs a cast.

## Depth pass (2026-12-03)

- `parseDatEventTriggers` (155): **matched** (score 54 -> 0), no permuter, three edits, all from the build-check
  fork's shape:
  1. The `'|'` scan uses one byte local and the fork's loop:
     `v = *obj; while (v != 0 && (v = *obj) != 0x7C) { obj++; v = *obj; } if (v == 0) obj--; else *obj = 0;`.
     The old nested-`if` form re-read `obj[0]` after the loop. That moved two blocks and was the real cause of the
     object/cursor register swap. With this form alone the score went 54 -> 7.
  2. The record offsets use integer address arithmetic, `(u8 *)(*(s32 *)(obj + 0x58) + (s32)obj)`, which gives the
     target's `addu s0,v0,s1` order. The pointer form `&obj[off]` puts the base first. Commented in the source.
  3. The case-0x19 `getLevelDatItemByName` result is its own local (`hdr`, in v1) rather than sharing `item` with the
     later lookup (a2).
- The fork's `register asm("$4")` variable and `__asm__` barrier were not needed: the draft's index loops for the
  `ply` buffer and the item list were already right.
