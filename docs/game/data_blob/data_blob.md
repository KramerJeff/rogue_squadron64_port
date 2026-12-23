# The Data Blob

The beginning of the data blob is at ROM address `0x144340`.
From here on that address will be referred to as `data_start`.
The blob is where most (if not all) assets for the game reside.
Textures, image, sounds, songs, models, text, and probably a couple other things.
The ReRogue project has a decent explanation of what it looks like here `https://github.com/dpethes/rerogue/blob/master/doc/file_data_spec.txt`.
I'll give a more verbose explanation here, using of C styled structs to specify the structure of the blob.

## Data Blob Structure

The blob starts with a list of what I'll call `segment_header`s.

```cpp
struct segment_header {
    char     segment_name[16];
    uint32_t unk10;
    uint32_t unk14;
    uint32_t unk18; // If this is non-zero the data block for this header won't get DMA'd. I don't know why that would ever be useful
uint32_t data_offset;
}; // size: 0x20 bytes
```

Currently there are only 2 of these: `data` and `dbg_data`.

The `data_offset` value is relative to the end segment definitions (ROM address `0x144380`).
It points to the beginning of the data for that segment.

The data blocks themselves have a tiny header too, henceforth called `block_header`s.

```cpp
struct block_header {
    union {
        uint32_t block_size;
        uint32_t manifest_offset;
    };
    uint16_t flags;
    uint16_t manifest_size;
}; // size: 0x8 bytes
```

`block_size` is the size of the data block (including the header!) in bytes.
You could also call this value `manifest_offset`, which is relative to `data_start + segment_header.data_offset`.
Alternatively, you can say the offset is relative to the `block_header`'s location.
It indicates where the manifest for the data block can be found.

`manifest_size` indicates the size in bytes of the manifest.
After the header is the raw data for the entire block.

The manifest is exactly what it sounds like.
A series of structs that explain the structres of the raw data for a given data block.

```cpp
struct manifest_entry {
    uint32_t asset_offset;
    uint32_t decompressed_size;
    uint32_t compressed_size;
    uint8_t  flags;
    uint8_t  unk0D;
    uint16_t directory_size;
    char     asset_name[16];
}; // size: 0x20 bytes
```

`asset_offset` is relative to the `block_header`'s location.
So, `data_start + segment_header.data_offset + manifest_entry.asset_offset`.

A `compressed_size` of `-1`/`0xFFFFFFFF` indicates that the asset is uncompressed (what I'll call "raw" for now).
When its something other that `0xFFFFFFFF` that indicates that the asset is a `zlib` data stream.
Such sizes are always over-sized by exactly 10 bytes.

For flags, bit 7 (0x80) indicates that the `manifest_entry` is really a directory, not a single asset.
Other flag bits are checked in the code but none are ever set so I don't know what they're meant to do yet.

`directory_size` is only ever non-zero if the directory bit flag is set, and it is the size in bytes of all the `manifest_entry`s (including itself!) in the directory.
You can get a count of `manifest_entry`s in the directoy (including the directory entry itself!) by dividing this value by 32.

## Assets Types

There are several asset types, I will do my best to explain them here.
For some files their type is easy to deduce by just looking at their name, for other you'll have to decompress them and investigate them manually.

### HOB

[ReRogue's version](https://github.com/dpethes/rerogue/blob/master/doc/file_hob_spec.txt)
These appear to be 3D models.
See the [HOB file specification](../hob_files/hob_files.md) for more details.

### HMT

[ReRogue's version](https://github.com/dpethes/rerogue/blob/master/doc/file_hmt_spec.txt)
These appear to be texture collections.
In 3D modeling parlance I think textures are more commonly called "materials".
See the [HMT file specification](../hmt_files/hmt_files.md) for more details.

### Various Image files

File types like:

- ANM
- IMG
- SPR
- TM

Are all invividual or collections of [images](../image_files/image_files.md)

### Files like atpt_walk/start/stop

Presumably these are 3D model animations, although I have no idea what their internal structure is like.

### PAL

Presumably a pallette of some variety, although I can't say that with certainty.

### SND

Presumably short for "sound", I have to assume these are Musyx related files.

### SNG

Presumably short for "song", like [SND](#snd) I have to assume these are Musyx related.

### Speech file

The "speech" file is presumably where all the voice acted audio is stored.
Again, probably Musyx related.
This file is huge and I have no idea where to begin with it.

### HMP

Probably short for "height map", see [ReRogue's spec file](https://github.com/dpethes/rerogue/blob/master/doc/file_hmp_spec.txt).
I've done some manual verification on a couple of these files to ensure they match up with ReRogue, but I don't know how to extract them into, say, Blender for viewing.
[load_level_hmp.c](load_level_hmp.c) is deeply involved with HMP files, doing some form of initial parsing of the file.

### DAT

Appears to contain a variety of things: spawn locations, splines, event triggers, and a couple other things that I can't readily identify.
See the [DAT File](../dat_files/dat_file.md) specification for more information.

### GVM

I have no idea what these files are, I don't think the game ever uses them.

### TEX

Tiles in the [HMP](#hmp) files have a `texmap_idx` entry (`struct hmp_tile`), which indexes into the level's `data/level/lv_<N>_TEX` table (`(tex_index, runtime_cache_slot)` `u16` pairs; see `src/main/grid_cell_cache.c`). Each `tex_index` (`0..1396`) points to a `0x820`-byte record in `data/level/tex`: `0x800` bytes of `64×64` CI4 texels (already TMEM-swizzled on odd rows, `x ^ 4`) followed by `0x20` bytes of 16 big-endian `RGBA5551` TLUT entries (`terrainTextureLoaderWorker`). `tools/convert_images.py` exports all 1,397 tiles to `assets/png/data/level/tex/`.

### INTRO/EXTRO

Don't know what these are, they start with strings the look like `F5KKc:\project\rogue\FrontEnd\Cuts\intro\anim_id0.wrl` and `F5KKc:\project\rogue\FrontEnd\Cuts\extro\anim_id0.wrl`.
I've looked for information on `wrl` files but nothing I found really fit with what I was looking at.

### JFIF

JFIF is short for "JPEG File Interchange Format".
As best as I can tell it is an ancient version of JPEG, most commonly appearing in the ROM in raw form.

### DEM

Presumably short for "demo", these are input replay files.
They have entries that can be described with the following C struct:

```cpp
struct demoInput {
    float    duration;
    uint16_t button;
    int8_t   stick_x;
    int8_t   stick_y;
}; // size: 0x8 bytes
```

`button`, `stick_x`, and `stick_y` are all named after their counterpart in the `OSContPad` struct found in `libultra`.
I'm not entirely sure that `duration` is truly the duration of the input.
In practive its always the value `1/30` or `1/20`, which kind of lines up with a one-per-frame setup.
But modifying this value never had any perceptible effects on the demos.

### TXT

Text files, things like menus and subtitles.
The [text file specification](../text_files/text_files.md) has more information.

## Extracting Assets

The build unpacks the blob and packs it back:

- `tools/extract_assets.py <rom> <outdir>` writes every asset decompressed to `<outdir>/files/<segment>/<path>`
  (e.g. `assets/blob/files/data/pl_crafts/xwing_HOB`), the layout to `<outdir>/layout.json`, and to
  `<outdir>/zz/` the original streams of the 131 assets that Python's zlib does not reproduce at any level.
- `tools/pack_assets.py <outdir> <out.bin>` rebuilds the blob. An unchanged asset is stored as before: its saved
  stream, or recompressed at the level recorded in `layout.json`. A changed asset is recompressed at level 9.
- `make` runs extract once (when `assets/blob/layout.json` is missing) and pack whenever a file changes.
  `python3 tools/test_assets.py` tests both, including a byte-for-byte round trip of the real blob.
- `tools/convert_images.py` turns the unpacked textures and images into PNG files under `assets/png/`
  ([image_files.md](../image_files/image_files.md), "Converting to PNG").

### Layout rules

Measured on the USA 1.0 ROM; the packer follows them, so an edited asset can change size.

- `compressed_size` is the true zlib stream length plus 10; those 10 bytes overlap whatever follows.
  `manifest_entry.unk0D` is 1 for compressed assets and 0 otherwise.
- Assets sit in manifest order. The first is at block offset 8; each next one starts at the previous one's stream
  (or raw data) end rounded up to 8, with zero padding. The manifest starts at the last asset's end rounded up to 8,
  and `block_size` is that offset.
- A directory entry's `asset_offset` is its first asset's, its `compressed_size` runs from there to the last
  descendant asset's end rounded up to 8, and its `decompressed_size` is the sum of each descendant's decompressed
  size rounded up to 8 (61 of 62 directories; the layout keeps the ROM's value for the other).
- `dbg_data` follows the `data` manifest directly and ends at ROM `0xFF7350`; the remaining `0x8CB0` bytes
  (36,016 bytes, ~35.2 KB) up to the 16 MB ROM end (`0x1000000`) are `0xFF` fill, which is the free space available for
  repacked edits.
- 534 of the 665 compressed assets equal Python zlib output at level 7, 8 or 9 (`windowBits` 15); the rest do not
  match any level.

## Game Code stuff

### Getting a handle to a manifest entry

[find_manifest_entry.c](find_manifest_entry.c) is the function used by the game to get a `manifest_entry` pointer to a specific asset.
It takes 2 arguments, the first being an index into `gManifestTable`, one entry per loaded data block (its manifest, its ROM address and an optional path prefix).
The 2nd is the name of the asset its searching for.
For example, you could give it `pl_crafts/xwing_HOB` to find the X-Wing's HOB file.

Its also possible (in theory at least) to have entries in `gManifestTable` contain a path (`pathPrefix`, set by `setManifestPathPrefix`) that is prepended to all search names.
So, plausibly, you could stuff `pl_crafts` into an entry in `gManifestTable` and then your search string would only need to be `xwing_HOB`.
I don't think this ever happens in the game though, at least not that I've ever seen.

### Other assorted functions

[get_asset_size_simple.c](get_asset_size_simple.c) and [get_asset_size_extra.c](get_asset_size_extra.c) both search for an asset and then return it's size (compressed if its compressed, decompressed otherwise), although `get_asset_size_simple` is more "vanilla" than `get_asset_size_extra`.
