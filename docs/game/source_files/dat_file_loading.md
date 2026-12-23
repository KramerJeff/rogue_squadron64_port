# main/dat_file_loading

## Port from build-check

- Matched first try: `insertDatItemIntoGrid` (89), `getDatItemByName` (50), `findDatItemInTableByName` (66).
- The name lookup is a `static inline getDatItemInline` used by both lookup functions.
- `struct LevelDat` gained `originX`/`originZ`/`width`/`depth`; the node pool uses `struct hmp_related_linked_list` from `main/terrain_grid_raster.h`.
- Header note: `struct D_main_bss_801375D8_type` in `include/dat.h` does not match these offsets (0x04 origin x, 0x08 origin z, 0x14 width, 0x18 depth, 0x1C u16 cell heads). Not used here.
- Not attempted: the tier B and C functions.

## Legitimacy fixes

`isNpcWithinActiveReferenceRange` returns the result of `isPointXzWithinRangeOfRef` (`s32`). Object match.

## Depth pass (2026-11-30): giant loadDatFile

Result: **`loadDatFile` (761 insns per check_func) and `npcStaticPropUpdate` (214) MATCH**;
`updateActiveGridCellState` (270) is a score-6 draft whose instructions are identical and whose only differences
are two relocation symbol names (orchestrator fix below). The file ends in `OBJECT MATCH`. No `INCLUDE_RODATA`
lines were involved: the three functions carried their own strings, floats and jump tables. No permuter run.

Started from the `build-check` fork's C as a draft. Everything was retyped onto this tree's structs: no `__asm__`
aliases and no `__asm__("" :: "r"(x))` barrier (the barrier's job is done by the case 0x32 form below).

### Structs and declarations (all local to the file)
- `struct LevelDat` (gLevelDat) gained `maxX`/`maxZ` at 0x0C/0x10 in place of `pad0C[8]`.
- Dat item views on top of `dat.h`'s `struct dat_item_header`: `DatType0Item` (pos 0x10, rot 0x1C, scale 0x28,
  u16 0x34, flags 0x4C (2 = no mesh name offset, 4 = not placed in the grid), s32 0x54, `char *meshName` 0x5C),
  `DatPosItem` (header + pos; a type 2 item, and the view the grid code uses for any placed item), `DatType3Item`
  (offsets at 0x20 and 0x2C, count 0x28), `DatType6Item` (box: pos, sizeX 0x28, sizeZ 0x30, flags 0x34 with 0x80 =
  has an NPC handler; subtypes 4/5 call markHigh/LowLodCellsInGrid), `DatType7Item` (flags 0x20).
- The header's `typeN_ptrs` / `buckets` (`struct dat_file_header`) are used as declared; the offset-to-pointer
  conversions and the per-type item views need casts.
- `DatPropCtx` (context of npcStaticPropUpdate: mesh 0, dat item 4, pos 8, out-of-range counter 0x38,
  radius 0x3C, `struct GlowNode` 0x40) and `union DatPropMsg` (1 dat item, 3 dt, 4 render ctx, 5 projectile slot),
  the same pattern as `DebrisState`/`union DebrisMsg` in main/craft_npc_spawning.
- Local prototypes, each matching its definition: `sprintf`, `parseDatEventTriggers(u8 **, s32)`
  (mission_overlay/dat_event_triggers, no header), `instantiateHobObjectByName(u8 *)` (main/mesh_objects, no header),
  `getCutsceneDestroyedModel(char *, char *, s32, u8)` (cinematic_overlay/cutscene_player, no header; the caller
  stores the result in a `u8` as in craft_npc_spawning). New includes: game_settings, levels, hmp, main/main_heap, math_vec_trig, mesh_objects,
  lookup_tables_asset_load, dat_npc_setup, npc_slots, debris_npcs, cinematic_overlay/cutscene_player, npc_common.
- `isNpcWithinActiveReferenceRange` now returns a `static inline isNpcWithinActiveReferenceRangeInline`, which
  npcStaticPropUpdate (defined earlier in the file) inlines for message 3. Both match.

### loadDatFile: what decided the match (first compile 94 -> 48 -> 29 -> 8 -> MATCH)
- **Five offset-conversion loops use `i = 0; if (count) { list = ...; store; if (count) do { ... i++; } while (i <
  count); }`.** With `for (i = 0; i < count; i++)` inside the block, the reloaded count is compared with `sltu`
  against `i`; the target tests the count against zero (and has `i = 0` in the delay slot of the outer branch).
  `i = 0` only inside the block folds the test but loses the delay-slot fill. `i` is one `s32` for every loop.
- **Hash buckets**: convert into a local `b`, store it, then walk `b` with a full `switch` in which every case writes
  both `dat_entry = typeN_ptrs[index]` and `entry_name = ...->item_name`; cross-jumping merges the tails. The two
  offset additions are written `(u8 *)offset + (u32)base` (the target adds in that operand order).
- **Rounding block**: a function-level `f32 v` computed in both arms, then `mn[0] = v;` after the if; the target
  keeps the last result in a register for the depth computation. Each `4.0f` is its own literal (8 in rodata).
- **a2/a3 swap (list base vs the hoisted 0xFFFF)**, the reason for the fork's asm barrier: `case 0x32: if
  (gCutsceneIsExtro != 0) subtype = 0xFFFF; break; default: subtype = 0xFFFF;`. The second store adds a
  reference to the hoisted HImode 0xFFFF pseudo, which raises its global-alloc priority above the list pointer
  (before, the greg dump had the constant at 7 refs over 172 insns against the list's 5 over 89); cross-jumping later merges the two stores, so the code is
  identical to the fall-through form. Found with `cc1n64 -dg/-dl` dumps.

### npcStaticPropUpdate
Matched on the first compile once typed like updateDestructionDebrisNpc (craft_npc_spawning): `rec = &arg->item` next to
`arg` (the target keeps both in s1/s3), the scale-selection if/else as in craft_npc_spawning, `gNpcCategoryHeads[10]`.

### updateActiveGridCellState: draft, score 6, BLOCKED on a symbol
Instructions identical. Needed: `f32 quarter = 0.25f; f32 ten = 10.0f;` locals (one literal each, hoisted), no
`off` variable (the target's spilled `(u16)cell * 2` at 0x1C(sp) is a loop invariant, indexed in place), and
`s32 kind` (no `andi`). The six remaining differences are relocations: the target reaches `gLevelDat.width`
and `.depth` as `D_main_bss_801375EC` / `D_main_bss_801375F0` (splat labels inside the struct); the C emits
`gLevelDat+0x14/+0x18`. Fix (orchestrator): add to `symbol_files/main_overlay.txt`
```
gLevelDat = 0x801375D8; // size:0x20
```
(the same mechanism as `gGameSettings`' `size:0x30` that gives `%hi(gGameSettings + 0x23)`), re-split, restore
`roguesquadron.ld` / `undefined_syms_auto.txt`, rebuild + hash, snapshot, then enable the draft (remove the
`INCLUDE_ASM` line and the wrapper). Only this function and the bss labels reference 0x801375EC/0x801375F0.

Timings (wall clock): briefs, asm and the fork's C about 25 minutes; loadDatFile from first compile to match about
40 minutes; the other two about 15 minutes together.

**Orchestrator (2026-11-30):** the symbol size alone did not fold `D_main_bss_801375EC/F0` into `gLevelDat`; six `addend:+0x14/+0x18` lines in `reloc_addrs.txt` did (the symbol and its size are in `symbol_files/main_overlay.txt` too). After the re-split the draft matched unchanged; `updateActiveGridCellState` (270) MATCHES and the file is all C.

## Data and bss (80136FD0 0x600-0x640)

- Defined `gConditionalSpawnItems`, `gConditionalSpawnCount`, `gLevelDat`, `gCameraItemReferencePos` after the includes. `dat_file_loading.h` declares `gLevelDat` and `gCameraItemReferencePos` extern first, in the wrong order, so incomplete-type `extern` lines for all four sit right after `common.h` (before any include), in target order.
- No fillers. `gLevelDat` is the 0x20-byte `struct LevelDat`.

## Aliases

- `D_main_bss_801375EC` = `gLevelDat.width` (+0x14)
- `D_main_bss_801375F0` = `gLevelDat.depth` (+0x18, with `cellHeads` after it)
