# src/main/debris_npcs.c report

Final: `src/main/debris_npcs.c: 18 matched in C, 4 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2).
Remaining asm: npcDebris1Update (draft), spawnOrientedEffectIfBudgetOk (draft), trailNpcHandler (1030 insns, skipped as over 600), fake_func_80072CE8 (padding).

## Matched this pass (14)
releaseMeshGlows (58), advanceMeshGlowBlink (66), spawnTrailNpc (70),
spawnOrientedEffectIfBudgetOkAlt (79), spawnOrientedNpc (80), spawnAttachPointTrailNpc (81),
randomDirectionInCone (88), composeRandomRotationMatrixVariant (93), spawnDebrisSmokeEmitter (132),
addMeshGlowsAtAttachPoint (173), loadSfxAsset (195), queueMeshGlowsForDraw (262),
shockwaveNpcHandler (278), createMeshGlows (392).

## Drafts
- spawnOrientedEffectIfBudgetOk, score 6: the only difference is that the 1e-4 template constant gets $f2 and is stored in the jal
  delay slot. The target loads it into $f0 and stores it before loading the stack arg. Tried every store order, and a
  static-inline copy of spawnShockwaveAtFrame (worse, 28). --try-compilers: gcc281 -O2 is best.
- npcDebris1Update, score 16: everything matches except (a) in the msg-3 bounce code the zero constant and `speed` get
  $f4/$f6 swapped, and (b) in msg 1 the `fwd.x` load is scheduled after the `fwd.z = 0` store (the target loads it before).
  Tried declaration order, block-scope locals, reusing `f`/`e` and `0.0f < d2`. Notes: the ground-info struct passed to
  sampleTerrainHeightAtWorldXz must be 0x28 bytes (normal at +0xC) to get the 0x80 frame. The bounce threshold literal is
  0x3D23D70B, which is `0.2f * 0.2f` and not `0.04f`. `if (s->unk58 < 0 || !(rand() & 3)) {...} else mesh = ...` gives the
  right block layout and keeps 0.5f in $f22.

## File-level things
- Rodata: `D_main_8003CEE0` (the 1.0f literal of spawnOrientedNpc) carries three trailing words (0x152A00C3, 0, 0x03688024).
  I removed its INCLUDE_RODATA and emit those three words with a top-level `__asm__(".section .rodata ...")` at the end of
  the file, as npc_at_st.c already does.
- `main/math_vec_trig.h` declares `normalize_vector` and `vec3NormalizeInto` as void, but both return the f32 length (both
  npcDebris1Update and queueMeshGlowsForDraw use or take the result). Worked around locally with
  `#define X X_hdr` around the include, then redeclared them returning f32. **Header fix suggested.**
  (Update: the header now declares `vec3NormalizeInto` as returning f32 and its workaround is removed;
  `normalize_vector` is unchanged.)
- `findAttachPointByName` is defined in mesh_objects.c as returning u8, but the caller here does a signed `blez` on the result.
  I declared it locally as returning s32.
- `computeNamedAttachPointTransform` is declared locally as `(void *, s32, s32, s32 *, void *, s32, s32)`. Its first argument
  is a mesh/attach owner pointer.
- Local declarations of `releaseMeshInstance(void *)`, `instantiateHobObjectByName` (returns `void *`) and `submitMeshInstanceIfVisible(s32, void *, Mat4x3, f32)`
  avoid conflicts between uses.

## Local structs added (all in debris_npcs.c)
GlowNode (0x38: branch nodes use +0x08 as a child array, leaves use +0x08/+0x0C as a list link, plus +0x10..0x14 s16 offsets,
+0x24 f32 angle, +0x34 RGBA), DatLink, UnkDatCamera (+0x18 pos, +0x24 dir, +0x48 list owner), UnkBurstVariantTemplate
(copied from explosion_effects.c with unk64 as `void *` and unk7C as u16), UnkMultiEventTemplate (0x1C), UnkOrientFrame and UnkVec3,
UnkOrientedNpcState (0x54) and UnkOrientedNpcArgs, UnkSfxRoot / UnkSfxQuad (gTrailRenderNodeTemplate render state and 7 quads),
UnkSfxMeshFlag (hobGlowFlags table), Debris1State (0x5E).

## Reusable tricks found
- s16 args: declaring the parameter as s32 and comparing `(s16)arg2 <= 0` fixed callee-saved register order (spawnMultiEvent and spawnNpcChild).
- Pointer temp `fp = &frame;` after the orthonormalize call keeps &frame in s0 (spawnOriented*). The same goes for `r = rot;` in shockwaveNpcHandler.
- A float zero shared across a call (spawnDebrisSmokeEmitter) needs a named local `zero = 0.0f` set after the 1.0f store.
- Reuse a float local for a later unrelated value to pick the target's FP register (queueMeshGlowsForDraw: `t` reused for the dir dot).
- `if (!(flag)) t += 0.6f; else t += 0.95f;` gives bnezl with the 0.95 literal emitted first.
- A switch over {1,2,3} with tree root 1 needs an explicit `case 0: break;`.
- Loop with two pointers (loadSfxAsset): `q = D.unkB0 = ...` pattern via `D.unkB0 = D.quads; q = D.unkB0;`, all fields through q, with q++ at the end of the body.
- Index loop `for (i = 0; T[i].name != NULL; i++)` gives the "hi in a0, init s0 after the test" shape where the pointer loop does not.
- `node->unk06 = D_89C[--D_898];` (pre-decrement) to reuse the decremented value.

## Depth pass

Final state: `20 matched in C, 2 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2). Both drafts
now match.

- spawnOrientedEffectIfBudgetOk (78): MATCH. The 1e-4 template constant is a named local initialised at the top,
  `f32 k = 0.0001f;`, and the template stores are written in offset order (`unk0C = k` first, `unk14 = arg4` last).
  Why: with the literal written in place, the constant is a pseudo set inside the spawn block, so sched1 ranks its
  store differently from the other five stores and puts it last; `arg4` then loads first and the constant is pushed
  to $f2. As a pseudo live from the function entry (REG_EQUIV to the constant), reload rematerialises the `lwc1`
  right before its single use, and sched1 keeps the stores in source order. Assigning `k = 0.0001f` just before
  the `if` matches too. Store order alone (every permutation) changes nothing.
- npcDebris1Update (380): MATCH. Three changes:
  1. msg 1: `f = *(volatile f32 *)&s->fwd.x; *(volatile f32 *)&s->fwd.z = 0.0f;`. Both accesses must be volatile;
     only then does sched1 see a dependence between them and keep the `fwd.x` load above the `fwd.z` store.
     A volatile load alone, or a volatile store alone, does not move it.
  2. msg 1 uses `speed` (not `e`) for the reloaded `fwd.z` (`speed = s->fwd.z; if (f == speed) {...}`). In the
     `.greg` dump `e` (11 refs / 35 insns) was allocated before `speed` (8 / 48) and took $f4. The extra refs move
     `speed` ahead of `e`, so the bounce code gets speed=$f4 and zero=$f6 as in the target. Reusing `d2` or `d`
     there instead, or splitting `e` in case 3 into a new variable, made it worse.
  3. case 3: `s->unk54 < s->unk44 && (e = s->unk44) <= (s->unk54 += 1.0f)` (assignment moved into the second
     comparison) loads `unk54` before `unk44`, as the target does. The `(e = s->unk44)` in the first comparison
     is evaluated first because it has side effects.
- Not touched: trailNpcHandler (1030 insns, out of scope).
- Needs nothing outside the file.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Audit fixes, 2026-11-29

U1 (`spawnTrailNpc` never sets `tmpl.unk04`): not a bug in effect. The original wrapper also leaves it
unset (the function matches). `trailNpcHandler` copies it to `data+0xB` on message 1 (0x80070244), but
its only read of `data+0xB` (0x80070590, the attach-point index for `computeNamedAttachPointTransform`) is behind
`bltz data+0xC` at 0x80070554. `data+0xC` is `tmpl.unk08`, which this wrapper sets to -1, and nothing in the
handler writes `data+0xC` again. No code change; a comment above the function records this. Object match.

## Depth pass (2026-11-30): giant trailNpcHandler

**trailNpcHandler (1007 insns per check_func, 1030 in the queue; one jump table) MATCHED.** The file is
now fully C (only the `fake_func_80072CE8` padding stays `INCLUDE_ASM`) and ends in `OBJECT MATCH`: 21 matched,
0 not matching. The jump table and all eleven float literals come from the compiler; no `INCLUDE_RODATA` line was
involved. No permuter result was used (two 900 s runs at score 2 found nothing; both were stopped/finished).

Score history (check_func): first compiling draft 273 (1006 insns) -> 249 (loop forms) -> 223 (arg casts) -> 97
(shared loop/count variables) -> 86 -> 72 (ME_TARGET macro, getPlayerNpcSlot in the compare) -> 15 (s16 st/step,
1007 insns) -> 14 (s16 key) -> 8 (`t` reused for the fade) -> 2 (k / n per branch) -> MATCH (inline owner lookup).

### What the handler is
A ribbon/trail effect that follows an npc (or one of its attach points): message 1 allocates the 0x2E0 context and
copies the sfx render node template `gTrailRenderNodeTemplate` into it, 2 frees the slot chain, 3 accumulates segment time
and fades the alpha (msg 12 starts the fade), 4 samples the npc position, writes up to 8 segments (two `s16`
vertices each, 1/256 units relative to `last`), builds the quads (vertex indices, `st`, colours) and links the node
into the draw list unless it is the player's own trail in a cockpit/first-person view.

### Structs (local to the file)
- `struct MultiEventState` (0x2E0): key 0x00 (slot from createNpcReference or 0xFFFF), npc 0x02, count 0x04,
  life 0x06, active/done/fade/attachIdx 0x08-0x0B, attachId 0x0C, width 0x10, accum 0x14, rate 0x18, last 0x1C,
  offset 0x28, colour 0x34, per-segment colours 0x38, `struct UnkSfxRoot root` 0x3C, `struct MeVtx verts[16]` 0x260.
- `struct UnkSfxRoot` (0x224) and `struct UnkSfxQuad` (0x34) moved above the handler. Quad 0x0C-0x12 are four `u16`
  vertex indices (was `pad0C[8]`) and `col` is `struct UnkColor4b col[4]` (loadSfxAsset now writes `.r/.g/.b/.a`;
  still matches). Root 0x00/0x04 are the draw-list links (`struct UnkSfxRoot *`), 0x70 the vertex buffer (`void *`).
- `struct UnkColor4b` is now a top-level struct (it was defined inside `struct GlowNode`; the permuter's parser
  could not see it there).
- `struct UnkMultiEventTemplate`: 0x10 is `struct MeVec3 *` (offset) and 0x14 `struct UnkColor4b *` (colour or
  colour array if 0x19); the two spawn wrappers cast their s32 parameters (the header types them s32).
- `union MeFrame` (Mat4x3 / 4 rows) for the npc frame from getNpcFrame and the local scratch matrix,
  `struct MeVtx`, `struct MeCamera` (gPrimaryViewCamera: mode u16 0x04, position 0x4C), `MeDrawMsg/MeDrawList`.

### What decided it
- **Loop forms.** msg 1 colour loop: pointer `q` + `for (i = 0; i < 7; i++)` (count up); msg 3 alpha loop and the
  msg 4 vertex rebase loop: explicit count-down `for (i = 7; i > 0; i--)` / `for (j = 16; j > 0; j--)` with a
  pointer (gcc 2.8 only reverses loops with at most one memory store, so the target's `addiu -1; bgtz` loops are
  written that way); the quad loop is `for (; i > 0; i--)` on the clamped count itself.
- **Variable sharing gives the s-registers:** `i` (s2) is the msg 1/3 loop counter and the segment count; `j` (s3)
  is the rebase loop counter and the first segment index; the unclamped count is `k` in one branch and `n` in the
  other (each gets its own register in the target).
- **`ME_TARGET` is a macro, not an inline**, and the player test is `ME_TARGET(data) == getPlayerNpcSlot(0)`: fold
  distributes the compare into the ternary arms and evaluates the call first through a SAVE_EXPR (`andi s0`); a
  `player` variable instead becomes a SAVE_EXPR copy (`move a0,s0`).
- **`s16 step, st`**: HImode pseudos keep `li v0,4096` (dividend) and `li t0,4096` (st) apart and produce the
  `move t1,v0` copy of the quotient. **`s16 key`** temp for `key = unk18 == 0 ? findFree(...) : -1`: a u16 constant
  0xFFFF is always `li 0xffff` in gcc 2.8 (no trunc_int_for_mode), an s32 temp adds `andi`.
- `t` reused for the msg 3 fade value (target $f6, the register of `t` in msg 4).
- **The last 2 points: `lw a0,12(v0)` above `move a1,zero`.** sched1 traces (`cc1n64 -dS` prints priorities and the
  ready list per cycle) showed the owner load and the attachIdx `lbu` both "blocked" by the memory-unit hazard of
  the stack-argument stores and then launched together. The target needs a basic-block boundary between the owner
  load and the argument setup: `static inline void *meAttachOwner(d) { if (d->key != 0xFFFF) return
  (void *)getNpcContextByIndex(getNextNpcIndexInChain(d->key))->unk0C; return (void *)getNpcContextByIndex(d->npc)->unk0C; }`.
  The load sits in each arm before the inline's return label; cross-jumping later merges the two arms into exactly
  the target's single `jal getNpcContextByIndex` with the `j` / `andi a0` join. Tried before that, all at score 2 or
  worse: separate `attach`/`owner` variables (u32, void *, block-local), nested call in the argument (13),
  `do { } while (0)` around the load (2, but then `lbu` moves to the top), const-qualified pointer, a u8 third
  parameter, identical-arms `if` around the call (arms not merged), two permuter runs.
- Smaller: `MEH_TMPL` cast macro for the template argument (a typed `tmpl` local took its own register), the
  `vis = arg` copy for message 4 (s4), the count==0 segment written through `v = data->verts`, `q->unk12` stored before
  `q->unk10`, `st - step` stored before `st -= step`, the list insert written out in place.

### Timings (wall clock)
About 55 minutes in this session after reading the briefs and sibling reports: whole draft in one go 5 min (compiled
first time, 273); 273 -> 15: 15 min; 15 -> 2: 10 min; the last scheduling difference: about 25 min (two permuter runs
in parallel with the sched1 dump analysis).

### For the orchestrator
- Nothing required. Note: `createNpcReference`, `getNextNpcIndexInChain` return u16 as declared; the local
  prototype of `computeNamedAttachPointTransform` stays `(void *, s32, s32, s32 *, void *, s32, s32)`.

## Phase 4 trick cleanup, 2026-12-06

`check_func.py`: 21 matched in C, 1 still asm, 0 not matching, OBJECT MATCH.

- The `u16[]` alias of `gExplosionTextures` in `shockwaveNpcHandler` is gone: the file now declares it once as
  `extern u16 gExplosionTextures[]` (explosion texture ids). A `((u16 *)gExplosionTextures)[i]` cast at the use does
  not match (+6 insns): the two `remapMeshFaceMaterial` arms are no longer cross-jumped, so the element type
  has to be in the declaration.
- `queueMeshGlowsForDraw`: the `do {} while (0)` around the list push was not needed; removed.
- Kept, comments present: the `volatile` pair in `npcDebris1Update` and the trailing `.word` padding block.
  `meAttachOwner`'s comment needs no `TODO(revisit)`: its two arms differ (an if/return inline, not dead code).

## Vec3f cleanup, 2026-12-06

Retyped `struct DebrisVec3` and `struct MeVec3` as `{ f32 v[3]; }` (struct copies kept) and rewrote every `.x/.y/.z` use as `.v[0..2]`; vector arguments now pass `.v`. Fixes the 7 region warnings (npcDebris1Update, trailNpcHandler). OBJECT MATCH.

## Data and bss

Defined `shockwaveMeshNames`, `glowBlinkPhaseRates` (u16[19][4]), `glowColors` (struct Color4b[19]), `glowScales`, `glowCameraOffsets`, `hobGlowFlags` (40 name/flag pairs plus a NULL terminator, at the old extern's place after `struct UnkSfxMeshFlag`), and the pad `D_main_800A0D64` (u32[3]). The first five sit where the shock-string `INCLUDE_RODATA` lines were; their externs above stay as forward declarations. Deleted all 43 string `INCLUDE_RODATA` lines (strings are literals now). OBJECT MATCH.

## Data and bss

Defined (range 80139990 0xCE0-0xF20): `gTrailRenderNodeTemplate` (struct UnkSfxRoot, 0x224), `gActiveTrailCount`, `gGlowMatrixFreeCount` (u8), `gGlowMatrixFreeList`, `gGlowMatrixCache`. The extern lines at the top fix the common order (the struct is defined later in the file); the definitions sit where the old externs were. No aliases, no INCLUDE_RODATA removed. check_func: OBJECT MATCH.
