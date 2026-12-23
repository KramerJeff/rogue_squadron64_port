# Image File Specification

I want to highlight that the image file specification from the [ReRouge project](https://github.com/dpethes/rerogue/blob/master/doc/file_image_spec.txt) is a very good resource.
This document is, really, just a more verbose version of that one.

Most but not all images in the game meet this specification.
The ones that don't are JFIF (ancient JPEG format) files, and are raw (uncompressed).

A single image file may contain multiple images.

[func_8001EB24](func_8001EB24.c) is a function deeply involved of the parsing of these images.
It very noticeably has a switch/case inside for [image types](#image-types) and it clearly checks for various [flags](#flags).

Image data is prefaced by a header, either "full" or "partial".
I have written 2 utilities to extract images from files with either header type, named [extract_full_header_img.c](extract_full_header_img.c) and [extract_partial_header_img.c](extract_partial_header_img.c).
They aren't perfect, but they should work for most files I've tried them with.
You'll need to install the [spng](https://libspng.org/) library and link against it when compiling the utilities.

```bash
gcc -g -o extract_full_header_img extract_full_header_img.c -lspng -lm
gcc -g -o extract_partial_header_img extract_partial_header_img.c -lspng
```

## Header Structs

### Full Header

Example files from the [Data Blob](../data_blob/data_blob.md) include: `ionex2_IMGS`

!! WARNING !!
In its current state, [extract_full_header_img.c](extract_full_header_img.c) doesn't fully work for the listed example.
For one, that example is using the `0x080` flag which complicates matters greatly.
For two, that example isn't getting extracted right.

```cpp
// Multi-byte values are big-endian
struct full_image_header {
    uint32_t image_size;
    uint32_t pixel_offset[8];
    uint32_t palette_offset;
    uint32_t image_name_offset;
    uint16_t image_pixel_width;
    uint16_t image_pixel_height;
    uint8_t  always_1; // May not always be 1, but I personally have only seen 1
    uint8_t  bit_depth;
    union {
        struct {
            uint16_t flags      : 12;
            uint16_t image_type :  4;
        };
        uint16_t flags_type;
    };
    uint32_t transparency_color;
};
```

### Partial Header

Example files from the [Data Blob](../data_blob/data_blob.md) include: `m_bronze/m_silver/m_gold` and `yellow_bnt`

Author's note to self: all those images have the `0x800` flag set, whereas I don't think I've seen either `0x800` or `0x400` set in full header images with this type. Very peculiar, wonder if that's indicative of anything.

```cpp
// Multi-byte values are big-endian
struct partial_image_header {
    union {
        struct {
            uint16_t flags      : 12;
            uint16_t image_type :  4;
        };
        uint16_t flags_type;
    };
    uint8_t  always_0; // May not always be 0, but I personally have only seen 0
    uint8_t  bit_depth;
    uint16_t image_pixel_width;
    uint16_t image_pixel_height;
    uint32_t transparency_color;
};
```

## Image Size

`image_size` is the size in bytes of both the header and the image data itself.
Counter-intuitively, `image_size` does not include the 4 bytes used to store the size itself.

## Pixel Offsets

Offests are NOT relative to the beginning of the file.
They are relative to the point AFTER `image_size`, which is very frustrating.

[load_hmt_and_hob.c](load_hmt_and_hob.c) isn't related to image files directly, infact its more focused on [HMT](../hmt_files/hmt_files.md) and [HOB](../hob_files/hob_files.md) files.
HMT files do have image-like entries in them though and code in this function suggests that there's potentially 8 pixel offsets.
I don't know what multiple non-zero entries would imply, but the game's code suggests that its possible.

## Palette Offset

`palette_offset` is zero if the image type in question does not use a palette at all.

## Image Name Offset

What it says on the tin: offset in bytes to reach the string with the image's name.

Note: Files with multiple images in them are NOT guaranteed to have unique names for each image.
The asset file from the [Data Blob](../data_blob/data_blob.md) named `wrld_vsanim` is one such file.
It might be the only such file, but I can't say that with certainty.

Note: partial header images do not have names.

## Image Pixel Width and Height

What is says on the tin: the width and height of the image measured in pixels.

## Decoding (from the game's code)

The game decodes images in `parseImageFile`, `packTlutEntriesRgba5551` and `loadTextureToMemory`
(`src/main/texture_loader.c`); this section follows that code and replaces the earlier guesses.

The 16-bit word the structs above call `flags_type` is used whole: the type is `flags_type & 0xF`, and the flags are
its top bits, so the "12-bit" flags `0x800`, `0x400`, `0x080` and `0x040` are `0x8000`, `0x4000`, `0x0800` and
`0x0400` of the word.

- The byte the structs call `always_1` is the mipmap level count (1 in every shipped image), and the byte called
  `bit_depth` is `lod`, the size shift of the extra layer below. The game never infers bit depth from it.
- Source rows have no padding: a 4 bpp row is `(width + 1) >> 1` bytes. (In `parseImageFile`, the keyed I4 loop
  only advances `src` on odd `x`, reading `width >> 1` bytes per row and skewing odd-width keyed I4 textures in-game
  such as `radardish_HMT`'s 19-wide `sensor.0`; the source asset itself has `(width + 1) >> 1` bytes per row.)
- Palettes are RGB888 (RGBA8888 with `0x8000`); the game packs them to RGBA5551 when it loads them. In a
  partial-header paletted image (`CI4` / `CI8`), the palette sits immediately after the 12-byte header at `0x0C` and
  the pixel data follows it (`loadBackdropAsset`, `loadDebugAssets`).
- `0x0800` / `0x0400`: an extra I4 / I8 image (type 4 / 5, no flags) at `pixel_offset[1]`, sized
  `width >> lod` x `height >> lod`. The `ionexp_IMGS` frames and `xwng_glw` have one.
- Original-game bug on keyed type 3 (`0x4003`, RGB888 + colour key): `parseImageFile` advances `src` past the three
  channel bytes before comparing with the key, so each pixel's alpha tests the *next* pixel's RGB bytes. The converter
  compares each pixel against its own RGB.

| Type | Source pixel | `0x8000` (alpha embedded) | `0x4000` (colour key = transparency colour) | neither |
|---|---|---|---|---|
| 0 CI4 | 4-bit index, high nibble first | palette RGBA8, opaque if A != 0 | palette RGB8, clear if RGB == key | palette RGB8, opaque |
| 1 CI8 | 8-bit index | as CI4 (256 entries) | as CI4 | as CI4 |
| 2 | 16-bit big-endian | A1R5G5B5 (alpha = top bit) | X1R5G5B5, clear if its RGB555 == the key's | X1R5G5B5, opaque |
| 3 | | RGBA8888 | RGB888, clear if RGB == key | RGB888 (3 bytes), opaque |
| 4 | | I4A4 per byte | I4 (4 bpp), clear if `i << 4 == key[0] & 0xF0` | I4 (4 bpp), opaque |
| 5 | | I8A8 | I8, clear if `i == key[0]` | I8, opaque |

## Converting to PNG

A full-header file is a chain: the game steps from one image to the next by `(image_size + 7) & ~3` bytes, so each
image starts on a 4-byte boundary, and it stops 0x10 bytes before the file end (`loadAssetAndIterateSubchunks`).

`python3 tools/convert_images.py` (after `make` has unpacked the blob) writes every texture and image in the blob to
`assets/png/` and prunes stale outputs:
- **1,789 HMT textures** (`<asset path>/<index>_<name>.png`, `_layer.png` for an extra layer), including the
  encrypted Naboo Starfighter textures (`koelsch_HMT`, decrypted first; see
  [cheat_codes.md](../cheat_codes/cheat_codes.md), "Naboo Starfighter").
- **251 full-header images** across 105 chain files (`<asset path>/<index>_<name>.png`, plus **54** `_layer.png`
  files).
- **44 partial-header images** (`<asset path>.png`): the 9 font glyph sheets and 6 icon/medal images in `data/fonts/`,
  the 28 raw backdrops in `data/backdrop/`, and `dbg_data/dbg_font`.
- **1,397 terrain textures** from `data/level/tex` (`data/level/tex/<0000..1396>.png`, `64×64` TMEM-swizzled CI4 +
  `RGBA5551` TLUT; see [hmp.md](../hmp_files/hmp.md)).
- **61 JFIF backdrops** (`<asset path>.jpg`).

`assets/png/report.txt` lists the counts and anything skipped. `python3 tools/test_convert_images.py` tests it.
