# mission_overlay/npc_phased_destruction

## Port from build-check

- Matched: `spawnPhasedCraftDeathEffects` (295), `npcPhasedCraftUpdate` (746). Only `fake_func_800E9AD8` stays asm.
- Their file-level asm was only the trailing rodata padding word; here it is `const u32 D_mission_overlay_800A86CC = 0x14610004`.
- `FABSF` became `fabsfAsm` (the allowed volatile form matches). `a`/`b` need `a = fabsfAsm(x); a += k;`; the third random value is written inline in the call.
- Cases 2, 3, 4 of the first switch need three identical bodies: merged labels give a compare chain instead of the 5-entry jump table.
- A `goto` into the switch in their C was replaced by a repeated destroy-and-return; still matches.
- Local types: `PhasedCraft`, `PhasedDatItem`, `PhasedCurveParams`, `PhasedCurveCtx`, `PhasedNpc`, `PhasedHitMessage`, `PhasedScriptMessage`, plus local prototypes.
- Header fix: `isNpcWithinActiveReferenceRange` (include/main/dat_file_loading.h) returns a value that this file tests; it should be `s32`.

## Legitimacy fixes

Script message and template fields that carry floats are typed `f32` (unions where a word is also read as `s32`). Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## B11 fix, 2026-12-07

`PhasedCraft` now starts with `union PlayerFrame frame;` (0x00, 0x30 bytes) instead of four `struct Struct3f`. Accesses
use `frame.v.pos/fwd/up/vel`; callees get members (`frame.v.pos`, `frame.m`) or a typed cast of the right member
(`struct SndFVector *`, `struct Unk3DVec *`, `struct MovingPoint *`, `struct BankingBasis *`). The locals `limb`,
`pos`, `dir` stay `struct Struct3f` and are passed as `&x.x`. OBJECT MATCH.

B11 follow-up: `limb`, `part`, `pos`, `dir` and `points[4]` in spawnPhasedCraftDeathEffects are file-local
`struct PhasedVec { f32 v[3]; }`, passed as `.v`. Element-wise copies of the frame rows into `points` did not match
(DIFF), and a 3-iteration loop made the function 0x20 bytes larger. `PhasedCraft.frame` is therefore a file-local
`union PhasedFrame` (the PlayerFrame layout with the rows as `PhasedVec`), so `points[2] = obj->frame.v.up;` is a
struct copy with no cast. OBJECT MATCH.

## Data and bss

Defined in C: `gPhasedCraftPathParams` (PhasedCurveParams[5]: entries 0 and 3 set, the rest zero) and the pad word
`D_mission_overlay_8010B15C`. No aliases, no INCLUDE_RODATA lines removed. `OBJECT MATCH`.
