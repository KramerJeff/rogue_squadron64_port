# mission_overlay/npc_probe_droid (probe droid)

## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. All five functions match
(gcc 2.8.1 -O2, `OBJECT MATCH`): `initProbeDroidObject` (77), `fireProbeDroidShot` (111),
`initProbeDroidScatterLaunch` (112), `updateProbeDroidHopState` (301), `npcProbeDroid` (1139). The file has no
assembly functions left. The eight string `INCLUDE_RODATA` lines at the end stay: the pointer table in
`npc_at_at.data` refers to them.

What it took:

- Their `FABSF` macros became `fabsfAsm`. Their code matched on the first build after that.
- Their argument to `rand()` in the hop state is not needed and was removed.
- `D_mission_overlay_800A6B94` is the compiler's constant for `f32 up[3] = { 0.0f, 1.0f, 0.0f };`.
- One local `Probe` struct (0x11C bytes) replaces their three views of the same actor. The level item (`rec`) is
  still accessed by offset.
- In `npcProbeDroid`, their pointless duplicate `return 1` blocks were removed, and the `SlotMsg` pointer cast over
  the vector local became a union.

Things that are needed to match (each was tried the plain way first):

- `updateProbeDroidHopState`: the case-3 timeout does `goto stop;` into the body of the later
  `if (spawnNpcAnchoredEffectSlot(...) == 1)`. Writing the block twice, or as a `static inline`, gives 304
  instructions (score 14).
- `updateProbeDroidHopState`: `lim = fabsfAsm(ang);` before the first comparison, and a local `a` for the new
  `hopStep`.
- `npcProbeDroid`: a `do { } while (0);` around the first slot-table offset choice; the table is read through byte
  offsets; separate `m4` / `m6` copies of `arg2`; a separate loop count `n4` for case 4; the reset of
  `soundTimer` to 5.0f written as a raw `*(f32 *)` store (a field store schedules differently).
- A block-local `SlotMsg` instead of sharing the vector's stack slot does not match.

Types and prototypes are all local to the `.c` file. No header changes are needed. There is no
`include/mission_overlay/npc_probe_droid.h`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Vec3f cleanup, 2026-12-06

ProbeVec3 became struct { f32 v[3]; } (all pos/vel/home/fwd/up/sp28 uses rewritten as .v[i]); 3 region warnings fixed. All functions still match.

## Data and bss

Defined `gProbeDroidLodDistances` as a single `f32 = 5.4f` (the call site now passes `&gProbeDroidLodDistances`; the old extern was `u8[]`) and the pad `D_mission_overlay_8010A604` as `u32[3]`. No aliases. `check_func`: OBJECT MATCH.
