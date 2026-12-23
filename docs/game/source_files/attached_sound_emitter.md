# attached_sound_emitter report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- attached3DSoundEmitterNpcHandler (185): MATCH, using sqrtfAsm (volatile form) for their SQRTF. Local structs
  Emitter3DDesc / Ctx / Spawn / Target; uses struct D_80130BB8_type. `goto destroy` jumps into the case 1 if block.
- Trailing padding words are `const u32 D_mission_overlay_800A6248[2]`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Data and bss

Defined `attachedSoundEmitterDescs` as `Emitter3DDesc[18]` (floats as `f` literals). No aliases, no rodata lines removed. `check_func`: OBJECT MATCH.
