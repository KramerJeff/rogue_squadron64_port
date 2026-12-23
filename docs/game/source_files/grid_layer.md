# main/grid_layer

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch `build-check`, commit b470215.

Matched: `applyWaterTileHeights`, `getWaterCellColors`, `initTerrainTextureAnims`,
`updateTerrainTextureAnims`. File ends in OBJECT MATCH. None of the four needs their file-level asm.

- `applyWaterTileHeights`: their body; a duplicated `arg0->tile = ...` statement was removed. The `u8 *d`
  temporary in the loop was kept as they had it.
- `getWaterCellColors`: their version and several rewrites scored 16 (register choice, placement of `i = 0`).
  Matched by indexing `src[i]` in the loop instead of `*src` with `src++`.
- `initTerrainTextureAnims`: their body, with the local view merged into one `CraftGridEnt` type. The sub-entry
  store has to stay as `*(u16 *)((((j * 4) | 2) + (u8 *)p + 0xC))`; plain u16 indexing is 2 instructions short.
  The index-array fill has to be a pointer walk (`*q-- = i`).
- `updateTerrainTextureAnims`: their body.
- Rodata: removed `INCLUDE_RODATA D_main_8003A604`; the two padding words are now
  `const u32 rodata_padding_grid_layer[2]` after `initTerrainTextureAnims`.
- Local types: `GridTileEnt`, `GridTileSet`, `GridCellEnt`, `GridHdr` (view of `gLevelTerrain`),
  `SelCell`, `GridVariantSrc`, `GridColor`, `GridColorSet`, `LblCell`, `CraftGridEnt`.
- Not touched: `initWaterFromLevelData`, `updateWaterWaves` (tier B).
- Header note: `src/main/terrain_grid_raster.c` declares `applyWaterTileHeights` with 4 arguments; the definition uses
  only the first. No change needed for matching.

## Depth pass

Both remaining functions matched; the file is at OBJECT MATCH with every function in C.

- `initWaterFromLevelData` (228): matched on the first compile from the build-check fork's body, mapped onto
  this tree's `struct hmp_context` / `struct hmp_tile` (`include/hmp.h`). Kept from the fork: the integer address
  arithmetic `cp = (u16 *)(i * 2 + (s32)arg0->tile_indices)` (commented), and the `f32 z = 0.0f` block that stores
  one register into both `gWaterWavePhaseZ` and `gWaterWavePhaseX` (two `= 0.0f` stores make the object
  differ). The level .dat item "player_StartPosition" is the local `GridStartPosItem` (fields 0x60-0x6C).
- `updateWaterWaves` (308): two natural forms failed. Pointer walks `a[0..4]`, `b[0..4]` with `a += 5` scored
  62 (the tile-1 base folds into one `sym+0x1E` constant, and the j counter lands in another saved register).
  Indexing everything with `j * 5 + k` scored 158 (loop.c combines the givs differently, 15 instructions short).
  The fork's loop shape scored 11: per row two pointer bivs (`row0`, `row1`) plus two pointers indexed with
  `j * 5 - k` (`h0 = row0 + 4`, `h1 = tile1 + 8`). The tile-1 start must be its own variable with two uses (`+5`,
  `+8`) so combine does not fold it into the symbol constant. The last 11 points were a v0/v1 swap in the second
  loop's setup: the tile-3 base was the same variable as the tile-1 base in the first loop. Giving it its own
  variable (`bot1`) matched. The value expression is a `WAVE_HEIGHT(k, s)` macro (text only).
- Local types/declarations added: `GridVariantSrc` extended to the full 0xB8 `GridCell` layout of main/grid_cell_mesh.c
  (`flags`, `x`, `z`, `unk1E`, `unk30`, `heights` at 0x44, `unk57`); `GridStartPosItem`; externs for
  `gWaterWaveAmplitudeWorld`, `80137150`-`80137164`, `801374B0`, `80136FD0`; local prototypes for `sinf` and the four
  `main/grid_cell_mesh.c` grid-cell functions taking `GridVariantSrc *` (grid_cell_mesh's `GridCell` is file-local).
- Symbols: the target addresses the tile buffer `gWaterTiles` through two split labels,
  `gWaterTile0Heights` (tile 0 heights) and `gWaterTile2` (tile 2), used only by this function. They are
  declared as `u8[]` externs. Optional cleanup for the orchestrator: addend relocs onto `gWaterTiles` would
  let the C use `gWaterTiles[sel].e[k]`; not needed for the match.

## Data and bss in C (2026-12-12)

Owns `9EAC0.data.s`: `gWaterBlendCountMax` (s32 0) and the non-zero pad `D_main_8009DEC4` (u32[3]). The `extern` for `gWaterBlendCountMax` was deleted. OBJECT MATCH.

## Data and bss (80136FD0 0x0-0x600)

- Defined in target order before the includes (`grid_layer.h` declares `gWaterTerrain` first otherwise). The typedefs the definitions need moved above the includes, with `PR/ultratypes.h` and `hmp.h`.
- Filler: `D_main_bss_801374A8` (u8[8]) after `gWaterTerrain` (0x58 bytes): `gWaterTileIndices` sits at +0x4E0 in the target, the tool would put it at +0x4D8.
- `gWaterCells` is `GridVariantSrc[4]`; the type's tail is now `GridColor colors[25]` at 0x54 (was `pad48`, `color0Alpha`, `pad58`). `GridColor` moved above it; `GridColorSet` was removed (unused).
- `gWaterWaveAmplitudeWorld` stays an extern (defined in terrain_grid_raster).

## Aliases

- `gWaterCellColors` = `gWaterCells[0].colors` (+0x54)
- `gWaterTile0Heights` = `gWaterTiles[0].tiles[0].heights` (+0x5)
- `gWaterTile2` = `gWaterTiles[0].tiles[2]` (+0x3C, read as `.pad0`)
