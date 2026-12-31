# HD texture pack

A pack is one zip of pictures that replace the game's textures by asset name. `tools/hd_upscale.py` makes the pictures,
`tools/build_hd_pack.py` packs them. Packs and any art made from the ROM stay on your machine: never commit them.

To use one, put the zip in `<save-dir>/texture_packs/` and turn HD TEXTURES on (then restart), or run
`rs64 --hd-pack pack.zip`. If the folder has several zips, only the first by name is used.

## Backdrops

With HD TEXTURES on, these full-screen pictures come from the pack at every WIDESCREEN setting, OFF included. This is
intended; without a pack, or with HD TEXTURES off, WIDESCREEN OFF still shows the N64 pictures.

With HD TEXTURES off, the wide backdrops still come from the pack when WIDESCREEN is on and MENU ART is WIDE. Nothing else
in the pack is used: a backdrop that is no wider than the N64's, the bottom screen's logo and all other textures are the
game's own.

| Name in the pack (`data/backdrop/...`) | Screen | N64 size | Size that fills 16:9 | Size that fills the Thor at FILL (2400x1080) |
|---|---|---|---|---|
| `title`, `back1` to `back7` | title, main menu, results | 512x448 | 640x448 | 800x448 |
| `credits` | credits | 640x300 | 640x300 | 656x300 |
| `music`, `team` | Concert Hall | 512x300 | 512x300 | 528x300 |
| `planet_0` to `planet_3` | opening crawls | 640x128 | 640x128 | 656x128 |

The sizes are rounded up, `music` and `team` to a width MENU ART can cut cleanly (below). The
exact width is `original x display shape / (4/3) / zoom`: the original covers a 4:3
screen, and with WIDESCREEN on the picture is zoomed. The title shows 221 of 240 lines, zoom 240 / 221, so it needs 629 at 16:9
and 786 at FILL. The other screens show 147 lines, zoom 240 / 147 at FILL, so they need 653 (from 640) and 522 (from 512); at
16:9 their zoom stops where the original already fills the width.

A picture that is missing, narrower than the N64 size or of another height is ignored, and the game's own is drawn.

## Adding a wider backdrop

1. Draw the picture at a multiple of the wider size. For `title` at 4x for the Thor: 3200x1792, which is 800x448 N64
   pixels. The original picture must sit exactly in the middle: here, 576 new pixels on each side of its 2048.
2. Save it as `my_art/data/backdrop/title.png`.
3. Give its size in N64 pixels in `my_art/manifest.json`:
   `{"data/backdrop/title.png": {"src_size": [800, 448]}}`
4. Add it to your pack:
   `python3 tools/build_hd_pack.py --src my_art --base build/rogue_hd_astc.zip --out build/rogue_hd_wide.zip`

The packer stops if a backdrop has no `src_size`, is narrower than the original, has another height, or if `src_size` does
not have the shape of the pixels.

One picture serves every setting. With WIDESCREEN on, the new art shows on both sides and is cut at the display's edges;
where the picture ends before the display does, the sides stay black. At OFF only the middle shows, framed as on the N64.
Menus and text do not move.

## HUD

With HD TEXTURES on, the flight HUD comes from the pack: the ship, weapon, digits, radar ring, crosshair and lock marks
keep their size, place and colour. The bottom screen uses the same ship, weapon and digits. A picture the pack lacks stays
the N64 one. The names are `data/<file>/<index>_<texture>`, such as `data/ov/1v_xwing/00_ov_xwing_512`.

- The digits are one tall strip, `data/ov/1v_font` (or `ov_font` in low resolution), with each digit in a tenth of it.
- The crosshair and lock marks have no alpha on the N64: the darker a texel, the clearer. The port does the same with the
  pack's, so draw them light on black.
- The crosshair is drawn at 81% strength, so its solid lines are as dark as the N64's soft ones.

## MENU ART: wide or original

The settings panel's GRAPHICS page has a row MENU ART (`menu_art=wide|original` in `settings.ini`). WIDE, the default,
shows the wide art as above. ORIGINAL shows only the middle of each backdrop, the N64 picture's size, with black sides,
as a pack without wide art does. It needs no restart; the first one or two frames after the panel closes can still show the
old choice. It changes nothing with WIDESCREEN off, without a pack, or for a picture that is not wide.
With HD TEXTURES off, ORIGINAL shows the game's own picture.

ORIGINAL cuts the middle out of the picture and out of its smaller copies. An ASTC picture can be cut only on its 4-pixel
blocks, and each smaller copy halves the side. So make each side a multiple of 32 pixels, better 64: at 4x scale that is
8 or 16 N64 columns. The 144 columns of an 800 wide title are fine. The 8 columns of a 528 wide `music` or `team` leave
three smaller copies; 524 wide (6 columns) leaves only one, which can look rough at RESOLUTION N64.

## Sky tiles

A sky (`data/level/sky_<n>_HMT/...`) is a dome of tiles, most of them 32x32 on the N64 and 128x128 in the pack. The game
draws a tile from the middle of its first pixel to the middle of its last one, so two tiles that touch both hold the row of
pixels between them. In the pack that row is 4 pixels wide: the outer 4 pixels of one tile must equal the outer 4 pixels of
the other, turned or mirrored as the dome turns them. One edge can touch several tiles, and all of them must agree. The
sky's HOB file says which edges touch.

`tools/hd_upscale.py` upscales each tile alone unless a `--layout` sheet joins it to its neighbours, and repeats the tile
around itself. That puts the opposite side's colours into each edge, and the sky shows seams. A flat sheet cannot describe
the top of the dome, where tiles are turned.

`a_rogue_hd_tatooine_wide_sky.zip` is `a_rogue_hd_tatooine_wide.zip` with 14 skies joined (all but `sky_0`, joined before,
and `sky_5`, the stars):

1. Each tile is upscaled again with its real neighbours around it, by the same model.
2. The new picture replaces only the edge of the pack's tile, fading out by 28 pixels (fine detail by 15).
3. The shared 4 pixels become the average of every tile that has them, and the rest of the tile takes up the change smoothly.
4. The 2x2 tiles are plain blends of their four N64 colours, as the N64 draws them.

The tiles were then packed with `tools/build_hd_pack.py --base`. The scripts are not in the repository.

Take the old zip out of `texture_packs` when you add this one: only the first zip by name is used, and
`a_rogue_hd_tatooine_wide.zip` comes before `a_rogue_hd_tatooine_wide_sky.zip`.

## Levels with the bolder pass

The base pack smooths fine grain away, which shows most on snow and sand. A level with its own build script gets the
`--strong` recipes and joined ground tiles instead:

| Level | Script | Pack |
|---|---|---|
| 0 Mos Eisley | `tools/hd/build_tatooine.sh` | `a_rogue_hd_tatooine.zip` |
| 18 Battle of Hoth | `tools/hd/build_hoth.sh` | `a_rogue_hd_hoth.zip`, made on top of `a_rogue_hd_tatooine_wide_sky.zip`, so it holds that pack's work too |
| 3 Defection at Corellia | `tools/hd/build_corellia.sh` | `a_rogue_hd_corellia.zip`, made on top of `a_rogue_hd_hoth.zip` |
| 1 Rendezvous on Barkhesh | `tools/hd/build_barkhesh.sh` | `a_rogue_hd_barkhesh.zip`, made on top of `a_rogue_hd_corellia.zip` |
| 2 The Search for the Nonnah | `tools/hd/build_nonnah.sh` | `a_rogue_hd_nonnah.zip`, made on top of `a_rogue_hd_barkhesh.zip` |

To add a level:

1. Make its ground sheet: `python3 tools/hd/ground_layout.py assets/blob/files i tools/hd/hoth_layout.json`. The level is
   the character in its `lv_` folder name: 0 to 9, then `a` for 10 to `k` for 20.
2. Copy `build_hoth.sh`, and list the level's model textures in it. `RS64_ASSET_TRACE=1` with `--mission <level>` prints
   the size of each texture file the level loads, which tells you which files they are.
3. Name flat, man-made textures (walls, hulls) with `--no-grain`: on them the added grain shows up as fine lines.
4. Look for ground tiles that another level's sheet already has, and set them to `null` in the new sheet, or the other
   level's joined tile is replaced. In `corellia_layout.json` that is `0367.png`, a landing pad Hoth also uses.
   If the level's own tiles border the shared one, name it under `"fixed"` instead of leaving a gap: it keeps its
   finished picture, and the tiles around it are made to meet it. The finished picture must be in the output folder
   first, so `build_nonnah.sh` makes Corellia's ground again before its own: they share the open sea (`0228.png`).
5. Run it on the newest pack, so earlier levels and the joined skies are kept. Leave the level's sky out.

Water tiles are flipbooks of 8 to 10 pictures. `ground_layout.py` lists them under `flipbook` in the sheet, and
`hd_upscale.py` upscales every picture in its place on the ground. The first Corellia pack had only the first picture of
each, so the sea and the beaches jumped between sharp and soft (fixed 2026-12-23).

The Corellia script leaves out the shuttles' round engine glows, which the network makes squarish. The Barkhesh script
scales the round openings of the two gun turrets smoothly (`--method lanczos`) for the same reason. The Nonnah script does
so for the crashed ship's hull, burn mark and engine rim and one A-wing cockpit panel, where the network made up lumps
and patterns, and leaves out the A-wing's engine glow.
