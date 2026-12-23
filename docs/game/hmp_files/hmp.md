# HMP Files

This stuff is well covered by the [ReRogue's spec file](https://github.com/dpethes/rerogue/blob/master/doc/file_hmp_spec.txt).
As such this file's purpose is to be a slightly more verbose explanation of the details found there.

## File Header

The file starts with a header-like section, specifying a bunch of global settings and offsets to other bits of data.

```cpp
struct hmp_header {
    // ReRogue suggests these are always 0 which seems plausible
    // load_level_hmp (main/terrain_grid_raster.c) uses them as the world x/y/z origin of the grid: gLevelTerrain.origin,
    // and the minimum x / z in gLevelTerrain.extentX[0] / extentZ[0]. One tile covers 2 world units.
    /* 0x00 */ f32 floats[3];
    // I wonder if these are meant to be X/Y/Z scales.
    // If that's correct, only the Y scale (height_scale) is read/used by the game, the other 2 go entirely unused
    /* 0x0C */ f32 always_half;
    /* 0x10 */ f32 height_scale;
    /* 0x14 */ f32 always_half2;
    /* 0x18 */ u16 tile_count;
    /* 0x1A */ u16 texture_count;
    /* 0x1C */ u32 tile_offset; // File relative!
    /* 0x20 */ u32 lighting_offset; // File relative!
    /* 0x24 */ u16 width;
    /* 0x26 */ u16 height;
}; // size = 0x28
```

## Tile Indices

After the header is an array of `u16`s.
Presumably this is something akin to the color indices in a palletted imaged; rather than having a bunch of repeated information, you have 1 copy of each "tile" and then have as many references to it as you want in this array.

The game code suggests that the top 3 bits of the `u16` are used as bit-flags.
Everytime a value from this list is used to access the tile array proper it gets and'd with `0x1FFF`.
They are presumably all 0 in the `hmp` file itself: the game sets them at load time. `load_level_hmp` sets `0x8000` on
every cell whose tile is flat (tile flag 1, set when the summed height differences of its inner points are under 20),
and `markLowLodCellsInGrid` / `markHighLodCellsInGrid` set `0x8000` / `0x4000` over a level-data rectangle (and tile
flags 1 / 2). `computeGridTileEdgeAdjacencyMasks` then rewrites those tiles' inner heights by interpolation, and their edge heights too where a neighbouring cell lacks the bits.
On a level with water, `initWaterFromLevelData` (`main/grid_layer.c`) sets `0x2000` and clears `0x4000` / `0x8000`
on every cell whose tile reaches the water (see "Water" below).

## Water

The water level comes from the level `.dat`, not the `hmp`. The "player_StartPosition" item holds at 0x60 a value `v`
(water level `0x7F - v` in tile height units; 0 means no water), at 0x64 the wave amplitude and at 0x68 / 0x6C the wave
speeds along x and z. Tiles whose `min_height` is at or above the level get tile flag `0x08` (fully in water), tiles
that straddle it `0x10`, and both get their height range widened by the amplitude. Height samples at or above the
level are drawn at an animated sine-wave height instead (`gWaterLevel`, `gWaterTiles`, `updateWaterWaves`), and
`terrain_sampling.c` uses the same test to tell whether a point is in water.

## Lighting Data

After the tile indices there's some lighting data.

There' 3 words worth of a header-like section for the lighting data, with the data proper coming after.

ReRogue puts the header-like data into the first, "global", lighitng object, but I think that's wrong.
Or, at least, the game does something slightly goofy that makes the game's code hard to line up with what ReRogue says.
The 2 colors the ReRogue identifies are handled separately from all the light objects (global or otherwise).
I can't quite tell what's going on, but I don't *think* the game treats the global object any different from the other light objects.
But its hard to tell what's going on in the raw decomp output though.
There's definitely some type of special handling going on but I think its for handling inactive lights across the board, which the global object happens to be one of.

```cpp
struct lighting_data {
    /* 0x00 */ u32 light_object_count; // This is the number of `light_object`s + the `global_terrain_light_object`
    /* 0x04 */ rgba terrain_shadow_color;
    /* 0x08 */ rgba world_light_color;

    struct global_terrain_light_object {
    /* 0x0C / 0x00 */ f32 rgb_intensity[3];
    /* 0x18 / 0x0C */ u8 active;
    /* 0x19 / 0x0D */ u8 mode;
    /* 0x1A / 0x0E */ u8 intesity_boost;
    /* 0x1B / 0x0F */ u8 unk0F;
    // As ReRogue suggests, this is always normalized. Which makes it extra funny that the game normalizes it upon ingestion too
    /* 0x1C / 0x10 */ f32 light_direction[3];
    /* 0x28 / 0x1C */ f32 unk24;
    }; // size 0x20

    struct light_object {
    /* 0x2C / 0x00 */ f32 rgb_intensity[3];
    /* 0x38 / 0x0C */ u8 active;
    /* 0x39 / 0x0D */ u8 mode;
    /* 0x3A / 0x0E */ u8 intesity_boost;
    /* 0x3B / 0x0F */ u8 unk0F;
    /* 0x3C / 0x10 */ f32 location[3];
    /* 0x48 / 0x1C */ f32 size_scale;
    }; // size = 0x20
}
```

## Tiles

And finally there's the tiles themselves.
As noted by ReRogue, they are followed by 2 bytes of zeros.
I can't say I rightfully understand why though.
The game code doesn't use the zero's as a end-of-list marker, which is the only practical purpose that I can think of.
I guess it could be padding, rather than something done on purpose by the developers.

Something that ReRogue doesn't mention, and took me awhile to notice on my own, is that the height values are signed values.
Or, at the very least, I think they are.
If you treat them as unsigned bytes, you end up in situations where the minimum height is larger than the maximum height

```cpp
struct hmp_tile {
    /* 0x00 */ u16 texmap_idx;
    /* 0x02 */ u8 flags;
    /* 0x03 */ s8 min_height;
    /* 0x04 */ s8 max_height;
    /* 0x05 */ s8 height_values[25];
}; // size 0x1E
```

## Terrain Textures (`lv_*_TEX` and `level/tex`)

`hmp_tile.texmap_idx` is a slot index (`texmap_idx * 2` in `u16`s) into the level's `data/level/lv_<N>_TEX` file.
Each 4-byte entry in `lv_<N>_TEX` is two big-endian `u16`s: `(tex_index, runtime_cache_slot)` (`0xFFFF` means no
texture). `terrainTextureLoaderWorker` (`src/main/grid_cell_cache.c`) streams `tex_index` from `data/level/tex`, which
holds 1,397 fixed-size `0x820`-byte records:

- `0x000..0x7FF`: `64×64` CI4 texels (already TMEM-swizzled: odd rows have the 32-bit word swap `byte_offset ^ 4`).
- `0x800..0x81F`: 16 big-endian `RGBA5551` (`R5G5B5A1`) palette entries copied straight into the TLUT slot.

`python3 tools/convert_images.py` unswizzles all 1,397 tiles to `assets/png/data/level/tex/0000.png`..`1396.png`.

## Utility Programs

I've made a couple utility functions for dealing with HMP files.
[hmp_parse.c](hmp_parse.c) Presents the HMP data in a more human-redable format, while [hmp_to_png.c](hmp_to_png.c) takes the height data and turns it into a png file.
I'm probably doing something wrong the PNG conversion though, the images come out updside down.
