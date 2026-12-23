# menu_overlay/menu_screens

## Port from build-check

Source: fork `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. 36 of the 37 tier A functions
match under gcc 2.8.1 -O2 (the file's default). `check_func.py` ends in `OBJECT MATCH` (62 matched in C, 27 asm).

### What it took

- Most functions matched after replacing the fork's symbol aliases and raw offsets with our types.
- `struct UnkMenuView` (size 0xF8) is the menu list used by the craft select, settings and account functions:
  `text[8]` +0x08, `kind[8]` +0x28, `pos[9]` +0x30 (s16 pairs; cast to u16 when read), `scale[8]` +0x54,
  `entry[8]` +0x74, `count` +0x95, `baseY` +0x96, `animX` +0xB0, `animY` +0xD0.
- `UnkMaterialTextureEffectSlot`: `unk18` and `unk44` are f32 (were s32). `resetMenuSaveSlots`
  still matches.
- `drawSaveSlotLogos` uses `fabsfAsm`.
- `layoutDropShadowSprites` needs a prototype in the caller; without one the 0.0f is passed as a double.
- `placeLetterWheelGlyph` calls `getGlyphWidth` through an s16-returning pointer cast. The target
  sign-extends the result; the definition in main/font_and_player_anim returns u8.
- The old `scaleEmblemShadowSprite` draft is gone; the ported version matches.
- Deleted the `INCLUDE_RODATA` lines for `D_menu_overlay_800A7354` and `800A737C` (the two array initialisers in
  `setLegalScreenText` emit them).

### Not matched: runEraseAccountConfirm (draft, score 10)

All 390 instructions match. The only differences are relocation names. The target reaches the confirm count as
`gEraseConfirmStep + 0x1` with its own `%hi/%lo` pair at every access. Any C spelled as an offset from
`gEraseConfirmStep` (struct, array, `*(&x + 1)`) makes gcc share one base register (score 29-32). With a
separate `extern u8 gEraseConfirmCount` the code is identical, so the original used two separate variables.
To unblock: add `gEraseConfirmCount = 0x800CEF31;` to `symbol_files/menu_overlay.txt`, re-split, re-snapshot,
then enable the draft. No other function in this file's asm references `gEraseConfirmStep`.

### Matching artifacts kept (all defined behaviour unless noted)

- `allocControllerLabelLines`: a dead `0.0f` store at quad+8, overwritten on the next line (needed).
- `updateScreenWipeMesh`: `colX += 0.0f` (needed).
- `placeLetterWheelGlyph`, `drawControllerModel`: `do { } while (0)` blocks.
- `updateSaveSlotImages`: a `found:` label inside the switch, reached by `goto` from `case 0`.
- Calls through casted function pointers, which are not strictly conforming C: `setEchoConfigIfSynthActive` (three
  `cueMenuScreenAudio*` functions pass an argument to a `void(void)` function) and `getGlyphWidth`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Second pass (b11b970)

Matched (4): createEmblemShadowSprites (76), loadRogueLogoModels (85), drawHelmetModel (162), initMainMenuGraphics (165).
Drafts (5): createMissionResultBanner score 5, readAccountForSelectionScreen score 51, allocLetterWheel score 102,
drawRogueLogoModel score 23, updateCreditsText score 5. Each sits under its `INCLUDE_ASM` in the standard
`#if 0 // NON_MATCHING` shape and compiles when enabled (scores are from the last compile).

### Matched
- `createEmblemShadowSprites`: the old `#if 0` draft was already text-identical. The blocker was rodata: `strMenuMedalSh` is
  also used by `runCreditsScreen` and `runConcertHallScreen`. Fix: keep the `INCLUDE_RODATA(strMenuMedalSh)` line,
  use `extern char strMenuMedalSh[]` in C, and let the compiler emit only `"rebel_sh"` (it lands at 800A6FC0 as needed).
- `loadRogueLogoModels`: the odd loop (`bgtz v1` re-test when `arg0 == 0`) is `for (i = 0; i < (arg0 ? 3 : 1); i++)` with
  `u8 i`. `do/while` and `(arg0 && i < 3) || i == 0` forms give the wrong branch layout. The node returned by
  `findModelChildNodeByName` is stored in `gRogueLogoWindowNode` and `node->mesh` is the first word.
  The array `gRogueLogoModels[]` must be indexed in the loop (not hoisted through a local pointer).
- `drawHelmetModel`: same matrix-copy/list-link block as `drawControllerModel`, in two loops
  (`1 - i`, then `3 - i`). The 0x401A826B constant in `translateMat34` needs the literal `2.41421f` (not 2.4142135).
- `initMainMenuGraphics`: needs `UnkMenuRenderCtx` (moved up in the file). The `createTypewriterText`
  call passes s16 values (-0xC8, -0x80, 0xB4), so it goes through the same s16-view function-pointer cast as in
  `menu_overlay/bridge_level_select.c`.

### Drafts: what differs
- `createMissionResultBanner`: the target holds the texture-element pointer in a second register (`move a0,v0`, used for the
  alpha `sb`) and schedules that store after the `scales[]` address calc. Tried a second local, moving the store, temps
  for width/height. The `D_menu_overlay_800A6FF8` / `800A7008` tables are the two local initialised arrays
  (`char *names[4]`, `f32 scales[4]`); the draft is written for that, so when it is enabled delete those two
  `INCLUDE_RODATA` lines (strings `strMenuTy*` stay, they are `extern`ed).
- `readAccountForSelectionScreen`: structure and instruction count are right. The target keeps `fp = gMenuSaveSlots + 0x10`
  in a register derived from the slot pointer; gcc folds it into `%hi/%lo(gMenuSaveSlots+0x10)` and then
  indexes the slot with -16 offsets. This function needs `UnkMaterialTextureEffectSlot` and `UnkFourBytes` earlier in the
  file, so those two structs (and the `gMenuSaveSlots` extern) were moved above it. The draft is inside `#if 0`, the moved structs are live.
- `allocLetterWheel`: all 176 instructions present. The target schedules the header constants (0x06C6000B,
  0x06D6000B, 0x0E0C9345, 4096, loop seeds) before the loop-seed `li`s and uses t3/t2 for the colour copies.
  Loop index must be `s32 i`, with `placeLetterWheelGlyph(ctx, i, 1.0f); i++;`.
- `drawRogueLogoModel`: target keeps `sinf(arg2/39)` / `sinf(arg2/47)` in a callee-saved reg and multiplies by 2.5f
  after the second `sinf` call. Every source form tried multiplies right after the first call. The head-of-list temp
  (`head = arg0->head`) was needed for the delay-slot store. `-0.099999994f` is the literal for 0xBDCCCCCC.
- `updateCreditsText`: everything matches except the float to u32 conversion of `unkC * arg1 * 254.0f`: the
  target converts into a2 and then `move s2,a2`; we convert straight into s2. Tried s32/u32/u8 key, a float temp, the
  inline expression in the loop (worse). Switch layout, fall-through from case 0 into case 1, the `unk8 -= arg2` form in
  case 2 and `while (*arg0->unk0++ != 0x7E)` in case 4 all matter.

### Header notes
- `main/font_and_player_anim.h`: `createTypewriterText` should be `(u16, s8, u16, s16, s16, s16, f32)` (see the AUDIT note
  in bridge_level_select.c); this file now has a second cast call.
- Moved within the file (declaration only): `struct UnkMenuMat`, `UnkMenuRenderCtx`, `UnkFourBytes`,
  `UnkMaterialTextureEffectSlot` (+extern). New local prototypes: `placeLetterWheelGlyph`,
  `resetLetterWheel` (inside the draft), `layoutNextCreditsPage` / `scrollCreditsPage`,
  `allocCreditsLineBuffers`, `computeEnvMapUvs` (declared in resource_tracking.c only, not in a header).

## Permuter pass (2026-11-29)

- `updateCreditsText`: MATCH. `key` declared `u16` (the callee takes `u8`; u32/u8/s32 were tried before)
  gives the target's convert-into-a2-then-`move s2,a2`. The permuter's two alias temps were not needed.
- Improved, not matching: `readAccountForSelectionScreen` (1445 -> 640), `drawRogueLogoModel` (1395 -> 670),
  `allocLetterWheel` (3315 -> 1740), `createMissionResultBanner` (360 -> 330).

## Depth pass 2 (2026-11-29)

All six assigned functions match; `check_func.py` ends in `OBJECT MATCH` (74 matched in C, 15 asm). No permuter
candidate was needed for any of them (one 900 s run on `crossfadeMenuTitle` stayed at its base score and
was stopped once the hand fix matched).

- `createMissionResultBanner` (115): MATCH. No `e` local at all: assign the call result straight to
  `gMissionResultBanner` and do every store through the global. CSE then keeps the value in two pseudos (`v0` for
  the flags/rgba copy, `a0` for the alpha `sb`), which is the target's `move a0,v0`. That alone gave score 2; the
  last difference (`addiu v1,sp,64` order) went away by writing `scales[arg0]` in place twice instead of through
  `p = &scales[arg0]` (`arg0 + scales` and moving the `p` assignment did nothing). The two `INCLUDE_RODATA` lines
  for the local array initialisers (`D_menu_overlay_800A6FF8`, `800A7008`) are deleted.
- `drawRogueLogoModel` (173): MATCH. Three changes: (1) `s67 = sinf(arg2 / 67.0f)` and
  `s53 = sinf(arg2 / 53.0f)` as their own statements, so both calls of each rotation run before the multiplies
  (writing the whole thing as one expression does not do this; gcc does not pre-expand the calls); this also puts
  `67.0f` before `2.5f` in `.rodata`, as in the target. (2) `temp_fv0 = sinf(temp_fs0); VWL->x = temp_fv0;`, which
  keeps the `lui/addiu` of `gRogueLogoLight` after the first call. (3) The list head as
  `gRogueLogoModels[0]->link.next = head = arg0->head;` (from the permuter's candidate); a separate
  `head = arg0->head;` loads in the wrong order, and testing `link.next` reloads it.
- `readAccountForSelectionScreen` (130): MATCH. The old draft hand-wrote the strength-reduced loop (`slot++`,
  `off`, `off5`, `np`, `fp`). The original indexes everything: `gMenuSaveSlots[i].field`,
  `gMenuSaveSlots[i].name` and `i * 20` for the `copyTextureContextTiles` argument, with the
  `unk18`/`unk1C` stores before `i++`. Loop optimisation then makes exactly the target's registers (`s1` slot giv,
  `s4` = `i*0x48`, `s8` = base+0x10 as an invariant, `mask` spilled to the stack). The RTL dumps (`-dL -dt -dg`,
  run on a private copy) showed why the hand-reduced draft could not work: an explicit `slot` biv gets its
  address givs rebased to slot+28, and `fp` gets no hard register so reload rematerialises the constant.
  `UnkMaterialTextureEffectSlot.pad10[4]` is now `name[4]` (the 3-letter account name and NUL); nothing else in
  the file used `pad10` of this struct.
- `computeScaledEnvMapUvs` (223): MATCH as written. It is the same source as
  `computeEnvMapReflectionUvs` in `cinematic_overlay/cutscene_player.c`; that function, its `EnvMapMesh` /
  `EnvMapGroupList` structs and the two cache arrays (here `gMedalNormalCacheIds` u16[64] and
  `gMedalNormalCache` Vec3f[64]) were copied with the names changed.
- `crossfadeMenuTitle` (221): MATCH. `arg0` is `struct UnkMenuView *` (`unkA4` fade value,
  `unkAC` label text). Written directly, everything matched except `move s0,v0` scheduled before `li a0,5` after
  each `getFontTextElement` call (score 4). A copy through a `void *` temp and an `s16` local for the y value
  did nothing. A `static inline setFalconLabelPair(view, a, b)` that does the lookup and both
  `setFontText` calls matches; it is used for both label pairs.
- `drawMedalModel` (226): MATCH. Same shape as `drawRogueLogoModel` plus
  `drawControllerModel` (the matrix copy and list-link block in `do { } while (0)`, `s32 i` with an
  `(i & 0xFF) < 3` test). Needs a prototype for `computeScaledEnvMapUvs` above it (it is defined later in the
  file; without one the `f32` is passed as a double). `arg1 * 1.54f` must go into its own variable: reusing the
  `t` of `arg2 / 45.0f` spills `arg1` to the stack as well as `arg3`. The light at `gMedalLight` is
  reached through a local view struct, `UnkMenuSceneLight` (`dir0` at +0x18, `dir1` at +0x70).

New in the file: `UnkMenuSceneLight`, `EnvMapGroupList`, `EnvMapMesh` (copies of the cinematic_overlay ones),
externs `gMedalNormalCacheIds` / `800CFB10`, a forward prototype of `computeScaledEnvMapUvs`, and the
`setFalconLabelPair` inline. Nothing outside the file needs to change. Possible clean-up for the orchestrator:
`computeScaledEnvMapUvs` and `cinematic_overlay`'s `computeEnvMapReflectionUvs` are one function
compiled into two overlays, so their structs could live in a shared header.

Note for the orchestrator: the session scratchpad directory is shared between workers. A helper script I wrote
there was overwritten by another worker's script with the same name, so I kept everything in `~/rs64_work/menu_screens/`.
- Orchestrator follow-up: the light at `gMedalLight` was reached through a second struct view
  (`UnkMenuSceneLight` cast). The two direction vectors are now fields `dir0` (0x18) and `dir1` (0x70) of
  `struct UnkMenuObjColor`, which `setMedalLightColors` already uses, so `drawMedalModel` uses plain
  field accesses. Still `OBJECT MATCH`.

## Depth pass (2026-11-30)

Four of the five assigned functions match; `check_func.py` ends in `OBJECT MATCH` (78 matched in C, 11 asm).
`allocLetterWheel` stays a draft, unchanged at score 102. Only one permuter candidate was used, for
`runLegalScreen`. A 15-minute run on `scrollCreditsPage` produced nothing usable, and a hand fix
matched it.

The main lesson, which applies to every `run*Screen` loop in this overlay: **sched1 (the pass before register allocation)
moves pseudo sets across calls.** Where a `move sN,...` or `li` of a variable's initial value sits in the target
decides where the statement goes in the source. It is not always "right after the previous call". The RTL dumps
(`cc1n64 -dS -dL -dl -dg` on a private copy) showed both effects:
- The initial `done = 0; state = 0;` of `runCreditsScreen` sit in the target between the argument setup of
  `loadBackdropTextureContext` and the loop-invariant hoists. They are written just before the loop, after
  `allocCreditsState`, and sched1 moves them up there.
- A zero that the target puts in the delay slot of the first `jal` is assigned in the source *after* that call.
  reorg pulls it back into the slot, and the prologue `sw sN` order shows which way round it is.

### Matched
- `scrollCreditsPage` (300): the scrolling-credits text layout. `struct UnkMenuContent` now spells out
  0x16..0x60: `char *unk18, *unk1C, *unk20[14]; f32 unk58, unk5C`. `updateCreditsText` still matches. Needed:
  - A `while (!done)` loop with `c = *p++; if (c == 0) break;` as the first statement. A do-while gets its exit test
    duplicated at the bottom.
  - `line = 0;` *before* `y += getFontLineHeight(9) * 0.5f;`. The constant then lives across the call, so `line`
    gets `s0` and the constant 1 is left with caller-saved `t0`, as in the target. sched1 sinks the move below the call.
  - `visible = 1` after the `if (!started) {...}` block. Otherwise CSE copies the 1 into `started`.
  - `u8 done` declared before `u8 started` (this swaps s7/s8).
  - `count = count + 1; nshown = count;`, with `nshown = 2;` written before `count = 2;`. This makes `count` win `s2`
    over `arg0`; the allocation priorities were 0.162 against 0.163. `nshown` has no hard register and lives at sp+0xBF.
- `runCreditsScreen` (302): `u32 state` gives the target's `beq 1 / beqz / beq 2` switch tree. `u8` adds an
  `andi`, and `s32` adds a range test. `u8 done` (so CSE writes `move s6,s5`), and `done = 0; state = 0;` placed just
  before the loop (see above). `state = 2;` comes *after* `startScreenFade(...)`, and reorg fills the
  call's delay slot with it. `gCreditsFinished` is now `extern u8` (`lbu` in the target); it is declared once,
  above this function.
- `runLegalScreen` (346): the mempak model viewer. The mesh object is a `struct UnkVwingTrailObj`, with the
  matrix at +0x28 (`VWING_MAT_OF(obj)` macro, new) and the link at +0xC. The list head is
  `gMenuCameraSetup.unk00`. The difficult part was loop-invariant motion: written plainly, `obj+0x28` and the
  constant 1 get hoisted into s3/s8 (an extra saved register). The permuter's candidate showed the fix: case 0 passes
  `(u32)(fade * 254.0f)` in place, and case 2 goes through `s = fade; s = s * 254.0f;`. That changes the movable
  list, and loop.c then leaves both in the loop. The list-link code sits in `do { } while (0)` after
  `node = &obj->link;`, which puts `addiu v1,s1,12` ahead of the head load. `done = 0` comes after
  `initMenuScreenCameraViewport()`. Tried without success, to stop the hoisting:
  - a user variable `m`, also computed from `node`;
  - an inline helper for the matrix block;
  - `do { } while (0)` around the matrix calls.
  A small test showed that gcc 2.8.1 hoists even a conditionally set user variable.
- `drawConcertHallBackdropCraft` (369): the backdrop craft preview. The header part is the same as `initCutsceneRenderMsg`
  in `cinematic_overlay/cutscene_player.c`; local copies of its structs are `MenuDispatchCtx` and `MenuListNode`.
  `struct UnkMenuBackdropState` is now typed and moved up: `unk4/unk8/unkC` f32, `unk10` object, `unk14` anim state,
  `unk18` DAT node. `UnkMenuBackdropAsset` is `{path, name, scale, yoff}`, and `initMenuBackdropAndPickRandom` now
  reads `.path` (offset 0, unchanged code). Needed: `m = VWING_MAT_OF(arg1->unk10)` as a local; the chained
  `->link.next = head = *arg0` form; `arg1->unk1 += (u8)((rand() & 1) + 1);`, where the cast keeps the rand term ahead
  of the `lbu`.
  `struct AnimTexState` is declared locally with only its first two fields (the full definition is in main/resource_tracking.c).

### Not matched: allocLetterWheel (draft, unchanged at score 102)
I tried rewriting it with a typed 0x1504-byte context struct and indexed `front[i]` / `back[i]` arrays (also as one
`ent[2][29]`). loop.c then strength-reduces both entries to a single pointer biv off ctx, which scored 207. The target
has two separate *integer* offset givs (`fp` = 0x170+0x38i, and a spilled 0x7C8+0x38i) added to ctx every iteration.
That fits the draft's explicit `off` / `sp14` offsets better than plain indexing. I restored the draft unchanged.

### New in the file
- Structs: `UnkMenuBackdropAsset` and `UnkMenuBackdropState` (moved and typed), `AnimTexState` (first two fields),
  `MenuDispatchCtx`, `MenuListNode`.
- Macro: `VWING_MAT_OF`.
- Externs: `gMenuSongHandle`, `800CF108`, `800CFF40`, `800CFE40`, `800CFE90`, `800CFEF0`, `strMenuImpShuttle`.
- Includes: `main/snd_file_parsing.h`, `main/song_sequencer.h`, `main/controller_si_polling.h`, `menu_overlay/menu_init_and_unlocks.h`, `main/video_scheduler.h`, `main/debris_npcs.h`.
- Local prototypes: `freeCreditsLineBuffers`, `allocCreditsState`, `cueMenuScreenAudioC`,
  `initMenuScreenRenderContext`, `initMenuScreenCameraViewport`, `setLegalScreenText`,
  `allocAndSetupModelInstance` (`s32` → `void *`, as in main/resource_tracking.c), `updateCraftEnvMapAndEngineFlicker`,
  `composeInterpolatedNodeMatrices` (defined in menu_overlay/hangar_scene.c; no header declares it).

Nothing outside the file needs to change.

Orchestrator cleanup after this pass (2026-11-30): the `VWL` macro, which cast `gRogueLogoLight` to a
second struct type (`UnkVwingLight`), is gone; drawRogueLogoModel now writes `gRogueLogoLight.dir1`
(the same offset, 0x70, in `UnkMenuObjColor`, whose definition moved up). `UnkVwingTrailObj` gained its model
matrix as a real field (`Mat4x3 mat` at 0x28), so `VWING_MAT` / `VWING_MAT_OF` are field accesses instead of
`(u8 *)p + 0x28` arithmetic. The file still ends in `OBJECT MATCH`.

## Depth pass 3 (2026-11-30)

Four functions match: layoutNextCreditsPage, updateLetterWheel, postLevelStatScreen and
allocLetterWheel (the old score-102 draft, now rewritten on a typed struct). Two new drafts: updateMenuPerFrame
(score 18) and runMissionResultsScreen (score 1, blocked outside the file). `check_func.py` ends in
`OBJECT MATCH` (82 matched in C, 7 asm). No permuter candidate was used: two 900 s runs on updateMenuPerFrame found
nothing usable, and a run on allocLetterWheel was stopped when a hand fix matched.

### Matched
- `layoutNextCreditsPage` (447): the credits-page parser (`#s`, `#p`, `#g`, `#e`, `#l/#r/#c`, `#q`, `#m`, `##N`).
  - The cursor reads after a command letter are `c = *arg0->unk0++;` (the separator, read into `c` and then dead)
    followed by `x = *arg0->unk0++ - '0';`. A used post-increment is expanded with the cursor incremented in place
    in one register. A bare `arg0->unk0++;` statement becomes a pre-increment, and combine then folds both steps
    into `lbu 1(v0)` / `addiu v0,v0,2`. `*++arg0->unk0`, do-while(0) and pointer locals all fold the same way.
  - The `##N` number loop is `for (;;) { u8 d; c = *arg0->unk0++; d = c - '0'; if (d >= 10) break; ... }`. The
    block-scoped `d` (a block note in the exit test) stops jump.c from copying the exit test to the bottom. Reading
    into the shared `u8 c` gives `c` the target's a0.
  - `s32 style = 0;` is declared before the `scales[16]` initialiser (a block-copy loop), so CSE cannot reuse its zero.
  - `if (line != 0) { if (line != -1) ...` is nested, because `line == 0 || line == -1` folds into one range test.
  - The minimum is `b = e->ypos; minY = (minY < b) ? minY : b;`.
  - The target uses `scaleFontTextAboutCenter`'s f0 (the y offset it applied) as a return value, so the call goes
    through an `f32 (*)(u16, u16, f32)` cast. `main/font_and_player_anim.h` declares the function `void` (see below).
  - `UnkMenuContent.unk4` is now `u8 *` (the restart pointer). The `D_menu_overlay_800A70F4` INCLUDE_RODATA (the
    scales initialiser) is deleted.
- `updateLetterWheel` (490): the T16 preview's roll/snap control. New typed structs replace byte offsets:
  `NabooT16Ctx` (0x1504 bytes: two list nodes, two matrices, two `NabooT16Mesh` headers, two `NabooT16Group`s,
  `front[29]` / `back[29]` `NabooT16Entry`, `verts[116]`, `normals[29]`, then rollVel/angle/timer/height/pitch/slot),
  `NabooListNode`, and `NabooLight` for `gLetterWheelLight`.
  - The fade loop needs pointer locals (`e = &ctx->front[i]; ... e = &ctx->back[i];`), which give the target's two
    integer offset givs added to ctx on each pass. Indexing `ctx->front[i].c24.a` directly lets loop.c fold both
    arrays into one pointer biv, with an end-pointer test.
  - The snap test is `if ((a < t) ? (t - a < 0.5f) : (a - t < 0.5f))`: two compares and two 0.5 literals, as in the
    target. if/else merges them.
  - Both list inserts are `do { } while (0)` blocks. Both abs.s use `fabsfAsm`. 0x3ED41358 is `0.41421008f`.
- `postLevelStatScreen` (681): the post-mission stats page. It adds `#include "menu_overlay/medals_and_rank.h"` and
  `"mission_state.h"`, and deletes the INCLUDE_RODATA lines for the two local-array initialisers
  (`D_menu_overlay_800A7038`, `800A7040`). `calculatePlayerRank` takes `extern u8 gMissionStateMedalPerLevel[]`
  (= `gMissionState.medalPerLevel`), because the target's relocation names that symbol.
  - The text ternaries put a call in each arm: `(level == 16) ? getGameOrFrontText(0xC5) : getGameOrFrontText(0xC4)`,
    and the same for the lives text and the rank text. Cross-jumping merges the two jals into the target's layout. A
    ternary inside the argument becomes "set, then conditional overwrite" in jump.c, and CSE skips that block and
    keeps `(u8)level` and 16 in saved registers across the calls (seen in a `-dj -ds` dump).
  - `u8 next` is written as a ternary. `if (failed) unlock = NULL; else unlock = generateUnlockString(level);` gives a
    real join; the `unlock = NULL; if (!failed)` form lets CSE keep `&gMissionState` alive.
  - Other forms that matter: `sprintf(buf + strlen(buf), ...)` written nested; `(rank != oldRank) ? ... : ...`;
    `len2 = 0;` before `len = 0;`; `getGameOrFrontText(missionResultTextIds[failed])` twice;
    `if (lives <= 0 || !failed) buf[0] = 0; else sprintf(...)`.
- `allocLetterWheel` (176): rewritten on `NabooT16Ctx`, with `e0 = &ctx->front[i]; e1 = &ctx->back[i];`. This
  gives the int givs that depth pass 1 could not get by plain indexing. Two orders decided the rest:
  - The header store order is `mesh0, mesh1, meshA.group, meshA.{verts,numVerts,normals,numNormals,flags},
    meshB.group, meshB.{...}, groupA.entries, groupA.count, groupB.entries, groupB.count`. sched then emits the
    stores in the target's order, and the verts/normals/116/29 temporaries get a2/a1/a0/v1.
  - In the loop, the first entry's stores go `unk00, unk04, unk08`. With `unk00, unk08, unk04` the reloaded
    0x0E0C9345 is scheduled after the `sw zero`.
  - The loop indices are plain `i * 4 + k`; loop.c makes the three s5/s6/s7 counters.
  - `resetLetterWheel` is now `(struct NabooT16Ctx *, f32 height, f32 pitch)`, still matching.
    `UnkMenuScrollAnim` is gone. updateLetterWheel's flags are `meshA.flags` / `meshB.flags`.

### Drafts
- `updateMenuPerFrame` (460), score 18: the yellow pulse colour, the menu-entry colours and the drop shadows. The
  instruction count, FP allocation and the head match. What was needed:
  - Each sin product goes into a temporary `p` (`p = sinf(...); r = color.r + arg2 * p * 20.0f - 20.0f`), so the
    call comes before the byte load.
  - The clamp is `r = CLAMP_BYTE(r)` (a nested-ternary macro) on s16 r/g/b. The ternary temporary is then copied
    into a1 / s1 / v1, as in the target.
  - `off = 250.0f; flip = 0;` come before the alpha line, and the flip is a `(flip ? -q : q)` ternary.
  - `UnkMenuView.unk9C` is now `f32`, and the prototype takes `(..., u8, u8)`.

  What is left is local-alloc in the two drop-shadow copies: the target has dst s1, src s2 and
  `%hi(mainMenuBlackColor)` s0. Tried:
  - dst/src as one variable each, split per pair, and every mix of the two (18 to 34);
  - dst or src as the loop's `e`;
  - store order, and `p = arg2 * 5.0f` placement;
  - two permuter runs.

  One shared dst variable gets s0 right but swaps dst and src (20). Using the B block's `t` as src scores 8, but
  needs a `ui_element` to `ui_element_mk2` cast and moves that block's pointer from a0 to s2. So src is probably a
  global pseudo with a lower priority than `e`.
- `runMissionResultsScreen` (505), score 1: the medal backdrop screen. The instructions are identical. The only
  difference is the target's unpaired `lw a2,-0xF90(s1)` at rom 0x126E24 (`gMenuSongHandle`). When it is
  enabled, delete the `D_menu_overlay_800A6EB8` INCLUDE_RODATA line (it is the `tracks[4]` initialiser). Needed:
  - `f32 dir = 1.0f` for the `scene` approach test. The variable is spilled and rematerialised from .rodata, which
    gives the target's `lwc1 1.0; mtc1 zero; c.lt.s`. A literal `1.0f > 0.0f` folds away and changes all the FP
    allocation.
  - `u8 done` and the three timers declared in spill-slot order.
  - `skip = 0; restarted = skip; state = 0;` after the sprintf.
  - `state = 3` after the case-2 `setLookupEntryActive`.
  - An own `f32 t` for the `kind != 0` branch.
  - `postLevelStatScreen`'s result into an `s32 kind`.

  Signature changes inside the file: `loadMedalModel` now takes an unused `void **` (the asm caller
  passes `&gMenuCameraSetup` in a0), and `gMenuVoiceLine` is `struct UnkVoiceLine *`. The draft
  still passes `gMenuCameraSetup` as `void **` / `struct UnkVwingTrailList *` to the existing callees.

### For the orchestrator
- `reloc_addrs.txt`: `rom:0x126E24 reloc:MIPS_LO16 symbol:gMenuSongHandle`, then re-split and re-snapshot,
  then enable the runMissionResultsScreen draft.
- `main/font_and_player_anim.h`: `scaleFontTextAboutCenter` returns the y offset it applied (f0) and should be `f32`.
  layoutNextCreditsPage calls it through a cast until then.
- `menu_overlay/menu_screens.h`: callers pass two floats to `setResultsTextAlpha` (frame, dt); the definition uses only
  the first. The backdrop draft calls it through a cast.
- Clean-up: `gMenuCameraSetup`'s first two words are a render list (head, light) that functions here take as
  `void **` or `struct UnkVwingTrailList *`. A shared type would remove the draft's casts.
  `placeLetterWheelGlyph` still takes `u8 *` with byte offsets and could take `struct NabooT16Ctx *`.

Orchestrator follow-up (2026-11-30): `reloc_addrs.txt` names the unpaired `%lo` at rom `0x126E24` as
`gMenuSongHandle`, so `runMissionResultsScreen` is enabled and the `D_menu_overlay_800A6EB8`
`INCLUDE_RODATA` line is gone. `setResultsTextAlpha` is declared `(f32, f32)` (callers pass the frame step, which it
ignores), and `scaleFontTextAboutCenter` returns `f32` in `main/font_and_player_anim.h`; neither call needs a function-pointer
cast now.

## Depth pass: giant setupMenuData (2026-11-30)

`setupMenuData` (1105 insns) matches. `check_func.py` ends in `OBJECT MATCH` (84 matched in C, 5 asm). No permuter.

- Started from the build-check fork's C (`MenuD` view of `D_menu_overlay_800CE730`, named `gCurrentMenuData` in
  this tree's symbol file). It was already a clean port: no `__asm__` barriers or register variables, only the
  `__asm__` names for two tables and raw offsets for 0xA4 / 0xAC. Mapped onto `struct UnkMenuView` it scored 5 on
  the first compile; the only difference was `li v0,0xffdd` against the target's `li v0,-35` for the five negative
  `baseY` stores.
- Fix: `UnkMenuView.baseY` is now `s16` (the fork wrote `*(s16 *)&baseY = -0x23`). The two title-position reads that
  the target does with `lhu` cast it back, `(u16)gCurrentMenuData.baseY - 0x48 - count * 0x12`. Every other function
  that reads `baseY` still matches unchanged.
- `struct UnkMenuView` fields named from this function (layout unchanged): `pad00[4]` -> `char *title`,
  `pad05[3]` -> `u8 unk05; u8 pad06[2]`, `padF4[4]` -> `f32 unkF4` (the y of slot 5/9, next to `unkF0` = x).
  `unkA4` is written as `0.0f` (still `sw zero`), `unkAC` as `NULL`.
- New local declarations above the function: `struct MenuDashString` (the 9-byte `"--------"` at
  `D_menu_overlay_800A6658`, copied by value into the `"12345678"` buffer in case 7; its `INCLUDE_RODATA` stays
  because `runMainMenu` is still asm), `struct ConcertHallEntry {name, id}` for `concertHallSongs`
  (`runConcertHallScreen` also uses it), externs `gCurrentMenuData`, `strMenuBlankText`, `800CF050`,
  `800CF151`, `languageTextIds`, `gConcertHallDisplayIndex`, `gMissionStateMaxUnlockedLevel` / `B46` / `B58`, and prototypes
  for `handleGameSettingsMenu` (defined just below) and `strlen`.
- Callers mask two `s32` returns to u8: `(u8)isViModeTypePal()` and `(u8)hasKasanMoorDefected(...)`, commented.
- The function's own literals (`"%s: %s"`, `"<<<"`, `">>>"`, `"12345678"`, `"MAY THE FORCE..."`, 1.0/0.0, the jump
  table, 0.9/0.6/1.4/-256) are emitted by the compiler in the target order with no rodata bookkeeping.

Nothing outside the file needs to change.

## Depth pass: giant eliteRoguesMenuHandler (2026-11-30)

`eliteRoguesMenuHandler` (822 insns) matches. `check_func.py` ends in `OBJECT MATCH` (85 matched in C, 4 asm). No
permuter, no fork lead (the fork has it as `INCLUDE_ASM`); the m2c draft in `docs/game/save_data/func_800BEA00.c` was the
starting map. First compile scored 184, then 136 -> 110 -> 100 -> 91 -> 73 -> match in about a dozen compiles.

- Signature: `(struct EliteRogueData *scores, struct EliteRoguesState *st, u8 port, f32 dt, f32 fade)`; the caller
  (`runMainMenu`, still asm) passes `getHighscoreTable()`. New local `struct EliteRoguesState`
  (`state`, `s8 start`, `s8 dir`, `timer`, `x[20]` at 0x08, `y[20]` at 0x58). The file now includes `save.h` for
  `struct EliteRogueData`. New externs: `gEliteRoguesText` (name/level text), `800CF114`, `800CC898`,
  `mainMenuWhiteColor`.
- Rodata: the two local-array initialisers (`D_menu_overlay_800A6DC0` = `u16 xs[6]`, `800A6DCC` = `u16 ys[4]`), the
  icon string `800A6DF8` and the 31 float literals `800A6E24`..`800A6E9C` are all emitted by the compiler; their
  `INCLUDE_RODATA` lines are deleted.
- What decided it:
  - Rank: `(u32)(((u8)as_short & 0x1F) + ((as_short >> 5) & 0x1F) * 2 + ((as_short >> 10) & 0x1F) * 4) >> 2`. The
    `(u8)` cast makes the separate `lbu 5`; without it CSE shares one `lhu`. The `(u32)` gives `srl`. The three medal
    `sprintf`s read the bitfields (`lhu`, shift, `andi`).
  - Rank suffix: a `getGameOrFrontText(0xBF..0xC2)` call in each arm of the if/else-if chain (cross-jumped to one
    `jal`). With an `id` variable, sched1 puts the `id = 0xC2` preset ahead of the `li 2` and jump2 then turns the
    `i == 1` arm into set-before-branch (one instruction short, `beq` instead of `bne`+`j`). Seen in `-dS -dg -dJ` dumps.
  - Medal column x: `ys[i] - 0x1C5 + (i == 2)` gives the target's set-then-overwrite (`addiu v0,v1,-453` in the delay
    slot, then `-452`). A ternary inside the argument or an explicit `if` gave either two `lhu`s or the wrong order.
  - Slide loop: `if (i < 2) { d = -off; el->ypos = y + d; } else el->ypos = y + off;`. `y + -off` folds to `sub.s`;
    `(c ? -off : off) + y` keeps the `neg.s` but swaps the `add.s` operands.
  - Case 1/3 clamp through a temporary (`v = st->timer + dt * 1.2717f; st->timer = v; if (v > 1.0f)`), and separate
    float locals for the case temporary, the slide fade and the colour-pulse value (sharing one `t` cost a sixth
    saved FP register and an 8-byte bigger frame).
  - Registers: the name loop needs its own counter `k` (target s4); with the shared `i` every counter moved. `j` (the
    row counter) is reused by the bright-yellow loop.
- Lesson for later giants: when jump2 merges an if/else-if chain of constant assignments into set-before-branch
  (branch inverted, one instruction short), put the call in each arm instead of assigning a variable.

Nothing outside the file needs to change.

## Depth pass: giant runConcertHallScreen (2026-11-30)

`runConcertHallScreen` (966 insns, the concert hall / "music" menu) is a complete draft at **score 9**: every
instruction is identical, and the only differences are nine relocations. `check_func.py` ends in `OBJECT MATCH`
(85 matched in C, 4 asm). There was no fork lead (the fork has it as `INCLUDE_ASM`) and no old m2c draft in `docs/`.
The m2c draft was the map, and `runCreditsScreen` / `runMissionResultsScreen` gave the frame-loop idioms.
First compile: score 177. Then 149 -> 123 -> 43 -> 33 -> 25 -> 13 -> 11 -> 9. One 15-minute permuter run found
nothing usable (its best candidate changed the semantics of the list insert).

### Blocked: relocations (orchestrator)
The target reaches `gConcertHallDisplayIndex` through `lui s6, %hi(...)` (hoisted out of the loop), but splat left
nine of the `%lo` offsets as a bare `-0x1C3($s6)`. Our object has `%lo(gConcertHallDisplayIndex)` relocations there.
Add these lines to `reloc_addrs.txt`, then re-split, re-snapshot and enable the draft (delete the `INCLUDE_ASM` line
and the `#if 0` wrapper):
```
rom:0x12A964 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A970 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A98C reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A9A8 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A9B8 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A9C4 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A9E8 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12A9F4 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
rom:0x12AAE4 reloc:MIPS_LO16 symbol:gConcertHallDisplayIndex
```
The draft emits all of the function's own rodata (`"team"`, `"music"`, the floats and the jump table) in target order.
No `INCLUDE_RODATA` line has to change.

### What decided it
- **Types.** `UnkMenuView` from setupMenuData (`unk94` = selected row, `count`, `unk98` = row mask, `unkA0` = pulse
  phase). `struct ConcertHallEntry`'s second field is now `s32 song` (it was `char *sfx`; setupMenuData does not use
  it). New local structs: `ConcertHallSongBank {u16 song; u16 bank;}` for the 0x5E-entry table at
  `songBankTable`. `MenuListNode` and `UnkSongLoadRequest` moved up the file, unchanged. New extern:
  `u8 gConcertHallPlayingIndex`.
- **Loop structure:** `u32 state` and `u32 musicState` switches (the `beq 1 / beqz / beq 2` trees), and
  `state = musicState = 0` (the target's `move s8,zero; move s5,s8`). The per-loop initial values are written just
  before `for (;;)`, and sched1 moves them up, as in runCreditsScreen.
- **The relabel loop** is `layoutMenuRowTexts`' body as a `static inline relayoutMenuRows(view, 2, 0)` defined
  above the function. Written out with `1 << i`, fold-const turns it into `(2 >> i) & 1`. With a `mask = 1` variable,
  loop.c hoists the 1 into a saved register. Inside the inline, the 1 becomes a hoisted, spilled constant. It is
  rematerialised as `li t1,1`, and CSE also uses that register for the `count*9 << 1` shift.
- **`s32 p = port;`** before the B/A button tests gives the target's `lbu s0,0x20(sp)` / `move a0,s0`. A `u8` copy (or
  reusing `old`) adds an `andi`.
- **The B button on the top menu is a `goto exitMenu`** into `case 0x19`. A duplicated exit block (cross-jumped later)
  adds two weighted references to the hoisted `%hi(gMenuSongHandle)`. That pseudo then outranks `musicState`,
  and `musicState` is spilled.
- **`case 0x1C` goes to `relabel:` in `case 0x1B`**, which owns the single `rs_strcpy` + relayout copy. Duplicating
  it fixes the register priority, but shifts reload's round-robin choice of t0/t1, so cross-jumping can no longer merge
  the copies (+54 insns).
- **`case 0x1B`'s if/else is wrapped in `do { } while (0)`.** flow weights every register reference by loop depth,
  and the loop notes of a `do {} while (0)` survive until then. The wrapper raises the references to the hoisted
  `%hi(gConcertHallDisplayIndex)` from 30 to 36. Its global-alloc priority then passes `song`'s (0.0834 against
  0.0859 before), so it gets s6 and `song` gets s7. A test with one extra real load showed the same flip. Wrapping any
  of the idx accesses works (the `case 0x1C` body, or either decrement); the whole if/else reads best.
- The list insert of `gConcertHallGlowNode` sits in `do { } while (0)`. This keeps the `lui v0,%hi(...CFEF0)`
  ahead of the list-head load.
- `musicState = 1;` comes **after** `sendServiceMessage(...)`. This puts `move a3,zero` right after `move a2,s0`.
  None of the six orders of the three request stores did that, and neither did an inline request builder.
- Smaller orders: `sndSeqVolume(...); state = 3;` (the state set goes into the call's delay slot);
  `next = view->unk05; state = 2;`; `selected = -1; musicState = 0;`; `wait = fade` after the first
  `insertLookupEntry`; request stores `unk14, unk18, unk1C`. Declaration order `done, musicStarted, fadedIn,
  selected, next, bank, wait, prevFade, backdrop` gives the target's stack slots 0x2F..0x48.
- The colour pulse is updateMenuPerFrame's idiom: `s = sinf(...)` as its own statement, then `CLAMP_BYTE` on s16.

### Tools
RTL dumps (`cc1n64 -dS -dg -dl -df` on the preprocessed file) settled every allocation question. Global-alloc
priority is `floor_log2(refs) * refs / live_length`. `refs` are weighted by loop depth. The live length is the one
after sched1, and it is doubled for pseudos with a `REG_EQUIV` constant (the hoisted `%hi`s). Scripts are in
`~/rs64_work/giant_menusub02/` (`prio2.sh` prints the priorities of the contested pseudos).

Lesson for later giants: a `do { } while (0)` around a block raises its register references by one loop-depth weight
before global alloc. Use it when two long-lived pseudos get each other's callee-saved registers and no reference
can be added.

**Orchestrator (2026-11-30):** the 9 lines above were added to `reloc_addrs.txt` and the tree re-split; the draft matched unchanged and `runConcertHallScreen` (966) MATCHES.

## Depth pass: updateMenuPerFrame and giant runMainMenu (2026-12-03)

### Matched: updateMenuPerFrame
The score-18 draft matches. Two things fixed it. The separate `dst` pointer was merged into `e`, which removed one
pseudo and its register. A `do { } while (0)` wrapper raised one block's register references, so the global-alloc
priority came out in the target's order.

### Draft: runMainMenu (3641 insns)
This is a new draft. It has the right size (3641 instructions) and its score is 131. It sits under
the `INCLUDE_ASM` line as a `NON_MATCHING` draft. The draft also moves ten struct definitions above the function and
gives `loadControllerModel` its real `(struct UnkMenuRenderCtx *)` parameter. Both changes are needed for it to compile.

To enable it:
- Delete `INCLUDE_RODATA` 6644..684C. The function owns those strings, floats and jump tables. Keep 6850 and 6854.
  6644, 6654 and 6658 are also referenced as externs by functions after it; check those once the lines go.
- Apply the reloc fixes listed for the orchestrator below.

What still differs:
- Reload's spill-register round-robin picks t1..t4 in a different rotation from `0xa24` onwards, about 100 rows.
  Every instruction before `0xa24` matches register for register, so the extra or missing reload is not visible in
  the output. It may come from an inherited or deleted reload, or from an FP reload, since they share the counter.
- The toggle case (kind 5) loads the `gameSettingsMenuEntries` base before the index; we load it after.
- `bio = &biographies[gBiographyIndex]`: the order of the two `lui` instructions.
- The state-2 list insert of `preview->unk14`: we load `gMenuCameraSetup` before `preview`.

What decided the structure (lessons):
- **`u8 arg0` instead of s32.** A QImode parameter halves its live length (5806 -> 2903). It then gets s7, and the
  hoisted port copy gets fp, as in the target. `flags` is spilled to 0x7F.
- **Spill slots follow declaration order.** QImode pseudos that are used in wider modes take 8-byte slots (0x?F). The
  target's slot map, 0x7F..0x138, came out by declaring u8s, then floats, then pointers in the target's order.
- **Move a "state = X" (or another spilled-var store) after the call that follows it.** sched1 hoists the pseudo set
  back above the call, to the target's position. That fixed `state = 0x10`, `state = 0xE`, `state = 8`,
  `delStep = 1`, `ctrlTitle = 1`, `optStep = 4`, `volStep = 1` and `wipeStep = 2` (2-5 points each). Writing the
  store in its natural place puts it too early.
- **Clamp ternaries.** `t = (x < 0.5f) ? 0.5f : x` gives `lwc1 f0; mov.s fs0,f0; c.lt.s fs0,..`. The if-form loads
  straight into fs0.
- **Use the base pointer everywhere.** State 17 uses `vol = &gGameSettings.musicVolume` and indexes `vol[1]` and
  `vol[2]` for the sfx and speech volumes, `gSpeechMuted = vol[2] == 0` included. Using
  `gGameSettings.soundFxVolume` costs extra `lui/addiu` and shifts s0..s2.
- **`keep = rand(); x = table[keep & 3];`** stops the table base from being hoisted into a saved register across
  `rand()`.
- **`if ((*p = global) != 0)`** keeps one load of the global. A separate `*p = g; if (g)` reloads it after the
  store, because the two may alias.
- **Original-game bugs kept, with comments:**
  - `elite = ((struct EliteRoguesState *(*)(void))resetEliteRoguesState)()`: the function returns
    nothing, and its v0 is read.
  - `drawSaveSlotLogos` is called with an extra argument (`&D_CF090, 1.0f, D_CF074`), so its f32 parameter is
    always 1.0f.
- Byte reads of the `s8` globals `gEraseRowsRestored..57` are `lbu` in the target. Write `*(u8 *)&` (a cast of
  the value still gives `lb`). The file declares them `s8` further down.
- The bio text writes go through a struct member (`struct MciTextCtx`). Under MEM_IN_STRUCT they do not alias the
  global loads, so the scheduler can hoist those loads, as in the target.

Scripts are in the session scratchpad (`mci/`) and `~/rs64_work/giant_menuControllerInput/`:
- `splice.py base draft out test|final` puts the draft into the file: test mode enables it, final mode writes it as
  a `#if 0` draft.
- `g.sh lo hi` prints the opcode-level diff rows in an address range.
- `try.sh edit.py` applies an edit and keeps it only if the score drops.

### For the orchestrator: reloc_addrs.txt
```
rom:0x11C708 reloc:MIPS_HI16 symbol:gMenuSaveSlots addend:+0x10
rom:0x11C710 reloc:MIPS_LO16 symbol:gMenuSaveSlots addend:+0x10
rom:0x11E6D4 reloc:MIPS_HI16 symbol:gGameSettings addend:+0x20
rom:0x11E6D8 reloc:MIPS_LO16 symbol:gGameSettings addend:+0x20
```
The target references these as `gMenuSaveSlotNames` (kind 12, the `.name` field at +0x10 of `D_CF180[i]`) and `gGameSettingsMusicVolume`
(`&gGameSettings.musicVolume`). Our C emits `D_CF180+0x10` and `gGameSettings+0x20`.

## Depth pass 16: giant runMainMenu matched (2026-12-03)

`runMainMenu` (3641 insns) **matches**: 127 -> 123 -> 44 -> 27 -> 19 -> 15 -> 12 -> 10 -> 8 -> 4 -> 0 in
about 20 compiles, no permuter. `check_func.py` ends in `OBJECT MATCH` (88 matched in C; only the `fake_func`
padding is asm). Scratch scripts: `~/rs64_work/depth16_11B970/` (`en.py` enables a draft into a scratch copy,
`xc.py` scores the copy against build/ref, `rl.py` lists the reload-register sequence, below).

### The reload rotation (most of the score)
gcc 2.8.1 here spills t1..t4 (regs 9-12) and f4/f6 (36-39) for the whole function, and `allocate_reload_reg`
takes the next free one after the last one used, in insn order, **sharing one counter between GR and FP**. So an
FP reload resets the next GR pick to t1, and a GR reload makes the next FP pick f4. `rl.py greg ms.s` (dumps from
`-dg -dp`; `-dp` puts the insn uid on every asm line) prints every insn that sets or uses a spill register, in
reload's order, with its asm. Comparing that sequence with the target at the first wrong register shows how many
reloads the target had in between. All three rotation breaks were reloads the target makes and then loses:
- **Code cross-jumped away after reload.** The B-button `back:` path and bio case 4 did `goto previous;`
  (`previous: next = view->unk05; goto startTransition;`). The target has its own copy of those two statements at
  both sites (one reload: `lbu tN,5(s4); sb tN,191(sp)`); jump2 later cross-jumps the copy onto `previous:` and only a
  branch remains, but the reload already advanced the rotation. Writing them out fixed two whole regions (127 -> 123,
  44 -> 27). The other `goto previous` sites are neutral; the one in case 24 must stay a goto (+2 insns otherwise).
- **Statement order across GR/FP.** `startGame:` is `loadT = 1.0f; newGame = 1; state = 0xA;`: the FP reload of
  `1.0f` first resets the rotation so `newGame`'s `li` gets t1 (123 -> 44).

### Small orders
- Toggle case: `{ u16 idx = view->entry[view->unk94]; struct UnkSettingsMenuEntry *base = gameSettingsMenuEntries;
  ent = &base[idx]; }` (index read first, then the base; the other order swaps v1/a0).
- Bio case 0: `{ struct some_biography_thing *base = biographies; bio = &base[gBiographyIndex]; }`
  puts the `%hi(CC89C)` lui before the `%hi(CF150)` one.
- Volume cases 22/23: `volSel = N; state = 0x11;` (the reload `li` then comes before `li s6,17`).
- Case 11: its own `s32 sel` for `runEraseAccountConfirm`' result (v1); sharing `keep` put it in s0.
- Options reset: `keep = (u8)gGameSettings.unlockAndSettingsFlags[1]; keep &= 0x80;` loads straight into s0.
- Volume case 3: `t *= 0.75f; t = 1.0f - t;` reuses `t`'s fs0 as the target does.
- State 2 list insert of `preview->unk14` in `do { } while (0)` (commented): the reload of `preview` and its
  `unk14` load then schedule before the `%hi(gMenuCameraSetup)` reload.

### Rodata
All `INCLUDE_RODATA` lines 6644..684C are gone (6850/6854 stay). Later functions that read `D_menu_overlay_800A6644`
/ `6654` / `6658` / `6678` through externs now use the literals `"back%d"`, `"---"`, `"--------"`, `"empty"`;
gcc reuses the identical string constant that `runMainMenu` emitted, so the relocations point at the same
`.rodata` entry as in the target. Those four externs are removed.

### For the orchestrator
- Full build and hash check (this change deletes `INCLUDE_RODATA` lines and moves four symbols from asm into C).
- `docs/ISSUES.md` section 4: add the two reproduced bugs in `runMainMenu` already commented in
  the source (`resetEliteRoguesState`'s unset v0 read as the elite state; `drawSaveSlotLogos` called
  with an extra argument, so its f32 is always 1.0f).
- Lesson for the worker brief (reload rotation): use `-dp` + a greg scan of spill-register sets to count reloads
  between two points; the GR/FP counter is shared; a `goto` to a shared tail where the target inlined the tail (and
  jump2 merged it after reload) is invisible in the output except through the rotation.

## Trick investigation, 2026-12-06

`createEmblemShadowSprites` (ISSUES.md section 1, U8) matched only by passing `why2_son_of_why`, set to 0x40 in one arm
of the alpha `if` and unset on the other path, as both sizes of the second `loadNamedTextureDescriptor` call.
Removed; the function matches with legitimate C.

**Mechanism.** With the literal `0x40` and the alpha chosen into a register (`if (!arg0) a = -56; else a = -1;`
then one store), the if/else is simple enough that cse's `-fcse-skip-blocks` path runs across it and keeps the
`%hi` of `gEmblemShadowSprite` live past the branch (the target rematerialises it with a new `lui` for the
`insertLookupEntry` argument). Confirmed with flags: the literal form scores 28 at `-O2` and 6 with
`-fno-cse-skip-blocks`. The trick's extra set in one arm stopped cse from skipping the block; the single set of a
constant then became a `REG_EQUIV` and reload put `li a1,64` back at the call. A store in each arm, through a local
pointer, also stops the skip; cross-jumping later merges the two `sb` into the one at the join. Separately, the
target loads `-1` / `-56`: a direct store of `0xFF` / `0xC8` (or any constant, cast or not) is folded to the `u8`
field type at tree level and gives `li 255` / `li 200`, so the value must reach the store through an `s8` (or
`s32`) variable or parameter.

Forms tried (diff lines in a single-function harness against `build/ref`; 0 = identical):

| Form | Diff |
|---|---|
| literal `0x40`, alpha via `s8` var, if/else, one store (phase 4 form) | 28 |
| same, `var = -1; if (!arg0) var = -56;` / swapped arms / `== 0` / `switch` | 28-30 |
| ternary into `s8` / `s32` var, one store | 30 |
| direct ternary or if/else store of constants (with or without `(s8)` casts) | 4 (only `li 255/200` vs `li -1/-56`) |
| `size = 0x40` before the branch / in both arms of the name `if` | 28 / 41 |
| `size = 0x40` in both arms of the alpha `if` (two sets, no REG_EQUIV: `s0` kept) | 3 |
| store in each arm through the global, not a local pointer | 24-30 |
| store in each arm through a local pointer, `u8` value | 4 |
| store in each arm through a local pointer, `s8` or `s32` local | 0 |
| **inline `setUiElementAlpha(struct ui_element *, s8)` called in each arm on a local pointer** | **0** (kept) |

Permuter not needed. The kept form is the inline helper; `if (x) { alpha = -1; label->rgba.a = alpha; } else ...`
with an `s8 alpha` local also matches. `check_func.py`: `createEmblemShadowSprites MATCH`, `OBJECT MATCH`.

## Data and bss in C (2026-12-12)

The file now defines its `.data` (0xA40) and `.bss` (0x1850). `check_func.py` ends in `OBJECT MATCH` on the first
compile after the layout below.

- **Data** is defined in address order where the data-string `INCLUDE_RODATA` lines were, so its strings keep their
  place in `.rodata`. Typed tables: `biographies` (`PilotBiography[6]`), `gameSettingsMenuEntries[7]`,
  `controllerSettingTables` (`union ControllerSettings *[4]`, from `main/data_9E9D0.h`; the caller reads
  `->asArray`), `controllerButtonLabelSlots[14]`, `controllerLabelLayout[14]` (new `struct ControllerLabelLayout`,
  six floats; `allocControllerLabelLines` now reads its fields instead of `u8 *` offsets), `gLetterWheelLight`
  (`struct LetterWheelLight` grown to its real 0x58 bytes), `concertHallSongs[62]`, `songBankTable[94]`,
  `concertHallBackdropCrafts[18]`, `legalScreenLines[2][10]`. `gVolumeSampleVoiceLine` is `u16[2]` (clip id,
  0xFFFF end). The non-zero pad `D_menu_overlay_800CD2A4` is `u32[3]`. `gEraseRowsRestored` and the three bytes
  after it (`gAccountErased`, `gEraseConfirmShown`, `gErasedSlotStep`, splat's `D_menu_overlay_800CCC55..57`) are
  four `s8` globals. The three took their names from `undefined_syms_auto.txt`, whose assignments were deleted at
  the flip; their `extern` lines in this file are gone.
- **Lights.** `gRogueLogoLight` and `gMedalLight` are each two linked 0x58-byte light nodes. New `struct MenuLight`
  (`next`, `prev`, `flags`, `dir` at 0x18, `color` at 0x24); `struct UnkMenuObjColor` is now `{ struct MenuLight
  light[2]; }` (0xB0) and the initialisers link `light[0].next` / `light[1].prev`. Accesses moved from
  `dir0/dir1/unk24../unk7C..` to `light[n].dir` / `light[n].color[k]` (same offsets, still MATCH).
- **Strings.** All 117 data-string `INCLUDE_RODATA` lines are deleted; the literals are in the initialisers.
  `strMenuBlankText` (the empty last concert-hall entry) and `strMenuImpShuttle` were also used by functions; those
  now use the literals `""` and `"imp_shuttle"`, which gcc merges with the table's copies.
- **Bss** is one block of tentative definitions above the data, in target order (no header declares these names).
  Field changes: `MenuSaveSlot.pendingImage` is `char[0x20]` (it was `u8` plus `pad22[0x1F]`), and
  `gEliteRoguesState` is `struct EliteRoguesState` (`resetEliteRoguesState` writes `state`, `start`, `timer`;
  `UnkMenuSelectionState` is gone). Moved up the file unchanged: `EliteRoguesState`, `MenuListNode`,
  `MenuDispatchCtx`, `UnkControllerMapEntry`, `ConcertHallEntry`, `ConcertHallSongBank`, `UnkMenuBackdropAsset`.
- **Fillers** (modern-asn64 puts objects over 4 bytes on 8, 3 or 4 bytes on 4 and 2 bytes on 2, so only real gaps
  need one): `D_menu_overlay_800CE728[8]`, `800CE828[8]` (splat's pad name), `800CE928[8]`, `800CEF38[8]`,
  `800CEFE8[8]`, `800CF018[8]`, `800CF088[8]`, `800CF118[8]`, `800CF178[8]`, `800CFA78[8]`, `800CFB08[8]`,
  `800CFE18[8]`. The fillers that only aligned the next object were removed on 2026-12-12: `800CE726`, `800CEF32`,
  `800CF016`, `800CF084`, `800CF152`, `800CF163`, `800CFA72`, `800CFA74`, `800CFB04`, `800CFE14`. The three song
  configs are 0x26-byte `UnkMenuScreenAudioCue`s; A and C sit in 0x30 slots.
- Field-alias rewrites: `updateSaveSlotImages` copies into `gMenuSaveSlots[i].pendingImage` and sets `imageState`;
  `cycleAccountLabelText` takes `&gMenuSaveSlots[front]` and reads `name`, `rank`, `account`. Both still MATCH.

## Aliases

- `gMenuSaveSlotNames` = `gMenuSaveSlots[0].name` (+0x10)
- `gMenuSaveSlotPendingImages` = `gMenuSaveSlots[0].pendingImage` (+0x21)
- `D_menu_overlay_800CCCB0` = `gRogueLogoLight.light[1]` (+0x58)
- `D_menu_overlay_800CCD68` = `gMedalLight.light[1]` (+0x58)

## Naming wave 9 (2026-12-13)

Struct tags renamed (names only, still `OBJECT MATCH`): `UnkMenuScreenAudioCue` -> `MenuEchoConfig`,
`UnkMenuRenderCtx` -> `MenuCameraSetup` (fields as `CameraSetup`), `UnkHelmetMat` / `UnkHelmetMatData` /
`UnkHelmetMatInner` -> `MenuMeshNode` / `MenuMeshInstance` / `MenuSourceMesh`, `UnkMenuContent` -> `CreditsState`,
`UnkMenuTextElement` -> `CreditsStateHeader`, `UnkMenuScreenState` -> `CreditsLineBuffers`, `UnkMenuBackdropState` ->
`BackdropCraftState`, `UnkMenuBackdropAsset` -> `BackdropCraftAsset`, `UnkSongLoadRequest` -> `SongLoadRequest`,
`UnkMenuElementInput` -> `MenuViewRowCounts`, `UnkMenuObjColor` -> `MenuLightPair`, `UnkMenuViewPos` -> `MenuViewPos`,
`UnkMenuMat` -> `MenuMatCopy`, `UnkFourBytes` -> `AccountNameBytes`, `UnkControllerMapEntry` ->
`ControllerButtonLabelSlot`, `MciTextCtx` -> `TextureContextSizeView`, `UnkReticleMesh` -> `DropShadowTextureView`.
`LetterWheelLight.dir` is now `pos` (a type 2 point light) and its old `unk18` is `dir`.
