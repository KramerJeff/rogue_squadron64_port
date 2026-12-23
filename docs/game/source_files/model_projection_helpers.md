# model_projection_helpers report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- projectModelBoundsToScreen (233): MATCH. Their VABS/FABSF macro replaced by fabsfAsm. Local struct BoundsView
  (f32 nearZ at 0x24); externs gUnitCubeCorners (Vec3f[8]) and gUnitCubeEdges (u8[12][2]).
- placeOnSplineWithOrientation (tier B) was not attempted.

## Depth pass

- placeOnSplineWithOrientation (270): MATCH on the first compile, ported from the build-check fork's shape
  (`~/rs64_work/build-check-fork/src/main/model_projection_helpers.c`). Changes from the fork: its `evalCubicSplineAtTimeF` `__asm__`
  alias became the real `evalCubicSplineAtTime`, whose file-local prototype is now `(void *, f32, void *)` (the
  target passes the time as an `f32` in `a1` via `mfc1`; `applyDatItemWorldOffset` now passes `0.0f`, still a
  match). Every `FABSF_SELF`/`VABS` macro became `fabsfAsm`. Local struct `SplineVec3` (x, y, z) gives the struct
  copies (`*out = p1; n = d;`) as `lw`/`sw` triples. The prototype is moved above the function; the old one below
  it and the old `s32` evalCubicSplineAtTime declaration were removed. Parameters stay `void *` (with `#define`
  casts in the body) so the matched callers here, in scripted_actor_effects and hangar_scene keep compiling. `arg5` is unused.
- The file is now fully in C (only `fake_func_800663AC` padding left).

## Data and bss

Defined `gUnitCubeCorners` (Vec3f[8]), `gUnitCubeEdges` (u8[12][2]) and the pad `D_main_8009FCC8` (u32[2], leftover code words). OBJECT MATCH.
