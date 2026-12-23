# main/image_downscale

## Port from build-check

Matched `sampleRgbBoxFilter2x2AtSubpixel` (92) and `downscaleImageHalfResBoxFilter` (387); their C matched as written.

- Cleanups that kept the match: removed two unused float locals, a redundant prototype, and a `void *` parameter that was copied into a `u8 *` local.
- `INCLUDE_RODATA` for `D_main_8003D4F4` is gone (the compiler emits the 1.0f); its two padding words are `const u32 rodata_pad_7ACF0[]`.
- Local type: `HalfImg` (data at 0x00, width/height at 0x28/0x2A, format at 0x2E). `main/mesh_objects.c` declares the function as `void (struct texture_entry *)`; the definition returns s32.
- Matching artifact: in `downscaleImageHalfResBoxFilter`, `x`/`xi` and `y`/`yi` are separate counters, `ystep` is an `s32`, and `x`/`y` are stepped with truncation to integer (defined behaviour).

## Legitimacy fixes

`downscaleImageHalfResBoxFilter` is back to asm with a draft (score 1). Original bug: with `fmt & 0x8000` the branch at 0x7AEE8 lands on the `img->w` / `img->h` stores, which read `$fp` and `0x26($sp)` before they are set. The draft stores only after downscaling. Tried: stores inside the block (3), computing `w2`/`h2` before the test (16), an `else` copy (42), early return (1, used). `rs_malloc`, `rs_free` and `zmemcpy` come from their headers. Object match.

## Original-bug reproduction (2026-12-01)

`downscaleImageHalfResBoxFilter`: **MATCH**. The two `img->w`/`img->h` stores moved after the `if (!(fmt & 0x8000))` block, so with that bit set they store unset `w2`/`h2`, as the target does. The `INCLUDE_RODATA` line is gone again and `rodata_pad_7ACF0[]` is back (1.0f comes from the compiler).
