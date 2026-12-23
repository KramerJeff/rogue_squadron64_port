## Port from build-check

Source: fork `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. File ends in `OBJECT MATCH`.

- `allocAndInitParticlePool` (55) and `particleEmitterNpcHandler` (366): matched with their body. `rand` is declared
  `u16` in `main/random_numbers.h`; each signed use is cast `(s16)rand()`. In case 4 the copy `a2 = arg2` is required (without it
  the function is one instruction short and two saved registers swap).
- `initEmitterTemplate` (76): matched. The float constants must go through named locals loaded before the
  stores; plain literals in the stores score 33. The compiler now emits all six literals, so the
  `INCLUDE_RODATA(D_main_8003A4C4)` line is gone and the two padding words are a `const u32` array at the end of the file
  (replaces their file-level `.word` asm).
- `spawnEmitterParticle` (506, tier B): matched without their two aliases (the second view of
  `gParticleFreeHead` was not needed). `arg1` is NULL-checked for the x term only; y and z read it either way, as in
  the target.
- Not attempted: `spawnRandomBurstNpc`, `updateEmitterParticles` (still asm in their tree).
- Local types: `PartCell`, `BurstV3w`, `BurstNode`, `BurstNpc`, `SfW4`, `SfV3`, `NpcV3w`, `NpcCtxInit`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`spawnEmitterParticle`: not a reachable NULL dereference. Its only caller (`particleEmitterNpcHandler`; the only `jal` in the asm) passes `&s->f150`. Comment updated. Object match.

## Audit fixes, 2026-11-29

B7 (`spawnEmitterParticle` reads `arg1[1]`, `arg1[2]` from `&s->f150`): `BurstNpc.f150/f154/f158`
are now one `f32 f150[3]` (the x, y, z offset added to each spawned particle), the callee's `arg1` is `f32 *`
(prototype updated) and the caller passes `s->f150`. The original's x-only NULL check is kept as in the target; it
is unreachable since the only caller passes a non-null pointer. Object match.

## Session: spawnRandomBurstNpc and updateEmitterParticles (drafts)

- `spawnRandomBurstNpc` (139 insns): draft, score 8. It is the inlined body of `initEmitterTemplate` (non-NULL
  `tf` path) followed by the caller's own stores into the same stack struct, which explains the two views (`a1` and
  `sp`) in the target. The draft uses a `static inline initCtxInl` plus `NpcCtxInit` (typedefs moved above it) and a local
  `BurstSpawnerState` for `gBurstEmitterAttractor`. Only scheduling differs: `li a2,4` is two slots early, the
  `gPlayerNpcSlot` `lui` / `li 0xFFFF` land late, and the `sw w64` to the stack copy is one store late. A 110-way
  permutation of statement order (w64/w68 positions) got 31 -> 8; moving the key load, u32 key and nested ifs did not help.
  The draft's helper sits inside the `#if 0` block.
- `updateEmitterParticles` (484 insns): complete hand draft, score 333. Structure matches the target (group
  centroid pass, per-particle life/free-list unlink, child attraction loop, integration, frame advance, node link).
  Differences: `dt` lives in `$f30` instead of the stack slot `0x9C(sp)`, `sqrtf_recomp` is a call (target is inline `sqrt.s`),
  the child loop does not keep `p.f4/ctx.f4/c.f0...` in fs0-fs5 (target CSEs them), and `gParticleFreeHead` is declared
  `s16` while the target loads it as `lhu` (draft casts to `u16`). The unaligned `lwl/lwr` copy of the colour word is written
  as a plain `u32` copy (draft only).
- Header/symbol fixes outside the file: none required. `gBurstEmitterAttractor` and `gPlayerNpcSlot` have no header
  declaration; the draft declares them locally.

## Depth pass (2026-12-03)

Worked from `cc1n64 -dsLtjflgcSR` dumps (`.sched`, `.sched2`, `.lreg`) plus small statement-order sweep scripts.
File ends in `OBJECT MATCH`: 12 functions in C, `spawnRandomBurstNpc` still a draft.

### updateEmitterParticles (484) - MATCHED (was draft, score 333)
What moved it, in order:
- Child-attraction loop rewritten with named locals for `part`/`ctx`/`kid` x, y, z, and the approved volatile
  `sqrtfAsm` in place of the `sqrtf_recomp` call (333 -> 189). Once the target's fs0-fs5 values exist as locals,
  `dt` no longer fits in `$f30` and is read from its stack home as in the target.
- `ctx` used as the parameter itself instead of a `u8 *ctx = arg0;` copy (185 -> 157). The prototype at the top of
  the file now takes `u8 *`; the two callers in this file cast.
- **Variable reuse decided most of it.** The target keeps several C values in one register, and each was one
  variable in the original:
  - The first loop's index and active-child count are `cur` and `next`, the free-list walk's variables
    (`cur = next = 0;`). This gives `move s2,zero; move s1,s2`.
  - The centroid sums `sx/sy/sz` are the per-particle accumulators too (`sx = c[0]; ...`). 157 -> 63.
  - The child-loop index `i` also holds the frame-counter snapshot (`i = H(part, 0x26) & 0xFF00;`). That is why the
    target re-masks it (`andi v0,a2,0xffff`) at the compare, and why the counter lives in `a2`. 51 -> 19.
  - One `t` for dx, dy and dz and later for the pull factor `g`, and `d2` reused for the weight `w`. These live
    across blocks, so global-alloc gives them their own registers (`$f6`, `$f8`) instead of local-alloc tying them
    to the temporaries. 19 -> 5.
- The child loop is `if (kids != NULL) for (i = 0; kids[i] != NULL; i++)`, with no explicit `kids[0]` test. gcc's
  loop entry test puts `i = 0` into the `beqz` delay slot.
- `*(SfW4 *)(part + 0x60) = ((SfW4 *)*(void **)(part + 0x68))[H(part, 0x2C) >> 8];` gives the `lwl/lwr` copy with
  index-first `addu` (5 -> 2). The byte-offset form put the base first.
- The last store: the spill store of `cx` (`swc1 $f16,52(sp)`) has to come after the `px` load. In `.sched2` the
  `px` load depends on the spill store (sp-relative spill MEMs alias every load, struct or not). So `px` must come
  before `cx` in the source, and sched2 then hoists the `cx` load above it. Loading `px` first alone flips which of
  the two gets spilled, because the global-alloc priorities tie. Declaring `px` before `cx` breaks the tie the
  target's way (2 -> 0).

### spawnRandomBurstNpc (139) - draft, score 8 -> 4
- The tail is an inlined copy of `attachEmitterToNpc(id, gPlayerNpcSlot, NULL, 0.0f)`: `npc = NULL`
  is its `ctx = NULL`, and `sw zero,0x15C` is its `unk15C = arg3`. The draft now uses a `static inline` copy,
  `assignTargetInl`. The score is the same as the open-coded tail, but the structure is the real one.
- Statement-order sweeps (a script that moves single lines and keeps any improvement): moving `tmpl.f0 = 5.0f;` to
  the top of the caller's overrides gave 8 -> 6. Moving the inline's `self->h70 = 0xC;` after `self->b6C = 0;` gave
  6 -> 4. The whole pre-call block (`li a2,4`, `sw w64/w68`) now matches.
- What is left, read from `.sched`: after the `spawnNpcOfType` call, sched1 gives "register birth" priority
  (7f000001) to the id zero-extend, the `0xFFFF` constant and the key's `lui`/`lhu`. Among equal births, the `lui`
  loses the tie to independent insns, because it has a true dependence on the `lhu` that was just scheduled. So it
  always ends up before `andi s0,v0` and gets `v1`, where the target has `v0`. The target needs the id zero-extend
  to lose its birth priority.
- Tried with no gain:
  - `s32`/`u32` id and an `s32` id with the u16 inline: extra `andi`, or no change.
  - A `u32` or `s32` inline parameter: 18-22 (extra `andi` for the u16 callees).
  - Reusing `arg0` as the id; calling through an `s32`-returning cast: no change.
  - An `s32` inline parameter plus `s32`-parameter casts on `slotDispatcherIter`/`createNpcReference`: score 6.
    This one fixes the register (the zero-extend moves to the argument evaluation), but `li s1` and the `lhu` land
    in the wrong place. It is also a hack.
  - The matched `initEmitterTemplate` store order as the inline body: 26.
- The two struct types for the inline (`UnkTargetVec3Words`, `UnkNpcTargetCtx`) moved above the draft, out of the
  `#if 0`, because `attachEmitterToNpc` uses them.

Nothing outside the file needs to change.

## Depth pass, wave 16 (2026-12-03): spawnRandomBurstNpc 4 -> 2

Worked from `cc1n64 -dS -dc -dj` dumps. The fork lead (`~/rs64_work/build-check-fork`) still has this function as
`INCLUDE_ASM`, so nothing to port.

What the dumps showed (gcc 2.8.1 sched1 runs backwards; among equal priorities the tie is broken by
`rank_for_schedule`: class relative to the last scheduled insn, then the higher luid is picked first, i.e. placed later):
- With the u16 inline, the id zero-extend, the `0xFFFF` constant and the key's `lui` are all register births
  (`7f000001`), and the `lui` does get the birth priority here. combine always lands the id zero-extend at the
  inline's compare (i3), so its luid is after the `lui` (emitted at argument binding) and it wins the tie. The `lui`
  then sits before `andi s0,v0`, v0 is still live, and it gets v1. Every form that keeps `arg0` u16 collapses the
  same way: `s32 id` in the caller, `id = arg0; ... id = spawn...` (set twice: combine still merges both sets away),
  `const` formals, `id = 0xFFFF` outside the `if` (changes the CFG, 29), `return` form of the condition.
- An `s32` inline `arg0` puts the zero-extend at argument binding, before the `lui` (fixes v0), but the two callees'
  u16 prototypes then add a second `andi` in a later block that combine cannot see (18). Calling them through
  unprototyped casts `((s32 (*)())slotDispatcherIter)(...)`, `((u16 (*)())createNpcReference)(...)` removes it
  (6; the earlier pass's "s32-parameter casts" result).
- The remaining 6 was the `lhu` of `gPlayerNpcSlot` moving above the last stores in sched2: as a plain scalar
  at a fixed address it does not depend on the struct stores through `v1` (only on the QImode `sb`), and its sched2
  priority (4) is below the float stores (5). Reading it through the approved cast
  `((struct { u16 v; } *)&gPlayerNpcSlot)->v` makes it in_struct, so it depends on the stores and stays last,
  with `andi s2,a1` going to the `beq` delay slot as in the target. Score 2. (The same cast on the u16-inline draft
  stays at 4.) `gPlayerNpcSlot` is 0xB6 bytes into the bss block that starts at `D_main_bss_80137DBC`, so a
  struct field is plausible.
- Left: `li s1,0xffff` and `lui v0` swapped. In the target `li s1` lands right after `andi s0`, before the float
  loads, which sched2 only does if sched1 put it at the top of the block, i.e. the `0xFFFF` constant was NOT a
  register birth in the target (REG_N_SETS != 1). In ours it is a birth with a later luid than the `lui`, so it is
  picked first and placed after it. No C form found that sets the compare constant's pseudo twice; the luid route is
  closed because the key load must be in block 1 (before the first compare), so it is always emitted before the
  compare's constant.
- Legitimacy note for the orchestrator: the draft now relies on an `s32` parameter in the inline copy and on the two
  unprototyped call casts (the param-side analogue of the brief's approved return-type cast). Together with the
  target this suggests the original file called these without u16 prototypes. If that is judged a hack, the previous
  u16 draft (score 4) is in git history.

## Depth pass 17 (2026-12-03): spawnRandomBurstNpc MATCHED (was draft, score 2)

File ends in `OBJECT MATCH`; every function in the file is now C (only `fake_func_80041EEC` padding is asm).

What the dumps showed (`cc1n64 -dS`, gcc 2.8.1 `sched.c` source in `~/rs64_work/depth16_84830/gcc/`):
- `adjust_priority` gives any set-once pseudo that is live when it is released the birth priority (`max_priority`,
  i.e. 7f000001). In the draft the id zero-extend, the `0xFFFF` compare constant and the key's `lui` are all births,
  so their order is decided by `rank_for_schedule`: dependence class on the last scheduled insn (the `lui` -> `lhu`
  latency is 1, so it counts as independent), then the higher luid is placed later. The target order
  (zero-extend, `li 0xffff`, `lui`) needs exactly that luid order; the draft had the constant last because the key's
  `lui` was emitted at the inline's argument binding, before the compare that creates the constant.
- Test proof: any form that puts a `0xFFFF` set between the zero-extend and the key load matches. Three found:
  1. an identical-arms no-op branch setting a sentinel variable (`if (id > 0) none = 0xFFFF; else none = 0xFFFF;`),
  2. an empty `if (id == 0xFFFF) { }` anywhere after the spawn call (cse keeps its zero-extend and constant and the
     inline's compares reuse them),
  3. the one kept: the key's address in a pointer local initialised at the top of the function,
     `u16 *key = &gPlayerNpcSlot;`, read at the call through the struct view `((struct { u16 v; } *)key)->v`.
     The decomp-permuter (one run, -j 2, about 12 minutes) found this shape on the old s32 draft; it carries over to
     the real-typed version. Initialising `key` just before the spawn call instead gives 4, a plain `*key` gives 6
     (the in_struct view is still what keeps the `lhu` below the stores, as in wave 16).
- Legitimacy: the wave 16 hacks are all gone. The inline copy takes `u16 arg0` like `attachEmitterToNpc`,
  and both callees are called through their real `main/npc_slots.h` prototypes (no unprototyped casts). The s32 arg0
  and the casts only steered codegen; they are not real type fixes. What remains is a pointer local and the approved
  struct-view cast; no dead code.
- Also tried without gain: inline-local sentinel `u16 slot = 0xFFFF` reused for the `createNpcReference` result
  (non-birth, score 4, the `li` lands by priority instead of luid); a dead caller local `none = 0xFFFF` (deleted, 4);
  `s32`/`u32` caller id (combine still moves the zero-extend to the compare, 4).

Nothing outside the file needs to change.

## Vec3f cleanup, 2026-12-06

BurstNpc f144/f148/f14C became f32 f144[3] (zero-init chain reordered before f150 to keep the original store order); NpcCtxInit f2C/w30/w34 became f32 f2C[3] (w30/w34 stores are now f2C[1]/f2C[2] = 0.0f); 3 region warnings fixed. All functions still match.

## Data and bss

Defined `gParticlePool`, `gParticleFreeHead`, `gBurstEmitterAttractor` (`EmitterForceField` moved to the top), `gParticlePalette`, `gParticleSprites` above the includes, because `npc_spawn_groups.h` declares the last two first. Filler: `D_main_bss_80130BD8` (8 bytes, puts the attractor on 0x10). No aliases. `check_func.py`: OBJECT MATCH.
