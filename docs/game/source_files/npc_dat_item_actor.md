# npc_dat_item_actor report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- datItemActorNpcHandler (206): MATCH. Uses struct D_80130BB8_type, level_objectives.h and main/npc_slots.h. Local
  structs DatSpawnItem, DatSpawnCtx, DatSpawnParams.
- Matching artifact: `case 3`, `case 6` and `case 7` have identical bodies. Merged labels score 24 (gcc emits range
  checks). `goto destroy` jumps back into an earlier if block.
- main/dat_file_loading.h declares isNpcWithinActiveReferenceRange as void; it returns s32 (local prototype, header not
  included).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Vec3f cleanup, 2026-12-06

DatSpawnCtx f4/f8/fC became f32 f4[3]; 1 region warning fixed. All functions still match.
