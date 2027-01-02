# Thor port: Factor 5 microcode commands

The game drives the RSP with Factor 5's own microcode. Most RDP commands and the simple RSP commands are F3D's
(`PR/gbi.h` without `F3DEX_GBI_2`), but the vertex, triangle, colour and viewport commands are Factor 5's. This file
records each Factor 5 command as the game's own code builds it, because that code is the only authority. Every
layout below was read from `src/main/display_list_builder.c`; function names are given so each one can be checked.

Words are the two 32-bit words of an 8-byte `Gfx` (`w0`, `w1`). "Inline" means the 8-byte slots right after the
command, which hold data, not commands. Bit ranges are inclusive, high to low.

Natively, every word below holds the same value it holds on the N64. The game builds most of them with shifts, so
that is automatic. The one place it built words byte by byte, `emitTexturedFaceDl`, is patched to build them with
shifts (see "Byte order").

## Lists start with a header slot

Every display-list address the game hands the microcode (the task's data pointer, `G_DL`, `0x07`) names an 8-byte
header slot, and the commands start in the slot after it. The header's `w0` is the address of the next chunk of the
same list, or 0. The game builds lists in `DisplayListBuffer` chunks of 32 slots and passes `displayList - 1` (or
`dl - 8`); its one static list, `gFrameInitDisplayList`, starts with a zero slot for the same reason. Natively the
chunk struct is patched to `prev, next, displayList` so that `next` is that header slot; its low 32 bits are `w0`.

## 0x06 `G_DL` and 0x07: call, branch and link

`G_DL` is F3D's: bits 23-16 = 0 calls (returns at `G_ENDDL`), 1 branches; `w1` is a header address. `0x07` has the same
`w1` and always branches; `beginFrameDLChunk` uses it to link the frame's lists (`gFrameDLChunkLink`).

## 0xB5: chunk end

`w0` is `0xB5000000`, `w1` is 0 (built as `gSPLine3D(p, 0, 0, 0)` just before `allocateDisplayListBuffer`). It is
not a line: it means "this chunk is full, go on in the next one". The walker reads the next chunk's address from
the current list's header and continues after that chunk's header. The game writes it as soon as the next command
would not fit, so it can sit before the chunk's last slot.

## 0x01 `G_MTX`: matrix

F3D's command. `w0` bits 23-16 are the flags (`G_MTX_PROJECTION` 1, `G_MTX_LOAD` 2, `G_MTX_PUSH` 4), bits 15-0 the
length (0x40). `w1` is the address of a 64-byte `Mtx`: 16 words, the first 8 holding the integer halves and the last
8 the fraction halves of the 16 elements in row order, two elements per word (the even element in the high half).
Built by `gSPMatrix` in `setupCameraMatrices` (projection, load) and the ordered-draw loop (modelview, load). The
game never pushes or multiplies, but the interpreter does both as F3D defines them: load replaces, multiply puts the
new matrix first (`new = M x current`, vectors as rows), push saves the modelview before the change.

## 0x02: vertex colour base

`w0` bits 15-0 are the colour block's length in bytes, rounded up to 16, minus 1. `w1` is the block's address. The
block holds one 4-byte colour per entry, bytes in memory order red, green, blue, alpha. Built by `closeFaceColLoad`
(`gColLoadCmd`) and `reserveColLoadSlots`; the colours come from the face's colour words or from the CPU lighting in
`transformAndEmitFaceVertices` (hand assembly, `asm/main/192E0.s`), which stores the four bytes one at a time.
Triangles name colours by byte offset into this block.

## 0x03 with bits 23-16 = 0x80: inline viewport

`w0` is `0x03800000`, `w1` is 0. Two inline slots follow with the viewport as eight 16-bit values, two per word, the
first in the high half: scale x, scale y, scale z, 0, then translate x, translate y, translate z, 0. x and y are in
quarter pixels (`width * 4 / 2`, `centerX * 4`); z is `0x1FF` for both. Built in `setupCameraMatrices`. This replaces
F3D's `G_MOVEMEM` with a pointer.

The y scale is not negated as in F3D: clip y grows down the screen. The game's own CPU projection of the same camera
(`addSkyHorizonScreenRects`, `y = centre + half_height * clip_y`) does the same, and with the F3D sign every mission
frame showed the terrain above the camera.

## 0x04: vertices

`w0` bits 15-10 are the vertex count (at most 32), bits 9-0 the byte length rounded up to 16, minus 1. `w1` is the
address of `count` 8-byte vertices (`struct FaceVtx`: signed 16-bit x, y, z, then a 16-bit word the microcode does
not need). The vertices are loaded into slots 0 to count - 1 and transformed by the current modelview and projection.
Positions are model units times 256 (`* 256.0f` in `emitTexturedFaceDl`); the matrices carry the matching scale.
Built by `closeFaceVtxLoad` and `flushOrientedFaceVerts`.

## 0xBF: one triangle; 0xB4: two triangles (a quad)

`w0` is `0xBF000000` or `0xB4000004`, with bit 1 set when the face is textured. `w1` holds four vertex references,
each a slot number times 5: bits 23-16 the first vertex, 15-8 the second, 7-0 the third, 31-24 the fourth (for 0xBF
it repeats the first). The quad is drawn as triangles 1-2-3 and 1-3-4.

Culling: with `G_CULL_BACK` (0x2000) set, a triangle whose clip-space (x, y, w) determinant is positive is dropped.
`G_CULL_FRONT` (0x1000) does not cull. The game sets it from mesh flag 0x200000 (`appendRdpStateDl`) on the sky
(`0x3D0008`), the radar and the save-slot logos, and those draw on the N64: the sky with 0x3000, the radar and the
sky's horizon bands with 0x1000 alone. What the bit does instead is not known.

Inline slot 1: `w0` holds four colour offsets into the 0x02 block, in the same positions as the vertex references
(bits 23-16 for the first vertex, 31-24 for the fourth). A flat face gives all four the same offset. `w1` is unused.

Inline slots 2 and 3, only when bit 1 is set: one word per vertex (3 or 4 words), the texture coordinate s in the high
half and t in the low half, signed 16-bit, `uv * 4096`. So a command takes 2 slots untextured and 4 textured.

Built by `emitTexturedFaceDl` (both forms) and `buildOrientedFaceGeometry` (an untextured-colour quad with s and t
of 0 and 0x1000 at its corners).

## 0xBD: sprite

A camera-facing rectangle centred on a loaded vertex. `w0` bits 15-8 are a vertex slot times 5, bits 7-0 a mode
(bit 0 from face flag 0x400, bit 1 from 0x800, bit 2 from 0x1000). `w1` is the rectangle's colour, red in the top
byte. Two inline slots follow: the first holds red, green, blue of the fog colour in bits 31-8 of `w0`, and in `w1`
the width (high half) and height (low half) times 256, the same units as vertex positions. The second slot's `w0`
holds the texture size as texture-rectangle coordinates: width times 32 in the high half, height times 32 in the
low half (`getTextureSlotWidth << 21`, `getTextureSlotHeight << 5`); its `w1` is 0. Built by `SPRITE_PACKET` in
`renderLitMeshFaceGroup`. This is not F3D's `G_POPMTX`, which has the same number.

What the microcode does with it was read from its own routine (loaded from ROM 0x27368 to IMEM 0x1DB0). It sends the
RDP, in order:

- the vertex's depth as the primitive depth;
- `w1` as the primitive colour, with both level-of-detail fields 0. Sprite materials multiply the texture by the
  primitive colour, so this is the sprite's tint and opacity;
- only with `G_FOG` set: the fog colour, whose alpha is the vertex's own fog. Sprite render modes (`0xC4000000`) mix by
  that alpha;
- a texture rectangle centred on the vertex. Width and height are full sizes. Mode bit 0 turns the picture (a flipped
  rectangle, s down and t across, with width and height swapped on screen), bit 1 mirrors s and bit 2 mirrors t. s and t
  start half a texel early.

The renderer draws it as a quad in clip space around the vertex, so depth and perspective work as for triangles:
half the width times the projection's x scale each side, half the height times its y scale above and below. The
primitive and fog colours stay set after the sprite, as on the RDP.

## 0xE4 and 0xE5: texture rectangles

The RDP's own commands, in the two-slot form of `gDPTextureRectangle` (the game never uses the three-slot form with
separate `RDPHALF` commands). The first slot holds the lower-right corner in `w0` and the tile and upper-left corner
in `w1`, all in quarter pixels; the second holds s and t (S10.5) in `w0` and dsdx and dtdy (S5.10) in `w1`. Built
by `drawTextGlyphRect` and the debug text. In copy and fill modes the lower-right corner is inclusive, in one- and
two-cycle modes exclusive; copy mode moves four texels per dsdx step, so dsdx is divided by 4. 0xE5 swaps the axes:
s follows y and t follows x.

## 0x0382: texture size

Three slots: the header `0x03820000 0`, then the texture's extent as a texture scale, split like a matrix: the
second slot holds the high halves (s in bits 31-16, t in 15-0, written twice), the third the low halves (also
twice). The values are `(width - 1) << 9` and `(height - 1) << 9`, so a triangle's raw s or t (uv times 4096) times
the scale, over 65536, gives S10.5 texels from 0 to width - 1. Built by the material setup in `texture_loader.c`
right after `gSPTexture` with a zero scale; the renderer stores it as the G_TEXTURE scale. Before this was handled
the third slot was read as a command, which showed up as opcodes 0x0e to 0x7e.

## 0x05: triangle generator (terrain tiles)

Five slots, ten words `g[0]`-`g[9]`, built by `renderFlatMeshFaceGroup` (and rewritten in place by
`renderUnlitMeshFaces`). It is not a face list: each command draws one terrain tile, a square grid of heights.
The record it reads (`struct UnlitMat`) is the `GridFace` at offset 0x20 of a terrain grid cell (`struct GridCellNode`
in `grid_cell_cache.c`): `u08`/`u0A`/`u0C` are `posX`/`posY`/`posZ`, `b10`-`b14` are `lod[5]`, `b15` is the cell's
`unk35`, `u16_`-`u1E` are `blend[5]`, `u20` is the side (`unk40`, always 5), `s22` the vertex spacing (`unk42`, always
0x80), `p24` the tile's 25 `height_values`, `p28` its 25 RGBA colours and `flags` is `unk4E`. The level of detail
and blends come from `buildGridCellMeshForFace` (`terrain_grid_raster.c`). Grid index `z * side + x`: x grows with
the column (index 4 is one tile step along x), z with the row (index 20).

General form (bit 9 of `w0` clear):

| Word | Bits | Meaning |
|---|---|---|
| `g[0]` | 23-16 | side n, vertices per row (5) |
| | 15-12 | colour shift `sh`; the colour block is `((n - 1) >> sh) + 1` colours a side |
| | 8 | `flags & 1`; meaning unknown (open guess 57) |
| | 7-0 | interior level L: draw every `2^L`-th vertex (0: 5 by 5, 1: 3 by 3, 2: corners) |
| `g[1]` | 31-24, 23-16, 15-8, 7-0 | edge levels: the x = 0 edge (column - 1 neighbour), x = n - 1, z = 0 (row - 1), z = n - 1 |
| `g[2]` | | address of `n * n` signed height bytes |
| `g[3]` | | address of the RGBA colours, 4 bytes each, red first |
| `g[4]` | 31-16, 15-0 | the two block sizes in bytes: `n * n`, and colours times 4 |
| `g[5]`, `g[6]`, `g[7]` hi | | blends 0-4 (interior, then the four edges as in `g[1]`), 0 to 65535 |
| `g[7]` | 15-0 | texture step per drawn vertex, S10.5 texels: `((width - 1) << (L + 5)) / (n - 1)` |
| `g[8]` | 31-16, 15-0 | x and y of the tile's corner, signed, position units |
| `g[9]` | 31-16, 15-0 | z of the corner; spacing between drawn vertices, `s22 << L` |

Flat form (bit 9 set, bits 15-12 and 7-0 zero): built when all five levels are 2 and all blends 0, so only the four
corners matter. `g[1]` holds the corner heights (0, 0) and (n - 1, 0), `g[2]` (0, n - 1) and (n - 1, n - 1), each
already times 16 as a signed half; `g[3]`-`g[6]` the four corner colours as RGBA words (red in the top byte), in the
same order; `g[7]` low the step `(width - 1) << 5` across the whole tile; `g[8]` as above; `g[9]` the z of the
corner and the spacing `s22 * 4`, the whole tile.

What the renderer draws (the format above is read from the encoder; the drawing below rests on guesses 54-57 in
`../ISSUES.md`):

- Drawn vertex (i, j) is grid vertex (`i << L`, `j << L`) at x + i * spacing, y + 16 * height, z + j * spacing,
  transformed by the current matrices. The 16 matches the flat form's pre-scaled heights and the terrain matrix's y
  scale of `heightScale / 16` (`terrainRenderNpcHandler`), which together give the `heightScale` units the collision
  code uses (`terrain_sampling.c`).
- Its texture coordinate is (i, m - 1 - j) times the step, in texels, where m is the number of drawn vertices a side:
  t runs against z, so a tile's texture is not upside down (the boot cutscene's LucasArts logo, built from 64×64
  terrain tiles, reads right only this way); its colour is colour (`gx >> sh`, `gz >> sh`).
- Each quad (A = (i, j), B = (i + 1, j), C = (i + 1, j + 1), D = (i, j + 1)) is drawn as A-B-C, then A-C-D, quads row
  by row. The diagonal A-C is the one `sampleTerrainHeightAtWorldXz` splits on. The world is y down (a craft above
  the ground has a smaller y than the terrain under it), so from above this order is the front side and survives the
  terrain list's `G_CULL_BACK`; A-C-B hid almost every tile.
- An edge coarser than the interior takes its in-between heights on the straight line between the edge's own
  vertices, so it meets its neighbour without cracks.
- A vertex that the next coarser level drops moves toward the height that level would give it (the middle of its
  coarse edge, or of the coarse A-C diagonal) by its blend over 65536: interior vertices by blend 0, edge vertices by
  their edge's blend. Corners never move.
- n below 2 draws nothing. Heights and colours are read only as far as the two block sizes (worked out from n and sh, the
  same values `g[4]` carries); a block that runs past
  memory is reported and the tile is not drawn. n above 33 is reported.

## 0xBC move-words 8 and 0xA: fog

`G_MOVEWORD` (F3D's 0xBC) with index 8 sets the fog multiplier and index 0xA the fog offset; the offset field is
0 and `w1` is a signed 16.16 number. `setupCameraMatrices` builds them from the fog range turned into window depth
(`(z / w + 1) / 2` through the game's own projection terms `gProjZScale` and `gProjZOffset`): with `near` and `far`
in window depth and `range = far - near`, the multiplier is `0.5 / range * 65536` and the offset
`(0.5 - near) / range * 65536`. So `(z / w * multiplier + offset) / 65536` is 0 at the fog's start and 1 at its
end, read straight from the encoder. This is not F3D's `G_MW_FOG` layout (two 16-bit halves in one word).

The renderer gives each vertex of a 0xBF, 0xB4 or 0x05 triangle drawn with `G_FOG` (0x10000) in the geometry mode
the shade alpha `(z / w * multiplier + offset) / 256`, from the clip-space z and w after the matrices, cut to a
whole number and clamped to 0..255 (1.0 maps to 256, so it saturates just before 1); a vertex with w at or below 0
gets 0 (open guess 58). Without `G_FOG` the alpha from the colour block is kept. The game sets `G_FOG` per
material (`appendRdpStateDl`) when the mesh does not opt out and `fogEnabled` is set, and then moves the face's
own alpha into the primitive colour and combines with alpha from primitive (`0xFFFFFF 0xFFFE7638`), leaving shade
alpha to the fog. The blender's first cycle mixes in the fog colour: `G_BL_CLR_FOG` with `G_BL_A_SHADE` (render
modes `0xC8000000`) by shade alpha, with `G_BL_A_FOG` (`0xC4000000`) by the fog colour's own alpha, which each
sprite (0xBD) sets to its vertex's fog.

## 0xBE: other mode high through a mask

Two slots: `0xBE000000 <bits>`, then `<mask> 0`. The renderer keeps the other-mode-high bits the mask has set and
ORs in the new bits: `othermode_h = (othermode_h & mask) | bits`. The game sends mask `0xFFF7CF0F` with
`G_TF_BILERP` (unless the material sets 0x8000), `G_TP_PERSP` (unless 0x200000) and the dither presets. Built by
`appendRdpStateDl` in `display_list_builder.c`. The microcode's immediate table (DMEM 0x80038DD8 on, descending
from 0xBF) sends 0xBE to IMEM 0x12E4, which works on the DMEM other-mode-high word (0x10C), and 0xB3 to 0x12EC, the
same masked write on the low word (0x110); the game does not send 0xB3. The microcode starts each task with both
words 0, so textures are point sampled until a material sets the filter.

## Byte order

`emitTexturedFaceDl` filled the colour-offset word as four bytes in an array and stored that array as the word, and
in its float path stored s and t as two 16-bit halves. On the N64 that gives the layouts above; on a little-endian
host it reverses them. The patch builds both with shifts, so the interpreter decodes every inline word the same way.

## Where the frame lands on screen

The microcode draws into the colour image; the VI decides which of its rows reach the TV. The renderer places each
frame from the mode the game last passed to `osViSetMode` (`port/src/gfx/vi_place.c`, decisions.md 3c Task 1b):
the picture starts `(vStart first - 37) / 2` lines down (35 for field 0 of an interlaced mode) and is
`(last - first) / 2` lines tall; each line shows `yScale / 1024 x VI width / colour image width` rows, starting at
the row field 0's origin points to; everything else is black. The title (512x448, interlaced, one shared buffer)
shows rows 1 to 442 on lines 8 to 228; a low-res mission (320x224) shows rows 1 to 221 on the same lines, and a hi-res one (512x448) about 1.93 rows a line on lines 4 to 232. Width fills the
output.

## Port-only widescreen words (0x00 `G_SPNOOP`)

Natively, patched game code writes three `G_SPNOOP` words the N64 game never writes (settings Task 8, FS1 and FS2,
decisions.md). All three are cleared at the start of every display list and written only while widescreen is on, so the
lists at Off are unchanged.

- `w0` 0x00575301 (area): `w1` holds flags for the following draws; 0 is the plain picture. `setupCameraMatrices` writes
  it, with the flags from `rs64_screen_area` (`port/src/screen_area.c`), which holds one table of screens.
  - 1 (wide) lets them use the screen beyond the 4:3 picture: full-width scissors span the target, and fill rectangles
    that touch an edge reach past it.
  - 2 (zoom) enlarges the whole frame evenly until the VI's visible lines fill the display's height, trimming at most 7%
    a side. The zoom is per frame: one zoom flag in the list zooms all of it.
  - 4 (sides) is reserved: it is carried and does nothing.
  - 8 (fit), with 2, stops the zoom where the picture reaches the display's width.
- `w0` 0x00575302 (shift): `w1` is a signed x shift in quarter N64 pixels for the following draws, 0 ends it.
- `w0` 0x00575303 (stretch): `w1` 1 maps N64 x 0 to the screen width onto the whole target for the following draws, 0
  stops it. The rows are the picture's, zoom included; the zoom does not change x. `drawGlyphGrid` writes it around the
  black swipe and the full-screen fades.

A fourth word, `w0` 0x00575401 (far sky), does not depend on widescreen or on the draw distance: `setupCameraMatrices`
writes it for every camera, with `w1` from `rs64_far_sky` (`port/src/screen_area.c`): 1 for the mission camera and for
level cutscenes, 0 for other cameras and menus. Under it, draws with a fixed depth (`G_ZS_PRIM`) of 32688 or more and no
depth test, which in effect is only the sky, are put at the far plane (`rs64_gfx_at_far_plane`); screen-space rectangles
never are. `RS64_GFX_STATS=1` prints their number at exit (`gfx: far sky draws`). The word is also cleared at the start
of every list.

A fifth word, `w0` 0x00575402 (scene ends), says that the draws after it are 2D; `w1` is the level + 1. It is written only
while colour grading or the glow is on. In flight `renderSceneViewSlots` asks for it at the camera that draws the HUD, and
`setupCameraMatrices` writes it. In level cutscenes `beginFrameDLChunk` writes it before each pass's late text. The last one
in a list wins (`scene_end` and `scene_look` in `Rs64GfxFrame`), and the renderer adds the glow to what was drawn before it and grades it. It is not
in the 0x005753xx range, so it does not count as a widescreen word.

A sixth word, `w0` 0x00575403 (water), says which slot of `port/src/water.c` holds this frame's waves; `w1` is the slot + 1.
`setupCameraMatrices` writes it for each camera on a level with a sea, and never while the look's WATER and TERRAIN are both N64.

`w0` 0x00575405 (static model) draws one group of a static model with the state of that moment (`port/src/gfx/static_model.h`).
`w1` is what `rs64_model_mark` gave: the model's number in the high 24 bits, the group in the low 8. The triangles after it, up
to the next such word or the end of that list, are stepped over if the model exists and drawn if it does not. 0 draws the
triangles after it. `w0` 0x00575600 to 0x00575647 carry the lights of the next model, one 32-bit word of
`Rs64ModelLighting` each; only the words in use are written, and an unlit model has none. `rs64_mesh_cover` writes both, only
while the static model path is on.

`w0` 0x00575410 (whole model) draws a new building in place of all the triangles of the list called next. `w1` is the model's
number, with the top bit set when the list must draw nothing at all (a second pass over the same mesh); 0 ends it. `w0`
0x00575411 is its tint. `w0` 0x00575412 is its pose, for people: only the groups of that level are drawn. It is 0 without the word.
`beginFrameDLChunk` writes them, only while the new buildings, ships, people or domes are on.

`w0` 0x00575420 to 0x0057542B (level light, `port/src/level_light.h`) are the 12 words of `Rs64LevelLight` as float bits: the level's base light
(3) and sunlight (3), 0 to 255, how far it dims buildings (3, 0 to 1), and the way the light travels as the camera sees it (3).
`setupCameraMatrices` writes them for every camera while new buildings, ships or people are held, and after a sun block that ends in 1.
The first nine are 0 outside the mission camera and level cutscenes, which means plain white light.

`w0` 0x00575406 (sky) turns the new sky on for the frame; `w1` is its clock in seconds, as float bits.
`setupCameraMatrices` writes it for every camera, and never while SKY is N64.

Two more words carry the sun shadows (`port/src/sun.h`), and the first is not written while SUN SHADOWS is off. The second is also written while TERRAIN is DETAIL or SKY is REAL. `w0` 0x00575404
(casts) says whether the draws after it cast a shadow: `w1` is 1 if they do, 0 if not, and 2 for bolts, which do not and take no lamp light either; `beginFrameDLChunk` writes it when the answer
changes. `w0` 0x00575500 to 0x0057550F (sun) are 16 words `setupCameraMatrices` writes for the mission camera and level
cutscenes: the camera's rotation by rows (0 to 8), its position (9 to 11) and the direction towards the sun (12 to 14),
all float bits, then 1, or 2 when only the terrain or the sky needs the camera or the sun is too low for shadows (its direction is then lifted, and nothing casts). Other cameras write the last word alone, with 0. The first camera of a list owns the shadow; a
later one takes shadows only if its lens and position are the same, so the HUD and the cockpit take none.
The level light (0x00575420) sets how dark a shadow is.

`w0` 0x00575700 to 0x0057576F (lamps, `port/src/lamps.h`) are up to 16 lamps of 7 words, all float bits: place (3), reach, and colour (3, 1 is full). `setupCameraMatrices` writes them for the
flight camera while LAMP LIGHT is on and a lamp is near. They need the camera of the sun words, which is then written too.
