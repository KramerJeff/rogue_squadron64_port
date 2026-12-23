# Field names for the decomp to take back

The port names struct fields that the decomp still reads by raw offset. The decomp takes them back batch by batch
(decision 4 of the simplify plan; what is left of that plan is in `../PLANS.md`). Offsets below are the N64 ones.
Each batch kept every game object identical natively
(`tools/port/compare_game_objects.py`), except where a batch says otherwise.

## Batch 1 (Task A3, 2026-12-21)

### `include/mission_overlay/npc_wingman.h` (new types, moved out of `npc_wingman.c`)

`WingSpeech`, the wingman's speech timers at `WmObj + 0x68`, size 0x30:

| Offset | Field |
|---|---|
| 0x00 | `f32 hitLineTime` |
| 0x04 | `f32 hitLineDelay` |
| 0x0C | `u8 saidHurtLine` |
| 0x10 | `f32 flyingLineTime` |
| 0x14 | `u8 saidFlyingLine` |
| 0x18 | `f32 downedLineTime` |
| 0x1C | `u8 saidDownedLine` |

`WmObj`, the wingman's context (`NpcContext.ctx` of `npcWingmanUpdate`):

| Offset | Field |
|---|---|
| 0x00 | `union PlayerFrame frame` (pos 0x00, fwd 0x0C, up 0x18, vel 0x24) |
| 0x30 | `struct MeshInstance *mesh` |
| 0x34 | `u8 *rec` (the level dat item) |
| 0x38 | `void *obj` (the actor object) |
| 0x3C | `struct CraftShadow *ctx` |
| 0x40 | `f32 radius` |
| 0x44 | `f32 scale` |
| 0x48-0x50 | `u16 slot48, slot4A, slot4C, slot4E, slot50` |
| 0x52 | `s8 outCount` |
| 0x53 | `u8 weaponMode` |
| 0x54 | `f32 crashTime` |
| 0x58 | `f32 groundOffset` |
| 0x5C | `u8 mode` (0 idle, 1 flying, 2 falling, 3 skidding, 4 downed) |
| 0x5D | `u8 type` (craft type, item word 0x8C) |
| 0x5E | `u8 barrel` |
| 0x5F | `u8 barrelB` |
| 0x60 | `f32 sparkTimer` |
| 0x64 | `f32 crashGroundY` |
| 0x68 | `WingSpeech speech` |
| 0x98 | `void *wingNodeA` ("wngrot_a") |
| 0x9C | `void *wingNodeB` ("wngrot_b") |
| 0xA0 | `struct SndEmitter audio` |
| 0xE4 | `f32 wingAngle` |
| 0xE8 | `f32 wingPos` |
| 0xEC | `f32 wingRate` |
| 0xF0 | `u8 audioOn` |
| 0xF1 | `u8 audioVolume` |
| 0xF4 | `u8 skipHitSound` |

`TvObj`, the TIE variant's context (`NpcContext.ctx` of `npcTieVariantUpdate`): `frame` 0x00, `mesh` 0x30, `def`
0x34, `obj` 0x38, `ctx` 0x3C, `audio` 0x40, `pitchBend` 0x84, `audioOn` 0x86, `state` 0x87, `pad88` 0x88, `kind`
0x8A, `radius` 0x8C, `slot90`-`slot96`, `spinAxis[3]` 0x98, `spinSpeed` 0xA4, `dropTimer` 0xA8, `dropInterval`
0xAC, `dropIntensity` 0xB0, `dropCueValue` 0xB4, `dropsLeft` 0xB8, `dropActive` 0xBA, `dropFixedVelocity` 0xBB,
`crashDebris` 0xBC, `outCount` 0xBD.

In `npc_wingman.c`, the functions that took `u8 *npc` or `u8 *tie` (`initWingmanFireCallback`,
`npcWingmanStateEffectShared`, `npcWingmanPlaySpeech`, `npcWingmanUpdateCrash`, `npcWingmanUpdateWingsAndAudio`,
`npcTieVariantUpdateCrash`, `npcTieVariantTickAttachmentEffect`, `npcTieVariantHandleDestruction`) take `WmObj *` or
`TvObj *`. `struct UnkWingmanCtx` is gone: `npcWingmanState2`-`6` read `WmObj` (its `gunIndex` at 0x5E is
`WmObj.barrel`, its `vel` is `frame.v.vel`), and `struct UnkWingmanOwner.ctx` is a `WmObj *`.

### `include/mission_overlay/npc_tank_droid.h` (new type, moved out of `npc_tank_droid.c`)

`struct TankDroid`, the tank droid's context:

| Offset | Field |
|---|---|
| 0x00 | `union PlayerFrame frame` |
| 0x30 | `struct MeshInstance *mesh` |
| 0x34 | `u8 *tmpl` |
| 0x38 | `struct ActorObject *obj` |
| 0x3C | `struct meshdef0_inner *topNode` ("toptrns") |
| 0x40 | `struct meshdef0_inner *barrelNode` ("barreltr") |
| 0x44 | `u8 *topBone` |
| 0x48 | `u8 *barrelBone` |
| 0x4C | `f32 radius` |
| 0x50 | `f32 scale` |
| 0x54 | `f32 yaw` |
| 0x58 | `f32 pitch` |
| 0x5C | `f32 height` |
| 0x60-0x66 | `u16 slot60, slot62, slot64, slot66` |
| 0x68 | `struct SndEmitter turretAudioNode` |
| 0xAC | `struct SndEmitter engineAudioNode` |
| 0xF0 | `u8 turretAudio` |
| 0xF1 | `u8 engineAudio` |
| 0xF2 | `s8 outOfRange` |
| 0xF3 | `u8 state` |
| 0xF4 | `f32 turnSpeed` |
| 0xF8 | `f32 recoilTimer` |
| 0xFC | `f32 recoilOffset` |

`npcTankDroidComputeAimMotion` takes a `struct TankDroid *`. `TankDroidOwner` (a pad view of `struct NpcContext`) is
gone: `initTankDroidObject` reads `NpcContext.ctx`.

### `src/menu_overlay/menu_screens.c`

- `struct MenuSourceMesh`, `struct MenuMeshInstance` and `struct MenuMeshNode` are gone. `loadMedalModel` and the
  helmet setup read `struct meshdef0_inner.meshdef1_pointer->sourceMesh` as a `struct meshdef1 *`;
  `gMedalLayerMeshes` is `struct meshdef1 *[3]`.
- `struct LetterWheelMesh` is `struct meshdef1` and `struct LetterWheelFaceGroup` is `struct facegroup`:
  `group` is `facegroup_pointer`, `verts`/`normals` are `vertex_pointers[0]`/`[1]`, `numVerts`/`numNormals` are
  `vertex_counts[0]`/`[1]`, `entries`/`count` are `face_offset`/`face_count`.
- `struct LetterWheel`'s two scene nodes (0x00 and 0x4C) name the `struct meshdef0_inner` fields in place of the
  pads: `parent0`/`firstChild0` (0x08/0x0C), `mesh0` (0x10, now `struct meshdef1 *`), `twoFloats0` (0x14), `mat0`
  (0x1C); `parent1`, `firstChild1`, `mesh1`, `twoFloats1`, `mat1` likewise from 0x4C.
- `struct MenuModelObject` names the `struct MeshInstance` fields in place of its pads: `object_entry` 0x00,
  `lodDistances` 0x04, `flags` 0x08, `currentLod` 0x0A, `id` 0x0B, `link` 0x0C, `parent` 0x14, `firstChild` 0x18,
  `mesh` 0x1C, `twoFloats` 0x20, `mat` 0x28.

## Batch 2 (Task A4, 2026-12-21)

Fields that held a pointer as an integer (`s32` in the decomp, `intptr_t` or `uintptr_t` in the port) now have the
pointer's type. Offsets do not move.

### `include/hob.h`

| Struct | Offset | Field |
|---|---|---|
| `meshdef1` | 0x08 | `struct meshdef1 *sourceMesh` |
| `meshdef1_prelude` | 0x04 | `struct meshdef1 *meshdef1_offsets_mostly[1]` |
| `object_entry` | 0x28 | `void *namedEntryTables[3]` (`UnkHmtMaterialName`, `UnkMeshExcludeEntry`, `UnkHmtTexNode`) |
| `object_entry` | 0x58 | `struct ObjCollShape *header_end_offset` |

`meshdef1_prelude.zero_word` stays an integer: it is the list's end mark. The local `offs` of
`instantiateHobObjectByName` and `rebuildMeshInstanceNodesInline` is a `struct meshdef1 **`.

### `include/main/asset_dma_manifest.h`

`AssetRequest.loadState[11]` at 0x48 is `u8 *buf` at 0x48 and `loadState[10]` at 0x4C.

### Inline meshes (views of `meshdef0_inner`, `meshdef1` and `facegroup`)

| Struct | File | Fields |
|---|---|---|
| `UnkSfxRoot` | `src/main/debris_npcs.c` | `struct meshdef0 *parent`, `*firstChild`; `struct meshdef1 *nextMeshdef1`, `*prevMeshdef1`, `*sourceMesh`; `void *meshdef1Unk10`, `*vertexPointer1`; `struct facegroup *nextFacegroup`, `*prevFacegroup` |
| `ShadowHob` | `src/menu_overlay/hangar_scene.c` | `struct meshdef0 *nextMeshdef0`, `*prevMeshdef0`, `*parent`, `*firstChild`; `struct meshdef1 *meshdef1Next`, `*meshdef1Prev`, `*sourceMesh`; `void *meshdef1Unk10`; `Vec3f *vertexPtr1`; `struct facegroup *facegroupNext`, `*facegroupPrev` |
| `UnkParticleNode` | `src/main/explosion_effects.c` | `struct UnkParticleNode *parent`, `*firstChild` |
| `ParticleEmitter` | `src/main/npc_spawn_groups.c` | `struct meshdef0 *w88`, `*w8C`; `struct meshdef1 *wCC`, `*wD0`, `*wD4`; `void *wDC`, `*padF0[2]` |
| `TerrainRenderNode` | `src/main/terrain_grid_raster.c` | `struct meshdef0 *unk08`, `*unk0C`; `struct meshdef1 *unk50`, `*unk54`, `*unkB0`; `void *unk5C`, `*unkB8`; `struct vertex *unk70`, `*unk74`, `*unkCC`, `*unkD0` |

### `src/cinematic_overlay/cutscene_player.c`

- `CinematicListNode`: `struct CutsceneSceneNode *parent` (0x08), `*child` (0x0C).
- `CinematicDispatchCtx`: `void **renderLists[4]` (0x04), pointing at `void *gCutsceneRenderLists[4]`.
- `CutsceneHobView.firstChild` is a `struct UnkAnimHandleNode *`.

### `src/menu_overlay/menu_screens.c`

- `MenuSaveSlot`: `struct account_data *account` (0x0C).
- `MenuCameraSetup`: `void *scene` (0x00), `void *lights` (0x04), `struct ui_element_mk2 *late` (0x08), `*early` (0x0C).
- `MenuListNode`: `struct MenuListNode *parent` (0x08), `*child` (0x0C).
- `MenuDispatchCtx`: `void **renderLists[4]` (0x04), pointing at `void *gConcertHallGlowListHeads[4]`.
- `ScreenWipeState`: `struct TextureContext *oldImage` (0x04), `*newImage` (0x08); `startScreenWipe` takes the same types.
- `runConcertHallScreen`: the local `saved` that keeps `gMenuCameraSetup.scene` over the first pass is a `void *`.
- `CreditsStateHeader` and `CreditsLineBuffers` are gone: `allocCreditsState`, `allocCreditsLineBuffers` and
  `freeCreditsLineBuffers` use `struct CreditsState` (`cursor` and `textStart` are `u8 *`, `scrollY` is an `f32`), and
  the state is allocated with `sizeof` (0x64 on the N64).
- `runEraseAccountConfirm` blanks the slot through `MenuSaveSlot.name`, not through offset 0x10.
- `MenuTitleView` and `MenuViewRowCounts` are gone: `setPendingMenuTitle(struct MenuView *, char *)` and
  `resetMenuElementInputState(struct MenuView *)` use `struct MenuView`.
- `BackdropCraftState.glow` (0x18) is a `struct GlowNode`, in place of a `u8` and 0x37 bytes of padding.
- `runMissionResultsScreen`: the local `saved` is a `void *`.
- `setupMenuData`, menu 11: the song name's row points at `char gConcertHallSongTitle[0x20]`, not at a string literal
  that is then written over.

### `src/main/font_and_player_anim.c`

- `UnkInitOnceStruct` is gone: `startTypewriterScroll` and `isTypewriterIdle` take a `struct TypewriterText *`, and
  `isTypewriterIdle` tests `scrolling` and `active` by name.

The items from the Concert Hall `saved` on are fixes or go with them: `menu_screens.c` and `font_and_player_anim.c` are
the objects this batch changes natively.
