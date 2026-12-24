# Shadow rework: notes from the mockup

2026-12-24. Existing plan: [`PLANS.md`](../PLANS.md), item 10 "Sun shadows" (milestone R5). The pictures and clips are in
`build/shadow_mockup.html`, which is not committed because it holds game screenshots.

Nothing in the project was changed. The mockup came from a throwaway copy of the renderer. Points marked **(guess)**
were reasoned out, not tested.

## Summary

- Real sun shadows work with the data the renderer already has, plus the level's sun direction.
- The biggest gain is the player's craft: its true outline, in the right place, changing as it banks.
- The biggest problem is shadows already painted into the ground, which double up.
- Suggested first step: the player's craft only. **(guess)** This avoids most doubling. The mockup did not test it.
- Speed on the Thor is not measured.

## How shadows work today

The code is in `src/main/craft_npc_spawning.c`: `allocateCraftShadow`, `sampleCraftShadowGrid`, `updateCraftShadow`.

- Each shadow is a ready-made flat silhouette (`pl_crafts/shadows_TM`) on a 3x3 grid that follows the ground.
- It moves sideways by light direction x height x `lightShift`, fades with height, and is hidden when terrain blocks it.
- `lightShift` is 0.5 by default and 0.2 in cutscenes. AT-ATs, AT-STs, AT-PTs and troops set it to 0, so theirs sit
  directly underneath. Ground transports use a table.
- The silhouette does not change shape as the craft banks.
- In the renderer these draws have combine mode `0x1217FF / 0xFFFFFE38`, do not write depth, and have a multiple of
  24 vertices. The mockup used this to hide them.

## What the pictures showed

| Level | Result |
|---|---|
| Tatooine (0) | Today the player's shadow is off the bottom of the screen. In the mockup the X-wing's outline is in view. |
| Hoth (18) | The speeder's outline changes as it banks. Towers, transports and troopers cast shadows too. |
| Hoth transports | A shadow is already painted into the snow. The new one on top goes nearly black. |
| Dark levels (such as 6 and 13) | Little visible gain. |

Letting hills cast shadows added little in the frames viewed. Suggest leaving it out.

Eight levels were looked at briefly. Only Tatooine and Hoth were looked at closely.

## Facts needed to build it

- **Scale:** 1 world unit is 256 render units.
- **Up is negative:** the game's Y axis points down.
- **Sun direction:** `gLevelTerrain.lights[0]->location` is the way the light travels. Negate it to point at the sun, and
  normalise it. It can be NULL.
- **World positions:** every world draw shares one projection. The inverse of the terrain's `combined` matrix, scaled by
  the terrain model matrix's row lengths, turns any vertex back into a world position.
- **Missing faces:** `port/src/gfx/geometry.c` drops triangles facing away from the camera. The sun may still see them,
  so they must be kept for the shadow pass only.
- **What casts:** draws that write depth. Skip decals, 2D draws, lights, the sky at the far plane and depth fills.

## How the mockup draws them

1. Draw the casters from the sun into two 2048x2048 depth maps: one reaching 2.5 world units each way near the camera, one
   reaching 16. Both sit ahead of the camera and move in whole texels, to limit shimmer.
2. In the terrain and mesh shaders, look up the map and darken the colour **before** fog.
3. Blur by the distance between caster and ground: 16 samples to find the caster, 32 to soften the edge.
4. Hide the game's own flat shadows.

Shadow tint (red, green, blue multipliers): ground `0.50, 0.53, 0.64`; objects `0.62, 0.65, 0.74`. Chosen by eye.

## Problems hit

| Problem | Fix |
|---|---|
| No shadows landed | The sun was underground: negate the light vector |
| Towers cast solid blocks | Honour see-through texels when drawing the depth map |
| Sides facing away from the sun went too dark | Do not shade them again: the game's lighting already did |
| Speckles on slopes | Depth offset that grows with the slope |
| Craft shadow too blurry | Less blur for each unit of distance |
| Wrong draws hidden as old shadows | Match the combine mode |

## Still open

- **Painted shadows:** probably needs a per-level or per-object switch. Only Hoth's transports are confirmed; no other
  level was checked for this.
- **Finding the player's craft:** the renderer cannot tell which mesh is the player. Game code needs to mark it.
- **Hiding old shadows, craft only:** the combine mode does not say who owns a shadow. **(guess)** The player's needs
  its own mark, or walkers and troops lose theirs.
- **Pop-in:** things the game does not draw because they are off screen cast no shadow.
- **Thor speed:** the plan guesses 0.8 to 2.0 ms. The mockup draws every caster twice and takes up to 48 samples a pixel;
  it was not tuned for speed.
- **Not tested:** cutscenes, indoor or canyon areas up close, all 19 levels, and the N64/remaster look toggle.

## Suggested order

1. Player's craft only, in the remaster look, with its old flat shadow hidden.
2. Measure on the Thor.
3. Other craft and objects, with a switch for those already painted in.
4. Skip hills.

## Where the prototype is

- Source and build: WSL `~/rs64_work/shadow/src`. Captures: `d_*` folders beside it.
- Changed files there: `port/src/gfx/{gfx.h,frame.c,geometry.c}`, `port/src/gles/{shader.c,draw.c}` and
  `src/main/craft_npc_spawning.c`.
- `RS64_DUMP=<folder>` and `RS64_DUMP_AT="<from> <count> <step>"` save frames. `SUN_MODES` picks versions by adding: 1 no
  shadows, 2 today, 4 craft and objects, 8 those plus hills.
- It is a hack for pictures. Do not merge it.
