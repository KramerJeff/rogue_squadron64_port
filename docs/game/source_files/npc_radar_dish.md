# mission_overlay/npc_radar_dish (radar dish NPC)

No breadth-pass report existed; `initRadarDishObject` was already matched.

## Depth pass

Both assigned functions match; the file is `OBJECT MATCH` (gcc 2.8.1 -O2, no override).

Local types added at the top of the file:
- `struct RadarDish` (the NPC context: frame `Mat4x3` at 0, mesh 0x30, template 0x34, object 0x38, top/dish
  materials 0x3C/0x40, top/dish `struct meshdef0 *` nodes 0x44/0x48, radius 0x4C, scale 0x50, yaw 0x54, pitch 0x58,
  eye height 0x5C, turn speed 0x60, four NPC slots 0x64, audio node 0x6C, audio flag 0xB0, state 0xB1,
  out-of-range counter 0xB2, `struct GlowNode` 0xB4).
- `struct RadarDishTmpl` (the level dat item), `struct RadarDishHit` (message 5), `RadarVec3` / `RadarVec4`
  (12-byte vector in a 16-byte stack slot; the struct copies of `gRadarDishForwardAxis` need the struct type).
- Local prototypes: `instantiateHobObjectByName`, `findMeshInstanceNodeByName`, `spawnTerrainPointLight`, `rand`,
  `extern u8 gRadarDishAimEnabled`, `extern RadarVec3 gRadarDishForwardAxis`.

### npcRadarDishComputeAimMotion (252 insns) - MATCH
Ported from the build-check fork (`rdImpl`). First compile scored 2: the LOS result held as `u8` got its own
saved register (`move s4,v0`). Declaring it `s32` (the `u8` return is stored into a `u8` field) matched.

### npcRadarDishUpdate (726 insns) - MATCH
Ported from the fork with this tree's headers. First compile scored 13, two causes:
- The two node-pose blocks in message 4 were `static inline` helpers taking the angle as an `f32` parameter. The
  argument was then loaded with `lwc1` before `setMat34Identity` and passed with `mfc1`; the target does
  `lw a1, 0x54(s1)` at the call. Reading `npc->yaw` / `npc->pitch` inside the inline fixed it.
- The message 3 state switch needs an explicit `case 0: break;` to get the target's `slti v0,v1,2` test.

Rodata: the `D_mission_overlay_800A7DD0` `INCLUDE_RODATA` (the 0.5f of message 5, plus three garbage words) is
gone; the 0.5f is now a literal and the garbage words are a `.word` block at the end of the file.

Nothing needed outside the file.

## Data and bss

Defined in C: gRadarDishForwardAxis, pad D_mission_overlay_8010A95C. check_func: OBJECT MATCH.
