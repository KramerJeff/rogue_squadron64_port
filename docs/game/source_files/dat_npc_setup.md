# main/dat_npc_setup

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch `build-check`, commit b470215.

Matched: `applyDatObjectiveTriggerEffect`, `spawnDatStructureNpcByType`, `isDatItemConditionMet`,
`setupNpcUpdateFunctions`. File ends in OBJECT MATCH.

- All four use their bodies. Jump tables and the 1/30 float literals come out of the compiler in the right
  places. `INCLUDE_RODATA D_main_8003C25C` (padding word) was already in the file and stays.
- `setupNpcUpdateFunctions` needs `spawnNpcOfType` to return a 32-bit type. With the `u16` return in
  `include/main/npc_slots.h` there is a stray `andi 0xffff` (score 2). The file does not include that header; it
  declares `s32 spawnNpcOfType(void *, void *, u32, u8)` locally, as other callers declare their own versions.
  The definition in `npc_slots.c` returns `u16`, so this is a caller-side prototype mismatch.
  `spawnNpcWithSubtype` (`u16`) and `slotDispatcherIter` are also declared locally, and the NPC update
  handlers as `void name();`.
- Item fields are accessed by offset from `u8 *`; `DatTriggerEffect` is a local type.
- Not touched: `load_dat_file_assets` (tier B).

## Legitimacy fixes

Uses `main/npc_slots.h` for `spawnNpcOfType` (`u16`); `slot` in `setupNpcUpdateFunctions` is `u16`; handler declarations return `s32`. Object match. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass (2026-11-30): load_dat_file_assets (giant, 669 insns per check_func)

**NEW DRAFT, score 39, and every one of the 39 differences is a relocation the target `.s` lacks.** The instructions,
registers, scheduling, block order, both jump tables, the `.rodata` layout (strings, the `""` at 0x8003B830, 12.0f and
its padding word) all match. The function stays `INCLUDE_ASM` with the draft beneath it; the file ends in `OBJECT MATCH`.

### What blocks it (orchestrator)
The loop hoists the high halves of the three prefix strings into saved registers (`s2` = `imp_stuff/`, `fp` =
`gnrc_stuff/`, `s6` = `reb_stuff/`) and forms each prefix with `addiu s1,sN,lo`. splat paired only the first
`lui s2` / `addiu s1,s2` of `strImpStuff`; the `lui fp`/`lui s6` are emitted as `(0x80040000 >> 16)` and the 37 other
`addiu s1,sN` as raw `-0x47CC` / `-0x4750` / `-0x4718`, with no relocation. The C emits `%hi/%lo(.rodata+0x4/0x80/0xB8)`
for them, i.e. exactly strImpStuff (0x8003B834), strGnrcStuff (0x8003B8B0) and strRebStuff (0x8003B8E8), so the
linked bytes are identical, but `check_func.py` compares relocations. Fix: add these lines to `reloc_addrs.txt`,
re-split, restore `roguesquadron.ld`/`undefined_syms_auto.txt`, rebuild + hash, snapshot `build/ref`, then enable the
draft (remove the `INCLUDE_ASM` line and the wrapper, and delete `INCLUDE_RODATA(... D_main_8003B830)`: the draft's
`prefix = ""` emits that word):

```
rom:0x655D4 reloc:MIPS_HI16 symbol:strGnrcStuff
rom:0x655D8 reloc:MIPS_HI16 symbol:strRebStuff
rom:0x6566C reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65684 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x656A4 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x656C0 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x656E8 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x656F8 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65720 reloc:MIPS_LO16 symbol:strGnrcStuff
rom:0x65730 reloc:MIPS_LO16 symbol:strGnrcStuff
rom:0x65740 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65750 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65760 reloc:MIPS_LO16 symbol:strRebStuff
rom:0x65770 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65780 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65790 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x657A0 reloc:MIPS_LO16 symbol:strRebStuff
rom:0x657CC reloc:MIPS_LO16 symbol:strGnrcStuff
rom:0x65800 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65810 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65820 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65830 reloc:MIPS_LO16 symbol:strRebStuff
rom:0x65840 reloc:MIPS_LO16 symbol:strGnrcStuff
rom:0x65850 reloc:MIPS_LO16 symbol:strRebStuff
rom:0x65860 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65870 reloc:MIPS_LO16 symbol:strGnrcStuff
rom:0x658B0 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x658C0 reloc:MIPS_LO16 symbol:strGnrcStuff
rom:0x658D4 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x658E4 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x658F4 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65914 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65964 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x659DC reloc:MIPS_LO16 symbol:strRebStuff
rom:0x65A30 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65A60 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65A80 reloc:MIPS_LO16 symbol:strImpStuff
rom:0x65A90 reloc:MIPS_LO16 symbol:strRebStuff
rom:0x65AAC reloc:MIPS_LO16 symbol:strRebStuff
```

### How it got to 39
- Started from the build-check fork's C (tier B) and removed every alias: `gGameSettings.unk23` from
  `game_settings.h` (the fork's `gGameSettingsLd` alias and its `D_main_bss_80130B63`; the target's post-loop reads
  are `%lo(gGameSettings + 0x23)`), `gCurrentLevel` from `levels.h` with `enum Level` names, `rs_memset` /
  `loadAnimatedTextureFrames` / `setPoolEntryPhaseAndMarkActive` / `load_hmt_and_hob` / `isHobObjectLoaded` /
  `isCraftAvailableByIdx` / `loadCraftShadowTextures` / `load_model_animation` from their headers (`main/string_utils.h`,
  `animation_phase_pools.h`, `mesh_objects.h`, `level_config.h`, `craft_npc_spawning.h`, `mission_overlay/scripted_actor_effects.h`); `anim` is `f32 *` (the header's `Vec3f`
  parameter), `gConstYardWalkerLightColor` is `f32[3]`; `prefix = ""` replaces the fork's `D_main_8003B830` extern. Local
  declarations: `loadShieldPalette` (defined in main/shield_ripple_npcs.c, no header) and `sprintf`, as other files do.
- Local types: `struct LdDatItem` (dat.h `dat_item_header`, then `s32 unk70` shield-high flag and `u32 unk8C` wingman
  kind) and `struct LdDatList` (`count`, `items`; the first two words of `dat_file_header`, which is how
  `gLevelDat` is used here). The per-subtype "loaded" bytes the troop/shield blocks test are separate
  externs (`gShieldAssetsLoaded/CB/CC/CD/E0` = `gDatSubtypeAssetsLoaded[0x32/0x3B/0x3C/0x3D/0x50]`) because the target
  references them by those names.
- First compile: score 46, same instruction count. Besides the relocations, only the two zeros before the loop were
  swapped: the target sets `anim` (`s3`) to 0 at the top (and the memset's `a1` and `name`/`i*4` copy it), mine set
  `name` (`s0`) first. RTL dumps (`-dsjLg`) showed why: CSE replaces `i` in the duplicated loop-entry test with the
  canonical register of the "0" class, and that register's set then moves down to the test. `make_regs_eqv` only
  makes `name` canonical if it lives longer than `anim`. The fork's dead `name = NULL;` after the lamps switch does
  exactly that; with it the score went 46 -> 39 (relocations only). Orders such as `name = anim = NULL`, both at the
  top, or `name` first all stayed at 46 or got worse (`name` first leaves an `sltu` in the entry test).
- No permuter run (nothing left for it to find).

**Orchestrator (2026-11-30):** the 39 lines above were added to `reloc_addrs.txt`, the tree re-split and the ROM hash re-checked; the draft was then switched on unchanged with `INCLUDE_RODATA(D_main_8003B830)` deleted, and `load_dat_file_assets` (669) MATCHES. The file is all C apart from its padding line.

## Data and bss

Defined `gConstYardWalkerLightColor` (f32[3]). The trailing zero word `D_main_8009FC4C` is padding. OBJECT MATCH.

## Data and bss in C (2026-12-12)

bss 0x70 defined right after `common.h`: `gDatSubtypeAssetsLoaded[0x53]`, `gGroundTroopAnimSlots[8]`, `gTurretFireEnabled[6]`. The `.data` range of this file is not part of this batch.

## Aliases

`gShieldAssetsLoaded` = `gDatSubtypeAssetsLoaded[0x32]`, `gTrooperAssetsLoaded` [0x3B], `gRebelPilotAssetsLoaded` [0x3C], `gCivilianAssetsLoaded` [0x3D], `gBlackSoldierAssetsLoaded` [0x50], `gTrooperShootAnimSlot` = `gGroundTroopAnimSlots[1]`, `gRebelPilotRunAnimSlot` [2], `gCivilianRunAnimSlot` [4], `gBlackSoldierRunAnimSlot` [6], `gRadarDishAimEnabled` = `gTurretFireEnabled[3]`. At the Task 8 flip npc_ground_troops and npc_radar_dish were rewritten to the array elements (`dat_npc_setup.h` now declares `gTurretFireEnabled`).
