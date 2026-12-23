## Port from build-check

Source: fork `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. File ends in `OBJECT MATCH`; no
functions are left in assembly.

- Matched: `fireTankDroidWeapon` (134), `npcTankDroidComputeAimMotion` (403), `npcTankDroidUpdate` (928), and the
  tier B `initTankDroidObject` (85; its two aliases were only renames, so plain prototypes work).
- Their `FABSF_VAL` macro became `fabsfAsm`; no change in the match.
- Cleaned up and still matching: removed the `goto other` into the else block in `npcTankDroidComputeAimMotion`, the
  `goto destroy` in `npcTankDroidUpdate` (the two lines are now written twice), and an unused inline helper.
- Matching artifacts that are needed or kept: the pass-through inlines `tdB0` / `tdC1` / `tdXf` (calling the functions
  directly adds one instruction, scores 30); the stack union in `npcTankDroidUpdate`; `AimV4` padding for one local;
  `los` (known to be 1) stored as the sound-active flag.
- All structs and prototypes are local (mostly untyped offset accesses); there is no header for this file.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Data and bss

Defined in C: gTankDroidLodDistances (f32[1]; the one use got a (u8 *) cast), gTankDroidForwardAxis, gTankDroidShotScaleA/B, pad D_mission_overlay_8010A8A8 (u32[2]). `AimV3`/`AimV4` typedefs moved above the data. No aliases. check_func: OBJECT MATCH.
