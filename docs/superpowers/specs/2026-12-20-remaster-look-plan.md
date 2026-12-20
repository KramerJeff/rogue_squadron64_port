# Thor port: remaster look plan

Written 2026-12-20 for the owner to review. Nothing here is built. The owner answered the open questions on
2026-12-20 (see "Owner decisions"); the plan itself is still for review. It sits after the approved polish roadmap
(`2026-12-20-polish-roadmap-and-controls-design.md`) and changes nothing in it.

## Owner decisions (2026-12-20)

- **Faithful.** The original art direction, levels and lights, with a modern finish. No reimagined look per level.
- **AI upscaling is fine** for the art packs, with hand cleanup on the textures that matter most.
- **A classic / remaster toggle during play: yes.** One button swaps between the N64 look and the player's remaster
  settings (see "Classic / remaster toggle"). A later enhancement lets the player toggle individual parts.
- **Thor models:** budget for the Base, Pro and Max. The Lite (Snapdragon 865) is not a target for the remaster look;
  it keeps the N64 look and the polish roadmap's settings.

## Intent

The polish roadmap makes the same game cleaner. This plan is the next step: the original art and levels, lit and
finished the way a 2026 remaster would be. Glowing lasers and engines, smooth per-pixel lighting with highlights on
the craft, a graded and tonemapped picture, softer fog, a sun in the sky, sharp 2D, and later upscaled art, normal
maps and shadows.

## Rules (the same as every port enhancement)

- Every effect is a setting. The default is the N64 look. At the defaults, display lists, goldens and input scripts
  are unchanged.
- Only drawing changes. Never game logic, timing, spawning or what the game culls. Effects that need the game's help
  get it through port-only marker words, like the widescreen `G_SPNOOP` words.
- Port work never edits `src/` or `include/`; game changes are port patches.
- Each milestone below is its own project: own branch, design if large, plan, tests written first.
- Test tiers per `CLAUDE.md` (native build section): agents run the unit tests, the nearest boot, menu or golden
  tests and `cmake --build build/android`; the orchestrating session runs the full `ctest --test-dir build/native -j4`
  once per commit.
- Packs built from the ROM (upscaled art, normal maps) stay local, like `build/golden/`: never committed.

## What the renderer gives us today

- `port/src/gfx/` walks the Factor 5 display lists. It transforms vertices on the CPU and hands `port/src/gles/`
  clip-space positions, texture coordinates and one colour per vertex. The GPU never sees normals, lights or world
  positions.
- Model lighting is computed on the CPU by `transformAndEmitFaceVertices` in `port/src/lit_faces.c`. This is port
  code, so it can be extended without a game patch. It has each corner's normal (from the HOB mesh), the light list
  (ambient, directional and point lights, in view space) and each material's ambient, diffuse, specular and
  shininess.
- Terrain tiles (`0x05`) arrive as height grids with baked per-vertex colours. The renderer has the heights, so it can
  work out terrain normals itself.
- Sprites (`0xBD`) are camera-facing quads: smoke, explosions, engine glows.
- The blender tells three cases apart: opaque, alpha blend and additive (`memory x 1`). Additive draws are a free
  "this glows" signal.
- Fog is per vertex: shade alpha from window depth, then a mix toward the fog colour.
- Textures can already be replaced by an HD pack (`hd_pack.c`, zip of KTX2/ASTC or RGBA8, mipmaps and anisotropy).
- MSAA renders into its own target and resolves (`msaa.c`), so there is already one place where the finished 3D
  picture exists before it is shown.
- Cost: missions draw in 1.4 to 4.6 ms a frame on the Thor at full resolution, with 4x MSAA free. At 60 fps the frame
  is 16.7 ms, so there is real headroom on the GPU.

## Foundation (needed by most items)

Built once, in milestone R0:

1. **Scene target and post chain.** Draw the 3D into an offscreen target, then run one post pass (bloom, grade,
   tonemap, fog extras) before the 2D is drawn on top. At the defaults this path is skipped entirely.
2. **The 2D boundary.** Post effects must not touch the HUD, menus' text or subtitles. A port patch writes one new
   marker word (`G_SPNOOP` `w0` 0x00575303, "2D begins") at the start of HUD and menu text drawing. Draws before it
   are the scene; draws after it are the 2D layer. Without the marker (screens not yet tagged), the whole frame is
   treated as 2D and gets no effects, which is the safe failure.
3. **Material tags.** Three sources, cheapest first:
   - inferred by the renderer: additive means emissive, `0xBD` means particle, `0x05` means terrain, the sky mesh's
     flags mean sky;
   - a table in the pack keyed by texture hash (`materials.json`: emissive, metal, glass, water, sky), for what
     inference gets wrong;
   - marker words from game patches, only for what only the game knows (for example "this is the player's craft").
4. **Frame light record.** `lit_faces.c` writes, beside each colour it emits, the view-space normal and position and
   which light list it used. The frame record gets a snapshot of the light lists. No game patch: it is port code.
5. **A LOOK page in the settings panel**, after GRAPHICS and CONTROLS: a preset row (N64, REMASTER, CUSTOM) and one row
   per effect. N64 is the default. The classic / remaster toggle (below) flips between N64 and this page's choice.
6. **Remaster goldens.** Separate references (`golden_remaster_*`) that the owner accepts by eye. The N64 goldens must
   stay byte-identical with every remaster setting at its default.
7. **A draw survey.** A `RS64_GFX_STATS`-style dump listing, per level, which draws are additive, sprites, sky,
   terrain and lit meshes. It settles which effects really are additive before bloom relies on it.

## The items

Sizes: **S** one plan of a few tasks; **M** one plan of six to ten tasks; **L** its own design and a long plan; **XL**
several plans, or a large amount of art. GPU costs are estimates for the Thor's Adreno at 1920x1080 on the top screen,
to be measured with the frame-time overlay. The bottom screen (1240x1080) is 2D and gets only item 11.

### 1. Bloom on lasers, explosions and engines

- **Player sees:** laser bolts, engine glows, explosions and muzzle flashes glow and bleed light softly into the
  picture around them.
- **Renderer fit:** emissive draws (additive, plus pack tags) also write into a second render target. The post chain
  blurs it down and back up (a short mip chain) and adds it to the scene. Bloom from emissive draws only, not a
  brightness threshold, so the bright sand of Tatooine does not glow.
- **Data:** which draws are emissive. Additive covers most; the survey and `materials.json` fix the rest.
- **Game patches:** only the 2D marker.
- **Thor cost:** 0.6 to 1.0 ms.
- **Risk:** low. Wrong tags make something glow that should not; the table fixes it without code.
- **Size:** M (with the foundation's post chain).

### 2. HDR scene and tonemapping

- **Player sees:** bright effects stay bright without clipping to flat white; highlights roll off smoothly.
- **Renderer fit:** the scene target is half-float (or R11G11B10F), emissive draws get an intensity boost, and the
  post pass tonemaps to the screen. The N64 combiner still runs as today; only emissive and lit highlights exceed 1.
- **Data:** none. An intensity per emissive tag, tuned by eye.
- **Game patches:** none.
- **Thor cost:** about 0.2 ms extra bandwidth; the tonemap shares item 3's pass.
- **Risk:** low to medium. Float targets with MSAA need `EXT_color_buffer_half_float`; without it, fall back to an
  8-bit scene (bloom still works, no HDR). The Thor's screen is SDR here: this is internal HDR only.
- **Size:** S.

### 3. Colour grading

- **Player sees:** each level gets a deliberate colour look: warmer desert, colder Hoth, deeper night levels, more
  contrast overall. Optional film grain and vignette as their own rows.
- **Renderer fit:** a 3D lookup table (32x32x32 stored as a 2D strip) applied in the post pass. The port already
  knows the level (mission hooks).
- **Data:** one LUT per level (and one for menus and cutscenes), authored by hand from screenshots. Shipped as small
  PNGs in the repo: they are new art, not ROM data.
- **Game patches:** none.
- **Thor cost:** under 0.2 ms (fused with tonemap).
- **Risk:** low technically; the risk is taste. The owner picks each look.
- **Size:** S for the code; the LUTs are an afternoon per level.

### 4. Per-pixel fog and height fog

- **Player sees:** fog that is smooth across big terrain triangles instead of banded, thicker in valleys and thinner
  up high, with a gentle sun-coloured tint toward the sun.
- **Renderer fit:** move fog from the vertex to the pixel (the same formula, so the curve matches the N64 at every
  vertex), then add a height term from the view-space position. Fog **end** never moves closer: it must still hide
  where the game stops drawing. It follows the polish roadmap's Draw distance setting, never overrides it.
- **Data:** world height per pixel (from the frame light record and the terrain transform); a height fog density per
  level, tuned by eye.
- **Game patches:** none.
- **Thor cost:** 0.1 to 0.3 ms.
- **Risk:** low. The one hard rule is fog end; a unit test pins it.
- **Size:** M.

### 5. Per-pixel lighting and specular on models

- **Player sees:** craft, walkers and buildings shade smoothly instead of in flat facets, with a moving highlight on
  hulls and canopies as the craft banks. The same lights as the N64, evaluated per pixel.
- **Renderer fit:** lit meshes get normal and view position as extra vertex attributes and the light list as uniforms.
  The fragment shader runs the same maths as `lit_faces.c` (ambient, diffuse, the game's highlight curve, point
  light falloff), so at each vertex it gives the N64's colour and only the space between changes. A strength setting
  can push the specular further for a more modern look.
- **Data:** normals and lights: all in `lit_faces.c` already. Material specular and shininess come with each face.
- **Game patches:** none (`lit_faces.c` is port code). Note: the game caches lighting by normal only, so point lights
  act per normal, not per position; the per-pixel version can follow that or fix it as an option.
- **Thor cost:** 0.3 to 0.8 ms (models cover little of the screen).
- **Risk:** medium. Faces drawn without lighting (pre-coloured) must stay as they are; the results-screen medal
  (open guess 83) is the test case for lighting being right first.
- **Size:** L.

### 6. Terrain relief lighting

- **Player sees:** hills and canyon walls show their shape against the sun instead of flat painted shading.
- **Renderer fit:** normals from the tile height grid, computed in `geometry.c`. Terrain colour is baked lighting, so
  relighting it would light it twice. Instead apply only the difference between the smooth per-pixel normal (or a
  detail normal map) and the vertex's own shading: a gentle relief term around the baked colour.
- **Data:** the sun direction: the level's directional light. Levels without one get no relief.
- **Game patches:** none.
- **Thor cost:** 0.2 to 0.4 ms.
- **Risk:** medium: easy to make the land look muddy. Tuned per level, off where it does not help.
- **Size:** M.

### 7. Sky: sun, flare and smooth gradient

- **Player sees:** a sun disc where the light comes from, a soft lens flare and glare when looking toward it, and sky
  gradients without bands.
- **Renderer fit:** project the directional light's direction to the screen; draw the disc into the scene (so it
  blooms) and the flare in post, hidden by depth. Smooth the sky mesh's gradient with dithering in the float target.
  HD sky textures already work through the pack.
- **Data:** sun direction (as above); sun size and colour per level, tuned by eye.
- **Game patches:** none.
- **Thor cost:** 0.2 ms.
- **Risk:** low. A level whose light does not match its painted sky gets the sun turned off in its table.
- **Size:** S to M.

### 8. Particle upgrades

- **Player sees:** smoke and explosions that blend into the ground instead of cutting hard lines through it, richer
  explosion art, and heat shimmer behind engines and over fires.
- **Renderer fit:** soft particles fade sprites by their depth distance to the scene. Heat haze is a small
  distortion pass driven by tagged sprites. Richer art comes from the pack (item 12). No extra particles: the game
  decides how many there are.
- **Data:** scene depth while drawing sprites.
- **Game patches:** none.
- **Thor cost:** 0.4 to 1.0 ms. On Adreno, reading depth mid-frame forces a tile resolve; framebuffer fetch
  extensions avoid it where present. Measure first.
- **Risk:** medium (the depth read cost on a tiled GPU).
- **Size:** M.

### 9. Ambient occlusion

- **Player sees:** contact darkening where walkers meet the ground, in building corners and in canyon crevices, which
  makes objects sit in the world.
- **Renderer fit:** two options. **Baked model AO** (preferred): an offline tool works out per-vertex occlusion for
  every HOB model once; `lit_faces.c` multiplies it into ambient. Nearly free at run time. **SSAO** (optional):
  half-resolution from depth, blurred, applied before 2D.
- **Data:** baked AO tables (generated locally from the ROM's models, kept with the pack). SSAO needs only depth.
- **Game patches:** none.
- **Thor cost:** baked: nil. SSAO: 1.0 to 1.8 ms.
- **Risk:** low for baked; medium for SSAO (halos around craft against the sky).
- **Size:** M each.

### 10. Sun shadows

- **Player sees:** craft, walkers, turrets and buildings cast shadows on the ground and on each other. The player's
  shadow racing over the terrain is the big one.
- **Renderer fit:** a depth pass from the sun before the main pass, then a shadow lookup in the lit-mesh and terrain
  shaders. Start with one cascade around the player's craft; extend to the scene later. The renderer has every draw
  of the frame and its matrices, so no geometry is invented.
- **Data:** sun direction; world positions for every draw (from `geometry.c`); which mesh is the player (one marker
  word from a patch, for the first step).
- **Game patches:** small (the player marker). The shadow pass draws only what the game already drew this frame, so
  things culled off screen cast no shadow into view: a known limit.
- **Thor cost:** 0.8 to 2.0 ms.
- **Risk:** high: shadow acne, shadows doubling the terrain's baked shading, alpha-cut trees, the N64 draw-order tricks
  for the sky and horizon.
- **Size:** L to XL.

### 11. Sharper 2D and fonts

- **Player sees:** crisp HUD, menu text, subtitles and logos on both screens, instead of magnified pixels.
- **Renderer fit:** replacement art through the existing HD pack (fonts and HUD textures are ordinary textures by
  hash). Where there is no replacement, an edge-aware pixel-art upscaling shader for 2D draws (beside today's
  `sharp_texture`).
- **Data:** redrawn or upscaled font and HUD sheets in the pack.
- **Game patches:** none.
- **Thor cost:** nil to 0.1 ms.
- **Risk:** low. Glyph widths stay the N64's, so text layout never changes.
- **Size:** S for the shader; the art is M.

### 12. Art upscaling pipeline

- **Player sees:** sharp, detailed textures on everything: craft, terrain, buildings, sky, menus' photos.
- **Renderer fit:** already supported: the HD pack. What is missing is the tooling: a dump mode that writes every
  texture the game uses with its hash, an offline upscale step (AI upscaling plus hand fixes), and a packer.
- **Data:** the new art itself. The ROM's textures are tiny and often palette-based, so automatic upscaling needs
  hand cleanup on the textures that matter most (player craft, common enemies, terrain sets, HUD).
- **Game patches:** none.
- **Thor cost:** memory, not time: ASTC keeps a full pack modest.
- **Risk:** low technically, high in effort and taste. The pack is built from the owner's ROM and stays local.
- **Size:** M for tools; XL for the art.

### 13. Normal maps

- **Player sees:** panel lines, rivets and rock detail that catch the light and move with it.
- **Renderer fit:** a second texture per material in the pack (`<hash>_n`), read by the per-pixel lighting shaders
  (items 5 and 6). Tangents come from screen derivatives in the shader, so meshes need no new data.
- **Data:** normal maps, generated from the upscaled art and hand tuned.
- **Game patches:** none.
- **Thor cost:** 0.2 to 0.4 ms.
- **Risk:** medium: generated normal maps from painted art can look like embossed noise. Hand pick the textures.
- **Size:** M code (after items 5 and 12), L art.

### 14. Water

- **Player sees:** the flat seas (Calamari, the level 0x01 band) shimmer, reflect the sky and catch the sun.
- **Renderer fit:** a water material (tagged in `materials.json` or by a marker word) gets an animated normal,
  Fresnel sky colour and a sun highlight. The geometry stays flat.
- **Data:** which draws are water.
- **Game patches:** maybe one marker, if tags cannot find water.
- **Thor cost:** 0.2 ms.
- **Risk:** low.
- **Size:** S to M.

### 15. Light shafts

- **Player sees:** sun rays through cloud, smoke and canyon edges.
- **Renderer fit:** a screen-space radial blur from the sun's screen position, masked by depth, in the post chain.
- **Data:** sun direction.
- **Game patches:** none.
- **Thor cost:** 0.5 to 1.0 ms.
- **Risk:** medium taste risk: overused, it dates the look badly.
- **Size:** S to M.

### Considered and left out

- **More particles or new effects spawned by the game:** breaks the "never spawning" rule.
- **Motion blur:** fights the clarity 60 fps gives, and needs per-object motion the port does not have.
- **Screen-space reflections, ray tracing:** too costly or not available on OpenGL ES; little to reflect.
- **Real HDR output to the screen:** the Thor's panel is driven as SDR by the app today.
- **Depth of field in cutscenes:** possible later, but cutscene framing was made for a sharp picture.

## Ranking: value against effort

| Rank | Item | Value | Effort | Why here |
|---|---|---|---|---|
| 1 | Bloom (1) + HDR and tonemap (2) | High | M | The single biggest "modern" signal in a space-combat game, and almost no data needed. |
| 2 | Colour grading (3) | High | S | Cheapest big change; sets the remaster's mood. |
| 3 | Per-pixel fog and height fog (4) | Medium | M | Removes the most visible N64 artefact on big terrain; low risk. |
| 4 | Per-pixel lighting and specular (5) | High | L | All the data is already in port code; the craft is on screen all the time. |
| 5 | Sharper 2D and fonts (11) | Medium-high | S-M | Both screens; the HUD is always visible. |
| 6 | Sky: sun, flare, gradient (7) | Medium | S-M | Cheap, and gives bloom and grading something to work with. |
| 7 | Baked model AO (9) | Medium | M | Nearly free at run time; grounds the models. |
| 8 | Terrain relief lighting (6) | Medium | M | Shape for the large terrain areas; needs per-level tuning. |
| 9 | Particle upgrades (8) | Medium | M | Explosions are the game's payoff moments; depth read cost to confirm. |
| 10 | Water (14) | Low-medium | S-M | Few levels, but cheap. |
| 11 | Art upscaling (12) | Very high | XL | The biggest visual gain, but mostly art effort. Tools early, art over time. |
| 12 | Normal maps (13) | Medium | L | Only worth it after 5 and 12. |
| 13 | Sun shadows (10) | High | L-XL | Highest risk; do it when everything else is stable. |
| 14 | SSAO (9) and light shafts (15) | Low-medium | M | Optional extras; easy to overdo. |

## Proposed order and milestones

Each milestone ends with an owner check on the Thor (frame-time overlay on, REMASTER preset, a mission flown by hand)
and with its remaster goldens accepted by eye. Total GPU budget for the REMASTER preset: 6 ms over today's drawing at
1920x1080, so 60 fps holds with room for Fill (2400x1080) and thermal throttling.

| Milestone | Contents | Owner sees |
|---|---|---|
| R0 Foundation | Scene target and post chain, the 2D marker patch, material tags, frame light record, LOOK page, the classic / remaster toggle, the texture memory cap, remaster goldens, the draw survey | Nothing changes yet; the LOOK page and toggle exist. Proves the defaults are untouched. |
| R1 Glow and grade | Bloom, HDR and tonemap, colour grading, per-pixel and height fog | The first clearly "remastered" picture, cheaply. |
| R2 Light | Per-pixel lighting and specular, sky sun and flare, terrain relief, baked model AO | Craft and terrain that read as lit 3D, not painted. |
| R3 Art | Dump and pack tools, sharper 2D and fonts, upscaled textures (player craft, common enemies, terrain, HUD first), normal maps | Sharp textures and detail; then art grows pack by pack. |
| R4 Effects | Particle upgrades and heat haze, water, optional SSAO and light shafts | Explosions and seas worth looking at. |
| R5 Shadows | Player craft shadow, then all sun shadows | The finishing touch, once everything under it is stable. |

R3's tools can start any time after R0 in parallel, since the art takes longest. Nothing here should start before the
polish roadmap's Picture item (mipmaps and filtering), because it changes how textures are sampled; ideally the whole
polish roadmap lands first, as agreed.

## Classic / remaster toggle

- **What the player gets:** one press swaps the whole picture between the N64 look and their remaster settings, in
  flight, menus and cutscenes, with no pause or reload. Pressing it again swaps back. A short label (`CLASSIC` or
  `REMASTER`) shows for a second in the corner.
- **Input:** a new bindable action on the Controls page (`LOOK TOGGLE`), not an N64 button. It defaults to **Y**, which
  the Controls design leaves unbound, so the N64 controls are unchanged. It can be rebound or cleared like any row.
  This needs the Controls work (polish roadmap item 1) merged first.
- **Rules:** the toggle changes only drawing, like every setting here. It does not save a new preset: it flips between
  N64 and the LOOK page's current choice. If the LOOK page is set to N64, the toggle swaps to the REMASTER preset.
- **Built in:** R0 (the switch itself, with the LOOK page) and grows with each milestone. The swap must be instant, so
  every remaster resource (targets, shaders, pack textures, LUTs) stays loaded while the toggle is on classic.
- **Later enhancement: toggle individual parts.** The player picks which effects the button swaps (for example only
  the art pack, to compare old and new textures, or only lighting). A list of tick boxes on the LOOK page. Not in the
  first version.
- **Tests (written first):** the toggle swaps and swaps back with byte-identical N64 frames on the classic side;
  unbound means no effect; scripted input never presses it; the label shows and clears.

## Thor models: what could struggle

The Base, Pro and Max all have the Snapdragon 8 Gen 2 with the Adreno 740, the same screens, battery and active
cooling. They differ only in memory and storage: Base 8 GB with 128 GB, Pro 12 GB with 256 GB, Max 16 GB with 512 GB
or 1 TB. Separately, units from Thor batch 6 on ship UFS 3.1 storage instead of UFS 4.0, on every model (about half
the read speed). So **GPU cost is the same on all three**; what differs is memory and loading.

### The same on all three: GPU and heat

These struggle on every model, since the GPU and cooling are identical:

| What | Why it struggles | What we do |
|---|---|---|
| Shadows + SSAO + light shafts together, at Fill (2400x1080), 4x MSAA, 60 fps | The worst stack: about 5 ms over today's drawing, the whole 6 ms budget, before heat | The REMASTER preset leaves SSAO and light shafts off; Fill drops MSAA to 2x when shadows are on |
| Long sessions with REMASTER on | Sustained GPU load heats the chip; Android lowers clocks after 15 to 30 minutes and 60 fps can dip | Test every milestone with a 30-minute flight, not a short run; the frame-time overlay logs throttling |
| Soft particles and heat haze in big explosions | Reading depth mid-frame forces a tile resolve on Adreno; many overlapping sprites cost fill rate | Use framebuffer fetch where the driver has it; cap haze sprites per frame |
| Half-float scene with 4x MSAA | Four times the bandwidth of the 8-bit scene | Fall back to R11G11B10F, or an 8-bit scene with emissive bloom, per driver support |
| Battery | More GPU work drains faster on every model | A note on the LOOK page; the N64 look stays the default |

### Base (8 GB, 128 GB): the tightest

| What | Why it struggles | What we do |
|---|---|---|
| A full 4x art pack with normal maps resident | Android and its services use roughly 3 to 4 GB; a full pack plus normal maps could take 1 to 2 GB of the shared memory the GPU and the game also need | A texture memory cap, chosen by RAM at startup: Base keeps the most-used textures at 4x and the rest at 2x |
| Suspend and resume (lid close) | With less free memory, Android is more likely to kill the paused app in the background, and resuming would mean a fresh boot | Release remaster resources on suspend and reload on resume; test lid close with REMASTER on |
| Classic / remaster toggle | Keeping both looks loaded costs memory | Pack textures stay loaded (needed for an instant swap); render targets are small (about 150 MB at 1920x1080 with shadows) |
| Storage for packs | 128 GB holds a pack of a few GB easily, but emulators and other games compete for space | Packs stay ASTC and compressed in the zip |

### Pro (12 GB, 256 GB)

| What | Why it struggles | What we do |
|---|---|---|
| A full 4x art pack plus normal maps | Fits, with room for the system; only a very large hand-made pack would press it | The same cap, set higher: everything at 4x |
| Nothing else beyond the shared list | | |

### Max (16 GB, 512 GB or 1 TB)

| What | Why it struggles | What we do |
|---|---|---|
| Nothing model-specific | The GPU limits are the shared ones above; memory and storage have room to spare | No cap needed; the Max is the reference for remaster goldens and owner checks |

### UFS 3.1 units (batch 6 on, any model)

| What | Why it struggles | What we do |
|---|---|---|
| First sight of a new texture | Loading a large pack texture from slower storage on demand can hitch a frame | Load each level's pack textures during the level load, not during flight |
| Level load time | A larger pack reads more data at each load | Measure on a UFS 3.1 unit; keep per-level texture lists so only what the level needs is read |

The remaster preset is the same on all three models. Only the texture memory cap changes with RAM.
