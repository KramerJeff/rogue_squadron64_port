# src/main/craft_npc_spawning.c report

Final state: `OBJECT MATCH` (9 matched in C, 9 still asm = 7 drafts + updateDestructionDebrisNpc + fake_func).

## Matched (new this pass)
- resetCraftShadowTextureIds (11): `for (i = 13; i >= 0; i--) arr[i] = v;` with `u16 v = 0xFFFF` local (a literal put `li v1,13` first).
- loadCraftShadowTextures (77): matched first try; `while(1)` + if/else-if chain over slots 9..12, string `D_main_8003C960` as `extern char[]` (string lives in 3D560 rodata).
- load_naboo_starfighter (92): HMT texture-table validation. Needed `&((struct full_image_header *)(off + (u32)buf))->ent` for the `addu v0,a1,s2` operand order.

## Drafts (all `#if 0` under INCLUDE_ASM; all compile when enabled together)
The whole .rodata of this file is still in separate asm segments (`asm/data/main/3D560.rodata.s` and `3D5D0.rodata.s`); the target `.rodata` size for this object is 0. Every float literal and the jump table therefore cannot match yet. In every draft below except where noted, `.text` is instruction-identical and only literal relocations differ:
- sampleCraftShadowGrid score 2: 0.5f = D_main_8003C978. 3x3 grid of Vec3f at ctx+0x178; corners are computed first, then midpoints. Midpoint statement order matters (v1, v3, v4, v5, v7x, v7z).
- updateCraftShadow score 12: 2^31 x4 (from the float to u32 conversion, emitted by gcc itself), 1.0f, 0.5f = D_main_8003C988..C99C. Tricks: `ABS()` macro on the s16 field (gives the bltzl/negu shape), `if (x != 0) x = -x; else x = 1;`, a quad pointer loop (`q->alpha = a; q++`), and a `next = *head` temp for the list insert.
- staticShadowNpcHandler score 2: 100.0f = D_main_8003C9A0. Needs `volatile` on `D_main_bss_80139594` AND on `state->pos[3]` to keep the global load after the pos stores (a hack; perhaps the real types differ).
- fadingShadowNpcHandler score 6: 1.0f/100.0f/0.5f = D_main_8003C9A4/A8/AC. CurvePathParams is 12 floats (frame size). Needs `ctx->unk18 = state->timer` before `ctx->unk10 = 0`. Same volatile hack (D_main_bss_80139574, pos).
- attachDebrisModelVariant score 8: jtbl_main_8003CA00 + 0.25f x3 live in 3D5D0 rodata, and that rodata references the `.L` jump labels, so check_func also reports "other objects reference .Lmain_8006CA2C..". Needs the `default:` case first in the switch, and the `mtx = mesh->mtx` temp.
- allocateCraftShadow score 8: 6 rodata (2.0/1.0/0.5 = D_main_8003C97C/80/84) plus one real scheduling diff: `addiu a0,s1,0x6C` (the &ctx->unk6C arg for resetMeshFrameStamp) lands 3 insns early. Chained assignments (`a = b = c = 0`) give the target's reversed store order.
- getPlayerPosition score 2: `.text` identical. The target relocation is `D_main_bss_80137DBC+0` with the +4 in the final addiu (splat's name for gPlayers+4), while C gives `gPlayers+4`. I could not get gcc to emit an unfolded sym+0 against a separate extern: nested structs, casts and index-first forms all fold the +4. Fix options: a symbol_addrs/undefined_syms change mapping it to gPlayers+4, or accept it.

## Not attempted
- updateDestructionDebrisNpc (851 insns, over the 600 cap; also has a jump table in 3D5D0 rodata).

## Header problems found
- `include/main/texture_loader.h` uses the include guard `MAIN_1D000_H` (copy-paste bug), so `main/math_vec_trig.h` is silently skipped whenever texture_loader.h is included first. Worked around with local prototypes for translateMat34 / buildScaleMat34 / rotateMat34X-2 (and buildTranslationMat34).
- `include/main/dat_file_loading.h`: `void isNpcWithinActiveReferenceRange(Vec3f)` is wrong; callers use its return value (s32). Declared locally as `s32 isNpcWithinActiveReferenceRange(void *)`. It is not included here, so there is no conflict.
- `sampleCraftShadowGrid` is called with 5 args (two extra f32 0.5f in a3 and on the stack), so the prototype is `(f32 *, struct CraftNpcCtx *, struct BankingBasis *, f32, f32)`.

## Local types added in the file
CraftShadowQuad (0x28: tex at 0x8, u/v shorts, alpha at 0x27), CraftNpcCtx (0x1E4: grid[9][3] at 0x178, bitfield/union flags at 0x78, quads[4] at 0xD8, mtx at 0x3C overlapping unk60..68, so it is accessed by a cast), SplineWalkerState/Args, StubMarkerState/Args, CurvePathParams, BankingBasis (pos/fwd/up), CraftNode, CraftPrimList, CurvedPathRefA/B (gLevelTerrainLight0 / 80138D1C), DebrisMesh/Obj/Params/State. Externs for the 3D560/3D5D0 strings as `extern char[]`.

## To unblock
Migrate main/3D560 + main/3D5D0 rodata into craft_npc_spawning.c (remove those yaml rodata segments, or give them to this file). The 6 rodata-blocked drafts should then match as written (allocateAndInit still has the 1-insn scheduling issue). Literal order in each draft follows the rodata order.

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- attachDebrisModelVariant (124): MATCH. The old note that this was rodata-blocked is out of date: the file now owns
  that rodata. Our draft matched once the four `extern char D_main_8003C9D0..` names became string literals. Their
  body was not needed.

## Legitimacy fixes

`spawnStaticShadowNpc` takes `(void *, f32, f32, s16)`; template fields retyped. The duplicate include guard that hid `main/math_vec_trig.h` after `main/texture_loader.h` is fixed. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30): giant updateDestructionDebrisNpc

**updateDestructionDebrisNpc (851 insns, two jump tables) MATCHED.** The file is now fully C (only the
`fake_func_8006D8FC` padding stays `INCLUDE_ASM`) and ends in `OBJECT MATCH`. The `INCLUDE_RODATA` line for
`D_main_8003CAE4` is gone: both jump tables and all 31 float literals come from the compiler, and the two garbage
words after the last literal (`0x3C01003F, 0x01415824`) are a `.word` block after the function. No permuter result
was used (one run was started at score 10 and killed when the hand fix matched).

Score history (check_func): first compiling draft 79 (854 insns) -> 39 (852) -> 12 (851) -> 10 -> MATCH.

Timings (wall clock): briefs, sibling reports and the `.s` about 25 minutes; types, callee prototypes and the whole
handler in one go about 25 minutes (compiled first time); 79 -> 10 in four check runs (about 15 minutes); the last
register swap about 30 minutes (one `-dg -dl` RTL dump to read the allocation priorities).

### Structs (all local to the file)
- `struct DebrisState` (the context, `self->unk04`, not malloc'd) now has its whole layout: `Mat4x3 frame` (rows
  position, forward, up, velocity), mesh 0x30 (now `struct MeshInstance *`, so the old
  `DebrisMesh`/`DebrisMeshObj` views are gone: attachDebrisModelVariant reads `object_entry->afloat` and
  `meshdef0[0].mtx` and still matches), params 0x34, radius 0x38, four NPC slot ids 0x3C-0x42, `u8` out-of-range
  counter 0x44, destroyed flag 0x45, visible flag 0x46, `struct GlowNode dat` 0x48 (copied from main/debris_npcs.c).
- `struct DebrisParams` (dat item spawned from main/dat_npc_setup.c): `u16 unk06` (set to 0xFFFF on teardown), pos 0x10,
  rot, scale, name 0x5C, the turret-style union at 0x6C of `s32 health[4]` (per difficulty) and the
  `struct UnkObjectiveArgs` at 0x70, detail level 0x88, fourth-slot flag 0x8C, variant 0x90 (passed as `u8`, which
  gcc narrows to `lbu 0x93`), scaleOverride 0x94, 0xA0 (damage only from others than player 0), 0xA4 (no second
  slot).
- `union DebrisMsg` is the handler's third parameter: `tmpl` (1), `dt` (3), `render` (4), `struct DebrisHitMsg hit`
  (5: slot, owner, kind, damage, `struct DebrisProjectile *proj` with pos 0x00 and power 0x20), `struct
  DebrisSetMsg set` (9, as the turret's), `struct DebrisInfoMsg info` (11: type at 0x02 = 0x14, health at 0x04).
  Message 9 falls through into 11.

### What decided it
- **Message 1 must use the parameter itself**, not a `tmpl = arg` copy (the copy gets its own saved register, s2,
  where the target keeps the template in s0 and the constant 1 in s2). Hence the union parameter: `arg->tmpl.x`.
  Messages 5 and 9 do take copies (`hit = &arg->hit` in s6, `set = &arg->set` in s2), as in the target.
- Block-local variables per case/block: case 1's `s`/`r`, the hit block's `a`/`b`, the debris loop's `a`/`b`,
  and the death block's floats. Function-wide `a`/`b`/`s` put the values in the wrong saved FPRs (79 -> 39).
- `b = fabsfAsm(..) * c + c;` as one expression keeps the add in the `jal rand` delay slot; `b *= c; b += c;` sinks
  the add below the call.
- Case 1's largest-axis test is `if (scale[1] > scale[0])` (loads scale[1] first), then `scale[2] < scale[1]`,
  `else if (scale[0] < scale[2])`, `else s = scale[0]`.
- `u8 spawned` in the hit block (the target's `andi s0,0xFF`), `(u8)attachDebrisModelVariant(..)` in message 5 (the
  target truncates the return value), `u8 r` for the getCutsceneDestroyedModel / health test in message 1.
- The hit-kind switch: case 12 first, then 10/11/13/14, then `default` falling into an explicit `case 8: case 9:
  break;` (needed for the 8..14 table).
- Debris count: `n = (s16)((s16)rand() % 3) + 4; n *= f;`; the c clamp is a nested ternary; the burst's
  `(gGameSettingsFlags1 & 1) ? e / 1.5f : e` ternary gives the target's `mov.s` and shared 1.5.
- **The last difference (score 10)**: c (the 1..3 clamp) and the loop-hoisted 64.0f had f24/f26 swapped. The lreg
  dump gave c 8 refs over 152 insns and the 64.0f pseudo 7 refs over 126, so c won global-alloc priority
  (`floor_log2(refs) * refs / live_length`). References are weighted by loop depth, so a `do { } while (0);` around
  the debris count computation and the loop raises the in-loop refs of the 64.0f pseudo (and of n, which needs it
  too: with the do-while around the `for` alone n dropped from s2 to s4) without changing any instruction. With the
  do-while *inside* the `for`, loop.c stopped hoisting `&at`/`&dir` (the `for` is no longer innermost).
- Everything else (the slot-table ternaries, the `ctx->params` reloads, the objective call through a block-local
  `t`, the cross-jumped `destroyNpcSlotByIndex(self->unk16); return 1;`) came out right from the sibling idioms.

### For the orchestrator
- `include/main/craft_npc_spawning.h`: `attachDebrisModelVariant` should return `u8` (its only C caller truncates the result,
  worked around with a `(u8)` cast). `updateDestructionDebrisNpc` has no header prototype (main/dat_npc_setup.c declares
  `s32 updateDestructionDebrisNpc();`); it could be `s32 updateDestructionDebrisNpc(struct D_80130BB8_type *, u16,
  union DebrisMsg *)` or take `void *` with the union kept local.
- Local prototypes: `getCutsceneDestroyedModel(char *, char *, s32, u8)` (matches its definition in
  cinematic_overlay/cutscene_player.c) and `transformMeshPartIntoWorld(u8 *, void *)` (matches main/object_collision.c); neither has a
  header. `gNpcCategoryHeadCollidables` is its own splat symbol (element 14 of `gNpcCategoryHeads`), declared locally as
  `extern u16`.
- Housekeeping slip: early in the session I wrote `chk.sh`, `func.c`, `splice.sh` and `new.c` into the session
  scratchpad shared with the orchestrator; `chk.sh` already existed there and was overwritten (`new.c` may have
  existed too). My other files were moved to `~/rs64_work/giant_debris2/`; the old `chk.sh` could not be restored.

## Phase 4 trick cleanup, 2026-12-06

`check_func.py`: 17 matched in C, 1 still asm, 0 not matching, OBJECT MATCH.

- Both `__asm__` rodata blocks that defined globals are gone. `D_main_8003C960` is now the literal
  `"pl_crafts/shadows_TM"` in `loadCraftShadowTextures`. `D_main_8003C9B0` is the literal `"pl_crafts/koelsch_HMT"`
  in `load_naboo_starfighter`; the ten non-zero bytes after it (`80 05 45 01 00 04`, then a zero word) are C data
  after `getPlayerNpcSlot`: `const u16 rodata_junk_koelsch_HMT_0 = 0x8005;` then `const u32 rodata_junk_koelsch_HMT_1[]
  = { 0x45010004, 0 };`. A single `const u8[10]` does not work: MIPS gcc word-aligns char arrays, so it lands at 0x68
  instead of 0x66 (.rodata 0x10 too big).
- `volatile` removed from `SplineWalkerState.pos`, `StubMarkerState.pos` and `D_main_bss_80139594`. The volatile
  chain only kept the `D_main_bss_80139594` load below the `state->pos` stores. Reading the slot index as an aggregate
  member does the same: `((struct { u16 v; } *)&D_main_bss_80139594)->v`. `D_main_bss_80139594` is element [26] of
  the slot pool `gNpcCategoryHeads`, and `gNpcCategoryHeads[26]` gives identical code with only the relocation name
  different (`gNpcCategoryHeads+0x34`), like the `[10]` uses in this file.
- Kept, comments present: the trailing `.word` padding block (the allowed form) and the depth-1 `do {} while (0)` in
  `updateDestructionDebrisNpc` (re-tested: still needed, OBJECT DIFFERS without it).

## Housekeeping 2026-12-12

`struct CraftShadow` (include/npc_common.h) now embeds the engine's hob.h structs instead of flat fields:
`struct meshdef0_inner node` at 0x20 (its `mtx` is the translation matrix at 0x3C, so the old `posX/Y/Z` are
`node.mtx[3][0..2]`), `struct meshdef1 mesh` at 0x6C and `struct facegroup faceGroup` at 0xC8. npc_common.h now
includes hob.h. allocateCraftShadow, updateCraftShadow and the two shadow handlers use the typed members; the
`(u8 *)ctx + 0x3C` matrix cast and the local `CraftPrimList` are gone, and the mesh mode write is
`mesh.flags = (mesh.flags & ~0x0E000000) | 0x08000000` instead of a bitfield. The `CraftNode` cast for the draw-list
link stays, since meshdef0's `prev` is a plain pointer while the list stores the address of the previous `next`.
Only this file touched the fields. `check_func.py`: 17 matched in C, 1 still asm, OBJECT MATCH; `check_all.sh` shows
only files with no reference object failing.

## Data and bss

Defined `craftShadowQuadTemplate` as `u32[40]` (was `extern u8[]`). OBJECT MATCH.

## Data and bss in C (2026-12-12)

bss 0x30 defined right after `common.h` (the header declares the texture ids first): `gShadowOcclusionTestCount` (u16), `gShadowOcclusionTestFrame` (u32), `gCraftShadowTextureIds[14]`. No aliases. The `.data` range is not part of this batch.
