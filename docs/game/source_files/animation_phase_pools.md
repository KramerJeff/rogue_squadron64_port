# src/main/animation_phase_pools.c

## Port from build-check

All 5 tier A functions matched (build-check commit b470215); the file has no `INCLUDE_ASM` left and is
`OBJECT MATCH`: `setPoolEntryPhaseAndMarkActive`, `tickTextureAnimSlots`, `registerTextureAnimSlot`,
`tickAnimatedTextures`, `loadAnimatedTextureFrames`.

What it took:
- Mapped their structs onto ours by offset. `struct UnkPoolEntry.unk0` is now `struct UnkPoolTexDesc *`, a local
  copy of `struct TextureDescriptor` (defined only inside `src/main/texture_loader.c`). `UnkTextureAnimSlot` now has two `u8`
  fields at 0x2/0x3 and a `u16` at 0x4.
- `getMaterialTlutSlot` must be declared as returning `s32` here (the target does `move v1,v0` and then masks).
  `main/texture_loader.h` and the definition say `u16`, so the header name is `#define`d away around the include. This is a
  matching artifact; do not change the header.
- `(u8)` cast on the result of `fillTextureDescriptorNoCopy`.
- Removed `INCLUDE_RODATA(D_main_8003AD14)`; its two trailing padding words are now `const u32 rodata_junk_55250[]`.
- `registerTextureAnimSlot`: their loop repeated `i++, s++` on three paths. A `for (; i < 8; i++, s++)` with `continue`
  also matches (with `i = 0` kept before the `s` assignment), so the file uses that.

## Legitimacy fixes

Removed the `#define` rename around `getMaterialTlutSlot`; `attr` in `registerTextureAnimSlot` is `u16`. Object match. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Data and bss in C (2026-12-12)

Owns `9F810.data.s` (0x40): `gCutsceneCameraItemName` (`char *`, NULL; header `main/effect_objects.h`), `gIdentityMat4x3` (`f32[12]`; header `main/animation_phase_pools.h`), `gZeroVector` (`u32[3]` zeros; same header). OBJECT MATCH.

## Data and bss (80136FD0 0xCB0-0xD10)

- Defined `gAnimationPhasePoolCount`, `gAnimationPhasePool`, `gTextureAnimSlots` where the externs were.
- Filler: `D_main_bss_80137C88` (u8[8]) between the pool pointer and `gTextureAnimSlots`: the slots sit at +0x10 in the target, the tool would put them at +0x8.
