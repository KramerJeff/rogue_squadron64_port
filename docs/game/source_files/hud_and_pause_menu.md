
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `initCockpitPartFace` (121): matched unchanged. Local type HudPt (8 bytes). `out` is still `u8 *` with raw
  offsets; there is no C caller yet (handleHUD is asm).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Audit fixes, 2026-11-29

B3 (`updateHudHealthIndicator` reads `var_a1[1]` past `advancedShieldColors`): the data at 0x80109CFC is one table
of 6 `healthIndicatorColors` entries, and the function always blends entry n into n + 1: advanced shield uses
[0]->[1], standard health [1 + k]->[2 + k] for k = 0..2, critical [3]->[4]. The three externs are replaced by one
`extern struct healthIndicatorColors advancedShieldColors[6];` and indices into it. The instructions are
identical; the only difference from build/ref is the relocation symbol (`advancedShieldColors+0x8` /
`+0x18` instead of `standardHealthColors` / `criticalHealthColors`, the same addresses), so `check_func.py`
reports `OBJECT DIFFERS` (score 4, relocations only) until build/ref is re-snapshotted after a full build and hash
check. Optional tidy-up in `symbol_files/mission_overlay.txt`: give `advancedShieldColors` size 0x30 and drop the
two inner labels.

## Depth pass

### updatePauseMenu (788 instructions): MATCH

Ported from the build-check fork (`~/rs64_work/build-check-fork`, b470215) and matched on the first compile once
the fork's byte offsets were mapped onto real fields. Changes from the fork:

- The fork's `PsHud` (raw `u8 pad` + byte-offset fields) became a local `struct PauseScreenHud`, a view of the HUD
  object (`struct func_800C0084_type`) with hud.h's names where they agree. The mini-hob part uses `Mat4x3` for the
  matrix at 0xC94 and the real `struct meshdef1` from `hob.h` at 0xCC4, so `resetMeshFrameStamp(mesh1)` needs no cast.
  Menu tables are `struct PauseMenuEntry { u16 flags; s16 action; s16 arg; }` (6 bytes).
- The `__asm__` aliases for `gMissionMode` / `8010C9E0`, `buildTranslationMat34`,
  `serializeSettingsToSaveAndPersist` and `applyVolumeSettingsToMixer` became the real names, from
  `mission_overlay/mission_flow.h`, `main/math_vec_trig.h` and `main/game_settings_save.h`. Also included: `main/display_list_builder.h`, `main/speech_playback.h`,
  `main/musyx_synth.h` (all with this tree's prototypes; no conflicts, no new warnings).
- `getSpeechPlaybackElapsedTime` has no header declaration; a local prototype matching its definition
  (`s32 (f32 *)`) is used and called with `NULL`.
- The unused `found:` label and the `PS_GET_MENU` macro were dropped (written out as nested ifs).
- `gGameSettingsFlags1` and `gGameSettingsMusicVolume/61/62` stay separate local externs: the target reads them through
  those splat names (they are `gGameSettings.unlockAndSettingsFlags[1]` and the three volume bytes) but writes the
  same fields through `gGameSettings`.

Required oddities (each checked by removing it):
- `cnt = s->inputLatch = 1;` in the B-button "back" branch: without it the dead-looking `addu v0, s3, zero` /
  `addiu s3, zero, 1` pair goes and the score is 37.
- `(u8)` casts on every `evalPauseMenuInputMode` call (target masks with `andi 0xFF`), commented in place.
- `gSceneViClearFlags |= ~0xC;` in the init path is what the target does (`or` with -0xD), probably an original bug.

Header notes for the orchestrator (not changed, worked around with the local view): in `include/hud.h`,
`struct func_800C0084_type` has 0x258 (u8 dim state), 0x25C and 0x260 (f32) buried in `rest01`, 0x7BC..0x7C5
(`u16[4]` + two `u8`) in `rest02`, `current_entry` (0xD68) is signed (`lh` compares), `unkD6C` is a `u8` (save delay),
`unkD78`/`unkD7C` are `f32`, and the comment on `vertices` says 0xD58 where the field is at 0xD48.

### drawPauseMenu (1401 instructions): MATCH

No fork lead (INCLUDE_ASM there too). Written from the m2c draft plus the `.s`, about 30 compile rounds, three
permuter runs (one useful hint). First full draft compiled at score 341; structure fixes took it to 41, then
allocation/scheduling details to 0. `check_func.py` ends in `OBJECT MATCH`.

What it is: the pause-menu layout pass. It builds one text element per menu entry in the HUD object's
`menu_elements[16]` (0x264, stride 0x30), measures them with `layoutFontText`, word-wraps objective
text at 28 columns, then centres the column, links the elements into the render context's UI list, builds the dim
quad's matrix and spins the medal model. Arguments: a render context (`struct PauseRenderCtx`: +0 UI target with
+8 list head / +0x14 height / +0x24 depth, +0xC and +0x10 mesh list heads) and the HUD object.

Types added (all local, in the `.c`): `struct PauseMenuElem` (the 0x30 element; 0x00 is the forward link, 0x04
the back link, the reverse of hud.h's `prev`/`next` names), `PauseMedalObj` (meshdef0_inner at +0xC),
`PauseMedalModel`, `PauseRenderTarget`/`PauseRenderCtx`, `PauseCamera` (Mat4x3 at +0x28 of
`gSceneViewSlots.cam`), `PauseLight` (`gPauseMedalLights`, Vec3f at +0x70, past its 0x58 symbol size).
`struct PauseScreenHud` gained 0x38 `barTexId`, 0x250 `medal`, 0x254 `medalModel`, the element / texture-id /
xy arrays at 0x264 / 0x564 / 0x7C6, and typed `mini_meshdef0` links; `updatePauseMenu` still matches.
`layoutFontText` has no header; a local prototype matching its definition in `main/font_and_player_anim.c` is used.
`gMissionStateCompletedObjectiveFlags/16` stay splat-named externs (the first loop reads them by those names; the second loop reads
`gMissionState.hiddenObjectiveFlags` through `&gMissionState`). The trailing `INCLUDE_RODATA` of
`D_mission_overlay_800A6724` (1.3f, only used here) became a literal; its two garbage padding words
(0xA3C20000, 0x93C20000) are now a `.word` block at the end of the file.

What decided it, in order of score:
- Loop 1 walks the table by pointer (`menu++`) so gcc makes the extra `&menu->action` giv (s4) and spills the
  element-offset giv to the stack, as in the target. Index form: score 341.
- Increment order `n++, menu++` in both loops; `zpos` load written right after `flags = 0x32`.
- Second loop, 0xE case: plain `elem->count--;` then both scans (an explicit `if (--count)` costs a reload).
  0x400 case: `ids = elem->texIds; ids[k] = ...` (stores off one address). A pointer to `&texIds[k]` broke the
  hoisting of `gCurrentLevel * 4` and changed the spill register (t8 -> t7) everywhere.
- `wrap = 27` as a variable initialised at the top: the target compares `slt v0, t8(27), col` with 27
  rematerialised in the reload register.
- The space-search scan is `for (tmp = col; buf[tmp] != '\0'; tmp++) {}`: cse knows `buf[col] == ' '` and drops
  the first test, and the duplicated exit test keeps that loop's own `addiu v1, sp, 24` instead of merging it into
  the hoisted `buf` (s3). A `do`/`while` gave `move v1, s3` (score 1).
- Medal block: one f32 temporary per sine (`s1..s4`), sines taken before the products; the clamp
  `2 * dimFade` reuses `f1`; the flip flag is `n` (s6); `rot[1] + (n ? 0.0f : 180.0f)` (fold distributes it, as the
  target needs); `rotateMat34Y(mesh->mtx, ...)` rather than `m` puts `move a0, s0` in the beqz delay
  slot (permuter find); the light's `sinf` result goes through a block temporary (delay-slot placement of `lui s0`).
- Highlight wobble: one block-local `f32 w` per colour channel (`r = r + w`), so the call precedes the byte load
  and the sum lands in f0.
- Chained `if ((x->next = head) != NULL)` for both list inserts.

Lessons for later giants: a `for` loop whose first test cse can prove (here a scan starting on a known non-zero
byte) leaves no initial test, but its duplicated exit test makes the loop's invariant address a second set of the
pseudo, so loop.c cannot merge it with the other copies; and `rot[1] + (c ? 0.0f : K)` distributed by fold is the
way to get a pre-branch operand load with one merged add.

### handleHUD (1720 instructions): MATCH

No fork lead (INCLUDE_ASM in the fork too; `docs/game/hud_stuff/func_800C0084.c` is an old m2c dump of it). Written in
one go from the `.s` and the m2c draft; first compile scored 741, then structure fixes, then about 40 rounds
(mostly scripted variant runs). No permuter. `check_func.py` ends in `OBJECT MATCH`.

What it is: the HUD NPC handler (`spawnHudNpc` spawns it). msg 1 allocates and builds the 0xF80-byte HUD object
(9 elements, radar, craft health textures, font, weapon icons, cockpit parts, medal model), 2 frees it, 3 updates it
(lives-counter fade, health, pause dim, weapon count digits, radar, screen fade), 4 links the elements into the render
lists, 5 starts the screen fade, 12 resets the lives display.

Types: local `struct HudState` (the whole object: `texIds[0xC]`, `fontTexIds[0x10]`, `barTexIds[2]`, `elems[9]`
at 0x3C, `countXy[2]`/`radarXy[4]`, `colors[9]` at 0x204, radar, fade, medal, `dimState`, `cockpit[7]` at 0xD84).
`struct PauseMenuElem` and `PauseRenderTarget`/`PauseRenderCtx` moved above handleHUD (the target gained `width` at
0x10); `struct UnkRenderTargetObject` too. Local prototypes for `findCockpitModelNode`, `instantiateHobObjectByName`,
`findModelChildNodeByName`, `initializeRadar`, `renderRadarMinimap`, `loadSpriteSheetTextureFrames`, `sprintf`;
`gPrimaryViewCamera` is a local `struct HudCamState *` (mode at +4). New includes: main/main_heap, random_numbers, string_utils, asset_subchunk_loading,
mesh_objects, craft_npc_spawning, mission_overlay/hud_targeting.

What decided it, roughly by score:
- `initHudElement` static inline (9 expansions): e computed first (before the two getBootConfigField calls), x/y as
  `s16` (f32 constants get substituted into `sw zero` stores; the target keeps 0.0 in a register), `hasXy = xy !=
  NULL;` as its own statement (else a branch, not sltu), colour stores through `hud->colors[idx]` (gives the
  `addiu vN, s2, idx*4` + 0x204 offsets). 741 -> 131.
- `probeNumberedAssetFilename` and `setCockpitPartTexture` are expanded inline: static inline copies before
  handleHUD. Making the originals `inline` does inline them, but their deferred out-of-line copies are then emitted
  after `fake_func_800C41AC`'s asm (and in first-declaration order), so the copies are the way. The probe body sets
  `var_a0 = 0;` before `var_s0 = arg0;` (delay-slot order in the expansions); the out-of-line one now reads the same
  and still matches.
- One `s32 i` for every probe result, the radar xy loop, the weapon count in msg 3 and the draw loop in msg 4: the
  target keeps all of them in s3, and splitting any of them changes the global allocation order. 124 -> 50.
- Unused strings `"gnrc_stuff/r_logo"` and `""` sit in the target's .rodata between the used ones: dead stores
  `name = "...";` at those points.
- `fontTexIds[n]` sub-array (`lhu 24(v0)` indexing), `radarXy[i]` loop, msg 12 texIds statement first, `u16 step`.
- `linkNpcIntoChain(gNpcCategoryHeadHud[0], self)`: the symbol is element [11] of the NPC slot pool; read as an
  array element (MEM_IN_STRUCT) the load is no longer scheduled above the preceding `barTexIds[1]` store.
- `if ((hud->elems[4].count = (i < 10) ? 1 : 2) == 1)`: the assignment in the test gives the reload + `andi 0xffff`.
- The draw-loop switch: case order 1, 4/5/6, 2/3/7/8, 0, default, and in case 4/5/6
  `idx = i; if (!drawn) break; goto noDraw;` with `noDraw:` on case 0. Every if/else or ?: form there either inverts
  the drawn branch (score 5) or lets jump2 cross-jump case 0 into that arm and default into case 2 (score 38); the
  goto keeps case 0's block as the shared target as in the target.

Lessons for later giants:
- Strings in .rodata that nothing references are dead stores of string literals (`name = "x";`): gcc 2.8 outputs the
  literal at expansion even though the insn is deleted.
- Non-static `inline` functions are output at the end of the file in first-declaration order, after any top-level
  `INCLUDE_ASM` blocks (fake_func padding) - use static inline copies when the originals must stay in place.
- A u16 field compared right after a store with `lhu` + `andi 0xffff` is `if ((s->f = expr) == k)`.
- A constant float argument to an inline whose value the target keeps in a register: make the parameter an integer
  type (`s16`) so the inliner cannot substitute the constant into the stores.

Process note: I once ran `python3 --version` from Git Bash on the Windows side by mistake (output hidden; it may
have opened the Store page).

NEEDS ORCHESTRATOR: `include/mission_overlay/hud_and_pause_menu.h` declares `handleHUD(..., s32, ...)`; the definition takes a
u16 message (npc_update), worked around with `switch ((u16)msg)`. Nothing else outside the file.

**Orchestrator (2026-11-30):** `handleHUD` now takes `u16 msg` in its definition and in `hud_and_pause_menu.h`; the `(u16)` cast in its switch is gone and its three including files still match.

## Phase 4 trick cleanup, 2026-12-06

- `updateHudHealthIndicator`: the locals `permuter` / `magic` are renamed `flashPhase` / `flashPulse`.
- `evalPauseMenuInputMode`: the "!! NOTE !!" comment now says what the modern-asn64 fix was (commit 05c9860).
- Final: `13 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## Data and bss

Defined the asset path tables (with string literals), ring/symbol colours, `advancedShieldColors[6]`, `missionObjectiveTextIds`, pad `D_mission_overlay_80109D7C`, `missionObjectiveSpeechIds[84]`, the four pause menu tables, `gPauseMedalLights`, pad `D_mission_overlay_80109FD4`. Removed 13 `INCLUDE_RODATA` lines. `struct PauseMenuEntry` moved up and `struct PauseLight` redefined as two 0x58 `PauseLightNode`s; code now uses `gPauseMedalLights.second.dir` (the old `dir` at +0x70 was inside the second light).

## Aliases

- `standardHealthColors` = `advancedShieldColors[1]`
- `criticalHealthColors` = `advancedShieldColors[3]`
- `D_mission_overlay_80109F7C` = `gPauseMedalLights.second`
