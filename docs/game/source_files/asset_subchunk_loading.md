# main/asset_subchunk_loading

## Port from build-check

Matched `loadAssetAndIterateSubchunks` (186) and `loadSpriteSheetTextureFrames` (172).

- Uses `struct material_entry` and `struct full_image_header`; their local copies of these structs were not needed.
- `texture_entry.width` and `height` are `u16` in `textures.h`, but `loadSpriteSheetTextureFrames` loads them signed; it casts with `(s16)`.
- `loadAssetAndIterateSubchunks` returns the index list (`u16 *`). `main/npc_spawn_groups.c` declares it locally as returning `s32`, and neither function has a header prototype.
- `rem` in `list[i - rem]` is always set on that path (`every != 0` and a non-zero remainder).
- Prototypes come from `main/main_heap.h`, `main/asset_dma_manifest.h`, `main/string_utils.h` and `main/bss_80130BD0.h`; `sprintf` comes from `PR/os_libc.h`. The DMA handle is cast to `void *`.
- The strings, floats and jump table now come from the compiler.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Data and bss in C (2026-12-12)

Owns `9F850.data.s` (0x50): `dDefaultCraftForLevel` (`enum PlayerCraft[NUM_LEVELS]`, via `common_variables.h`) and the pad word `D_main_8009EC9C = 0x8FC2001C`. OBJECT MATCH.
