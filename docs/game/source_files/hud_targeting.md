# hud_targeting

## Port from build-check

Source: fork MikeSemicolonD/rogue_squadron64, branch build-check (b470215). File ends in OBJECT MATCH.

- Matched: configurePlayerSecondaryWeaponHud (186; old draft deleted), projectForwardTerrainImpactPoint (111).
- configurePlayerSecondaryWeaponHud: the 5-element loop indexes `elements[i + 3]` through a local
  `struct HudUiElementView` starting at 0x28 (the ten contiguous ui_elements of `hud_struct`; elements[3] is
  `hud_elements[0]`). The bomb ring stores are in the order r, g, zero, b. It reads `gGameSettingsFlags0`
  (= `gGameSettings+0xC`), as game_settings_save and mission_flow do; the `gGameSettings` spelling differs only in relocation name.
- projectForwardTerrainImpactPoint: `HudTerrainHit` (0x28) and `HudModelPoint` (0x30) are sized from the stack
  layout; only their first three words are used.
- A cleaner fix for the element view would be a union in `include/hud.h` (not done).

## Depth pass (2026-11-30): giant from the build-check fork

**All three assigned functions MATCHED**, starting from the `build-check` fork's C (MikeSemicolonD/rogue_squadron64,
branch build-check) with every alias and the register pin replaced by real declarations. The file ends in
`OBJECT MATCH`; only `updatePlayerHudFrame` (1155, not assigned) and the `fake_func_800FEF04` padding stay
`INCLUDE_ASM`. No `INCLUDE_RODATA` line was touched (the three functions' strings, floats and jump tables were in
their own `.s` files and now come from the compiler). No permuter.

- `updateSecondaryWeaponFireState` (818 in the queue, 767 per check_func): matched on the first compile once the
  fork's `HudInst` byte layout was mapped onto this tree's types.
- `findNearestTargetableNpcInRange` (196): matched on the first compile. The fork's `__asm__` aliases for
  `findActiveNpcInSlotChain`, `revalidateNpcSlotIterator`, `getNpcContextByIndex`, `vec3Length` and `vec3Dot` became
  the real prototypes from `main/npc_slots.h` and `main/math_vec_trig.h`.
- `fireSecondaryWeapon` (514 / 486): the fork pinned the aim pointer with `register ... asm("$19")`;
  without it the first compile was already right (score 7). The last difference was the order of `%hi/%lo` of
  `gTargetingHuds` against the `andi idx,0xFF` in the seeker and ion-cannon cases: the target loads the
  base first, which needs a block-local base pointer (`struct hud_struct *huds = gTargetingHuds;
  h = &huds[idx];`). Indexing the global directly computes the index first. The other three cases index the global
  directly and match that way.

Timings: reading briefs and both fork functions about 15 minutes; function 1 about 10 minutes; functions 2 and 3
about 15 minutes together.

### Types (all local to the file)
- `struct HudInstance`: a full view of `hud_struct` (0x278) with the types the targeting code uses. `hud.h` is wrong
  at these offsets: 0x008 is a `u8` (fade alpha, `sb`), 0x009 a pad byte; 0x020 is an `f32` timer (header: `u32
  unknown020`); 0x208 is a `u16` target NPC index and 0x20C an `f32` lock timer (header: `u32 unknown_words208[2]`);
  0x214 is an `f32` target-switch timer (header: `u32 unk214`); 0x218 an `f32` charge time (header: `u32 unk218`);
  0x21C is copied as one 12-byte struct (header: `Vec3f`, which cannot be assigned). Other names used: 0x006
  `fireOnRelease`, 0x007 `released`, 0x210 `locked`, 0x212 `lockSlot`, 0x228 `hasImpact`, 0x22C `holdTime` (ion
  cannon charge), 0x274 `audioActive`.
- `struct HudVec3` moved above `findNearestTargetableNpcInRange` (it was already used by projectForwardTerrainImpactPoint).
- `struct HudCueArgs` (0x20, the 0xA message block for a spawned missile's slot chain: target u16 at 2, speed at 8,
  two per-level floats at 0xC/0x10).
- `struct HudVehicleSlot` / `HudVehicleSlotState`: `gSceneViewSlots` (stride 0x144, only `state->mode` at +4
  read). effect_objects has the same object as `struct UnkSceneNode`, player_t16 as a byte view; no header declares it.
- Local prototypes matching the definitions: `sndEmitterVoiceID(struct UnkMusyxGatedObject *)`,
  `accumulateVectorInObjectFrame(f32 *, f32 *, f32 *)` (called with `(f32 *)&gPlayers[0].inner`, the frame the
  definition indexes from).
- Casts only at calls whose prototypes use another file's struct for the same object: `(struct Unk3DAudioNode *)`,
  `(struct Unk3DAudioSource *)`, `(struct UnkMusyxGatedObject *)` on `&h->node`; `(struct Unk3DVecCopy *)` /
  `(struct Unk3DVec *)` on the aim matrix; `(struct MeshInstance *)ctx->unk0C` and
  `*(struct HudVec3 *)ctx->unk08` on the NPC context (as npc_cues_emitters/guided_effect_npcs/player_awing do).

### Header workaround (NEEDS ORCHESTRATOR)
- `mission_overlay/player_xwing.h` declares `u8 updateSecondaryWeaponFireState(s32, f32, void *, void *, u8, void *,
  s32); /* still asm */`. The definition is `(u8 idx, f32 dt, f32 *aim, struct MeshInstance *model,
  u8 fire, u16 *outTarget, u16 key)` (target: `andi a0,0xFF`, `lhu 0x82(sp)`). The file includes player_xwing.h under
  `#define updateSecondaryWeaponFireState tickHudInstanceTargetingAndSpawns_hdr`. Fix: move the prototype into
  `mission_overlay/hud_targeting.h` with the real types (callers in player_snow_speeder/player_xwing/player_awing/player_ywing/player_vwing/player_falcon/player_tie_interceptor/
  player_t16/player_naboo_starfighter pass constants for idx, so their code should not change; check each with check_func), then drop the
  `#define` here.
- `fireSecondaryWeapon` is declared locally in eight callers with two different parameter lists. The
  definition is `(u8 idx, u16 owner, f32 *aim, struct MeshInstance *model, s32 weapon, s32 side,
  u16 target)`; it belongs in `mission_overlay/hud_targeting.h`.
- `hud.h` `hud_struct`: retype 0x008/0x020/0x208/0x20C/0x214/0x218/0x21C as above; then `struct HudInstance` and the
  two `HudInstance` casts here can go, and `getBombImpactPoint`'s `UnkHudVec3Words` cast too.

## Depth pass (2026-11-30): updatePlayerHudFrame (giant)

**MATCHED** `updatePlayerHudFrame` (1155 in the queue, 1094 per check_func) in about 35 minutes, no permuter. No C
existed in the build-check fork; written from the `.s` and the m2c draft. The file now ends in `OBJECT MATCH` with
only the `fake_func_800FEF04` padding left as `INCLUDE_ASM`. No `INCLUDE_RODATA` line was touched (the function's
floats were in its own `.s`).

Path: first full draft score 353 -> 79 -> 61 -> 38 -> 24 -> 4 -> MATCH. What moved it:
- **353 -> 79**: the projection loop indexed as `pts[i]` (a pointer `p += 3` made an extra giv and an extra saved
  register), the ring-colour inline taking `struct rgba *` (the target addresses `r` off the HUD base and `g/b/a`
  off `a0 = &e->rgba`), and `f32 pts[3][3]`: the frame has a 16-byte hole between the two points (sp+0x10) and
  `v` (sp+0x38); a third, unused point gives exactly that layout.
- **79 -> 38**: the snowspeeder / T16 offset branches are cross-jumped in the target. A named scale local
  (`k = 0.35f`) schedules the constant load before `aim[6]`, so the identical tail starts one insn earlier; writing
  the literal at each use (`aim[6] * 0.35f` three times, CSE'd into one register) loads `aim[6]` first, as the
  target does. The zero arm is `v[0] = v[1] = v[2] = 0.0f` (stores v[2] first).
- **38 -> 24**: `fabsfAsm` in both on-screen tests: the volatile asm keeps the `1.1f` literal load below the stores.
- **24 -> 4**: the 1..5 clamp is a nested ternary (`s = (s < 1.0f) ? 1.0f : (s > 5.0f) ? 5.0f : s;`), which gives
  the target's temporary and `mov.s` pair; an if/else-if gave a branch+jump.
- **4 -> MATCH**: the seeker marker loop's x scale reuses `s` (`ys = s * h / 240.0f; s = s * (w / 320.0f);`); a
  separate `xs` swapped f6/f8 whatever the declaration or statement order.

Not tried / not needed: inlines for the projection and the list append (written out each time; they match as is).

### Types (local to the file)
- `struct HudCam` (the view passed as `struct HudCam **`): `tail` ui_element list at 0x08, `width`/`height` at
  0x10/0x14, `fov` 0x20, `nearZ`/`farZ` 0x24/0x28, `Mat4x3 mtx` at 0x2C (sky's `struct SkyCam` is the same view).
- `struct HudVehicleSlot` / `HudVehicleSlotState` moved above the function and extended: `active` byte at slot+0,
  `Mat4x3 mtx` at state+0x28 (its translation row is the cockpit position used when `mode == 3`).
- `struct HudByte2` / `HudFloat2` for `lockMarkerPixelAnchors` (five u8 x/y pairs, marker half-sizes) and
  `lockMarkerOffsets` (five f32 x/y pairs, marker offsets).
- `static inline setCrosshairRingColor(struct rgba *, u8 on, u8 bomb, u8 seeker, u8 fade, f32 alpha)`, used for the
  outer and inner rings.
- Local prototypes: `isTowCableDetached` (u8), `transformVec3ByMat34`, `cosf`, `sinf`; `fabsfAsm` (brief form).

### For the orchestrator
- The callers (player_snow_speeder, player_xwing, player_awing, player_ywing, player_vwing and others) declare `void updatePlayerHudFrame(s32, void *,
  void *)` locally. The definition is `(u8 idx, struct HudCam **cam, f32 *aim)` (target: `andi a0,0xFF`). A
  prototype in `mission_overlay/hud_targeting.h` would need `struct HudCam` (or `void **`); callers pass the constant 0, so
  their code should not change.
- `symbol_files/mission_overlay.txt` names 0x800A9364 `mallocCraftSelectionData`; in this segment that address is the
  last float literal of this function (`1/240`). The C no longer defines that label, and nothing else references
  it (only the old `.s` used it); worth confirming with the full build. The entry looks stale and could go.

## Vec3f cleanup, 2026-12-06

HudVec3 became struct { f32 v[3]; }; d, p, pos, next, dir, delta, base.pos and targetPos now pass .v; 3 region warnings fixed. All functions still match.

## Data and bss in C (2026-12-12)

The file defines its data. Function table: all 14 `MATCH`; `check_func.py` reports string-symbol PROBLEMs (below).

- `.data` (0xF0): `lockMarkerPixelAnchors[6]`, `lockMarkerOffsets[5]`, `targetingHudTextureNames[10]`, the
  missile/torpedo/seeker/cluster/bomb speed, turn and strength tables, `seekerTargetCategories[6]`,
  `secondaryProjectileScale[3]`, `ionCannonCockpitOffset[3]`, pad `D_mission_overlay_8010B4D8[2]`.
  `HudByte2`/`HudFloat2` moved to the top of the file for this. The ten `INCLUDE_RODATA` texture-name lines are
  gone (literals in the table, in table order; the compiler emits them in reverse, as the target has them).
- Tool limit: the table's string pointers are `ext strOv...TexName` on the target side and `.rodata+off` on ours, so
  `check_func.py` prints a `.data` PROBLEM and "other objects reference it" for the ten `strOv*` names. Checked by
  hand: every pointer resolves to the same rodata offset, all 240 `.data` bytes match, `.rodata` size matches.

## Aliases

None.
