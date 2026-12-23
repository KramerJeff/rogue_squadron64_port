# main/effect_objects

## Port from build-check

All 10 tier A functions match (fork `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215).
`check_func.py src/main/effect_objects.c` ends in `OBJECT MATCH` with the file's usual gcc 2.8.1 -O2. None of the ten was
rodata-blocked: their literals come out in the right place from the compiler.

Matched: `resetPlayerViewCamerasForCraft`, `startCameraTransition`, `updateNpcTrackCameraEye`,
`switchToPlayerViewCamera`, `switchToPlayerAuxCamera`, `renderSceneViewSlots`,
`orbitCameraAroundTarget`, `startCrashOrbitCamera`, `keepCameraAboveTerrain`,
`startNpcTrackCamera`.

### Local types added

- `struct CameraObject` (0xF8 bytes). Tables: `gPlayerViewCameras[][6]` and `gPlayerAuxCameras[][4]`.
  `gCrashCameras` and `gNpcTrackCameras` are slots 1 and 3 of the second table under their own symbols
  (declared with a 0x3E0 stride).
- `struct UnkEffectVec3`, `struct UnkEffectMtx` (4x3, translation in row 3).
- `struct UnkSceneNode` gained fields at 0x18-0x74 (`unk34` is a matrix). The scene structs moved to the top.

### What it took

- Most functions matched once their raw offsets were rewritten as struct fields.
- `startNpcTrackCamera`: the last part is an inline copy of `startCameraTransition`. Both now
  use `static inline startSceneNodeTransitionInline`. Passing a fresh read of `gSceneViewSlots[arg0].unk04`
  (not the `cur` local) gives the target's register copy, without the fork's `prev = cur` duplicate variable. The
  fork's `fk`, `id` and `key` locals were not needed.
- `updateNpcTrackCameraEye` takes an unused `f32` second argument. This replaces the fork's call through a
  cast function pointer.
- `startCrashOrbitCamera` takes `struct inner_player_struct *`, as `mission_overlay/player_craft_physics.c` already declares
  it. The fork's `FABSF` is now `fabsfAsm`.
- `orbitCameraAroundTarget`: the fork's `t0/t1/t2/n0/n2` temporaries were not needed.
- `resetPlayerViewCamerasForCraft`: the third argument must be written as
  `(u8 *)&gPlayers[0].inner.posX + idx * sizeof(struct player_struct)`.

### Matching artifacts (all defined behaviour apart from the pointer-cast stores)

- `startNpcTrackCamera`: five zero stores are written as `*(s32 *)&obj->unk58.x = 0` (type-punned store of
  +0.0f). With float stores gcc reuses the register holding `z`.
- `keepCameraAboveTerrain`: the locals are one `f32 buf[40]`. Separate arrays give a frame 8 bytes smaller.
  A struct of named arrays with a block-local corner pointer reached score 19 (`li s3,56` instead of basing the loop
  pointer on the buffer). `f32 groundZ = buf[28]` fixes the load order of the last subtraction.
- `renderSceneViewSlots`: needs the `goto done` form. A combined condition scored 5 to 14.
- `startCrashOrbitCamera`: `v[3]` is written and never read (the target has the stores).

### Header notes

None required. `updateNpcTrackCameraEye`, `startSceneNodeTransitionInline` and the effect-object externs are
local to this file.

## Legitimacy fixes

- `startNpcTrackCamera` (MATCH): the five `*(s32 *)&float = 0` stores are gone. `unk58` and `unk78` are now
  `union UnkEffectVec3Bits { struct UnkEffectVec3 v; s32 bits[3]; }`; the five stores write `bits` (all zero bits are
  +0.0f) and every other use goes through `.v`. This replaces the "pointer-cast stores" artifact noted above.
- Pure float stores did not match. gcc reuses `f20`, which holds `z` (score 7). Other forms (no `z`, `z` assigned
  later or behind `do {} while (0)`, chained assignment, an inline vector setter) scored 6 to 16. gcc 2.8.1 does not
  accept anonymous unions, so the union is a named member type.

## Second pass (b4d900)

Worked the seven smallest remaining functions. Matched 4, drafted 3.

### Matched

- `initSceneViewSlots` (89): the loop is written with `i` as the only biv (`node = &gSceneViewSlots[i]`,
  `src = gDefaultViewport[i]`, `gPlayerViewCameras[i]`). With `node++` / `src += 4` gcc reduces `node+0x34` and the
  camera block into one pointer and hoists the three float constants. The camera block at `UnkSceneNode+8` is a local
  view `struct UnkSceneCam` (words at +0x10..+0x1C are the 4-word copy from `gDefaultViewport`, floats at
  +0x20/+0x24/+0x28 are 65, 0.1171875, 93.75); its 4x3 matrix is at +0x2C (= `UnkSceneNode.unk34`). The tail stores
  `mode` (a local copy of `gUseActiveViewSlot`) into `pad000[0]`, so the value in the compare register is reused.
  `UnkSceneNode` gained `unk0C`, `unk20`, `unk24`.
- `placeCameraNearTrackedNpc` (182 insns incl. rodata scheduling): struct assignment `*arg1 = *(CameraObject *)node->unk04`
  gives the 0xF8-byte copy loop. `fabsfAsm` for the three `abs.s`. The last condition must read the global twice as
  `(u16)gNpcTrackCameraTarget != 0xFFFF` and `getNpcContextByIndex(gNpcTrackCameraTarget)`; a `u16 id` local makes the value live
  in a0 and loses the `move a0,v1`.
- `updateFreeFlyCamera` (187): matched on the first try from the m2c shape. Needed `gPolledControllerPads[0].button`
  (it is the OSContPad array), `extern f32 D_8010BDD8[]` (stick x/y), `extern u16 D_8010BE1E / D_8010BE38` (button masks)
  and `fwd = D_8010BDD8[1] * 2.5` (double constant, emitted as `mul.d`). The "first condition false" path is a plain
  fall-through into the second `if` (no goto), the "true" path jumps to `after:`.

- `updateSceneViewCameras` (189): takes `f32 dt` (it was declared `void`; `updateCamerasAndViewMatrices(f32 dt)` now passes `dt` through). Matched with a permuter hint: the first test and the last call read the node as `gSceneViewSlots[i].pad000[0]` / `gSceneViewSlots[i].unk04`, every other access uses `node = &gSceneViewSlots[i]` (a `node++` pointer makes a separate `node+4` register). Second slot loop: `s32 id = getNextNpcIndexInChain(..) & 0xFFFF` with the inner test written `!= 0xFFFF` (gcc substitutes `id`).

### Drafts (all compile; all still `INCLUDE_ASM` with the draft under `#if 0`)

- `finishLevelDatCamera` (93, score 14): the only differences are the reloc name (`D_main_bss_80137DBC` vs
  `gPlayers+4`, the known global issue) and `item2`/`type` landing in a0/v1 instead of v1/a0. `p` is
  `(inner_player_struct *)((u8 *)&gPlayers[0].inner + arg0 * sizeof(struct player_struct))`. A second local for the
  second `getLevelDatItemByName` result is needed (one shared local gives an extra `move`), and the name pointer is
  `item->nameOffset + (s32)item` (an integer add gives `addu v1,v0`, the pointer form swaps the operands).
  `gCutsceneCameraItemName` is a pointer in the original (`(s32)name` is stored). Tried: `u16`/`s32` type local, declaration order.
- `transitionFromDropCamera` (153, score 56): body is `startSceneNodeTransitionInline(arg0, cur, new,
  &gPlayers[arg0].inner.unk250, 1.0f, 1.0f)` after a node setup, as in the target. The slot-5 pointer is the symbol
  `D_main_bss_80138740` (declared `extern struct CameraObject D_main_bss_80138740[][6]`) and the second pointer is
  `arg0 * 6 + (gPlayers[arg0].inner.unk1C8 + (D_main_bss_80138740[0] - 5))`, which gives the target's `addiu -0x4D8`
  and `addu` order. Remaining: the row offset and symbol base trade s1/s2, and `gSceneViewSlots` is based later.
  Using `gPlayerViewCameras[arg0][5]` gives the right registers but the wrong reloc name (`gPlayerViewCameras+0x4D8`).
- `updateCameraLineOfSight` (161, score 78): control flow and frame size (144) match. The target keeps
  obj/&D_8010CA20/5/&p in s1/s2/s3/s4 and the slot-search loop in s0/s2/s3; mine allocates obj/D/5 in s2/s3/s1 and uses
  one more saved register for the raw `u16` return value. Vector copies must be struct copies (`lw/sw`), not float
  element copies. The `D_8010CA20 == 5` re-test inside the else branch is real (the global is reloaded after the call).

### New externs and local declarations

`struct UnkSceneCam`, `struct UnkLevelDatItem`, `D_main_bss_80138740`, `gDefaultViewport[][4]`, `D_8010BDD8[]`,
`D_8010BE1E`, `D_8010BE38`, `gNpcCategoryHeadCollidables`, local prototypes for `resetPlayerCameras`,
`updateSceneViewCameras(f32)`, `applyCameraLookAround`, `updateCameraLineOfSight`,
`revalidateNpcSlotIterator`, `findSegmentObjectSphereHit`. `startSceneNodeTransitionInline` moved to the top of the file.

### Header fixes wanted

- `include/main/effect_objects.h`: add `void updateSceneViewCameras(f32 dt);` (and `updateCamerasAndViewMatrices`
  is no longer "argument unused").
- `include/main/npc_slots.h`: add `u16 revalidateNpcSlotIterator(struct findActiveNpcInSlotChain_arg1 *);` (several files
  declare it locally).
- `include/main/level_config.h` `getScreenWidth/14` return `u16`: fine as is.
- Permuter (500 s, -j 2) on finishLevelDatCamera found nothing better than score 14.

## Drain pass 2 (2026-11-29)

`D_main_bss_80138458` and `D_main_bss_80138740` are now `gPlayerViewCameras + 0x1F0` / `+ 0x4D8` at every reloc
site, and both externs are gone from this file. `resetPlayerCameras` matches. `transitionFromDropCamera`
stays a draft at score 2. The natural `&gPlayerViewCameras[arg0][row]` scores 58. `&gPlayerViewCameras[0][row] +
arg0 * 6` (and five equivalent spellings) scores 2: the target adds row + base first and then the `arg0 * 0x5D0`
offset, and gcc adds the offset first. Tried: `[arg0] + row`, byte-offset casts, `arg0 * 6 + ...`, flat
`[0][row + arg0 * 6]` (26).
Permuter (1200 s, -j 3) on that draft: best candidate (reusing `a` for the row pointer) is still check_func score 2.

## Depth pass 2 (2026-11-29)

Three of the five assigned functions match, one is down to a relocation name, one is unchanged.
`check_func.py src/main/effect_objects.c` ends in `OBJECT MATCH` (29 matched in C, 7 still asm).

### Matched

- `transitionFromDropCamera` (153, was score 2): the second object pointer is the natural
  `&gPlayerViewCameras[arg0][gPlayers[arg0].inner.unk1C8]`, assigned to the same variable `a` that holds slot 5
  at the top. The natural form gives the target's add order (row + base, then `+ arg0 * 0x5D0`); with its own
  variable the result's pseudo gets a preference for s2 (the dying offset register, allocated by local-alloc),
  which is where the old score of 57-58 came from. With one variable the pseudo is live from the top and conflicts
  with s2, so it takes a1 as in the target. Dumps (`-dlg`) showed this directly.
- `setCameraFollowDistances` (246, was 66): five changes, each confirmed on its own.
  - The `unk04` if-chain is a `switch` with `case 2`, `case 3` and `default`. Because `unk02` was just checked to be
    3, CSE compares against the register holding `unk02` (`beql v1,a0`), and reorg folds the case-3 store into the
    branch delay slot. That gives the target's block order.
  - The settings flag is `gGameSettings.unlockAndSettingsFlags[idx] & 0x1000000`, read inside the loop. loop.c
    hoists `&gGameSettings + idx*4` after `idx * 0x5D0`, which fixes the two stack-slot spill orders. The old
    `gs` pointer set before the loop got them swapped.
  - The inner brake test reads `obj->unk0C` again instead of `j` (target recomputes the two addresses), and is
    two `if`/`else if` statements that each store `b` instead of one `||`. The `||` form swaps f24/f26 for `a` and
    `scale`: their global-alloc priorities only tie (and the lower pseudo `a` goes first) at some loop lengths.
  - `approachVec3Inline` now takes `(target, f, vel, pos)`. That order of the inline's argument evaluation gives
    the target's `addiu v0,sp,16` before `addiu a1,s0,100`.
  - `do { t2[0] = 0; t2[1] = 0; } while (0);` keeps the `t1[0]` reload below the two zero stores (permuter, 900 s,
    found it after the restructuring).
- `applyCameraLookAround` (452, new): matched from the m2c shape after these fixes:
  - `D_8010BDD8` is read as an x/y float pair per player (local `struct UnkStickXY` view, `STICK(j)` macro). An
    `f32 (*)[2]` view gives a separately computed (or symbol+4) address for `.y`.
  - The `obj->unk04 < 4` test goes through an `s32` copy (`(type = obj->unk04) < 4`). A direct u16 compare is
    shortened to `sltiu`; the target has `slti`.
  - Compare operands follow the target's load order: `fabs(E0) > fabs(E4)`, `fabs(D0) > D4`, `E0 > E8`.
  - The last `buildTransformMatrixFromEulerAngles` reads the just-cleared `m[3][2]` once into an `f32` local and
    passes it twice (lwc1/mfc1/move in the target).
  - `obj->unk0C` is read at every use, never cached: the target reloads it after each float store to `obj`.
  - New local declarations: `craftCockpitLookLimits` moved above it (with a comment on the a/b/c limits),
    `gDebugFreeCameraActive`, a second `extern u8 gMissionPaused`, and local prototypes `u8
    getHudSecondaryWeaponCount(void)`, `u8 isBombSightActive(void)`, `f32 getCockpitDisplayTimer(void)` (they
    agree with `include/mission_overlay/hud_targeting.h` and `cockpit_model.h`).

### Drafts

- `setupPlayerViewCameras` (262, was 156, now score 2, reloc name only). The draft is complete;
  instruction for instruction it equals the target. What moved it:
  - `unk90` as an address computed from scratch (not `pl + 0x284`). This stops the case-1 and case-2/3 tails being
    cross-jumped: the reload-register rotation then differs between the two tails, as in the target.
  - `row = idx * 3` set in the `for` init and the object as `((struct CameraObject (*)[2])gPlayerViewCameras)
    [row][i]`. The target hoists `idx*3` into a stack slot (`lw t0,0x30(sp)` each iteration), which also fixes the
    `craftCockpitLookLimits` reload registers (t1/t2).
  - `for (...; def++, i++)` (increment order). The first parameter is typed `struct UnkEffectPieceDef *def`
    (forward declaration added to the local prototype). The case-1 stores are in D4, E4, E8 order.
  - The matrix, the player and `unk250[12]` are all taken from `gPlayers`: `(u8 *)&gPlayers[idx] + 0x254`,
    `&gPlayers[idx]` and `(u8 *)&gPlayers[idx] + 0x284`. Only then does CSE derive the player from the matrix
    constant and `unk250[12]` from the player (`addiu v0,v0,-0x254` / `addiu v0,v0,0x284`), as the target does.
    With `gPlayerCraftMatrices` as the base, `unk250[12]` is derived from the matrix symbol itself (score 3).
  - **Remaining:** the target names the first `%hi/%lo` pair `gPlayerCraftMatrices`; mine is `gPlayers+0x254`.
    Fix in `reloc_addrs.txt`, then re-split and snapshot:
    `rom:0x51CF4 reloc:MIPS_HI16 symbol:gPlayers addend:+0x254` and
    `rom:0x51CF8 reloc:MIPS_LO16 symbol:gPlayers addend:+0x254`. After that, switching the draft on should match
    (re-check with `check_func.py`). The old `PLAYERS_FROM_8013800C` macro is gone; a comment above the function
    explains the dependency.
- `finishLevelDatCamera` (93, score 12, unchanged). Dumps show the cause. `item2` (5 refs, 11 insns) has
  a lower global-alloc priority than the switch index `type` (5 refs, 9 insns), so `type` takes v1. And the case-2
  `%hi(D_8010C9E0)` is block-local: local-alloc gives it v1 before global allocation runs, so `item2`, which is
  live in that block, conflicts with v1. In the target that `%hi` is in a0. So during local-alloc something
  local held v1 in the case-2 block, presumably a block-local copy of `item2` that survived CSE. No legal C
  produced one.
  Tried this pass, none better than 12: reusing `item` for the second lookup (no extra move, still 12), a
  block-local copy in case 2 (CSE removes it), a `pos` pointer local (21), the flag store first (12), natural
  pos/flag order (12), and a struct-copy local (38). `case 2: ...; break;` into the shared tail gives exactly the
  target registers, but it loses case 2's own copy of the flag store (15). No permuter run (no structural change).

### Tools and method notes

- `-dlg` dumps (cc1n64 under wibo with `-dlg`, from a scratch dir) were what solved `activateScene...` and
  explained `destroy...`. `;; N regs to allocate:` gives the global allocation order, and the `Register N used R
  times across L insns` lines give the inputs to its priority (`floor_log2(R) * R / L`, truncated to an int). Ties
  go to the lower pseudo number. A float param's use inside a loop counts double (refs are weighted by loop
  depth), so small changes in loop length can flip two params with equal refs.
- Orchestrator follow-up: `D_8010BDD8` is now declared `struct UnkStickXY D_8010BDD8[]` (an x/y float pair per
  player) instead of `f32[]` with a `STICK(j)` cast view, and the player-0 reads use `[0].x` / `[0].y`. Still
  `OBJECT MATCH`.
- Orchestrator: `rom:0x51CF4` / `0x51CF8` now name `gPlayers+0x254` in `reloc_addrs.txt`; after a re-split
  `setupPlayerViewCameras` is enabled and matches.

## Depth pass 2 (2026-11-30)

Three of the five assigned functions match, one is a new draft, one is unchanged. `check_func.py src/main/effect_objects.c`
ends in `OBJECT MATCH` (33 matched in C, 3 still asm: two drafts and `fake_func_800538AC`).

### Matched

- `startCrashCameraRandomView` (550). Shape of `startCrashOrbitCamera`, plus a 4-way `switch` on a `u16 type`.
  - Init block literal order is 1, 80, -45, 45, 0.0333, 0.075, 10, 0.3515625, 1.5: the stores go `... D4, E4, E8,
    A4, ...` and end `unkB8 = 0.3515625f; unk00 |= 0x53; unk94 = 1.0f; unkB8 = 1.5f;`.
  - `case 0: default:` share one block; without `case 0` gcc builds a different compare tree.
  - `fabsfAsm` for every `abs.s`.
  - The target re-loads the node's type (`gSceneViewSlots[...].unk04->unk04`) after the switch and never uses
    it. That is a 3-way `switch` on it whose three arms are the same `unk10 = unk28.m[3]` copy: jump2 cross-jumps
    the arms after reload and deletes both branches, but `delete_computation` only walks back to the previous jump,
    so the `lhu` survives. An `if (x == 3) A else A` (one branch) loses the load too (the walk reaches it).
  - Case 3: the stores are written `y, z, unkAC, x`. The literals (0.05, -0.375, -0.75) are placed by sched1 order.
- `updateCameraPosition` (584).
  - `unk90` is now `struct UnkEffectVec3 *` (it holds `&gPlayers[idx].inner.unk250[12]`); the two casts in
    `setupPlayerViewCameras` changed to match, still matching.
  - Case order in the source is 0, 2, 1, 3, 4: case 2's `if (v != 0) transform` tail is cross-jumped into case 1's.
  - Case 3's speed step: `len` and `f` are separate variables; `step = obj->unk9C; speed = f * step; ...;
    f = fabsfAsm(diff); step = step * dt; f = f * dt;`. Reusing `step` and `f` (assigned more than once) gives the
    target's sched1 order and registers (score 33 -> 3). The fabsfAsm is a scheduling barrier, so the `step * dt`
    multiply must come after it in the source.
  - The `lw; lui 0x410; and` test is `!(obj->unk00 & 0x400) && !(obj->unk00 & 0x10)` with the plain u16 field:
    fold_truthop merges the two bit tests into one word-sized access. No union or pun needed. (`& 0x410` gives
    `lhu; andi`.)
  - The `>= 2.5f` block needs `if (!(...)) goto skip;` with the shared `m[3] = unk10` stores after it; a nested `if`
    reorders the blocks (18).
- `updateCameraOrientation` (787).
  - The pitch/yaw-from-direction code is `static inline orientTowardMatrixInline(dst, src, angles, roll)` with its
    own `d[3]`: every expansion uses the same temp slot (sp+0xF0), so the case-1 and case-4 copies are identical and
    get cross-jumped (EBF0), as in the target. The inline must NOT call `buildRotationMatrixFromEulerAngles`: the
    callers do it with `obj->unk1C.x, obj->unk1C.y` and either `0.0f` (case 2/3) or `obj->unk1C.z` (cases 1, 4).
    Passing `roll` or `angles[2]` gives `mfc1` / `lw 8(s0)` (scores 27-43).
  - The `finishLevelDatCamera` call is written twice (once with NULL); one call with a selected argument
    loads `unk0C` once.
  - `case 2: case 3:` is one block; the decision tree then matches.

### Drafts

- `handleCameraViewButtons` (623, new, score 555). Complete and correct; it inlines
  `startSceneNodeTransitionInline` (four copies, 0.75f, 0.0f) as the target does. What differs is the loop
  strength reduction around `gPlayers[i]`. The target has three 0x2A0-stride givs: `i*0x2A0` alone (spilled to
  sp+0x10), `pl = &gPlayers[i].inner` (s7, init `lui gPlayers+4`) and `&pl->unk250` (s3, init `a3 = gPlayers+4;
  s3 = a3 + 0x250`). `gPlayers[i]` itself is rebuilt in the check block as `sp10 + (t0 - 4)` with `t0 = gPlayers+4`
  rematerialized. That pattern means: a `gPlayers+4` pseudo that loop moved out (and reload rematerializes), and a
  `t - 4` insn that loop did NOT move. In every form I tried, loop either moves both (`-4` is moved by the "forces"
  rule when its only dependency moved: `&gPlayers[i]` then becomes a giv of its own), or moves neither (`pl` is
  then not a giv). Tried: no `pl` (662), `pl` at loop top + `p = &gPlayers[i]` after the checks (555, kept),
  `pl` right before the checks (736), `pl` as a biv `pl++` in the `for` (576; check block then matches except
  `lui gPlayers` instead of `gPlayers+4 - 4`, frame +8). `-dL` dumps: the movable decisions are in `a.i.loop`
  ("move-insn ... not desirable / forces N"). Not permuted (score too high).
- `finishLevelDatCamera` (93, score 12, unchanged). Tried this pass: case 2 as an inline helper taking
  `item2` (12) and taking `&item2->pos` (21). No permuter run (no structural change).

### Locals and declarations added

`extern s32 D_8010CA1C`, `extern s32 D_8010BEA8[][16]`, `extern struct CameraObject gPlayerCloseViewCameras[][6]`
(slot 1 of `gPlayerViewCameras` under its own symbol), `s32 countTrailingZeros16(u16)`,
`void finishLevelDatCamera(s32, char *)` (declared before its first caller), and the
`gDebugFreeCameraActive` / `gMissionPaused` / `gPauseRequested` / `D_main_bss_80138926` externs moved up to
their first user. No header changes needed.

### Method notes

- `delete_computation` (jump.c) keeps a dead load when the deleted branch is not the first use of the value: a
  target `lhu` whose result nothing reads is the trace of a multi-way test on it whose arms became identical.
- A pair of single-bit tests on the same u16 field (`!(x & A) && !(x & B)`) can come out as one 32-bit `lw; and`
  of the containing word (fold_truthop picks the mode from the struct alignment).

Orchestrator follow-up (2026-11-30): `UnkEffectMtx` and `UnkEffectVec3` are replaced by the shared `struct PlayerMtx`
(player.h) and `struct Struct3f`; `unk250[9..11]` reads are `unk250.m[3][0..2]`. `setupPlayerViewCameras`
only matches with the matrix and unk280 addresses written in bytes from `&gPlayers[idx]` (commented as a matching
trick): the field form makes gcc take gPlayers+4 as the base instead of gPlayers+0x254.

## Depth pass

- `finishLevelDatCamera` (93): **matched**. In case 2, `flags = D_8010C9E0;` then a `do { } while (0)`
  around an `if ((s32)item2 > 0)` whose two arms are identical (`z = item2->pos.z; D_8010C9E0 = flags | 0x80;`).
  jump2 cross-jumps the arms away (no code), but the block split makes the case-2 `%hi(D_8010C9E0)` span blocks,
  so global-alloc (not local-alloc) gives it a0 once item2 has v1. The `do while (0)` gives item2's uses one
  loop-depth weight, so item2 outranks the switch index and gets v1 first. Commented in the source.
- `handleCameraViewButtons` (623): draft **555 -> 18**. What did it (all commented in the draft):
  - `players = gPlayers; p = &players[i];` after the first `continue`s, and `players` read in a no-op
    identical-arms `if ((s32)players < 0)` around `obj->unk00 &= ~0x400`. Because players is set after a jump
    (maybe_never) and is not block-local, loop.c does not hoist the `-4`, and `&gPlayers[i]` is rebuilt as
    `sp10 + (gPlayers+4 - 4)` as in the target.
  - `MTX(i)` (an integer-address form of `&gPlayers[i].inner.unk250`, a `#define` above the draft) gives the CSE
    related value gPlayers+4+592 and the s3 giv. The `(cur->unk08 + 1) % 5` inline call takes the loop-top `mtx`
    local and every other use takes `MTX(i)`. Out of all 2^7 combinations, that one brings the loop to 602 "real
    insns", so the constant-1 movable is hoisted and spilled (the target rematerializes `li tN,1`). Above about
    600 it stays in the loop.
  - The `obj` index in switch_view reads `p->inner.unk1C8` instead of `pl->unk1C8`. With one fewer ref, pl's
    priority drops below i's (1704 vs 1696 before), so i/pl land in s6/s7.
  - Left: that index load is `460(a0)` instead of `456(s7)`. The spill slots of `i*672` and `i*3` are swapped.
    The `gPlayers+4+592` init is scheduled later in the prologue, and its `+672` is emitted after s4/s5 at the
    loop end. These follow pseudo order (giv creation order), and I found no source handle for them.
  - One permuter run (15 min, on the score-39 version) found nothing better.

## Depth pass 16 (2026-12-03)

`handleCameraViewButtons` (623): **matched** (draft was 18). `check_func.py src/main/effect_objects.c` ends in
`OBJECT MATCH` (35 matched in C; only `fake_func_800538AC` is still asm). There is no build-check fork lead: the
fork has this function as `INCLUDE_ASM` too.

What the old draft had wrong, and what fixed each part (all read from `-dL` / `-dl -dg` dumps):

- **The `players` identical-arms branch is gone.** Its job was to stop loop.c hoisting the `gPlayers+4 - 4` of
  `p`. That insn is not "desirable" on its own (savings 1, life 1); it was moved only because `force_movables`
  ties it to the `gPlayers+4` movable when it is that register's **last use** (`move-insn forces 29` in `.loop`).
  Setting `mtx = MTX(i)` right **after** `p = &gPlayers[i]` makes the `+592` add the last use, so the `-4` stays in
  the loop with no trick. (A live `players` variable also put the `-4` result in a2 instead of v0.)
- **Giv reduction order = spill slots and loop-end increment order.** loop.c reduces givs in reverse order of
  each group's **last** occurrence in the body; the reduced pseudos are numbered in that order, which decides
  the stack slots of the spilled givs (lower pseudo = 16(sp)) and the order of the `addiu sN,sN,stride` at the
  loop end. The target needs: the `&unk250` giv's last occurrence between the last `[i][2]` (1488 stride) and the
  inline's `gPlayerAuxCameras[i]` (992 stride), i.e. the standard_view call's argument; and a fresh `i*672`
  after the `%5` path's fresh `i*3` (that path starts at a join, so CSE recomputes `i*1488` from `i*3`).
  - `%5` call: `MTX(i)` (not `mtx`): after the join CSE has no copy, so it is a fresh `i*672` giv.
  - standard_view call: CSE (path-following through the else-if chain) folds `MTX(i)`, `mtx`, field forms and
    every reassociation into `mtx`. Only a spelling with different RTL survives CSE while loop.c still sees the
    same giv: `- -i * sizeof(struct player_struct)` (kept, with a `TODO(revisit)`) or `(i << 5) * 21`. If the owner
    rejects this spelling, the function goes back to a draft at score 8 with the plain `mtx` there.
- **`pl->unk1C8` in the switch_view index** (target `lw v1,456(s7)`), not `p->inner.unk1C8`. With it, pl had one ref
  too many against i (1700 vs 1691 priority). The else-if arm now `goto setView;` into the `%5` path's
  `pl->unk1C8 = obj->unk08;` instead of its own copy (jump2 cross-jumped the two copies anyway), which drops pl's
  refs from 19 to 18 and gives i/pl s6/s7.
- The constant-1 hoist (target rematerializes `li tN,1`) still depends on loop.c's size threshold: move_movables
  lowers `threshold` by 3 after every insn it moves, so both the loop's "real insns" count and the number of
  earlier moves decide it. The match has 599 insns and 12 moves before it. `mtx` must stay live (used in the
  drop_camera copy), or CSE stops relating the drop_camera `MTX(i)` to `gPlayers+4` and an extra
  `gPlayers+596` constant is hoisted, which pushes the constant 1 out.
- Uses of `mtx` vs `MTX(i)` at the other sites: only the `%5` call must be `MTX(i)` (all 16 other combinations
  were scripted); the rest now read `mtx`.

Permuter: one run (6 min, on the score-18 version, killed when the hand work overtook it) found the CSE-defeating
standard_view argument (`- (-(i * size))`, score 18 -> 8), which led to the rest.

## Phase 4 trick cleanup, 2026-12-06

- `finishLevelDatCamera`: `if ((s32)item2 > 0)` with identical arms is now `if (item2 != NULL)` (same code),
  marked `TODO(revisit)`. The depth-1 `do { } while (0)` around it is still needed (without it, or with the
  case written as plain statements, item2 and the switch index swap v1/a0: score 12). Also tried a `type` local,
  `item` reused for both lookups, the flags load in different places: all 12.
- `setCameraFollowDistances` (barrier comment reworded), `startCrashCameraRandomView` (`TODO(revisit)` on the
  three identical switch arms): comments only.
- Final: `35 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## Vec3f cleanup, 2026-12-06

Region warnings 59 -> 0. Added a file-local `struct UnkEffVec3 { Vec3f f; }` (an array member, so struct copies still
work) and used it in place of `struct Struct3f` for `CameraObject` `unk10`, `unk1C`, `unk64`, `unk84`, the `v`
member of `UnkEffectVec3Bits`, `unk90` and the local triples (`a`, `b`, `axis`, `v`, `saved`, `pos`). Every `.x/.y/.z`
became `.f[0..2]` and `&p.x` became `p.f`. In `updateFreeFlyCamera`, `m` is a `Mat4x3` and `mtx` a
`f32 (*)[3]` row pointer to `obj->unk28.m`, so the whole frame is passed without casts. The cast to `struct Struct3f *`
for `findSegmentObjectSphereHit` stays (its prototype's type). No sites kept; `check_func.py` ends in OBJECT MATCH.

## Data and bss in C (2026-12-12)

Owns `9EAE0.data.s` 0x0-0xCF0: `gDefaultViewport[1][4]`; nine `struct UnkEffectPieceDef[6]` camera tables (`gAWingCameraDefs`, `gFalconCameraDefs`, `gTieInterceptorCameraDefs`, `gSnowspeederCameraDefs`, `gT16CameraDefs`, `gXWingCameraDefs`, `gYWingCameraDefs`, `gVWingCameraDefs`, `gKoelschCameraDefs`); `craftCameraDefTables[9]`; `gCableCamActive` (u8; the 4-byte slot is the u8 plus alignment padding); `gCableCamItemName` (`char *` = `strCableCam`, so `extern char strCableCam[]`; the cast at the one use was dropped); `gNpcTrackCameraTarget` (u16 0xFFFF). `struct UnkEffectPieceDef` moved to the top of the file (its forward declaration is gone). The rest of the 12-byte `gNpcTrackCameraTarget` splat object is unlabelled tail data, defined as fillers `D_main_8009EBC6` (u16 0), `D_main_8009EBC8` (u32 0x45000155) and `D_main_8009EBCC` (u32 0); a `u16[5]` gets 4-byte alignment and shifts. Deleted the file-local externs of the defined symbols. OBJECT MATCH.


## Data and bss (80136FD0 0xAB0-0xAE0)

- `gNpcTrackCameraEyeMtx` (0x30): the anonymous struct was already in the file as an `extern`; it is now the definition.

## strCableCam (Task 9, 2026-12-13)

The standalone rodata `main/3B4C0` (`strCableCam`, `"__cable_cam"` plus 4 zero bytes, 0x8003A8C0) is this file's.
Its only user is `gCableCamItemName`, and this file's first rodata constant is a `double` (0.5), whose 8-byte
alignment explains the 4-byte gap. `gCableCamItemName = "__cable_cam";` now emits it at `.rodata+0x0`; the local
`extern char strCableCam[]` is gone. Before the flip, the candidate `.rodata` equalled the 3B4C0 bytes followed by
the reference `.rodata` (0x320 bytes). Yaml: the 3B4C0 line is gone and this file's `.rodata` starts at 0x3B4C0.
The `strCableCam` label left `symbol_files/main_overlay.txt`. After the flip and snapshot: OBJECT MATCH.
