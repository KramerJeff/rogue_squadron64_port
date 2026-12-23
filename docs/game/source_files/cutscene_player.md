# cinematic_overlay/cutscene_player.c

No breadth-pass report existed for this pilot file; this report starts with the depth pass.

## Depth pass

Compiler: default gcc 2.8.1 -O2 (no override needed).

### tickEndingCutscene (346) - MATCHED

- Locals: `Vec3f eye`, `struct ui_element_mk2 *e`, `f32 v`. `endingMedalTintColors` is `f32 [][3]`
  (tint colours indexed by `gEndingMedalTier - 1`), `gEndingMedalTint` is a `struct rgba`.
- The two fade ramps use double literals (`1.0 - ((f32)frame - 170.0) / 30.0`): the target converts the u32 frame
  to float via double and does the arithmetic in double.
- Two things mattered. First, write `xpos` before `ypos`: float literals in this compiler go into `.rodata` in the order
  the insns have after sched1 (when reload creates the pool entries), not in source order, and the other order made
  the scheduler put the height chain first. Second, `e->rgba.a = D_..0B1E ? (u8)(v * 255.0f) : 0xFF;` has to be a
  ternary (an if/else gives two stores).

### buildCutsceneSceneGraph (357) - NEW DRAFT, score 10

- Builds the cutscene scene graph. Local `struct CutsceneSceneNode { next, prev, parent, child }`. An entry's
  node is `&gCutsceneEntries[i].unk004`; a hob's node is `(u8 *)gCutsceneEntries[i].unk050 + 0xC`. Byte 0x1F of
  each `unk13D8[]` entry: bit 0x80 means "has a hob", the low 6 bits are the parent index (0x3F means root).
- Helpers that matched: `LIST_PUSH` written as a macro (it re-evaluates its node argument, so the target's
  `unk050` reloads come out right), plus `static inline` `cutsceneNodeAddChild` and `cutsceneNodeUnlink` (each
  evaluates its arguments once). Unlink: write `if (n->parent->child == n)` and not `p = ...; if (p == n)`.
- First loop: `(flags & 0x80) == 0x80` is folded to `!= 0`. Writing `bits = flags & 0x80; if (bits == 0x80)` keeps
  the target's `li s6,0x80` / `bne` compare.
- The `isSphereInViewFrustum` scale must go into a local before the call (`scale = ...`). Otherwise the
  entry address comes out as (base, idx) and not (idx, base).
- The DAT block needs `*(dat = &gCutsceneEntries[i].unk0BC[0x48]) != 0xFF`. Computing the address before the compare
  is what puts the entry pointer in a1 and `addiu a0,a1,260` in the beq delay slot.
- Field 0x58 is read and written as a u32 here (`lw`/`sw`, compared with 0xFFFF), but the header has
  `u16 unk058; u16 unk05A`. The draft uses a local `ENTRY_U32(i, 0x58)` cast. Orchestrator: the header field is
  probably a u32.
- From the first permuter run: the non-hob add-child needs its parent pointer in a `u32 *pp` temporary.
- Still differs: in the non-hob add-child, the parent node and the walk pointer are v1/a0 where the target has
  v0/v1 (10 points). Tried index-first arithmetic, a byte-pointer form, a node-typed temporary and declaration order;
  none of them moved it.
- Three permuter runs (the 3rd from the score-10 base).

### spawnCutsceneObjectsFromList (503) - NEW DRAFT, score 15

- Locals: `name[0x40]` (sp+0x10), `lower[0x40]` (sp+0x50), `loaded[60][0x20]` (sp+0x90), s16 i/j/k, u8
  assetIdx/found/n/nLoaded. With these the frame and all spill slots (0x810, 0x811, 0x81F, 0x820, 0x824) come out
  exactly as in the target.
- `struct CutsceneAssetPath` got real fields: path[0x20], name[0x10] at 0x20, unk30[0xC], anim[0x18] at 0x3C,
  scale at 0x54, flags (u32) at 0x58 (the low byte becomes `unk003`). `cutsceneAssetShadowParams` is
  `{u16; u16 npcType; f32 unk04, unk08, x, z}` (0x14).
- `bytesDiffer` is inlined twice. It is defined at the end of the file, so the draft uses a `static inline` copy,
  `bytesDifferInline`.
- `path = strlen(p.path) != 0 ? p.path : name;` must be a ternary (it gives the s0 then s4 copy).
- `if (unk003 & 0x20) { if (!(unk003 & 0x40)) ... }` must be nested: with `&&` the two tests are folded into
  `(x & 0x60) == 0x20`.
- The lowercase loop steps k by 2 in the target (`k += 2`).
- Still differs: the `'/'` constant (47) of the inner `j` loop. Mine hoists it out of the outer loop, where it is
  spilled and rematerialised as `li t0,47` inside the loop; the target keeps it in v1 in the inner preheader.
  The `-dL` loop dump explains it. In gcc 2.8 loop.c `threshold` (61 here, i.e. 1 + 60 non-fixed regs, because
  the loop has calls) drops by 3 for each register moved, and `insn_count` doubles for each candidate that was
  already moved once. The constant is moved when (61 - 6) * 1 * life >= 2 * 494; its life is 18, and 17 or less
  would leave it in place. Tried: while/for/goto forms of the loop, u8/s16/u32 casts on the compare, and a
  separate `np = name` pointer (this does reach life 17, but it adds a pseudo and breaks the name-pointer spill).
  Nothing natural has removed one luid from the inner loop so far.

### spawnCutsceneParticleEmitter (505) - NEW DRAFT, score 186

- Signature `(u8 slot, u8 type, f32 *pos, f32 *dir)`. The local prototype and the one caller
  (`getCutsceneDestroyedModel`, still MATCH) now pass `(f32 *)arg2`.
- Local `struct CutsceneEmitterTemplate` (was `CutsceneBurstTemplate`) (0x80 bytes, the same layout as `UnkBurstVariantTemplate` in main/debris_npcs.c) is
  filled by `initEmitterTemplate` and passed to `spawnParticleEmitter`.
- The draft is complete and has the right shape: 458 instructions against 460, and the same switch and jump table.
  What is left is scheduling and register choice inside the seven cases. In the target, cases 2/4/5 share a tail
  through cross-jumping, which starts at `sh v1,0xB4` (unk74) with `li v1,100/150` in the jump delay slot.
  I could not reproduce that ordering: moving `unk74` to the end, putting the cases in an inline helper (worse,
  502 instructions), and storing in the target's store order all failed.
- Case 6: `t.unk68 = D_..1AE0[(s16)(rand() % 3)]` with a local `s16 rand(void)`. It must stay right after the
  rand call (moving it to the end made the score worse).
- The `.rodata` PROBLEM line this function shows while it is enabled is only the jump-table entries pointing at
  shifted code.

### destroyCutsceneEntryEmitter (38) - UNCHANGED, score 8

- Tried: loading `unk0B8` into the temporary before the test, an early return, a `none = 0xFFFF` variable,
  swapped declarations and u32/s32 temporaries. The 0xFFFF constant and the slot id stay swapped (s0/s1). No
  permuter run (two passes already done).

### initCutsceneScene (132) - UNCHANGED, score 20

- The loop dump shows `&chain[0]` (fp+16) is moved out of the inner while loop and then out of the outer loop too
  ("savings 2 halved since already moved, moved"). After cse2 the k-loop's `chain[k]` then reuses that register
  (s4). In the target it stays in the while preheader (a2), and the k-loop addresses `sp + idx + 16` directly. By
  the threshold rule above the outer move should always pass in this small loop, so the target's source must
  differ in a way that stops the address from being a movable at all. Tried: for/while forms and `chain[n = 0]`.

### Not attempted

- load_cutscene: blocked on rodata it shares with an assembly function (unchanged).
- sampleCutsceneTrack, initCutsceneVideo: already through two permuter passes and not in my list.

### Notes for the orchestrator

- `D_cinematic_overlay_800B1900_type.unk058` looks like a u32 (see dispatch and spawn); the header has two u16.
- The loop.c threshold rule above (threshold drops by 3 per moved register, `insn_count` doubles for each
  candidate already moved once) explains several "constant reloaded inside the loop" and "extra saved register"
  diffs. `cc1 -dL` prints the decision for each movable. The scratch script that runs the file's cpp/cc1 pipeline
  with `-dL` is easy to recreate from `check_func.py compile_file`.

## Port from build-check

Matched both former drafts, `initCutsceneScene` (132) and `buildCutsceneSceneGraph` (356). Our drafts were kept as the base; one idea from their version fixed each. Their file-level asm is not needed by either.

- `buildCutsceneSceneGraph`: `cutsceneNodeAddChild` now takes `(node, parent)`, as their inline does. With that argument order the non-hob call is simply `cutsceneNodeAddChild(ENTRY_NODE(i), ENTRY_NODE(parent))` and the `u32 *pp` temporary is gone. This was the whole score-10 difference.
- `initCutsceneScene`: the loop that fills `chain[]` stores through `p = chain` with integer arithmetic, `*(f32 (**)[3])((s32)p + (n << 2))`. That stops loop.c from hoisting `&chain[0]` into a saved register. `p[n]` and `*(n + p)` leave one swapped `addu` (score 1).
- Header fix still open: `D_cinematic_overlay_800B1900_type.unk058` is used as a `u32` (`ENTRY_U32(i, 0x58)`).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass 2 (d1381d0)

Compiler: default gcc 2.8.1 -O2. Audit P6 applied: `placeYwingCockpit((f32 *)&gCutsceneCameraPos, quat)`
(object still matches).

### spawnCutsceneObjectsFromList (501) - MATCHED

- The score-15 draft from the first depth pass now matches as written, with no edits. Something outside the
  function (most likely the header consolidation in 349a37a: `strlen`/`rs_strcmp` prototypes, or `unk058` becoming
  a u32) changed the loop.c decision on the `'/'` constant.

### initCutsceneVideo (173) - MATCHED

- Two things were needed. First, the table address is `table + (arg1 * 8 + arg2 * 160)` with
  `u8 *table = (u8 *)cutsceneViSettings;` assigned before the `D_800B09B6 = h4 + h8 * 2` store. The `[arg2][arg1]` form
  sums as `arg2*160 + (arg1*8 + base)`, while the target sums `(arg1*8 + arg2*160) + base` with the base in its own
  register, materialised early. Second, the four stores in the `gGameSettings.unk23` block are wrapped in
  `do { } while (0)` (found by the permuter, 2nd run). That gave the last register pair: the unk6/unk2/unk4 values
  go to a3/t0/a1.
- `&cutsceneViSettings[0][arg1 + arg2 * 20]` combines the multiply (worse). `cutsceneViSettings[arg2] + arg1` gives the same result
  as `[arg2][arg1]`. Reading the table through an inline `applyVideoMode(mode)` is worse (53).

### sampleCutsceneTrack (248) - MATCHED

- The key search and linear sample are a `static inline u16 sampleTrackKey(keys, t, f32 *out)`. It writes `*out` and
  returns the key index. The fast path calls it as `sampleTrackKey(keys, t, out); return;`, and the loop as
  `idx[i] = sampleTrackKey(keys, times[i], &vals[i]);`. With the inline, `&vals[i]` is evaluated (as a call argument)
  before the key search, so it is computed in the loop head as `(i*4 + sp) + 8`. That frees a0/a1 from the
  block-local temporaries in the loop tail, and keys/out keep a0/a1 for the whole function (that was the whole
  65-point regalloc cascade).
- `-dl/-dg` showed why: local-alloc gave block-local temporaries of the loop tail a0/a1, which pruned the a0/a1
  copy preferences of keys/out in global.c.

### tickCutsceneEffectSlots (538) - MATCHED (new)

- Signature `(struct CutsceneSceneNode **head, f32 dt)`. Locals in stack order: `Vec3f spawn` (0x28), `pos`
  (0x38), `dir` (0x48), `u8 snd[12]` (0x58), `struct D_cinematic_overlay_800B0D00_type slot` (0x68),
  `struct rgba col` (0x98). There is also a block-local `struct CinematicVec3 down = {0, -1, 0}` (0xA0, this
  function's own rodata, copied with lw/sw).
- `col = D_cinematic_overlay_800A52FC;` is a 4-byte rgba struct copy (lwl/lwr). The symbol stays `extern` with its
  INCLUDE_RODATA line because spawnCutsceneDebrisField and spawnCutsceneEffectsAndCues (asm) use it too. All the
  other rodata (5820..58BC, jtbl 5838, "i_missile") is now emitted by the compiler, and their INCLUDE_RODATA lines
  are gone.
- `switch (s->unk00)` needs an explicit `case 0: break;` (the jump table starts at 0). Inside case 4 there is a
  nested `switch (s->unk02)` with 0 falling through into 1.
- `rand()` is `u16` in main/random_numbers.h, but the target sign-extends it: `(s16)rand() % s->unk02`.
- case 2: `for (j = 0, spread = 2.0f; j < 3; j++)`. 2.0 is a float variable (it lives in an FPR and is passed via
  mfc1), and it has to be assigned after `j = 0`.
- case 5 builds a slot and inserts it through `insertCutsceneSlotInline` (a static inline copy of
  insertCutsceneEffectSlot, which is defined later in the file). The field stores have to be in the order unk02, unk28,
  unk00, unk24.
- The loop is `for (i = 0; i < 0x40; i++) { s = &D_800B0D00[i]; ... }`. With `s++` in the for header, loop.c
  makes a second, biased induction pointer.
- The hob node push reuses the file's `LIST_PUSH` macro on `(u8 *)s->unk2C + 0xC`.

### cinematicLoopBody (552) - NEW DRAFT, score 20

- The draft is complete, compiles and has the same size (552 insns). Only register choices differ. Signature
  `(u16 level, u8 type, u8 controller)`. `struct CinematicLoopCtx` (0x60 bytes at sp+0x18, list head first) is the per-frame context that all the callees
  receive. `dtArg` (sp+0x78) is the f32 passed by address to slotDispatcherIter.
- Header problems found. The extra argument is set explicitly in the target, so these are real parameters:
  - `noopHandler_800AEB30(void)` is called with `gCurrentCutsceneFile`.
  - `updateCutsceneEntryEmitters(file)` is called with `(file, dt)`.
  - `removeCutsceneFadeOut(root)` is called with `(root, &ctx)`.
  These three are declared in include/cinematic_overlay/cutscene_player.h. The file works around them by renaming the header
  declarations with `#define name name_hdr` around the include. Orchestrator: add the parameter in the header and
  drop the workaround. These definitions in the file have no header prototype, so they simply gained the unused
  parameter (all still MATCH): `setupCutsceneLevel(u32, u8)`, `renderCutsceneNpcs(.., u8)`,
  `tickEndingCutscene(u32, f32)`, and the three above.
- New includes for the callees: main/controller_si_polling.h, scene_bss_clear.h, grid_layer.h, dat_file_loading.h, voice_subtitles.h, game_settings_save.h (with a
  `struct account_data;` forward declaration before it, because the header uses the tag in a prototype),
  controller_input.h, common_variables.h, bss_80130B10.h.
- `gGameSettingsFlags1` (gGameSettings+0x10) has to be used by name in the shutdown part (the target relocates it
  by that symbol). Everywhere else it is `gGameSettings.unlockAndSettingsFlags[1]` through the fp base.
- What moved the score (186 -> 20), in order:
  - The clamp written as `t = (t < 0.99995f) ? t : 0.99995f;`.
  - `if (level != 3) { if (level == 0x13) speed = ...; } else camera...`.
  - The unlock bit argument goes through int variables. Passed straight as `isUnlockBitSet(level + 0x16)`,
    convert.c narrows the sum to u8 on the raw parameter. The target adds onto the zero-extended level and
    truncates afterwards (andi / lbu of the spill). So: `extroBit = level + 0x16` (set once, so loop.c hoists it
    and spills it at 0x90, as in the target), and `unlockBit`, which is set twice (`level + 6`, and `0` for the
    level 0x13 call), so it is not hoisted and is computed in the loop. The same `unlockBit` if/else feeds
    `setUnlockBitAndPersist` at the end.
  - `skip = pressed;` and `skip = done;`. The target copies the byte flags into one register (the
    `move a0,v1` pairs).
  - `gGameSettings.currentLevel = gCurrentLevel = level;` (the byte store uses the zero-extended value).
  - `u32 cutType = type;` before the populate call, used for the three in-loop type tests. That puts the type copy
    in spill slot 0x8C, before extroBit as in the target.
  - Passing `&dtArg` directly. A `pdt` pointer helped at one stage but is neutral now, so it was removed.
  - `do { extroBit = level + 0x16; skip = isUnlockBitSet(extroBit); } while (0);` (from the permuter, 59 -> 45).
    This put skip in a0.
  - `if (flags & 0x20) skip = 1; else if (cutType == 0) ... else ...` in place of `skip = 1; if (!(flags & 0x20))`
    (45 -> 26). The else label stops reload from inheriting the cutType reload, so it is reloaded from 0x8C for the
    second test, as in the target. That also restores the missing instruction.
  - The populate result goes through `struct CinematicVec3 *slots` before it is stored to D_800B1A08 (from the
    permuter, 26 -> 20).
- Still differs (20): the high part of D_800B0AFC is rematerialised in v0 where the target uses t1 (at the loop top
  and before startCutsceneFadeOut). The `-dL` dump shows the loop-top `high` as "move-insn savings 1 not
  desirable", and the second use does not count as a match. The reload registers t0/t1 are also swapped in three
  places (the type == 2 test at the bottom, the D_800B1938 address, and the volume restore).
- Tried without effect: moving the declarations of skip, unlockBit and cutType (cutType first: 71), a ternary for
  the unlock bit, one shared int for both sums (126), and a `u32 lvl = level` copy (166).
- Four permuter runs used (bases 158, 124, 94, 59), so do not permute again without a structural change.

### destroyCutsceneEntryEmitter (38) - UNCHANGED, score 8

- `-dg` shows global.c priorities: the slot id (4 refs over 10 insns) outranks the 0xFFFF constant (4 refs over 26
  insns), so the id gets s0. The target has the reverse.
- Tried without effect: an inline despawn helper, `(id = ...) != 0xFFFF`, an entry pointer local, and one 15-minute
  permuter run (base 50, never improved).

### spawnCutsceneParticleEmitter (460) - UNCHANGED, score 186 (the draft now scores 193)

- The same draft now scores 193 (456 insns) because of changes elsewhere (header and rodata), not because of edits.
  The draft comment is updated.
- In the target, sched1 puts every per-case load (C04, the float literals, m[1][0], m[1][1]) and then `li v1,100`
  before the unk74 store. Mine schedules the zero and constant stores (including unk74) above the loads.
- Moving `t.unk74 = 100` changed nothing: right after unk72 193, first in the case 191, after unk4C or unk68 193.
  Putting cases 2/4/5 in a `static inline setupBurstDebris(t, m, a, b, life, speed, c)` gives 516 insns (stores
  through the pointer).
- Not solved. The sched1 dump (`-dS`) is the place to look next.

### Notes for the orchestrator (pass 2)

- include/cinematic_overlay/cutscene_player.h needs these declarations corrected:
  - `noopHandler_800AEB30(struct cuts_file_constant *)`
  - `updateCutsceneEntryEmitters(struct cuts_file_constant *, f32)`
  - `removeCutsceneFadeOut(struct some_ui_list_root *, void *)`
  After that, delete the `#define ..._hdr` block around the include in cutscene_player.c.
- include/main/random_numbers.h declares `u16 rand(void)`. Every caller here sign-extends the result (sll/sra) as if it
  were s16. tickCutsceneEffectSlots casts it, `(s16)rand()`.

## Depth pass (2026-11-30)

### cinematicLoopBody (552): MATCHED
- The last difference (score 20: `%hi(D_800B0AFC)` in v0 instead of t1, and t0/t1 swapped in three reloads) is
  fixed by passing the fade time as a ternary in the argument list:
  `startCutsceneFadeOut(D_800B0AFC, &ctx, gEndingCutsceneActive != 0 ? 6.0f : 16.0f)` (the `fadeTime` local is
  gone). The next call already uses the same `gEndingCutsceneActive ? ... : ...` shape.
- How it was found: the target's t1 for the high part looked like a spilled pseudo rematerialised by reload. A
  `struct some_ui_list_root **root = &D_800B0AFC` local used in the loop gave t1 and fixed all three t0/t1 swaps
  (score 16, but `lui; addiu; lw 0(t1)`), which confirmed that. The loop dump showed the high part of D_800B0AFC
  as "move-insn savings 2 not desirable" (life 2): threshold * savings * life must reach the loop's 314 insns.
  Changing the argument evaluation around the second use was the cheap thing to try next, and the ternary did it.

### spawnCutsceneParticleEmitter: UNCHANGED, score 193
- Re-checked: moving `t.unk74` right after `t.unk72` in cases 2/4/5 is still 193. The sched1 dump shows our stores
  stay in source order with the m/constant/C04 loads after the zero stores, while the target hoists those loads
  above the unk74 store (but not above unk72) and keeps `li v1,100/150` last, so the 2/4/5 tails start at
  `sh v1,0xB4`. sched.c (gcc 2.8.1) schedules backwards and raises an insn to max priority when it sets a
  pseudo with REG_N_SETS == 1 (`adjust_priority`/`birthing_insn_p`); the target's load placement suggests their
  destinations were not single-set temporaries. Not pursued further.

### destroyCutsceneEntryEmitter: skipped as instructed.

## Depth pass (giants, 2026-11-30): spawnCutsceneEffectsAndCues

### spawnCutsceneEffectsAndCues (763 per check_func, 816 in the queue): NEW DRAFT, score 17, reloc-blocked

The draft's instructions are identical to the target's. All 17 scored lines are relocations: the target hoists
`%hi(gCutsceneEntries)` into `s4` once for the whole loop, and splat could not pair that `lui` with its 16 `lw
0x1900(s4)` uses, so the target `.s` has the raw constants `lui s4,0x800B` / `lw ..,0x1900(s4)` while the C build
has HI16/LO16 relocations against `gCutsceneEntries` (same bytes once linked). No `PROBLEM:` lines with the draft
enabled: the strings, the keyword table, the {1,1,1} vector, both jump tables and all floats come out at the right
offsets.

**Orchestrator, to make it match:** add these 17 lines to `reloc_addrs.txt`, re-split, then enable the draft and
delete the six `INCLUDE_RODATA` lines `D_800A5300`, `strCinRedbox1`, `D_800A5308`, `D_800A530C`,
`D_cinematic_overlay_800A5310`, `D_cinematic_overlay_800A5320` just above it (marked with a comment). The draft emits
that rodata itself from local initializers. `D_cinematic_overlay_800A52F0`/`52FC` keep their lines and stay `extern`:
52FC is also read by `spawnCutsceneDebrisField` (asm), and 52F0 comes before it.

```
rom:0x13AEA4 reloc:MIPS_HI16 symbol:gCutsceneEntries
rom:0x13B054 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B07C reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B0B8 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B0F8 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B148 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B19C reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B288 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B2F0 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B34C reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B39C reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B52C reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B594 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B688 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B6D0 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B710 reloc:MIPS_LO16 symbol:gCutsceneEntries
rom:0x13B88C reloc:MIPS_LO16 symbol:gCutsceneEntries
```

What the function does: it walks the cutscene's event list (`file->unk0058[]`, `struct cuts_0058_type`: type, time,
then four u32 arguments a/b/c/d at 0x08..0x14) from `gCutsceneNextEvent` while the event time is not after
the frame, and dispatches on the type (speech clip, music start/stop through `D_800B1A10[]`, speech handles in
`D_800B1A20[]`, five particle/debris effects on a cutscene entry, entry enable/disable, weapon cues on a hob's
keyword nodes "a"/"b"/"a_b"/"c_d", action-slot scheduling, grid scroll bounds, a few globals). The byte and halfword
arguments are `(u8)e->unk08` / `(u16)e->unk08` (lbu 0xB / lhu 0xA).

Started from the build-check fork's C (its `__asm__` aliases and byte-offset macros replaced by this tree's
`cuts_file_constant`, `cuts_0058_type`, `gCutsceneEntries` fields and the shared headers). First compile: score 192.

What decided it:
- **loop.c, cumulative `insn_count` doubling.** The target hoists `&D_800B1A10` (fp) and `&m` (s5) out of the event
  loop; ours did not. `-dL` showed why: every movable that an inner loop already moved ("halved since already moved")
  doubles `insn_count` for the rest of the outer loop, permanently. Ours had four such candidates from the case-3
  debris loop (`&dir`, 75, 0.8, 64), so everything after them was "not desirable". The target's inner loop does not
  hoist the constant 75 (`li v0,75` inside the loop). With the inner loop one RTL insn longer (59 instead of 58),
  75 fails the inner test (threshold 58 * 1 * 1 < 59), only three halved candidates reach the outer loop, and
  `&D_800B1A10`, `&m` move exactly as in the target. The extra insn came from `(s16)rand()` (header `rand` is u16;
  the other callers in this file already sign-extend). 192 -> 161.
  Rule worth remembering: threshold starts at 61 (loop with calls), drops 3 per moved register; for a candidate
  already moved by an inner loop `insn_count` doubles and stays doubled.
- **Separate locals per case** for the `D_800B1A10`/`D_800B1A20` handle in cases 2 and 12 (block `s32 v`), and a
  separate `r` for the `sndSeqPlay` result in case 1. With one shared `h` the handle sat in a saved register and
  `e` lost s2. 161 -> 17.
- `u8 ret = cue;` copied from the parameter (not the parameter itself) puts `silent` at spill slot 0xA8 and `ret` at
  0xA9 as in the target.
- Locals in stack order: `up` (0x20, copy of 52F0), `col` (0x30, copy of 52FC), `rot` (0x38), `dir` (0x48); the
  case-8 block declares `char *keywords[4] = {"a","b","a_b","c_d"}` (0x58), `Vec3f scale = {1,1,1}` (0x68) and
  `Mat4x3 m` (0x78). Block arrays keep their slots, so this gives the target layout and emits the rodata in order.
- The `(u8)` cast on `matchKeywordWithPriority`'s result gives the target's `andi 0xFF`: the original caller saw a u8
  return (the definition later in the file returns s32 and matches that way).
- The local prototype near the top of the file is now `u8 spawnCutsceneEffectsAndCues(..., u8 arg2, f32 t, u8 arg4)`
  (the target returns `lbu` of the spill and reads arg4 with `lbu 0x11B`); `cinematicLoopBody` still matches with it.
- New includes for the callees: main/npc_cues_emitters.h, explosion_effects.h, song_sequencer.h, snd_file_parsing.h.

Time: about 1.5 hours, most of it on the loop.c question. No permuter run (nothing left for it).

**Orchestrator (2026-11-30):** the 17 lines above were added to `reloc_addrs.txt` and the tree re-split; with the six `INCLUDE_RODATA` lines deleted, `spawnCutsceneEffectsAndCues` (763) MATCHES.

## Depth pass (giants, 2026-11-30): spawnCutsceneDebrisField

### spawnCutsceneDebrisField (1057 per check_func): MATCHED

Ported from the build-check fork's C (`dfImpl` there, which does exist despite the hand-off note), onto this tree's
types. Score 41 on the first compile, then MATCH after two prototype fixes. About 30 minutes, no permuter.

- Signature `(struct cuts_0058_type *e)`, `switch (e->unk08)` over 10 cases (2 is empty; 1 falls into 3, 3 into 4).
  Cases 0/1/3/4 look up a building NPC by model name ("b_fac_hi", "b_pwrtran_hi", "b_20sb_hi") through a
  `static inline findCutsceneNpcByName(name, iter, u16 *out)` (findActiveNpcInSlotChain / getNpcContextByIndex /
  rs_strcmp on `*(char **)ctx->unk0C` / revalidateNpcSlotIterator), then spawn smoke and debris and send message 5
  to the NPC through `slotDispatcherIter`. Cases 5-9 insert `D_cinematic_overlay_800B0D00_type` slots at fixed
  positions or around `gCutsceneEntries[36].unk070`.
- Local structs added next to the function: `CutsceneDebrisMsg` (0x38, the slotDispatcherIter message: four u16,
  `posp = &pos`, pos/dir as `struct CinematicVec3`, name at 0x34), `CutsceneDebrisObj` (ctx->unk04: x/y/z, a
  `**unk30` whose 0x48 is a squared radius, `*unk34` whose 0x28 is a scale), `CutsceneDebrisModel` (ctx->unk0C,
  name first).
- Locals in stack order: `col` (0x28), `v30` (0x30), `v40` (0x40), `p` (0x50), `pos` (0x88), `s` (0x98), `iter`
  (0xC8), `s2` (0xD0), `v100` (0x100), `idx` (0x110). The fork's order gave the frame exactly.
- `sqrtfAsm` (case 0) and `fabsfAsm` (case 3's three random terms) in the brief's exact forms.
- Case 5 keeps the fork's dead first `pos` stores (191.93/4.04/152.96, then 47.9825/1.01/38.24): `pos` is addressed,
  so both triples are stored, and their literals are in the rodata.
- What the last 41 points were:
  - `findActiveNpcInSlotChain` and `revalidateNpcSlotIterator` are `u16` in main/npc_slots.h, but the target treats
    the result as a full int (`move` after the call, `andi 0xFFFF` at the compare and when passing it on). The
    header declarations are renamed around the include with `#define ..._hdr` and redeclared as returning `s32`,
    with a comment. `destroyAllNpcsInSlotChain` (the other caller here) still matches.
  - `spawnEffectNpcWithRampedScaleExt` (no header; s16 arg1 in main/explosion_effects.c) gets `li a1,0xFFFF` unextended, so the
    local prototype has `u16 arg1`.
- Rodata: now that no assembly function reads them, `D_cinematic_overlay_800A52F0` (`{0, 1, 0}`) and
  `D_cinematic_overlay_800A52FC` (`{FF, FF, FF, 80}`) are `static const` objects defined where their
  `INCLUDE_RODATA` lines were (both lines and the two `extern`s are gone). gcc 2.8.1 emits them in place; object
  still matches. Nothing else in the tree names either symbol.

## Depth pass (2026-12-03): destroyCutsceneEntryEmitter, spawnCutsceneParticleEmitter

### spawnCutsceneParticleEmitter: IMPROVED, score 193 -> 58 (draft, 459 vs 460 insns). Stopped when the owner paused the wave.

- Case 6 was a real bug: `rand()` is `u16` in the header, so `(s16)(rand() % 3)` did an unsigned modulo (`andi 0xffff`, the
  0xAAAAAAAB magic). The target sign-extends first: `(s16)((s16)rand() % 3)`. 193 -> 101 with the statement orders
  from the first search runs.
- Everything else is sched1 statement order. A compile takes about 1.7 s, so a script searched the orders in
  `~/rs64_work/depth_1381D0/` (`climb.py`, `climbg.py`, `sweep.py`). It moves or swaps statements inside one case
  and keeps writes to the same field in order. Two things made it work:
  - **Cases 2/4/5 have to move together.** The target cross-jumps a shared tail, so a single-case move can never
    improve them. The group climber keeps the three cases in one order (statements matched by text with the
    constants masked) and applies every move to all three.
  - **Hand step:** once the tail cross-jumped, it started with `sh v1,176` (unk70) where the target has
    `sh v1,180` (unk74). Swapping the two statements' positions took it from 76 to 66.
- Case 0 now matches. The orders look arbitrary, but that is all they are: plain statement orders.
- Left (58): in 2/4/5, `m[1][1]` is loaded first (the target loads it after the 1.75 literal), which shifts the
  FPRs. In cases 1 and 6 some literal and field pairs are swapped (unk48/unk38, unk10/unk18, unk4C/unk38), and in
  case 6 `unk72 = 1` and `D_800B1AF0.unk14 = 0` are scheduled elsewhere.
- Ruled out: a shared `k` variable for the multiplier (98 -> 104, cse substitutes the constant anyway); a
  multi-set `flags` variable for `0x09000000`, meant to remove the sched1 "birth" priority (+36 insns).
- Next: keep running `sweep.py` (pairwise swaps, best-first) per case from the draft. No permuter run so far.

### destroyCutsceneEntryEmitter: UNCHANGED, score 8

- Small test file with `-dsLtjflgcSR` dumps (`~/rs64_work/depth_1381D0/t.sh`). global.c allocates in the order
  110, 96 (id: 4 refs over 10 insns, priority 0.80), 97 (0xFFFF: 4 refs over 26 insns, 0.31), 93, 87. For s0 to go
  to the constant, the id would need 3 refs, or a life of 27 or more insns.
- Every form tried is folded back to the same RTL by cse/combine or adds a `move`: casts on each use
  (`& 0xFFFF`, `(s16)`, `(s32)`), u32/s32/int copies of the field, a `none` variable, and a store of `id | 0xFFFF`.
  One level of `do {} while (0)` can add at most 2 refs to the constant (0.46), which is not enough. Treat it as a
  dead end unless someone finds a source shape that extends the id's live range.

## Depth pass 16 (2026-12-03): spawnCutsceneParticleEmitter, destroyCutsceneEntryEmitter

### spawnCutsceneParticleEmitter: IMPROVED, score 58 -> 48 (draft, now 460 insns like the target)

- **The missing instruction.** The target stores `-m[1][k]` into `unk10/14/18` and then stores the product. In the old
  draft case 2/4/5 had `t.unk10 = -m[1][0];` directly followed by `t.unk10 *= 1.75f;`: two adjacent stores to the same
  field, and the first is dropped (459 insns). Any statement between the two brings it back (460).
- **The old score hid a rodata error.** `check_func.py` compares relocations, not the float values behind them, and
  its rodata PROBLEM line only shows the first difference (the shifted jump table). With the old draft, case 3 had
  0.8/8.0 and case 6 had 3.0/0.02 in swapped `.rodata` slots. Literals go to `.rodata` in insn order after sched1, so
  statement order decides this too. The search script now adds 20 points for each `.rodata` word in 0x7B4-0x860 that
  differs from `build/ref` (`objcopy -O binary -j .rodata`). The draft at 48 has every literal in place.
- Statement orders found by a scripted search (`~/rs64_work/depth16_1381D0/srch2.py`: sweep = every single-statement
  move per case, best first; climb = random 1-2 moves; cases 2/4/5 kept in one order). Case 3 now matches, case 0
  still matches.
- Left (48): in the 2/4/5 tail the neg values are stored before an in-place `mul.s` (target: neg, mul into a new FPR,
  neg store later; the m12 component already does this); case 1 loads m[1][2] before m[1][0]; case 6 computes `&t`
  (a0) late, so local-alloc gives a0 to the rand() temporaries, and `D_800B1AF0.unk14 = 0` / `t.unk72 = 1` sit
  elsewhere. Putting `.unk14 = 0` after `.unk0C = 0` (target order) fixes the s0 pair but costs 6 elsewhere.
- Tried without gain: the target's store order written out for the group, for case 3 and for case 6 (81-107);
  a `scaleBurstVec3(&t.unk10, k)` static inline for the three products (same code as writing them out); one permuter
  run (15 min, -j 2, base 2260 -> 2110 with a `new_var = 80.0f` set before rand(), not natural; the other candidates
  are store moves that score 50-53 in check_func).

### destroyCutsceneEntryEmitter: UNCHANGED, score 8

- Checked again in a small dump harness (`ds.sh`): an inline `killTree(u16 id)` helper, `if ((id = ...) != 0xFFFF)`
  with `if ((next = ...) != 0xFFFF)`, `id = 0xFFFF; e.unk0B8 = id;`, and the early return all give the same RTL and
  `.lreg` counts (id 4 refs / 10 insns, constant 4 / 26). For the constant to win, the id needs 3 refs with a life
  of 10+ insns or a life of 27+; nothing in plain C does that without changing the code.

Lesson for the brief: a `check_func.py` score does not cover float literal values when the relocations agree. In a
function with many float literals, compare the `.rodata` bytes too before trusting a score or a search.

## Depth pass 17 (2026-12-03): spawnCutsceneParticleEmitter, destroyCutsceneEntryEmitter

Scratch: `~/rs64_work/depth17_1381D0/` (WSL). `setcase.py` (replace one case body, cases 2/4/5 kept in sync through
`@A/@B/@K/@L/@N` placeholders), `ext.py` (extract a case body), `mv.py` (one statement at every position), `try.sh`
(score a list of bodies plus a `.rodata` word check), `reg.py` (score split by case region), `blk.py` (compact per-block
listing of a `.sched`/`.lreg` dump), `srch2.py` (the depth-16 search, unchanged except the work dir).

### spawnCutsceneParticleEmitter: IMPROVED, score 48 -> 35 (draft, 460 insns, `.rodata` all in place)

- **Score by case region.** `reg.py` counts diff lines per case. Start: case 1 4, cases 2/4/5 28, case 6 16; 0 and 3
  match. The searches were then run per case, since the case blocks are independent and the gains add up.
- **Case 1 now matches.** The fix was the neg statements in field order (`t.unk10 = -m[1][0]; t.unk14 = -m[1][1];
  t.unk18 = -m[1][2];`) so m10's neg/mul chain comes first, then a climb (52 -> 48), then `t.unk6C = 2;` moved to the
  top of the case (48 -> 44; found by trying the statement at every position).
- **Case 6, 16 -> 7.** The rand()/`&t` part now matches: `D_800B1AF0.unk14 = 0` after `.unk0C = 0` (target
  order) plus a re-ordered body from a climb on a field-order start (`t6.c`). `addiu a0,sp,64` and the
  `lui/addiu s0` pair are then where the target has them, and `t.unk68` is stored in the jal delay slot. What is left
  is the order of a few constant stores (`li v1,32` for unk6D against `li a1,30` for unk70/unk74, and where unk2C,
  unk34 and unk74 land). Climbs (`t6b.c`, 43 -> 35 overall) and single-statement position scans of unk2C, unk34, unk70,
  unk6D and unk30 stop there.
- **Cases 2/4/5: unchanged at 28.** What the `.sched` dump shows: sched1 (backward, gcc 2.8.1) places stores of equal
  priority in luid order, so the neg stores land early when the neg statements are early in the source; the mul,
  whose result is a single-set pseudo, gets the birthing priority and is placed after them, so local-alloc ties the
  product to the neg register (in-place `mul.s`). Writing the neg statement after `t.unk7C |= 0x18` (with another
  statement before the `*=`, or the store is lost) moves m10's neg store after its mul as in the target (fresh FPR),
  but then m10's load moves into the cross-jumped tail and the cases lose 2 insns (458). No order found keeps both.
  Tried without gain: the target's store order written out (84-88, 462 insns), negs and products at the end of the
  case (78-103), a `static inline` for the whole case with the per-case constants as parameters (492 insns: the stores
  go through `a0`/`v1` pointers), and about 1.5 hours of `srch2.py` climbs from five starting orders (best 49 at 464 insns, the
  rest stuck at 28 in the group).
- No permuter run (the three group cases have to move together, which the permuter cannot do).

### destroyCutsceneEntryEmitter: UNCHANGED, score 8

- Ported the build-check fork's body as plain C (`u32 i = arg0; u16 slot = ...; s32 next = getNext(slot) & 0xFFFF`):
  the same RTL and the same `.lreg` counts as the draft (slot 4 refs / 10 insns, the 0xFFFF constant 4 / 26), so the
  same s0/s1 swap. The fork matches only through its `register asm` pins.
- Also tried, all with identical code and counts: a separate `raw` load copied into `slot` (cse merges the copy),
  `slot = 0xFFFF; e.unk0B8 = slot;` and `next = 0xFFFF; e.unk0B8 = next;` (folded), an inline `killTree(u16)`,
  identical-arms stores tested on `slot < 0xFFFF` / `slot != 0` (slot 5 refs / 12-13 insns, constant 5 / 34-38:
  the arms lengthen both lives), and one `do { } while (0)` around the store (constant 5 refs, 0.38 against slot's
  0.80). Global-alloc needs the constant's priority above the slot's: about 8 refs for the constant, or slot down to
  3 refs. Nothing in plain C without extra code does either; a dead end unless a different source shape turns up.

Lessons for the brief (orchestrator to carry over):
- In a multi-case function, score each case's address range separately (`reg.py`) and search one case at a time
  from the combined best; a whole-function score hides which case a move helped. Case 1 went from 4 to 0 diff lines
  this way after the whole-function sweep had stalled.
- A statement the search keeps at the wrong spot: try it at every position (`mv.py`, about 30 compiles) before a
  longer search. `t.unk6C = 2;` at the top of case 1 was the last step.
- In gcc 2.8.1 sched1, stores of equal priority keep source order and a mul into a set-once pseudo is placed as late
  as its latency allows. So a target that keeps a stored value live past a later `mul.s` of it (fresh FPR for the
  product) has the store statement late in the source, not early.

## Depth pass 18 (2026-12-03): spawnCutsceneParticleEmitter

Scratch: `~/rs64_work/depth18_1381D0/` (WSL). The depth-17 scripts plus `tmpl.py` (turn a case-2 body into the
`@A/@B/@K/@L/@N` group template), `mvscan.sh` (one statement at every position, scored per case region), `tg.sh`
(score a list of case bodies), `ours.py` (our disassembly of an address range), `trace.py` (the sched1/sched2
ready-list trace of one basic block from a `-dS`/`-dR` dump), `ends.py` (block head/end uids), `put.py` (write a
scratch copy's function back into the repo draft). Best files: `best9.c` (z2), `best6.c` (z4).

### spawnCutsceneParticleEmitter: IMPROVED, score 35 -> 6 (draft, 460 insns, `.rodata` all in place)

- **Cases 2/4/5 now match** (28 -> 0). All plain statement order, no tricks. What decided it, read from the
  `-dS` ready-list trace (`trace.py`): in sched1 every store of these blocks has the same priority and is placed by
  luid (later source statement = later in the code), while the loads, negs and muls are register births
  (`7f000001`) that drop in right before their first consumer once that consumer is placed. So the neg *store* must
  have a late luid (to land after its `mul.s`, which then gets a fresh FPR), and the m10 *load* still ends up in
  the case head because its neg is placed early. Steps:
  1. The m11/m12 roles: with `t.unk14 = -m[1][1]; ...; t.unk14 *= K;` written after `t.unk40 = L` and
     `t.unk18 = -m[1][2]; <stmt>; t.unk18 *= K;` last, the case head became 1.0, 0.8, m10, K, m11, L as in the target
     (35 -> 26).
  2. `t.unk10 = -m[1][0]; ...; t.unk10 *= K;` moved after `t.unk40 = L` (with `t.unk3E = 0` between): m10's neg
     store now follows its mul (fresh f14) and the load stays in the head (-> 21 in the group).
  3. `t.unk7C |= 0x18;` moved up next to `t.unk68` (mvscan): 9.
  4. A 1500-iteration group climb (`srch2.py z2.c climb`) moved `t.unk3C`/`t.unk72`/`t.unk18 = -m[1][2]` and
     `t.unk74` and got the last pair (the unk4C store before the neg stores): 7, group 0.
- **Case 6, 7 -> 6.** The literal stores in the order `t.unk70, unk54, unk58, unk4C, unk14, unk34, unk6D, unk7C,
  unk72, unk40, unk78, unk74, unk10, unk18, unk20, ...` (`c6f2.txt`). Left: `li v1,32` (unk6D) and `li a1,30`
  (unk70/unk74) swapped, and the unk14/unk34 stores land before the unk74 store; the target has every store from
  unk74 to unk38 in field order. The final store order follows the source order (sched1 keeps it, sched2 too), so
  the target source has unk14/unk34 in field order; but then their literals (-0.25, 1.2) are loaded just in time
  instead of in the head during the `mult` latency, local-alloc gives them f0/f2 instead of f4/f6, and the `.rodata`
  order breaks (4 words). Field order with `t.unk40` after `t.unk34` (`c6f7.txt`) keeps the stores right but the
  head then loads 80.0/0.02 (17 + 4 rodata words). Named locals for -0.25/1.2 (`va = -0.25f;` early, stores late)
  turn the loads into births placed just in time (31). Position scans of unk6D and unk70 and two case-6 climbs (from
  `c6f2` and from the field-order `c6f7`, about 30 minutes each) found nothing better.
- Permuter: one run (15 min, -j 2) with `PERM_RANDOMIZE` around case 6 only (the 2/4/5 group cannot be permuted: the
  three cases must move together for the cross-jumped tail). Best 1500 from base 1560; transplanted into the file
  every candidate scores 7-18 in case 6. Nothing kept.
- Tried without gain on the group: a `vx = -m[1][0] * K;` temporary computed before the neg store (`t.unk10 = vx;`
  later; it reorders the literal loads, 118), and a separate `x = m[1][0];` load statement (57+).

Lessons for the brief (orchestrator to carry over):
- In gcc 2.8.1 sched1, a block of struct stores is placed purely by luid (all stores share one priority), and loads,
  negs, muls and `li`s are register births that drop in right before their first consumer. So to keep a stored value
  live past its later `mul.s` (product in a fresh FPR), write the store's statement late in the case, after the
  statements whose stores the target places before it; the load still lands early because the neg is placed early.
  Read the `-dS` ready-list trace (`ready list at T-n`) to see this.
- Constant loads in such a block drift up past consecutive stores (each cycle they are "blocked" for the load
  latency while another store is placed) and stop at the next birth insn; that decides which literals end up in the
  block head, their FPRs and their `.rodata` order.

## Depth pass 19 (2026-12-03): spawnCutsceneParticleEmitter

Scratch: `~/rs64_work/depth19_1381D0/` (WSL). New there: `ev.py` (one compile gives the case-6 diff count, the total
score and the `.rodata` word check), `sweep.py` (best-first single-statement moves over a key list, run in a process
pool), `mk.py` (case-6 body from short statement keys), `run.sh` / `prun.sh` (score a list of key orders, serial or
parallel), `show.sh` + `cmp6.py` (side-by-side case-6 listing against `build/ref` with the `%lo` offsets masked),
`s1.sh` (the sched1 and sched2 output of the case-6 block from `-dS -dR` dumps, via a fixed `blk.py` that also reads
`insn:QI`-style headers).

### spawnCutsceneParticleEmitter (460): MATCHED

Case 6 was plain statement order. The final order is

`6C 64 6E 68 | 6D 7C 72 70 54 58 78 40 4C 74 10 14 18 20 24 28 2C 30 34 3C 3E 38 | child stores, call`

(byte fields first, then the field-order run from unk74 to unk34, with `unk3C`/`unk3E` before `unk38`). How it was
found, working back from the target and the sched1/sched2 dumps rather than from the old draft:

- **sched2 decides the store order, local-alloc decides the FPRs.** In sched2 every constant load has priority 2
  (no dependences) and goes to the top of the block (into the `mult` latency) as far as its register allows, so its
  sched1 position only matters through the register local-alloc gives it. Stores of equal sched2 priority keep their
  sched1 (= source) order. So the source must have unk74, unk10, unk14, ..., unk34 in field order, and the work is in
  getting local-alloc to give 1.0/80.0/0.02 one register (f0, one after another) and 3.0, -0.25, 1.2 f2/f4/f6.
- **How sched1 places a constant load among stores:** it becomes ready when its last consumer store is placed
  (backward), is "blocked" for its latency, slides up past consecutive stores (each wins on "greater potential
  hazard"), and lands just above the first ALU birth it meets (`li`, `ori`, `or`). Every `lwc1` between two ALU
  births therefore starts its life at the same point. With that, the f0 chain needs an ALU birth between the unk58
  store and the unk40 store (80.0 born after 1.0 dies) and one between unk34 and unk38 (0.02 born after 80.0 dies:
  `t.unk3C = 0x1C;` gives the `li 28`). 3.0/-0.25/1.2 must be born while 80.0 is live (else -0.25 takes f0 or f2),
  which the `unk78 |=` group in front of unk40 does (the loads land above its `or`).
- **The int side:** `li a1,30` needs v0 and v1 busy over its sched1 life, which the `unk78 |=` group (lw v0, lui v1,
  or v0) between unk70 and unk74 gives. `li v1,32` at the top with the `sb` late needs unk6D first in the case: then
  in sched2 the `li` has the lowest luid of the ready priority-6 insns and is placed last (topmost), and the `sb`
  follows the v1 anti-dependence from the later `lui 0x900`.
- Steps: the field-order tail with the byte-field statements after it (720-order enumeration, best 10, all FPRs and
  `.rodata` right, `li 30` in v0 and early), then the `unk78` group between unk70 and unk40 (`li a1,30` late and in
  a1, 9-5), then unk6D/unk7C first (sweep, 4), then unk72 next to them and `unk3C` as the ALU before unk38: match.
  Several neighbouring orders also match (`unk72` after unk58 or unk54; `unk3C` alone before unk38).
- Ideas from the brief not needed: the byte constants are plain literals, and case 6 shares no cross-jumped tail.

Lessons for the brief (orchestrator to carry over):
- In a block of struct stores with float literals, sched2 hoists every literal load to the block head as far as its
  FPR allows (priority 2, no dependences), so the final load order and `.rodata` order come from local-alloc's
  register choice, and that comes from where sched1 put each load. sched1 slides a literal load up past consecutive
  stores and drops it just above the first ALU birth (`li`/`ori`/`or`) it meets; to make two literals share an FPR one
  after the other, put a statement with an integer birth between the first one's store and the second one's store.
- To get a constant into a later argument register (`li a1` instead of `li v0`), its sched1 life must overlap v0/v1
  users: put a read-modify-write of another field (`x |= K`, lw/lui/or) between its two stores.
- When the store order is fixed by field order, a short enumeration of the remaining statements' order (720 orders,
  8 at a time, about 5 minutes with one compile per order) found the shape the 30-minute random climbs had missed.

## Depth pass 20 (2026-12-03): destroyCutsceneEntryEmitter

Scratch: `~/rs64_work/depth20_1381D0/` (WSL): `ds.sh` (the depth-16 dump harness), `run.sh`/`runall.sh` (compile
one or more bodies, print the key insns and the s-register priorities from `.lreg`/`.greg` via `pr.py`).

### destroyCutsceneEntryEmitter (38): UNCHANGED, score 8

New finding: **the 0xFFFF pseudo's live length is doubled by local-alloc, not by its life.** flow and sched1 give it
13 insns (`.sched`: "register 97 life shortened from 14 to 13"); `.lreg` prints 26. cse puts a `REG_EQUAL
(const_int 65535)` note on its single set, `update_equiv_regs` turns it into `REG_EQUIV` and doubles
`REG_LIVE_LENGTH` for a set-once constant register (the `.lreg` insn shows `REG_EQUIV`). So the constant's priority is
`2*4/(2*13) = 0.31` against the slot id's `2*4/10 = 0.80`. Consequences:

- With the doubling, the constant needs about 8 refs to win. Without it (two sets), 4 refs give 0.62 and 5 refs 0.77,
  still under 0.80 unless the id's life grows to 13+ insns. So the target's constant was not a set-once constant
  register in the original RTL, or the id had many more insns of life. No legal C here gives either.
- Every second set of the constant is deleted by cse before flow counts sets: cse tries every path through an
  extended block (TAKEN and NOT_TAKEN), so a redundant `none = 0xFFFF` in the inner `if` arm, before or after the
  calls, or after the join, is always known and removed (`g1`-`g3`, `sg1`-`sg3`, `h1`/`h2` with `none = next` in the
  equal arm: cse records the jump equivalence). A second set that cse cannot see (after a multi-predecessor label)
  survives as a real `li` because reload_cse also forgets at labels.
- A dead store behind an always-false NULL check on the `gCutsceneEntries` pointer (`if (entries == NULL) none =
  0;`, then `none = 0xFFFF;`) leaves no code, but flow deletes the dead set before counting, so `REG_N_SETS` stays 1
  and the length is still doubled (`i1`).
- Identical arms setting the constant (`none = 0xFFFF; next = 0xFFFF;` in both arms of a NULL check) do stop the
  doubling (constant 5 refs / 17, 0.59), but the join label costs cse the address (the final store recomputes
  `arg0 * 316`, the `lui` is no longer shared) and the arms are not cross-jumped (37 insns, `j1`). Even with an
  explicit offset the priorities would be 0.59 against 0.80-0.89.
- `s32 none = 0xFFFF;` declared first does make the constant a variable created before the id (pseudo 84 against
  96), so a tie would go to it, but it is still doubled (0.31). In the real file it scores 8 as well.
- A dead branch on the id after the final store (`if (id == 5) next = 0;`) lengthens the id to 16 insns with 5 refs
  (0.63), nowhere near the doubled constant; the same test against 0xFFFF is folded by cse (`id != 0xFFFF` is known).
- Changing conflicts instead: no pseudo here is local to a block and crosses a call, and the region where the id is
  live and the constant is not (between `lhu` and `ori`) has no call, so local-alloc cannot pin s0 against the id.
- One permuter run (`permute_func.py`, -j 2, 15 minutes, 17037 iterations): base 50, no candidate better than the
  base, no output directories.

Verdict: a dead end for plain C within the approved tricks. A match needs the constant register set twice in the
RTL that flow sees (no `REG_EQUIV` doubling) with the second set gone without code afterwards, plus about one more
ref or a longer id life; or the build-check fork's `register asm` pins. Draft left as it was (score 8), comment
updated.

Lesson for the brief (orchestrator to carry over): a set-once pseudo holding a constant gets `REG_EQUAL` from cse,
local-alloc's `update_equiv_regs` makes it `REG_EQUIV` and doubles its `REG_LIVE_LENGTH`, so `.lreg`'s "across N
insns" for such a constant is twice the flow/sched1 length (compare with the `.sched` "life shortened" line). In a
saved-register swap between a constant and a variable, compute the constant's priority with the doubled length; it
only wins with about twice the refs, and a dead store behind a branch does not help (flow deletes it before counting
`REG_N_SETS`).

## Last-four pass (2026-12-06): load_cutscene, destroyCutsceneEntryEmitter

### load_cutscene (185): MATCHED

The old draft compiled to the same text all along. Its blocker was that `processCutsceneActions` and
`spawnCutsceneObjectsFromList` named the strings `strCinPlCraftsVwing` and `D_cinematic_overlay_800A518C` through
`extern`s. Both functions are in C now and come after `load_cutscene` in the file, so they use plain `"pl_crafts/vwing"`
and `"pl_crafts/t16"` literals. gcc merges those with the copies `load_cutscene` emits first, and the three
`INCLUDE_RODATA` lines are gone. The draft also used the old name `D_cinematic_overlay_800B1900` for
`gCutsceneEntries`.

### destroyCutsceneEntryEmitter (38): UNCHANGED, score 8

No new source shape. Depth pass 20's priority arithmetic still holds. A fresh 15-minute permuter run is logged in
the decomp repository's `docs/HISTORY.md` for this pass.

## Naming wave 7 (2026-12-07)

Header structs renamed: `CutsceneEffectSlot` (was `D_cinematic_overlay_800B0D00_type`) and `CutsceneEntry` (was
`D_cinematic_overlay_800B1900_type`); the `cuts_*` file structs got field names (`events`, `cameras`, `entries`,
`entryCount`, `eventCount`, `frameCount`, `duration`, `framesPerSecond`, event `frame`/`param0..3`). The `ENTRY_U32(i, 0x58)`
cast stays as it was (it is `CutsceneEntry.animSlot`). The stale header prototype `func_cinematic_overlay_800AC75C` (a
duplicate of `spawnCutsceneParticleEmitter`) is gone. OBJECT MATCH.

## destroyCutsceneEntryEmitter: MATCHED (2026-12-12)

**MATCH, with three owner-approved tricks (`TODO(revisit)`).** The file is `OBJECT MATCH` with 58 functions in C;
only the padding `fake_func_800AF6A8` is left in assembly. Full build hash unchanged.

The steps, each with the score it left (the old draft was 8):

1. **The constant in a union, with clobbers (8 -> 4 -> 2).** `EmitterSlotNone none; none.w = 0xFFFF;` and, after the
   last use, `none = (EmitterSlotNone){ 0 };` twice. gcc 2.8.1 expands each to `(clobber (reg))` plus a dead set that
   flow deletes. One clobber makes the register set twice, so local-alloc no longer doubles its length
   (`.lreg`: 5 refs across 13 insns, priority 0.77 against the slot id's 0.80). The second gives 6 refs across 14
   (0.86), and the constant takes `s0`.
   - The slot must be loaded before the test (`slot = ...; if (slot != none.w)`). With the test on the field, the
     compare is done in SImode on a `zero_extend` of the memory and cse cannot merge it with the `u16 slot` copy: the
     slot splits into two pseudos (`lhu a0` then `move s1,a0`, score 4).
   - A literal `0xFFFF` in the first compare makes cse keep its own constant register and drop `none` (back to 8).
     `none` as a `u16` union grows the frame (20). `EmitterSlotNone none = { 0xFFFF };` at the declaration moves a
     register save (4).
2. **The address temporary (2 -> 2, other row).** The target has `addu v0,s2,v1`; local-alloc tied the sum to the
   dying base pointer (`addu v1,s2,v1`). The base must not be local to block 0. `base = gCutsceneEntries;` plus
   `if (base == NULL) emitter = 0;` inside the `if` (before the first call) does that; flow deletes the dead store
   and jump2 the empty branch. A base variable set twice, or a union base with a clobber, also fixes the register
   but schedules its `lw` first (not a "register birth" any more).
   - A pointer to the entry (`e = &gCutsceneEntries[entry]`, also as `entry + ptr`, `&entry[ptr]`) set in both
     places gives the right registers but `addu v0,v1,s2` (pointer first), score 4.
3. **The index copy (2 -> MATCH).** With `base` assigned by its own statement, the pointer load is emitted before the
   index's zero-extension, and `andi a0,a0,0xff` came two slots late. `u32 i = entry;` (or `s32`) first restores the
   order. `i` or `entry` in the final store both match.

Removing any one of the three gives 7, 2 and 2. Scratch: the session's `dce/` generators (`genc.py` to `genn.py`),
about 1,800 compiles; RTL dumps in `~/rs64_work/clob/`.

## Housekeeping 2026-12-12

`CutsceneEntry.unk0BC[0x80]` is now three typed members: `struct SndEmitter emitter` (0x0BC, size 0x44),
`u8 soundVolume` (0x100, then `unk101[3]`) and `struct GlowNode glow` (0x104, size 0x38). The header now includes
`npc_common.h` for `GlowNode`. All 26 cast-and-offset uses in `cutscene_player.c` use the members; none were left
as casts. `cutscene_player.c`, `dat_file_loading.c` and `main_game_loop.c` (the files that include the header) are
all `OBJECT MATCH`.

## Data and bss (2026-12-12)

All of the file's `.data` (0x1290, 13 symbols) and `.bss` (0x15B0, 55 symbols) are now defined in C, in address order
after `INCLUDE_RODATA D_cinematic_overlay_800A5130`. `check_func`: OBJECT MATCH.

- The struct types the tables use were moved to the top of the file: `CutsceneAssetPath`, `CutsceneSlotOffset`,
  `CinematicVideoMode`, `CinematicVec3`, `CinematicListNode`, `CinematicDispatchLink`, `CinematicDispatchCtx`,
  `CutsceneWingMove` (was `UnkCutsceneActionSlot`), `CutsceneForceField` (was `CutsceneBurstChild`). Every scattered `extern` for these symbols was deleted.
- Data: `cutsceneTypeStrings` (string literals), `gCutsceneSongFadeTime` (`s32` = 1000), `endingMedalTintColors[3][3]`,
  `gBackdropTextureSlot` (`u8`), `cutsceneSfxIds[102]`, `gCutsceneIdMappingTable[94]`, `gCutsceneAssetPaths[32]`,
  `cutsceneAssetShadowParams[32]`, `cutsceneViSettings[3][20]`, `cutsceneLevelMaxGridCells[20]`,
  `gCutsceneFadeOverlay`, `gCutsceneFadeHoldFrames`.
- `CutsceneAssetPath.lodDistances` (was `unk30`) is now `f32 lodDistances[3]` (the bytes are floats: 3, 8, 1000 or 1000, 1000, 1000).
- `gCutsceneFadeOverlay` is now `struct CinematicBackdropView *` (was `UnkCinematicFade`); the casts at its uses are gone.
- `gCutsceneCamera` is a `struct CameraObject` (0xF8): the target's `gCutsceneCameraMatrix` at +0x28 is its `mtx`.
  The unused local `CinematicListener` view was deleted. `gCutsceneSavedBootConfig` is a `struct game_config`.
- Removed `INCLUDE_RODATA` lines: `strCutsceneTypeSpecial`, `strCutsceneTypeExtro`, `strCutsceneTypeIntro` (now the
  literals of `cutsceneTypeStrings`).
- Fillers (not in the splat object). Bss: `D_cinematic_overlay_800B09D8[8]`, `800B0B38[8]`, `800B1908[8]`,
  `800B1A38[8]`, `800B1B18[8]` (8-byte gaps). modern-asn64 now gives a 2-byte object 2-alignment and a 3- or 4-byte
  object 4-alignment, so the alignment-only fillers `800B09B1`, `800B0B15[3]` and `800B0B26` are gone. Data: `u16 D_cinematic_overlay_800B093A =
  0x25C8`, unlabelled non-zero bytes after `gCutsceneFadeHoldFrames`.

## Aliases

- `D_cinematic_overlay_800AF6BE`: `gCutsceneSongFadeTime` low half (+2). Passing the `s32` to `sndSeqVolume`'s `u16`
  parameter gives the target's `lhu 2(...)`.
- `gCutsceneShadowDrawList`: `gCutsceneRenderLists[1]`.
- `gCutsceneCameraMatrix`: `gCutsceneCamera.mtx` (+0x28).
