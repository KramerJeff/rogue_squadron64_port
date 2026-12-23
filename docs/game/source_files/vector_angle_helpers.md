# src/mission_overlay/vector_angle_helpers.c

## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check` (b470215). `OBJECT MATCH`.

Matched with no change beyond `FABSF_VAL` -> `fabsfAsm`: `extractPosAndAnglesFromTransform` (188),
`buildOrientationFromPosAndAngles` (87), `stepAngleTowardTarget` (225). `stepAngleTowardTarget` calls
`floatModulo` three times and discards the result, as the target does.

`buildTransformMatrixFromEulerAngles` (draft, score 1): all 86 real instructions match. The `.s` also owns a
padding `nop` at 800AA6C8 (after `endlabel`), which is lost when the function is C, so `fake_func_800AA6CC` moves.
Their fork adds it with a file-level `.word 0`, which the quality bar rules out. To enable the draft, the nop has to
come from somewhere else (for example its own `fake_func` entry in the symbol files, then a re-split), or the owner
has to allow a padding word in `.text`. When enabling it, also replace the `INCLUDE_RODATA` of
`D_mission_overlay_800A51D8` with `const u32 D_mission_overlay_800A51DC = 0x8FC20038;` at the end of the file
(untested until the nop is solved).

Not attempted: `buildRotationMatrixFromEulerAngles` (their version uses register pins; not in this assignment).

## Second pass

- Matched `buildRotationMatrixFromEulerAngles` (83): same body as `buildTransformMatrixFromEulerAngles`, minus the
  three translation zero stores and with the matrix as `f32 (*)[3]` (3x3, 0x24 bytes). The shared 0.017453292f literal
  comes out of the file's own rodata (no extra INCLUDE_RODATA needed); `check_func.py` ends in `OBJECT MATCH`.
- The header declares it as `(Mat4x3, f32, f32, f32)`; the definition uses `f32 (*)[3]` like its sibling. Both are
  compatible as pointer-to-array of 3 floats at the call sites, so nothing needs fixing.
