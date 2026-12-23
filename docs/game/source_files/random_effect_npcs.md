# main/random_effect_npcs

## Port from build-check

Matched `loadExplosionTextures` (119) and `ionExplosionNpcHandler` (291).

- (Old note, obsolete: the workaround array for `D_main_bss_80139574` is gone; the code now uses `gNpcCategoryHeads[10]`.)
- Their `FABSF_VAL` is `fabsfAsm` here.
- Local types: `ColorFxVec3`, `ColorFxCtx`, `ColorFxParams`, `ColorFxUpdate`. The handler uses `struct D_80130BB8_type` (`unk04`, `unk16`).
- `rand` is declared locally as `s32 rand(void)`; `main/random_numbers.h` says `u16` and was not included.
- `loadExplosionTextures` stores byte 3 of each palette entry before byte 2 (through the temporary `t`).
- The strings now come from the compiler.
- `randomlyScaledEffectNpcHandler` (156) and `smokePuffNpcHandler` (192) now match. Types moved to the top of the file; `ColorFxCtx` gained `f1C`. Both use `ScaledEffectParams` / `MinimalEffectParams` argument structs.
- Matching tricks: (1) `u16 *tb = (u16 *)gExplosionTextures;` local pointer for the texture table lookup. (2) In `randomlyScaledEffectNpcHandler` the `D_main_bss_80130B63` flag is read through `((struct ExpansionFlagView *)&D_main_bss_80130B63)->flag`: a struct member access is MEM_IN_STRUCT, so the load is not hoisted above the preceding `sh` store through the NPC context (a plain u8 global got hoisted, score 6). (3) In `smokePuffNpcHandler` case 3 the `* 512.0f` statement comes before the two `* 1.1f` ones so the rodata order matches.

## Legitimacy fixes

`spawnRandomScaleColoredEffectFromCaller` takes `(void *, f32, f32, u8 *)`; template fields retyped; prototype in `main/random_effect_npcs.h`. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Drain pass 2 (2026-11-29)

`D_main_bss_80130B63` is `gGameSettings + 0x23`: every reloc site names it that way now, and this file reads
`gGameSettings.unk23`. That is a struct member access, so `randomlyScaledEffectNpcHandler` keeps the load order
without the `ExpansionFlagView` cast, which is removed.

## Data and bss in C (2026-12-12)

bss 0xF0 defined right after `common.h` (the header declares them in another order): `gExplosionTextures` (u8[0x28], as the header), `gExplosionHiTextures`, `gSmokeColorRampAlt`, `gIonExplosionTextures`, `gSmokeExplosionTextures`, `gIonExplosion2Textures`, `gSmokeColorRamp`. No aliases, no INCLUDE_RODATA removed.
