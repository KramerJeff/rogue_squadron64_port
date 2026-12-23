
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `playerAwingFireBlaster` (124): matched unchanged. Local types ImpactObj, ImpactAux, ImpV3. Its strings and
  floats come from literals.
- Tier B functions were not attempted.

## Legitimacy fixes

`findLockOnTarget` / `acquireLockOnTarget` parameter types corrected; prototype in `mission_overlay/player_awing.h`. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`D_main_bss_80137DBC` is gone from the C: every use is now `gPlayers[i].inner` with the real `struct inner_player_struct` (the local views of it are deleted), and the store that indexed before the array is `gPlayers[i].unk002`. The only differences left are relocation names (same address).

`reloc_addrs.txt` lines needed (check_func shows a name-only DIFF until they are added):

```
rom:0xB73D8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB73DC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

## Depth pass

Worker d0b64c0. All four assigned functions are now C. `acquireLockOnTarget` is `MATCH`; the other three have
identical instructions and differ only in relocation names (`D_main_bss_80137DBC` vs `gPlayers+0x4`). That counts
as solved, so they stay as C. The file is `OBJECT DIFFERS` until `reloc_addrs.txt` gets the lines below and the asm is
re-split.

- `acquireLockOnTarget` (250): matched. Local types `LockV3` / `LockFrame` (pos, dir and up vectors of the craft frame).
  The last parameter is a `u8` (read with `lbu 0xCB(sp)`), so the local `s32` prototype after `findLockOnTarget` is
  deleted. Three things fixed it: `arg3 *= 1.1f` reuses the parameter for the max range (fs4), the up-vector side
  test is a `switch (arg6)` (the target's two `vec3Dot` calls share one `bc1t`), and the slot-type list is walked by
  index (`gLockOnTargetCategories[i]`), not with a pointer, which put the list pointer in s2 and arg0 in s3.
- `playerAwingUpdate` (279): copied from `playerVwingUpdate` (player_vwing). Differences: `rs_malloc(0x4C)`, `"awing"`,
  `destroySceneNpcsAndUnlink` comes before `stopPlayerRumblePattern`, `allocateCraftShadow(0.125f, 0.125f, 0)`
  has no `gGameSettingsCheatCodeFlags` branch, and case 4 has no scale branch. The 2.0f literal is the last one in the file,
  so the `D_mission_overlay_800A5B14` `INCLUDE_RODATA` is replaced by `const u32 rodata_pad_0B64C0[] = {0x93C20000,
  0x24430001}`, the two padding words after it.
- `playerAwingUpdateFlight` (561): thrust and brake speed control (`p->unk0CC[7..10]`), `updatePlayerCraftPhysics`,
  `setCameraFollowDistances`, then poses four trail nodes with `rotateMat34Y`. It matched on the first
  try with a `static inline poseAwingTrailNode(obj, node, angle)`: the clear / pivot / scale / quat / rotate / pos
  sequence, the same shape as `rotateWingNodes` in cinematic_overlay/cutscene_player.
  `gPlayerCraftMatrices` is a local view of stride 0x2A0 (`gPlayers[i].inner.unk250`) so that its relocation name is
  kept.
- `playerAwingUpdateWeapons` (512): blaster fire (two-shot `fire_mode == 1` or alternating), missile HUD, lock-on
  with `acquireLockOnTarget(..., 10, 0.9659258, 15, 0)`, the target angles in the local frame, smoothing at 21 deg/s,
  then `poseAwingNode` (the same inline with `rotateMat34X`) for the two wing nodes. The new `AwingState`
  struct covers 0x00-0x48. The zero stores are a chained assignment (`a = b = c = 0.0f`, through a register, not
  `sw zero`).
  One difference was left after that: we kept `&sp98` in s1 across the calls, where the target recomputes
  `addiu a1,sp,0x98`. The cause is cse's skip-blocks. It skips the plain `if (cockpit view == 3) { pos += fwd * k }`
  block and then CSEs the address from the `acquireLockOnTarget` call to `transformVec3ByMat34`. These did not
  change it: `goto`/`else` layouts of the zero block, an if/else with duplicated zero blocks, a `do {} while (0)`
  body, a `switch` with one case, an inline add helper, an unused label. The permuter (run 1, score 10, which is the
  relocation names only) found the fix that is used here: the body is written twice under `if (arg0 != NULL)`. This
  gives the block a label at cse time, so cse does not skip it; jump2 merges the arms, so no code is added. It is
  commented in the source.

Shared prototypes used here and declared locally (not in any header): `fireSecondaryWeapon`,
`updatePlayerCraftPhysics`, `setCameraFollowDistances`, `instantiateHobObjectByName`, `handlePlayerCraftHit`,
`updatePlayerHudFrame`, `attached3DSoundEmitterNpcHandler`, `attachedMeshOverlayNpcHandler`,
`transformMeshPartIntoWorld`, `revalidateNpcSlotIterator`.

`reloc_addrs.txt` lines needed. Until they are added, each of these functions shows a name-only DIFF:

```
rom:0xB6760 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB677C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB75E0 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB75E4 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB7E20 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB7E24 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB7F84 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB7F88 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB7FF0 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB7FF4 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB8078 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB807C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB80C0 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB80C4 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

(`playerAwingInit`, still in asm, has the same pair at 0xB64E0 / 0xB64E4.)

## Depth pass 2 (2026-12-03)

- `playerAwingInit` (163): matched on the first compile from the build-check fork's version. Its byte offsets map
  onto `struct inner_player_struct` (`p = &gPlayers[arg1].inner`; 0xC0/0xC4 `currentHealth`/`maxHealth`,
  0xCC + 4n `unk0CC[n]`, 0x158 `blaster_to_fire`, 0x160/0x170 `unk160[]`/`unk170[]`, 0x180 `unk180.flags`), the
  `awLookupMat` `__asm__` alias became `findMeshInstanceNodeByName` (local prototype, as in player_vwing) and the
  `D_main_bss_80137DBC` alias became `gPlayers[i].inner`. The fork's 15 named float locals (a..o) are what put the
  constants in fs0-fs5 and load them all up front in the target's order; the literals 20/60/5/50/0.4 stay at their
  stores. The `gPlayers + 0x4` relocation pair already matches in the current split. File is `OBJECT MATCH`; every
  function but the `fake_func` padding is now C.

## Data and bss

Defined: gAwingShotScale, gAwingCraftAnimEntries[6], gAwingCraftAnimList, gLockOnTargetCategories u16[6], gAwingCockpitBlasterOffsets f32[2][3], gAwingUnitNegY, gAwingUnitX. Local CraftAnimEntry/CraftAnimList structs. 

### Aliases
- gAwingCockpitBlasterOffsetZ = gAwingCockpitBlasterOffsets[0][2] (offset 8; uses rewritten, still matches).

INCLUDE_RODATA removed: strAwingGlwb, Glwa, Trl2. Strings in the craft anim table are literals now; their INCLUDE_RODATA lines are gone. check_func.py prints a .data first-difference PROBLEM and 'symbol str...: other objects reference it' because the target relocation names the string symbol while ours names .rodata+offset (tool gap, not a code difference). Checked by hand: rodata size and bytes match, and every string reloc offset equals the original symbol's offset in build/ref.
