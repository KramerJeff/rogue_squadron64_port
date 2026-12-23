# mission_overlay/cockpit_model

## Port from build-check

- Matched first try: `initCockpitLightTimers` (71), `nudgeCockpitSway` (73), `accumulateVectorInObjectFrame` (60).
- Local types: `HangarDisplayItem`, `HangarDisplayState` (6 elements of 0x48 at 0x18, timers 0x1C8, count 0x1E0, phase 0x1E1).
- `D_mission_overlay_800A6958` INCLUDE_RODATA replaced by the literal plus `const u32` padding word 0x8FC30014.
- `gPlayers[].inner.unk28A` in `include/player.h` sits at inner offset 0x28E (`unk28C`/`unk28A` offset comments are swapped relative to names); it is the field this file needs.
- Not attempted: the two tier B functions.

## Legitimacy fixes

`nudgeCockpitSway` takes `(struct inner_player_struct *, f32 *dir, f32 scale)`, with `scale` unused, so the 3-argument call in `player_craft_physics.c` agrees with the definition. Object match.

## Tier B pass

- Matched `tickCockpitLights` (181). The trick: the alpha local is `u8` (not `u32`); with `u32`/`s32` the 255.0f constant is pooled once and hoisted, with `u8` the two separate `.rodata` 255.0f entries and the right conversion code come out. Both `alpha` and `color` are only assigned for phases 0-3 and names `r`/`g`/`w` (name[5]); the original leaves them unset otherwise, so the draft does the same (all callers use those names).
- `cockpitModelNpcHandler` (471): draft kept under `#if 0`, score 16. Local structs: `HangarNpc` (obj 0x00, player 0x04, unk08/0C/10, timer 0x14, size 0x1E8), `HangarMsg` (dt 0x00, list head ptr 0x0C), `HangarNode`/`HangarMesh` (intrusive list node at mesh+0xC). Register allocation of `arg2` (three copies s0/s3/s1) is matched by `struct HangarMsg *msg = arg2;` at the top and `msg4 = arg2;` in case 4. Remaining diffs: in case 3 the `gCockpitDisplayTimer = npc->timer` store is scheduled after the player-index load and the timer load is hoisted into $f4; in case 4 the `*msg4->head` load is hoisted above the `gCockpitNearPlane` store and the null test order differs. Permuter (800 s) found nothing below 225 (its scale differs from check_func's score).
- Draft uses `fabsfAsm` (abs.s helper) and needs `instantiateHobObjectByName` declared (char * -> struct UnkCurrentObject *, the file declares it `void *`).

## Seeded permuter pass (2026-12-01)

`cockpitModelNpcHandler`: **MATCH**; the file is all C. It needs two edits, one from each permuter pass, and
neither is enough alone (score 2 with only the first, 14 with only the second):
- case 3: `if (npc)` with the same `gCockpitDisplayTimer` store in both arms;
- case 4: take `node = &mesh->node` before the store to `mesh->node.next`, then test `node->next`.

## Data and bss

Defined all data (view offsets, hob names, scales, look limits, near/far planes, the nine light lists `xWingCockpitLights`..`3DC`, the three colours, `craftCockpitLightLists`, pad `D_mission_overlay_8010A444`) and bss `gActiveCockpitNpc`. Removed all 17 `INCLUDE_RODATA` lines; the strings are literals in the initialisers and come out in the original order. No aliases. All symbols stay global. Tool note: `check_func.py` reports `PROBLEM: .data ... {32 strCockpitXwg} vs .rodata+0x44` and `symbol strXxx: other objects reference it`, because the target data object names the strings and ours uses `.rodata+off`. The offsets are identical (checked with a patched copy that maps each `str*` symbol to its offset: OBJECT MATCH). The plain tool shows OBJECT DIFFERS for this file until it learns this case or the flip is built.
