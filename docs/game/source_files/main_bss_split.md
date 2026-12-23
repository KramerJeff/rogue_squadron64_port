# main bss split map

Task 7 of the data-and-bss wave (2026-12-12). main's bss was eleven splat blobs, each holding the bss of several C
files. This report says which C file owns which byte range, why, and lists every owner's symbols in target order, so
a Task 8 worker can write the definitions straight from it. The ranges are in `tools/data_owners.txt`;
`python3 tools/data_queue.py --check` validates them.

## Layout changes made first

- `roguesquadron.yaml`: `main/80130C10` and `main/80136FD0` both had `vram: 0x80138E60`. They are now `0x80130C10`
  and `0x80136FD0`. Before the fix `80130BD0` was 0x8290 bytes and the other two were empty; now `80130BD0` is
  0x40, `80130C10` 0x63C0 and `80136FD0` 0x1E90. Hash unchanged.
- `80139990` was split in three: `main/80139990` (0xFAE0), `main/8F970` (0x80149470, 0x580) and `main/801499F0`
  (0x9A30), with two new lines in `provisional.ld` `.main_bss_bss`. Every one of the 67 labels in 0x80149470-0x801499F0
  is used only by the hand-written assembly segment `asm/main/8F970.s`, whose text sits between `musyx_synth` and
  `song_sequencer`. That piece is 8F970's own bss, it has no C owner, and it stays in assembly like the rest of that
  segment. `data_queue.py` lists `8F970.bss.o` with `owner=?`; that is expected. Hash unchanged.

## Method

Each C file's bss is one contiguous run, linked in `.text` order, and each input section is `SUBALIGN(16)`. So:

1. A blob's owners are the C files whose `.text` lies between the two C files with their own `(.bss)` line around
   the blob in `provisional.ld` (the "window"), in text order.
2. Each symbol goes to the file in the window that uses it. A symbol used only by overlays or by main files outside
   the window goes to the window file at its position, the earliest one when nothing decides.
3. Boundaries are 16-aligned and never split a label. A gap after a file's last object up to the next 16-byte line,
   which the natural alignment (size 2 on 2, 3-4 on 4, over 4 on 8) would not leave inside one file, marks a file
   end. The sizes behind that come from the C declarations, not from splat, whose size is the distance to the next
   label.

Some labels end up in a file that does not use them; that is expected. The original linker allocated these as common
symbols, which interleaves files, so no rule-consistent boundary puts every label with its user.

Windows (text order between existing C `.bss` lines):

| Blob | Between | Files in the window |
|---|---|---|
| 8010D200 | (start) and main_heap | overlay_loading, boot_threads |
| 80111260 | asset_dma_manifest and service_workers | rs_heap_blocks, pi_dma_worker, save_eeprom_pak |
| 801128E0 | service_workers and texture_loader | periodic_callback, string_utils, display_list_builder, video_scheduler, math_vec_trig |
| 80130B10 | libultra vimgr and npc_slots | scene_bss_clear, main_game_loop |
| 80130BD0, 80130C10, 80136FD0 | npc_slots and text_files | npc_spawn_groups, terrain_grid_raster, grid_layer, dat_file_loading, grid_cell_cache, grid_cell_mesh, effect_objects, resource_tracking, animation_phase_pools, asset_subchunk_loading, player_struct_init |
| 80139020 | voice_subtitles and guided_effect_npcs | mesh_objects, matrix_frame_math, sky, npc_cues_emitters |
| 80139870 | guided_effect_npcs and font_and_player_anim | random_effect_npcs |
| 80139990, 801499F0, 80153420 | font_and_player_anim and the end | lookup_tables_asset_load ... voice_decode (with 8F970 between musyx_synth and song_sequencer) |

None of the owners below has a `.bss` today (only the 13 files with their own line do), so no owner already has
bss somewhere else.

## Worked example: `--propose` and the decision for 80111260

```
$ python3 tools/data_queue.py --propose 80111260.bss
asm/data/main/80111260.bss.o size 0x1670, 28 symbols
offset 0x10 before: src/main/rs_heap_blocks.c after: src/main/pi_dma_worker.c,src/main/save_eeprom_pak.c
offset 0x30 before: src/main/pi_dma_worker.c,src/main/rs_heap_blocks.c after: src/main/pi_dma_worker.c,src/main/save_eeprom_pak.c
offset 0x50 before: src/main/pi_dma_worker.c,src/main/rs_heap_blocks.c after: src/main/pi_dma_worker.c,src/main/save_eeprom_pak.c
offset 0x1450 before: src/main/pi_dma_worker.c,src/main/rs_heap_blocks.c after: src/main/pi_dma_worker.c,src/main/save_eeprom_pak.c
offset 0x1460 before: src/main/pi_dma_worker.c,src/main/rs_heap_blocks.c after: src/main/save_eeprom_pak.c
offset 0x1480 before: src/main/pi_dma_worker.c,src/main/rs_heap_blocks.c,src/main/save_eeprom_pak.c after: src/main/save_eeprom_pak.c
...
```

Read it as: each line is a 16-aligned offset that no label spans, with the users of every label before and after it.
A good boundary is the line where a user drops out of the "after" side for good. At 0x10 rs_heap_blocks leaves
the "after" set (its four heap words end there); at 0x1460 pi_dma_worker leaves it. The window is rs_heap_blocks,
pi_dma_worker, save_eeprom_pak, which is also the order the users appear in, so the ranges are 0x0-0x10,
0x10-0x1460 and 0x1460-0x1670. The 0x1294-byte unlabelled `D_main_bss_8011141C` sits between `gPiDmaRing` and
`gPiDmaRingReadIndex`, both pi_dma_worker's, so it is inside pi_dma_worker (the rest of the 256-entry ring).

## Decisions per blob

| Blob | Owner ranges | Evidence | Alternative |
|---|---|---|---|
| 8010D200 | boot_threads 0x0-0x2CE0 | every label is used by boot_threads; overlay_loading uses none | none |
| 80111260 | rs_heap_blocks 0x0-0x10, pi_dma_worker 0x10-0x1460, save_eeprom_pak 0x1460-0x1670 | users, in window order (worked example) | none |
| 801128E0 | periodic_callback 0x0-0x200, display_list_builder 0x200-0x16390, video_scheduler 0x16390-0x16610 | `struct PeriodicCallbackState` is 0x200 (its file comment says 0x801128E0-0x80112AE0). From 0x200 display_list_builder-only and video_scheduler-only labels interleave up to `gOrderedDrawCount` (0x1638C, display_list_builder only), so 0x200-0x16390 is one file; it starts with display_list_builder-only labels and that file comes first in text. After 0x16390 every label is video_scheduler's (some shared with display_list_builder), and 0x16390 is the first 16-byte line after the last display_list_builder-only label. string_utils and math_vec_trig own nothing. | soft: video_scheduler could start at any later 16-byte line (0x163A0, 0x163B0, 0x16400 ...), down to owning nothing; no padding gap decides it |
| 80130B10 | main_game_loop 0x0-0xA0 | main_game_loop uses `gMissionState`, `gGameSettings`, `gPolledControllerPads`; scene_bss_clear uses nothing here. Most users are overlays and later main files. | scene_bss_clear (no users; same bytes) |
| 80130BD0 | npc_spawn_groups 0x0-0x40 | all five `gParticle*`/`gBurstEmitterAttractor` used by npc_spawn_groups | none |
| 80130C10 | terrain_grid_raster 0x0-0x63C0 | `gTerrainView*`, then the `gLevelTerrain*`/`gLevelLights`/`hmpFile` group, nearly all used by terrain_grid_raster; the yaml already marked it terrain_grid_raster | none |
| 80136FD0 | grid_layer 0x0-0x600, dat_file_loading 0x600-0x640, grid_cell_cache 0x640-0xAB0, effect_objects 0xAB0-0xAE0, resource_tracking 0xAE0-0xCB0, animation_phase_pools 0xCB0-0xD10, player_struct_init 0xD10-0x1E90 | users in text order. Padding gaps mark four of the ends: `gWaterLevel` (s32) ends 0x5F4, next at 0x600; `gCameraItemReferencePos` (Vec3f) ends 0x634, next at 0x640; `gGridLitColorBufsLeft` (s32) ends 0xAA8, next (0x30) at 0xAB0; `gEnvMapTextureId` (u16) ends 0xCA2, next at 0xCB0. grid_cell_mesh owns nothing (its labels sit inside grid_cell_cache's run). The 0xD10-0x1E90 run is one file (`gLevelCenter` spans 0xD18-0xD24, so 0xD20 is not a line), and player_struct_init is its most specific user in the window (`gPlayers`, `gMissionPaused`, `gPauseRequested`, `gDebugFreeCameraActive`, the debug bytes). | soft: 0xD10-0x1E90 could be animation_phase_pools (no gap at 0xD10: `gTextureAnimSlots` is 8 x 0xA = 0x50, ends exactly there) or asset_subchunk_loading; both use only `gDataManifestSlot`/`gMainLoopWorkerId` there |
| 80139020 | mesh_objects 0x0-0x540, npc_cues_emitters 0x540-0x730 | `gMeshInstancePoolUsedCount` (s32) ends 0x538, next at 0x540 (gap). 0x540-0x580 is the `gNpcCategoryHead*` table, then npc_cues_emitters-only labels; npc_cues_emitters uses the table (`gNpcCategoryHeads`, `gNpcCategoryHeadCollidables`, `D_main_bss_80139566/68`) | soft: sky (uses `gNpcCategoryHeads` only) could own 0x540-0x580; no gap at 0x580 |
| 80139870 | random_effect_npcs 0x0-0xF0 | all seven explosion texture/ramp tables used by random_effect_npcs | none |
| 80139990 | dat_npc_setup 0x0-0x70, audio_listener_snd_load 0x70-0x1E0, speech_playback 0x1E0-0xB90, craft_npc_spawning 0xB90-0xBC0, game_settings_save 0xBC0-0xCE0, debris_npcs 0xCE0-0xF20, explosion_effects 0xF20-0xFC0, controller_input 0xFC0-0xFE0, shield_ripple_npcs 0xFE0-0xFF0, world_devastator 0xFF0-0x1000, model_animation 0x1000-0x1290, musyx_synth 0x1290-0xFAE0 | users in text order. Gaps: `gAudioListenerPos` (Vec3f) ends 0x1D4, next 0x1E0; `gCraftShadowTextureIds` (u16[14]) ends 0xBB4, next (0x20) 0xBC0; `gGlowMatrixCache` ends 0xF14, next 0xF20; `gWaterSprayLoaded` (u8) ends 0xFB5, next (0x10) 0xFC0; `gModelAnimFlattenCursor` ends 0x1284, next 0x1290. `gSaveDataBody` is 0xB0 (`rs_memset(&gSaveDataBody, 0, 0xB0)`), so it ends at 0xCE0 and `D_main_bss_8013A5D4..8013A669` are its fields. | see next row |
| 80139990 0x300-0xB90 | inside speech_playback | `gSpeechMusicDucked` (u8) at 0x2FF, then 0x800 unlabelled bytes, then `gMeshInstanceIdFreeTop` (u16, 0xB00) and `gMeshInstanceIdFreeList` (u8[0x80], 0xB08), used only by mesh_objects, which owns 80139020 and cannot own this. By rule 2 they go to the earliest window file at their position, speech_playback. The list ends 0xB88 and the next file starts 0xB90 (gap). | soft: terrain_sampling (the next file, no bss users) could own 0x300-0xB90 or 0xB00-0xB90; the bytes are the same |
| 8F970 (new) | none, stays assembly | see above | none |
| 801499F0 (new) | song_sequencer 0x0-0x8FE0, snd_file_parsing 0x8FE0-0x9030, streamed_voices_3d_audio 0x9030-0x9A30 | users; `gSndGroupStackDepth` (s16) ends 0x9022, next 0x9030 | none |
| 80153420 | voice_pool 0x0-0x1270 | all used by voice_pool | none |

## Lines in tools/data_owners.txt

```
asm/data/main/8010D200.bss.o 0x0 0x2CE0 src/main/boot_threads.c
asm/data/main/80111260.bss.o 0x0 0x10 src/main/rs_heap_blocks.c
asm/data/main/80111260.bss.o 0x10 0x1460 src/main/pi_dma_worker.c
asm/data/main/80111260.bss.o 0x1460 0x1670 src/main/save_eeprom_pak.c
asm/data/main/801128E0.bss.o 0x0 0x200 src/main/periodic_callback.c
asm/data/main/801128E0.bss.o 0x200 0x16390 src/main/display_list_builder.c
asm/data/main/801128E0.bss.o 0x16390 0x16610 src/main/video_scheduler.c
asm/data/main/80130B10.bss.o 0x0 0xA0 src/main/main_game_loop.c
asm/data/main/80130BD0.bss.o 0x0 0x40 src/main/npc_spawn_groups.c
asm/data/main/80130C10.bss.o 0x0 0x63C0 src/main/terrain_grid_raster.c
asm/data/main/80136FD0.bss.o 0x0 0x600 src/main/grid_layer.c
asm/data/main/80136FD0.bss.o 0x600 0x640 src/main/dat_file_loading.c
asm/data/main/80136FD0.bss.o 0x640 0xAB0 src/main/grid_cell_cache.c
asm/data/main/80136FD0.bss.o 0xAB0 0xAE0 src/main/effect_objects.c
asm/data/main/80136FD0.bss.o 0xAE0 0xCB0 src/main/resource_tracking.c
asm/data/main/80136FD0.bss.o 0xCB0 0xD10 src/main/animation_phase_pools.c
asm/data/main/80136FD0.bss.o 0xD10 0x1E90 src/main/player_struct_init.c
asm/data/main/80139020.bss.o 0x0 0x540 src/main/mesh_objects.c
asm/data/main/80139020.bss.o 0x540 0x730 src/main/npc_cues_emitters.c
asm/data/main/80139870.bss.o 0x0 0xF0 src/main/random_effect_npcs.c
asm/data/main/80139990.bss.o 0x0 0x70 src/main/dat_npc_setup.c
asm/data/main/80139990.bss.o 0x70 0x1E0 src/main/audio_listener_snd_load.c
asm/data/main/80139990.bss.o 0x1E0 0xB90 src/main/speech_playback.c
asm/data/main/80139990.bss.o 0xB90 0xBC0 src/main/craft_npc_spawning.c
asm/data/main/80139990.bss.o 0xBC0 0xCE0 src/main/game_settings_save.c
asm/data/main/80139990.bss.o 0xCE0 0xF20 src/main/debris_npcs.c
asm/data/main/80139990.bss.o 0xF20 0xFC0 src/main/explosion_effects.c
asm/data/main/80139990.bss.o 0xFC0 0xFE0 src/main/controller_input.c
asm/data/main/80139990.bss.o 0xFE0 0xFF0 src/main/shield_ripple_npcs.c
asm/data/main/80139990.bss.o 0xFF0 0x1000 src/main/world_devastator.c
asm/data/main/80139990.bss.o 0x1000 0x1290 src/main/model_animation.c
asm/data/main/80139990.bss.o 0x1290 0xFAE0 src/main/musyx_synth.c
asm/data/main/801499F0.bss.o 0x0 0x8FE0 src/main/song_sequencer.c
asm/data/main/801499F0.bss.o 0x8FE0 0x9030 src/main/snd_file_parsing.c
asm/data/main/801499F0.bss.o 0x9030 0x9A30 src/main/streamed_voices_3d_audio.c
asm/data/main/80153420.bss.o 0x0 0x1270 src/main/voice_pool.c
```

36 ranges, 36 owner files, one range each.

## Notes for Task 8

- **The flip.** Each owner's `(.bss)` line replaces its blob's line in `.main_bss_bss`, in the order above (a split
  blob becomes its owners' lines in range order). `8F970.bss.o` keeps its line, between musyx_synth and
  song_sequencer.
- **Linker-script symbols inside ranges.** `provisional.ld` lines 7-8 assign `preNmiThreadStack = 0x8010D5A0`
  (0x800, inside boot_threads' range; splat folds it into `gFieldScissorCmdCount`'s 0x804) and
  `viRetraceThreadStack = 0x8011A928` (0x2000, inside display_list_builder's range, folded into `gDpBufBusyTime`'s
  0x2008). The owner must define them and the assignments must go, or they override the C definitions.
- **Symbols the hand-written assembly uses.** `asm/main/8F970.s` references `gAudioTaskDoneMesgQueue`
  (display_list_builder's range), and `synthInfoPbInfo`, `D_main_bss_8014080C`, `D_main_bss_8014080D`,
  `D_main_bss_8014090E`, `synthInfoNumSamples` (musyx_synth's range). They must stay globals with those names.
- **Symbols owned by a file that does not use them.** By position: `gTlutArenaLow`, `gTextureArenaNext`
  (texture_loader only, in display_list_builder), `viRetraceThreadStack`, `dpInterruptThreadStack` and the other
  video_scheduler labels inside 0x200-0x16390 (display_list_builder), `gMeshInstanceIdFreeTop`/`List` (mesh_objects
  only, in speech_playback), the dat_npc_setup range's anim-slot and turret/radar labels (overlay users only), most
  of main_game_loop's 80130B10 and player_struct_init's range (overlay and later-file users). Rows marked "not used
  by owner" in the tables below.
- **Cross-segment users** (bold in the tables) need an `extern` in a shared header and must stay global; run
  `check_all.sh` after each flip. The heaviest: 80130B10 (`gGameSettings`, `gMissionState`, `gCurrentLevel` ...),
  player_struct_init's range (`gMissionDifficulty`, `gPlayers`, `gObjectiveCounts` ...), 80130BD0's
  `gParticlePalette`/`gParticleSprites`, npc_cues_emitters' `gNpcCategoryHead*`.
- **Splat sizes are not sizes.** The "Splat size" column is the distance to the next label. It folds in padding,
  unlabelled arrays and field aliases (the 0x800 block after `gSpeechMusicDucked`, `gDpDoneMesgBuf` 0xB004,
  `seqInstanceSyncActive` 0x68CC). Take each size from the C declaration and add filler globals for unlabelled
  gaps (the decomp repository's `docs/matching/WORKER_BRIEF.md`, "Data and bss").
- **Bss order.** Inside a file, statics come first, then globals in first-declaration order. Several ranges
  (display_list_builder, boot_threads, player_struct_init) interleave symbols that shared headers declare in
  another order, so most of them will need plain globals and definitions above the `#include`s.

## Symbols per owner, in target order

### boot_threads

`asm/data/main/8010D200.bss.o` 0x0-0x2CE0 (0x8010D200-0x8010FEE0, 0x2CE0 bytes, 24 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8010D200 | 0x8 | `gBootHeapFixedRegion` | scene_bss_clear |
| 0x8 | 0x8010D208 | 0x8 | `gRebuildHeapFixedRegion` | - |
| 0x10 | 0x8010D210 | 0x1 | `gPreNmiPending` | - |
| 0x11 | 0x8010D211 | 0x7 | `gSoundInitialized` | - |
| 0x18 | 0x8010D218 | 0x1B8 | `gIdleThread` | - |
| 0x1D0 | 0x8010D3D0 | 0x1B0 | `gVideoThread` | - |
| 0x380 | 0x8010D580 | 0x18 | `gVideoThreadMesgQueue` | - |
| 0x398 | 0x8010D598 | 0x4 | `gPreNmiMesg` | - |
| 0x39C | 0x8010D59C | 0x804 | `gFieldScissorCmdCount` | display_list_builder |
| 0x3A0 | 0x8010D5A0 | 0x800 | `preNmiThreadStack` (provisional.ld assignment, no splat label) | - |
| 0xBA0 | 0x8010DDA0 | 0x1B0 | `gPreNmiThread` | - |
| 0xD50 | 0x8010DF50 | 0x80 | `gFieldScissorCmds` | display_list_builder |
| 0xDD0 | 0x8010DFD0 | 0x4 | `gVideoThreadMesg` | - |
| 0xDD4 | 0x8010DFD4 | 0x2 | `gMeshCommitCount` | display_list_builder |
| 0xDD6 | 0x8010DFD6 | 0x2 | `gColorImageCmdCount` | display_list_builder |
| 0xDD8 | 0x8010DFD8 | 0x30 | `gPreNmiMesgQueue` | - |
| 0xE08 | 0x8010E008 | 0x8 | `gBootWorkerId` | display_list_builder |
| 0xE10 | 0x8010E010 | 0x80 | `gColorImageCmds` | display_list_builder |
| 0xE90 | 0x8010E090 | 0x818 | `gMeshCommitQueue` | display_list_builder |
| 0x16A8 | 0x8010E8A8 | 0x4 | `gMaterialBuckets` | display_list_builder |
| 0x16AC | 0x8010E8AC | 0x4 | `gMaterialBucketsStamps` | - |
| 0x16B0 | 0x8010E8B0 | 0x1000 | `gDepthBucketHeads` | display_list_builder |
| 0x26B0 | 0x8010F8B0 | 0x400 | `gDepthBucketStamps` | display_list_builder |
| 0x2AB0 | 0x8010FCB0 | 0x228 | `gBootConfigPtr` | asset_dma_manifest, fatal_error_halt, main_heap |
| 0x2CD8 | 0x8010FED8 | 0x8 | `gIdleThreadStackTop` | - |

### rs_heap_blocks

`asm/data/main/80111260.bss.o` 0x0-0x10 (0x80111260-0x80111270, 0x10 bytes, 4 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80111260 | 0x4 | `gRsHeapBase` | - |
| 0x4 | 0x80111264 | 0x4 | `gRsHeapTail` | - |
| 0x8 | 0x80111268 | 0x4 | `gRsHeapTotalFree` | - |
| 0xC | 0x8011126C | 0x4 | `gRsHeapMaxAlloc` | - |

### pi_dma_worker

`asm/data/main/80111260.bss.o` 0x10-0x1460 (0x80111270-0x801126C0, 0x1450 bytes, 9 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80111270 | 0x18 | `gPiDmaWorkerIoMesg` | - |
| 0x18 | 0x80111288 | 0x8 | `gPiDmaWorkerMesgBuf` | - |
| 0x20 | 0x80111290 | 0x20 | `gPiDmaWorkerMesgQueue` | - |
| 0x40 | 0x801112B0 | 0x16C | `gPiDmaRing` | - |
| 0x1AC | 0x8011141C | 0x1294 | `D_main_bss_8011141C` | not used by owner |
| 0x1440 | 0x801126B0 | 0x4 | `gPiDmaRingReadIndex` | - |
| 0x1444 | 0x801126B4 | 0x4 | `gPiDmaRingWriteIndex` | - |
| 0x1448 | 0x801126B8 | 0x4 | `gPiDmaWorkerBusy` | - |
| 0x144C | 0x801126BC | 0x4 | `gPiDmaWorkerId` | - |

### save_eeprom_pak

`asm/data/main/80111260.bss.o` 0x1460-0x1670 (0x801126C0-0x801128D0, 0x210 bytes, 15 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x801126C0 | 0x4 | `gGamesaveAsset` | - |
| 0x4 | 0x801126C4 | 0x4 | `gGamesaveAssetSaveFileSize` | - |
| 0x8 | 0x801126C8 | 0x18 | `gGamesaveAssetSaveDataSize` | - |
| 0x20 | 0x801126E0 | 0x4 | `gSaveSiMesgQueue` | - |
| 0x24 | 0x801126E4 | 0x4 | `gSaveControllerBits` | - |
| 0x28 | 0x801126E8 | 0x4 | `gSaveControllerStatuses` | - |
| 0x2C | 0x801126EC | 0x1 | `gEepromPresent` | - |
| 0x2D | 0x801126ED | 0x3 | `D_main_bss_801126ED` | - |
| 0x30 | 0x801126F0 | 0x10 | `gSaveErrorCallback` | - |
| 0x40 | 0x80112700 | 0x20 | `gEepromHeaderReadBuf` | - |
| 0x60 | 0x80112720 | 0x4 | `gDefaultSaveDevice` | - |
| 0x64 | 0x80112724 | 0x4 | `gSaveDataBuffer` | - |
| 0x68 | 0x80112728 | 0x4 | `gSaveDataBodySize` | - |
| 0x6C | 0x8011272C | 0x4 | `D_main_bss_8011272C` | - |
| 0x70 | 0x80112730 | 0x1A0 | `gControllerPakFs` | - |

### periodic_callback

`asm/data/main/801128E0.bss.o` 0x0-0x200 (0x801128E0-0x80112AE0, 0x200 bytes, 4 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x801128E0 | 0x4 | `gPeriodicCallbackState` | - |
| 0x4 | 0x801128E4 | 0x4 | `D_main_bss_801128E4` | not used by owner |
| 0x8 | 0x801128E8 | 0x28 | `D_main_bss_801128E8` | not used by owner |
| 0x30 | 0x80112910 | 0x1D0 | `D_main_bss_80112910` | not used by owner |

### display_list_builder

`asm/data/main/801128E0.bss.o` 0x200-0x16390 (0x80112AE0-0x80128C70, 0x16190 bytes, 188 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80112AE0 | 0x4 | `gFrameGfxTaskMsg` | - |
| 0x4 | 0x80112AE4 | 0xC | `gFrameGfxTaskMsgTask` | - |
| 0x10 | 0x80112AF0 | 0x30 | `gSceneNodeInvScratch` | - |
| 0x40 | 0x80112B20 | 0x4 | `gCurSceneMesh` | - |
| 0x44 | 0x80112B24 | 0xC | `gCurSceneLight` | - |
| 0x50 | 0x80112B30 | 0x4 | `gMeshReleaseQueue` | - |
| 0x54 | 0x80112B34 | 0x10 | `gMeshReleaseQueueVtxCol` | - |
| 0x64 | 0x80112B44 | 0x4 | `gMeshReleaseQueueFaces` | - |
| 0x68 | 0x80112B48 | 0x6E8 | `gMeshReleaseQueuePatches` | - |
| 0x750 | 0x80113230 | 0x10 | `gMeshReleaseQueueCount` | - |
| 0x760 | 0x80113240 | 0x2 | `gVtxCacheSlots` | - |
| 0x762 | 0x80113242 | 0x7E | `gVtxCacheSlotStamps` | - |
| 0x7E0 | 0x801132C0 | 0xDAC | `gVtxCacheSlotOfVertex` | - |
| 0x158C | 0x8011406C | 0x254 | `D_main_bss_8011406C` | not used by owner |
| 0x17E0 | 0x801142C0 | 0x2 | `gVtxCacheStamp` | - |
| 0x17E2 | 0x801142C2 | 0x2 | `gVtxCacheClearIndex` | - |
| 0x17E4 | 0x801142C4 | 0xC | `gClearRectList` | - |
| 0x17F0 | 0x801142D0 | 0x30 | `gCameraInvMtx` | - |
| 0x1820 | 0x80114300 | 0x7C | `gLightCacheValidMask` | - |
| 0x189C | 0x8011437C | 0x4 | `D_main_bss_8011437C` | not used by owner |
| 0x18A0 | 0x80114380 | 0x4 | `gMaterialBucketClearIndex` | - |
| 0x18A4 | 0x80114384 | 0x4 | `gGfxTaskDoneMesgBuf` | not used by owner; video_scheduler |
| 0x18A8 | 0x80114388 | 0x18 | `gViRetraceMesgQueue` | not used by owner; video_scheduler |
| 0x18C0 | 0x801143A0 | 0x4 | `gDepthDrawEntryCount` | - |
| 0x18C4 | 0x801143A4 | 0x4 | `gDepthBucketClearIndex` | - |
| 0x18C8 | 0x801143A8 | 0x4 | `gAlphaCompareOn` | render_mode_profiler, texture_loader |
| 0x18CC | 0x801143AC | 0x4 | `gMaterialNames` | texture_loader |
| 0x18D0 | 0x801143B0 | 0x2000 | `gVideoThreadStack` | boot_threads |
| 0x38D0 | 0x801163B0 | 0x4 | `gDLChunkFreeList` | - |
| 0x38D4 | 0x801163B4 | 0x4 | `gMaterialParamsTable` | texture_loader |
| 0x38D8 | 0x801163B8 | 0x4 | `gFaceRefBlock` | - |
| 0x38DC | 0x801163BC | 0x4 | `gFaceRefCount` | - |
| 0x38E0 | 0x801163C0 | 0x8 | `gProjZOffset` | - |
| 0x38E8 | 0x801163C8 | 0xC | `gFrameDLChunkHeads` | texture_loader |
| 0x38F4 | 0x801163D4 | 0x4 | `gDLChunkEnd` | debug_text, render_mode_profiler, texture_loader |
| 0x38F8 | 0x801163D8 | 0x4 | `gVideoBufferAddresses` | not used by owner; boot_threads, main_heap |
| 0x38FC | 0x801163DC | 0x4 | `D_main_bss_801163DC` | not used by owner |
| 0x3900 | 0x801163E0 | 0x4 | `D_main_bss_801163E0` | not used by owner |
| 0x3904 | 0x801163E4 | 0x4 | `D_main_bss_801163E4` | not used by owner |
| 0x3908 | 0x801163E8 | 0x4 | `D_main_bss_801163E8` | not used by owner |
| 0x390C | 0x801163EC | 0x4 | `D_main_bss_801163EC` | not used by owner |
| 0x3910 | 0x801163F0 | 0x4 | `D_main_bss_801163F0` | not used by owner |
| 0x3914 | 0x801163F4 | 0x4 | `D_main_bss_801163F4` | not used by owner |
| 0x3918 | 0x801163F8 | 0x4 | `D_main_bss_801163F8` | not used by owner |
| 0x391C | 0x801163FC | 0x4 | `gCurDLChunkHead` | texture_loader |
| 0x3920 | 0x80116400 | 0x4 | `gOrderedDrawDl` | - |
| 0x3924 | 0x80116404 | 0x4 | `gOrderedDrawMtx` | - |
| 0x3928 | 0x80116408 | 0x838 | `gOrderedDrawNode` | - |
| 0x4160 | 0x80116C40 | 0xFC0 | `D_main_bss_80116C40` | not used by owner |
| 0x5120 | 0x80117C00 | 0x8 | `gRenderPassCount` | - |
| 0x5128 | 0x80117C08 | 0x4 | `gDepthDrawEntries` | - |
| 0x512C | 0x80117C0C | 0x4 | `gDepthDrawEntryDl` | - |
| 0x5130 | 0x80117C10 | 0x4 | `gDepthDrawEntryMtx` | - |
| 0x5134 | 0x80117C14 | 0x4 | `gDepthDrawEntryNode` | - |
| 0x5138 | 0x80117C18 | 0x27F0 | `gDepthDrawEntryDepthOnly` | - |
| 0x7928 | 0x8011A408 | 0x18 | `gDpEventMesgQueue` | not used by owner; video_scheduler |
| 0x7940 | 0x8011A420 | 0x18 | `gSpSchedMesgQueue` | video_scheduler |
| 0x7958 | 0x8011A438 | 0x4 | `gColLoadCmd` | - |
| 0x795C | 0x8011A43C | 0x4 | `gColLoadBuf` | - |
| 0x7960 | 0x8011A440 | 0x4 | `gColLoadCount` | - |
| 0x7964 | 0x8011A444 | 0x4 | `gMaterialSlots` | debug_text, texture_loader |
| 0x7968 | 0x8011A448 | 0x4 | `gVtxLoadCmd` | - |
| 0x796C | 0x8011A44C | 0x4 | `gVtxLoad` | - |
| 0x7970 | 0x8011A450 | 0x4 | `D_main_bss_8011A450` | not used by owner |
| 0x7974 | 0x8011A454 | 0x4 | `gBucketStamp` | - |
| 0x7978 | 0x8011A458 | 0x8 | `gFrameColChunks` | - |
| 0x7980 | 0x8011A460 | 0x8 | `gTextDLCount` | - |
| 0x7988 | 0x8011A468 | 0x8 | `gFrameFaceRefChunks` | - |
| 0x7990 | 0x8011A470 | 0x2 | `gPassOrderedDrawStart` | - |
| 0x7992 | 0x8011A472 | 0x2 | `gPassOrderedDrawEnd` | - |
| 0x7994 | 0x8011A474 | 0x2 | `gPassLateTextStart` | - |
| 0x7996 | 0x8011A476 | 0x2 | `gPassLateTextEnd` | - |
| 0x7998 | 0x8011A478 | 0x2 | `gPassEarlyTextStart` | - |
| 0x799A | 0x8011A47A | 0x26 | `gPassEarlyTextEnd` | - |
| 0x79C0 | 0x8011A4A0 | 0x8 | `gFramePatchChunks` | - |
| 0x79C8 | 0x8011A4A8 | 0x4 | `gTextDlRefCount` | - |
| 0x79CC | 0x8011A4AC | 0x4 | `gCurColChunkList` | - |
| 0x79D0 | 0x8011A4B0 | 0x8 | `gFrameVtxChunks` | - |
| 0x79D8 | 0x8011A4B8 | 0x4 | `gCurFaceRefChunkList` | - |
| 0x79DC | 0x8011A4BC | 0x4 | `gCurPatchChunkList` | - |
| 0x79E0 | 0x8011A4C0 | 0x4 | `gFrameDLStart` | video_scheduler |
| 0x79E4 | 0x8011A4C4 | 0x4 | `gCurVtxChunkList` | - |
| 0x79E8 | 0x8011A4C8 | 0x4 | `gFarPlane` | - |
| 0x79EC | 0x8011A4CC | 0x4 | `gViRetraceMesgBuf` | not used by owner; video_scheduler |
| 0x79F0 | 0x8011A4D0 | 0x100 | `gTextDLs` | - |
| 0x7AF0 | 0x8011A5D0 | 0x4 | `gTextDlRefs` | - |
| 0x7AF4 | 0x8011A5D4 | 0x1FC | `gTextDlRefDls` | - |
| 0x7CF0 | 0x8011A7D0 | 0x4 | `gTlutArenaLow` | not used by owner; texture_loader |
| 0x7CF4 | 0x8011A7D4 | 0x4 | `gProjZScale` | - |
| 0x7CF8 | 0x8011A7D8 | 0x4 | `gTextureArenaNext` | not used by owner; texture_loader |
| 0x7CFC | 0x8011A7DC | 0x4 | `gCurDLChunkTail` | texture_loader |
| 0x7D00 | 0x8011A7E0 | 0x8 | `gFrameDLChunkTails` | texture_loader |
| 0x7D08 | 0x8011A7E8 | 0x18 | `gDpDoneMesgQueue` | video_scheduler |
| 0x7D20 | 0x8011A800 | 0x18 | `gAudioTaskDoneMesgQueue` | not used by owner; video_scheduler |
| 0x7D38 | 0x8011A818 | 0x18 | `gGfxTaskDoneMesgQueue` | video_scheduler |
| 0x7D50 | 0x8011A830 | 0x8 | `gDpEventMesgBuf` | not used by owner; video_scheduler |
| 0x7D58 | 0x8011A838 | 0x4 | `gScreenWidth` | math_vec_trig, video_scheduler |
| 0x7D5C | 0x8011A83C | 0x4 | `gScreenHeight` | video_scheduler |
| 0x7D60 | 0x8011A840 | 0x4 | `gViewAspectScale` | math_vec_trig |
| 0x7D64 | 0x8011A844 | 0x4 | `gDisplayFullHeight` | math_vec_trig |
| 0x7D68 | 0x8011A848 | 0x4 | `gFramebufferBpp` | video_scheduler |
| 0x7D6C | 0x8011A84C | 0x4 | `gDepthBuffer` | - |
| 0x7D70 | 0x8011A850 | 0x4 | `gTextureArenaStart` | texture_loader |
| 0x7D74 | 0x8011A854 | 0x4 | `gTextureArenaEnd` | texture_loader |
| 0x7D78 | 0x8011A858 | 0x4 | `gRenderPresetModeBits` | - |
| 0x7D7C | 0x8011A85C | 0x4 | `gSecondaryPresetModeBits` | - |
| 0x7D80 | 0x8011A860 | 0x1 | `gVideoFlags` | video_scheduler |
| 0x7D81 | 0x8011A861 | 0x1 | `gAntialiasMode` | render_mode_profiler |
| 0x7D82 | 0x8011A862 | 0x1 | `gViAntialiasFlag` | - |
| 0x7D83 | 0x8011A863 | 0x1 | `gViInterlaceFlag` | - |
| 0x7D84 | 0x8011A864 | 0x1 | `gFieldRenderFlag` | - |
| 0x7D85 | 0x8011A865 | 0x1 | `gViFieldModesFlag` | - |
| 0x7D86 | 0x8011A866 | 0x1 | `gViDitherFilterFlag` | - |
| 0x7D87 | 0x8011A867 | 0x1 | `gViDivotFlag` | - |
| 0x7D88 | 0x8011A868 | 0x4 | `gViGammaFlag` | - |
| 0x7D8C | 0x8011A86C | 0x1 | `gClearColorR` | - |
| 0x7D8D | 0x8011A86D | 0x1 | `gClearColorG` | - |
| 0x7D8E | 0x8011A86E | 0x2 | `gClearColorB` | - |
| 0x7D90 | 0x8011A870 | 0x1 | `gFrameRenderState` | main_heap, render_mode_profiler, texture_loader, video_scheduler |
| 0x7D91 | 0x8011A871 | 0x1 | `D_main_bss_8011A871` | not used by owner |
| 0x7D92 | 0x8011A872 | 0x1 | `D_main_bss_8011A872` | not used by owner |
| 0x7D93 | 0x8011A873 | 0x1 | `D_main_bss_8011A873` | not used by owner |
| 0x7D94 | 0x8011A874 | 0x1 | `D_main_bss_8011A874` | not used by owner |
| 0x7D95 | 0x8011A875 | 0x3 | `D_main_bss_8011A875` | not used by owner |
| 0x7D98 | 0x8011A878 | 0x4 | `D_main_bss_8011A878` | not used by owner |
| 0x7D9C | 0x8011A87C | 0x4 | `D_main_bss_8011A87C` | not used by owner |
| 0x7DA0 | 0x8011A880 | 0x2 | `D_main_bss_8011A880` | not used by owner |
| 0x7DA2 | 0x8011A882 | 0x2 | `D_main_bss_8011A882` | not used by owner |
| 0x7DA4 | 0x8011A884 | 0x2 | `D_main_bss_8011A884` | not used by owner |
| 0x7DA6 | 0x8011A886 | 0x2 | `D_main_bss_8011A886` | not used by owner |
| 0x7DA8 | 0x8011A888 | 0x1 | `D_main_bss_8011A888` | not used by owner |
| 0x7DA9 | 0x8011A889 | 0x1 | `D_main_bss_8011A889` | not used by owner |
| 0x7DAA | 0x8011A88A | 0x2 | `D_main_bss_8011A88A` | not used by owner |
| 0x7DAC | 0x8011A88C | 0x1 | `D_main_bss_8011A88C` | not used by owner |
| 0x7DAD | 0x8011A88D | 0x1 | `D_main_bss_8011A88D` | not used by owner |
| 0x7DAE | 0x8011A88E | 0x2 | `D_main_bss_8011A88E` | not used by owner |
| 0x7DB0 | 0x8011A890 | 0x4 | `gFrameRenderStateFrameCounter` | not used by owner |
| 0x7DB4 | 0x8011A894 | 0x4 | `D_main_bss_8011A894` | not used by owner |
| 0x7DB8 | 0x8011A898 | 0x1 | `D_main_bss_8011A898` | not used by owner |
| 0x7DB9 | 0x8011A899 | 0x1 | `D_main_bss_8011A899` | not used by owner |
| 0x7DBA | 0x8011A89A | 0x1 | `D_main_bss_8011A89A` | not used by owner |
| 0x7DBB | 0x8011A89B | 0x1 | `D_main_bss_8011A89B` | not used by owner |
| 0x7DBC | 0x8011A89C | 0x1 | `D_main_bss_8011A89C` | not used by owner |
| 0x7DBD | 0x8011A89D | 0x1 | `D_main_bss_8011A89D` | not used by owner |
| 0x7DBE | 0x8011A89E | 0x1 | `D_main_bss_8011A89E` | not used by owner |
| 0x7DBF | 0x8011A89F | 0x1 | `D_main_bss_8011A89F` | not used by owner |
| 0x7DC0 | 0x8011A8A0 | 0x4 | `D_main_bss_8011A8A0` | not used by owner |
| 0x7DC4 | 0x8011A8A4 | 0xC | `D_main_bss_8011A8A4` | not used by owner |
| 0x7DD0 | 0x8011A8B0 | 0x4 | `D_main_bss_8011A8B0` | not used by owner |
| 0x7DD4 | 0x8011A8B4 | 0x4 | `D_main_bss_8011A8B4` | not used by owner |
| 0x7DD8 | 0x8011A8B8 | 0x4 | `D_main_bss_8011A8B8` | not used by owner |
| 0x7DDC | 0x8011A8BC | 0x4 | `gBucketClearsPerFrame` | - |
| 0x7DE0 | 0x8011A8C0 | 0x4 | `gFrameMtxBuffers` | - |
| 0x7DE4 | 0x8011A8C4 | 0x4 | `gFrameMtxBuffer1` | - |
| 0x7DE8 | 0x8011A8C8 | 0x1 | `gPostSwapFlags` | video_scheduler |
| 0x7DE9 | 0x8011A8C9 | 0x3 | `D_main_bss_8011A8C9` | not used by owner |
| 0x7DEC | 0x8011A8CC | 0x4 | `gNearPlane` | - |
| 0x7DF0 | 0x8011A8D0 | 0x20 | `gSpSchedMesgBuf` | not used by owner; video_scheduler |
| 0x7E10 | 0x8011A8F0 | 0x4 | `gTimeSnapshotPrevTime` | - |
| 0x7E14 | 0x8011A8F4 | 0x4 | `gTimeSnapshotCount` | - |
| 0x7E18 | 0x8011A8F8 | 0x8 | `gTimeSnapshotSums` | - |
| 0x7E20 | 0x8011A900 | 0x4 | `gPrevFrameRetraceTime` | - |
| 0x7E24 | 0x8011A904 | 0x4 | `gFrameRetraceDelta` | - |
| 0x7E28 | 0x8011A908 | 0x2 | `gCurMaterialRenderMode` | render_mode_profiler, texture_loader |
| 0x7E2A | 0x8011A90A | 0x2 | `gViewportX0` | - |
| 0x7E2C | 0x8011A90C | 0x2 | `gViewportY0` | - |
| 0x7E2E | 0x8011A90E | 0x2 | `gViewportX1` | - |
| 0x7E30 | 0x8011A910 | 0x4 | `gViewportY1` | - |
| 0x7E34 | 0x8011A914 | 0x4 | `gCpuFrameTime` | - |
| 0x7E38 | 0x8011A918 | 0x8 | `D_main_bss_8011A918` | - |
| 0x7E40 | 0x8011A920 | 0x2008 | `gDpBufBusyTime` | - |
| 0x7E48 | 0x8011A928 | 0x2000 | `viRetraceThreadStack` (provisional.ld assignment, no splat label) | - |
| 0x9E48 | 0x8011C928 | 0x400 | `dpInterruptThreadStack` | not used by owner; video_scheduler |
| 0xA248 | 0x8011CD28 | 0x1B0 | `gViRetraceThread` | not used by owner; video_scheduler |
| 0xA3F8 | 0x8011CED8 | 0x1B0 | `gDpInterruptThread` | not used by owner; video_scheduler |
| 0xA5A8 | 0x8011D088 | 0x8 | `gPrimDepth` | - |
| 0xA5B0 | 0x8011D090 | 0x4 | `gDLPatchBlock` | - |
| 0xA5B4 | 0x8011D094 | 0x404 | `gDLPatchCount` | - |
| 0xA9B8 | 0x8011D498 | 0x100 | `gRenderPassBuckets` | video_scheduler |
| 0xAAB8 | 0x8011D598 | 0x500 | `gRenderPassTextBuckets` | - |
| 0xAFB8 | 0x8011DA98 | 0x1B4 | `gSpTaskSchedThread` | not used by owner; video_scheduler |
| 0xB16C | 0x8011DC4C | 0x4 | `gDpTmemBusyTime` | - |
| 0xB170 | 0x8011DC50 | 0x4 | `gFrameDLChunkLink` | - |
| 0xB174 | 0x8011DC54 | 0x4 | `gDpPipeBusyTime` | - |
| 0xB178 | 0x8011DC58 | 0x4 | `gDisplayListHead` | - |
| 0xB17C | 0x8011DC5C | 0x8 | `gMtxBufferHead` | - |
| 0xB184 | 0x8011DC64 | 0xB004 | `gDpDoneMesgBuf` | not used by owner; video_scheduler |
| 0x16188 | 0x80128C68 | 0x4 | `gAudioTaskDoneMesgBuf` | not used by owner; video_scheduler |
| 0x1618C | 0x80128C6C | 0x4 | `gOrderedDrawCount` | - |

### video_scheduler

`asm/data/main/801128E0.bss.o` 0x16390-0x16610 (0x80128C70-0x80128EF0, 0x280 bytes, 44 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80128C70 | 0x8 | `gSpTaskDoneMsg` | - |
| 0x8 | 0x80128C78 | 0x8 | `gGfxTaskRspStartTime` | - |
| 0x10 | 0x80128C80 | 0x4 | `gAudioTaskMsg` | - |
| 0x14 | 0x80128C84 | 0xC | `gAudioTaskMsgTask` | - |
| 0x20 | 0x80128C90 | 0x30 | `gCurrentViMode` | - |
| 0x50 | 0x80128CC0 | 0x2 | `D_main_bss_80128CC0` | not used by owner |
| 0x52 | 0x80128CC2 | 0x12 | `D_main_bss_80128CC2` | not used by owner |
| 0x64 | 0x80128CD4 | 0x2 | `D_main_bss_80128CD4` | not used by owner |
| 0x66 | 0x80128CD6 | 0xA | `D_main_bss_80128CD6` | not used by owner |
| 0x70 | 0x80128CE0 | 0x4 | `gRdpResetTaskMsg` | - |
| 0x74 | 0x80128CE4 | 0xC | `gRdpResetTaskMsgTask` | - |
| 0x80 | 0x80128CF0 | 0x18 | `gRetraceWaitMesgQueue` | - |
| 0x98 | 0x80128D08 | 0x8 | `gRetraceWaitMesgBuf` | - |
| 0xA0 | 0x80128D10 | 0x18 | `gFbArbiterLockMesgQueue` | - |
| 0xB8 | 0x80128D28 | 0x4 | `gFbArbiterLockMesgBuf` | - |
| 0xBC | 0x80128D2C | 0x4 | `gViCurrentField` | - |
| 0xC0 | 0x80128D30 | 0x4 | `gGfxTaskDpStartTime` | - |
| 0xC4 | 0x80128D34 | 0x4 | `gGfxTaskDpTime` | - |
| 0xC8 | 0x80128D38 | 0x4 | `gCurGfxTask` | - |
| 0xCC | 0x80128D3C | 0x4 | `gQueuedGfxTask` | - |
| 0xD0 | 0x80128D40 | 0x4 | `gPendingAudioTask` | - |
| 0xD4 | 0x80128D44 | 0xC | `gGfxTaskRunning` | - |
| 0xE0 | 0x80128D50 | 0xF0 | `gViModes` | - |
| 0x1D0 | 0x80128E40 | 0x50 | `D_main_bss_80128E40` | not used by owner |
| 0x220 | 0x80128E90 | 0x4 | `gPendingViSetFlags` | - |
| 0x224 | 0x80128E94 | 0x4 | `gPendingViClearFlags` | - |
| 0x228 | 0x80128E98 | 0x4 | `gFbArbiter` | display_list_builder |
| 0x22C | 0x80128E9C | 0x4 | `D_main_bss_80128E9C` | not used by owner |
| 0x230 | 0x80128EA0 | 0x4 | `D_main_bss_80128EA0` | not used by owner |
| 0x234 | 0x80128EA4 | 0x6 | `D_main_bss_80128EA4` | not used by owner |
| 0x23A | 0x80128EAA | 0x1 | `D_main_bss_80128EAA` | not used by owner |
| 0x23B | 0x80128EAB | 0x1 | `D_main_bss_80128EAB` | not used by owner |
| 0x23C | 0x80128EAC | 0x1 | `D_main_bss_80128EAC` | not used by owner |
| 0x23D | 0x80128EAD | 0x1 | `D_main_bss_80128EAD` | not used by owner |
| 0x23E | 0x80128EAE | 0x1 | `D_main_bss_80128EAE` | not used by owner |
| 0x23F | 0x80128EAF | 0x5 | `D_main_bss_80128EAF` | not used by owner |
| 0x244 | 0x80128EB4 | 0x4 | `D_main_bss_80128EB4` | not used by owner |
| 0x248 | 0x80128EB8 | 0x4 | `D_main_bss_80128EB8` | not used by owner |
| 0x24C | 0x80128EBC | 0x4 | `D_main_bss_80128EBC` | not used by owner |
| 0x250 | 0x80128EC0 | 0xC | `D_main_bss_80128EC0` | not used by owner |
| 0x25C | 0x80128ECC | 0xC | `D_main_bss_80128ECC` | not used by owner |
| 0x268 | 0x80128ED8 | 0x4 | `gLastRetraceTime` | display_list_builder |
| 0x26C | 0x80128EDC | 0x4 | `gDpDoneTime` | display_list_builder |
| 0x270 | 0x80128EE0 | 0x10 | `gRspGfxTime` | display_list_builder |

### main_game_loop

`asm/data/main/80130B10.bss.o` 0x0-0xA0 (0x80130B10-0x80130BB0, 0xA0 bytes, 38 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80130B10 | 0x2 | `gMissionState` | game_settings_save; **menu_overlay x3**; **mission_overlay x5** |
| 0x2 | 0x80130B12 | 0x2 | `D_main_bss_80130B12` | not used by owner |
| 0x4 | 0x80130B14 | 0x1 | `gMissionStateResult` | not used by owner; **mission_overlay x2** |
| 0x5 | 0x80130B15 | 0x1 | `gMissionStateCompletedObjectiveFlags` | not used by owner; **mission_overlay x1** |
| 0x6 | 0x80130B16 | 0x1 | `gMissionStateHiddenObjectiveFlags` | not used by owner; **mission_overlay x1** |
| 0x7 | 0x80130B17 | 0x1 | `D_main_bss_80130B17` | not used by owner |
| 0x8 | 0x80130B18 | 0x4 | `gMissionStateActiveUnlockFlags` | not used by owner; **mission_overlay x1** |
| 0xC | 0x80130B1C | 0x13 | `gMissionStateMedalPerLevel` | not used by owner; **menu_overlay x1** |
| 0x1F | 0x80130B2F | 0x5 | `gMissionStateMaxUnlockedLevel` | not used by owner; **menu_overlay x1** |
| 0x24 | 0x80130B34 | 0x1 | `D_main_bss_80130B34` | not used by owner |
| 0x25 | 0x80130B35 | 0x3 | `D_main_bss_80130B35` | not used by owner |
| 0x28 | 0x80130B38 | 0x1 | `gEndingCutsceneActive` | not used by owner; game_settings_save, sky; **cinematic_overlay x1** |
| 0x29 | 0x80130B39 | 0x1 | `gCinematicActive` | not used by owner; 12 main files; **cinematic_overlay x1**; **mission_overlay x10** |
| 0x2A | 0x80130B3A | 0x6 | `gMenuOverlayActive` | not used by owner; dat_file_loading, game_settings_save, resource_tracking; **menu_overlay x1** |
| 0x30 | 0x80130B40 | 0x1 | `gGameSettings` | 15 main files; **cinematic_overlay x1**; **menu_overlay x3**; **mission_overlay x18** |
| 0x31 | 0x80130B41 | 0x3 | `gGameSettingsVehicleId` | not used by owner; **menu_overlay x1**; **mission_overlay x1** |
| 0x34 | 0x80130B44 | 0x2 | `gGameSettingsSaveSlot` | not used by owner; **menu_overlay x1** |
| 0x36 | 0x80130B46 | 0x1 | `gGameSettingsLanguage` | not used by owner; **menu_overlay x1** |
| 0x37 | 0x80130B47 | 0x5 | `D_main_bss_80130B47` | not used by owner |
| 0x3C | 0x80130B4C | 0x4 | `gGameSettingsFlags0` | not used by owner; **menu_overlay x1**; **mission_overlay x3** |
| 0x40 | 0x80130B50 | 0x6 | `gGameSettingsFlags1` | not used by owner; craft_npc_spawning, debris_npcs, speech_playback, terrain_grid_raster; **cinematic_overlay x1**; **mission_overlay x5** |
| 0x46 | 0x80130B56 | 0x2 | `gGameSettingsNoControllerAtBoot` | not used by owner; **mission_overlay x1** |
| 0x48 | 0x80130B58 | 0x8 | `gGameSettingsCheatCodeFlags` | not used by owner; **cinematic_overlay x1**; **menu_overlay x2**; **mission_overlay x8** |
| 0x50 | 0x80130B60 | 0x1 | `gGameSettingsMusicVolume` | not used by owner; **menu_overlay x1**; **mission_overlay x1** |
| 0x51 | 0x80130B61 | 0x1 | `gGameSettingsSoundFxVolume` | not used by owner; **mission_overlay x1** |
| 0x52 | 0x80130B62 | 0x1 | `gGameSettingsSpeechVolume` | not used by owner; **cinematic_overlay x1**; **menu_overlay x3**; **mission_overlay x2** |
| 0x53 | 0x80130B63 | 0x1 | `D_main_bss_80130B63` | not used by owner |
| 0x54 | 0x80130B64 | 0x4 | `D_main_bss_80130B64` | not used by owner |
| 0x58 | 0x80130B68 | 0x4 | `gGameSettingsNabooStarfighterCheatHash` | not used by owner; mesh_objects; **menu_overlay x1** |
| 0x5C | 0x80130B6C | 0x4 | `D_main_bss_80130B6C` | not used by owner |
| 0x60 | 0x80130B70 | 0x8 | `gCurrentLevel` | not used by owner; 10 main files; **cinematic_overlay x1**; **mission_overlay x13** |
| 0x68 | 0x80130B78 | 0xE | `missionStats` | not used by owner; game_settings_save, guided_effect_npcs, npc_cues_emitters; **menu_overlay x1**; **mission_overlay x4** |
| 0x76 | 0x80130B86 | 0x2 | `D_main_bss_80130B86` | not used by owner |
| 0x78 | 0x80130B88 | 0xA | `gPolledControllerPads` | controller_input, effect_objects; **mission_overlay x15** |
| 0x82 | 0x80130B92 | 0xE | `gPolledPad2Errno` | not used by owner; **mission_overlay x1** |
| 0x90 | 0x80130BA0 | 0x2 | `gCutsceneIsExtro` | not used by owner; dat_file_loading, explosion_effects, game_settings_save; **cinematic_overlay x1** |
| 0x92 | 0x80130BA2 | 0x2 | `gTerrainRenderNpcSlot` | not used by owner; **cinematic_overlay x1**; **mission_overlay x1** |
| 0x94 | 0x80130BA4 | 0xC | `gMissionElapsedTime` | not used by owner; explosion_effects, world_devastator; **cinematic_overlay x1**; **mission_overlay x6** |

### npc_spawn_groups

`asm/data/main/80130BD0.bss.o` 0x0-0x40 (0x80130BD0-0x80130C10, 0x40 bytes, 5 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80130BD0 | 0x4 | `gParticlePool` | - |
| 0x4 | 0x80130BD4 | 0xC | `gParticleFreeHead` | - |
| 0x10 | 0x80130BE0 | 0x24 | `gBurstEmitterAttractor` | - |
| 0x34 | 0x80130C04 | 0x4 | `gParticlePalette` | debris_npcs, explosion_effects, guided_effect_npcs, world_devastator; **cinematic_overlay x1**; **mission_overlay x2** |
| 0x38 | 0x80130C08 | 0x8 | `gParticleSprites` | debris_npcs, explosion_effects, world_devastator; **cinematic_overlay x1**; **mission_overlay x4** |

### terrain_grid_raster

`asm/data/main/80130C10.bss.o` 0x0-0x63C0 (0x80130C10-0x80136FD0, 0x63C0 bytes, 36 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80130C10 | 0x3C | `gTerrainViewFrustum` | - |
| 0x3C | 0x80130C4C | 0x4 | `gMaxVisibleTerrainCells` | - |
| 0x40 | 0x80130C50 | 0x4 | `gTerrainViewDistanceScale` | - |
| 0x44 | 0x80130C54 | 0x4 | `gTerrainViewDistUpper` | - |
| 0x48 | 0x80130C58 | 0x4 | `gTerrainViewDistLower` | - |
| 0x4C | 0x80130C5C | 0x4 | `gTerrainViewDistUpperY` | - |
| 0x50 | 0x80130C60 | 0x10 | `gTerrainViewDistLowerY` | - |
| 0x60 | 0x80130C70 | 0xA0 | `gTerrainSpanMinX` | - |
| 0x100 | 0x80130D10 | 0xA0 | `gTerrainSpanMaxX` | - |
| 0x1A0 | 0x80130DB0 | 0x1000 | `gTerrainViewMaxHeights` | - |
| 0x11A0 | 0x80131DB0 | 0x1000 | `gTerrainViewMinHeights` | - |
| 0x21A0 | 0x80132DB0 | 0x4 | `gTerrainViewMinCellX` | - |
| 0x21A4 | 0x80132DB4 | 0x4 | `gTerrainViewCellCountX` | - |
| 0x21A8 | 0x80132DB8 | 0x4 | `gTerrainViewMinCellZ` | - |
| 0x21AC | 0x80132DBC | 0x4 | `gTerrainViewCellCountZ` | - |
| 0x21B0 | 0x80132DC0 | 0x4000 | `gTerrainViewCellNodes` | - |
| 0x61B0 | 0x80136DC0 | 0x4 | `gLevelTerrain` | dat_file_loading, grid_cell_cache, grid_cell_mesh, grid_layer, sky, terrain_sampling; **mission_overlay x3** |
| 0x61B4 | 0x80136DC4 | 0x8 | `gLevelTerrainTiles` | **mission_overlay x1** |
| 0x61BC | 0x80136DCC | 0x4 | `gLevelTerrainTexMap` | not used by owner; grid_cell_cache |
| 0x61C0 | 0x80136DD0 | 0x8 | `gLevelTerrainHeightScale` | grid_cell_mesh |
| 0x61C8 | 0x80136DD8 | 0x20 | `gLevelTerrainBaseHeight` | not used by owner; terrain_sampling |
| 0x61E8 | 0x80136DF8 | 0x2 | `gLevelTerrainWidth` | not used by owner; terrain_sampling; **mission_overlay x1** |
| 0x61EA | 0x80136DFA | 0xE | `gLevelTerrainHeight` | not used by owner; grid_cell_cache, terrain_sampling |
| 0x61F8 | 0x80136E08 | 0x10 | `gLevelTerrainLight0` | not used by owner; craft_npc_spawning, sky |
| 0x6208 | 0x80136E18 | 0x4 | `gLevelClearColor` | sky; **cinematic_overlay x1**; **mission_overlay x1** |
| 0x620C | 0x80136E1C | 0x4 | `gTerrainGridNodePool` | - |
| 0x6210 | 0x80136E20 | 0x160 | `gLevelLights` | - |
| 0x6370 | 0x80136F80 | 0x28 | `gLevelDirPath` | - |
| 0x6398 | 0x80136FA8 | 0x4 | `gWaterWaveAmplitudeWorld` | not used by owner; explosion_effects, grid_layer |
| 0x639C | 0x80136FAC | 0x4 | `D_main_bss_80136FAC` | **cinematic_overlay x1** |
| 0x63A0 | 0x80136FB0 | 0xC | `gWorldLightColor` | dat_file_loading |
| 0x63AC | 0x80136FBC | 0x4 | `gFogStartFraction` | **cinematic_overlay x1** |
| 0x63B0 | 0x80136FC0 | 0x4 | `gDoublyLinkedNodePool12FreeHead` | dat_file_loading, grid_cell_cache, grid_cell_mesh |
| 0x63B4 | 0x80136FC4 | 0x4 | `hmpFile` | - |
| 0x63B8 | 0x80136FC8 | 0x4 | `D_main_bss_80136FC8` | - |
| 0x63BC | 0x80136FCC | 0x4 | `gDoublyLinkedNodePool12` | dat_file_loading, grid_cell_cache, grid_cell_mesh |

### grid_layer

`asm/data/main/80136FD0.bss.o` 0x0-0x600 (0x80136FD0-0x801375D0, 0x600 bytes, 21 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80136FD0 | 0x20 | `gWaterWaveSinX` | - |
| 0x20 | 0x80136FF0 | 0x140 | `gTerrainTexAnims` | - |
| 0x160 | 0x80137130 | 0x10 | `gTerrainTexAnimOrder` | - |
| 0x170 | 0x80137140 | 0x8 | `gTerrainTexAnimCount` | - |
| 0x178 | 0x80137148 | 0x8 | `gWaterBlendBufs` | - |
| 0x180 | 0x80137150 | 0x1 | `gWaterEnabled` | - |
| 0x181 | 0x80137151 | 0x3 | `gWaterBufferIndex` | - |
| 0x184 | 0x80137154 | 0x4 | `gWaterWavePhaseX` | - |
| 0x188 | 0x80137158 | 0x4 | `gWaterWavePhaseZ` | - |
| 0x18C | 0x8013715C | 0x4 | `gWaterWaveSpeedX` | - |
| 0x190 | 0x80137160 | 0x4 | `gWaterWaveSpeedZ` | - |
| 0x194 | 0x80137164 | 0x4 | `gWaterWaveAmplitude` | - |
| 0x198 | 0x80137168 | 0x8 | `gWaterBlendCount` | - |
| 0x1A0 | 0x80137170 | 0x54 | `gWaterCells` | - |
| 0x1F4 | 0x801371C4 | 0x28C | `gWaterCellColors` | - |
| 0x480 | 0x80137450 | 0x60 | `gWaterTerrain` | - |
| 0x4E0 | 0x801374B0 | 0x20 | `gWaterTileIndices` | - |
| 0x500 | 0x801374D0 | 0x5 | `gWaterTiles` | - |
| 0x505 | 0x801374D5 | 0x37 | `gWaterTile0Heights` | - |
| 0x53C | 0x8013750C | 0xB4 | `gWaterTile2` | - |
| 0x5F0 | 0x801375C0 | 0x10 | `gWaterLevel` | terrain_sampling |

### dat_file_loading

`asm/data/main/80136FD0.bss.o` 0x600-0x640 (0x801375D0-0x80137610, 0x40 bytes, 6 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x801375D0 | 0x4 | `gConditionalSpawnItems` | - |
| 0x4 | 0x801375D4 | 0x4 | `gConditionalSpawnCount` | - |
| 0x8 | 0x801375D8 | 0x14 | `gLevelDat` | dat_npc_setup, explosion_effects; **mission_overlay x6** |
| 0x1C | 0x801375EC | 0x4 | `D_main_bss_801375EC` | not used by owner |
| 0x20 | 0x801375F0 | 0x8 | `D_main_bss_801375F0` | not used by owner |
| 0x28 | 0x801375F8 | 0x18 | `gCameraItemReferencePos` | **mission_overlay x1** |

### grid_cell_cache

`asm/data/main/80136FD0.bss.o` 0x640-0xAB0 (0x80137610-0x80137A80, 0x470 bytes, 18 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80137610 | 0x4 | `gGridCellCount` | - |
| 0x4 | 0x80137614 | 0xC | `gTerrainTexCache` | grid_layer |
| 0x10 | 0x80137620 | 0x400 | `gTerrainTexLoadRequests` | - |
| 0x410 | 0x80137A20 | 0x20 | `gTerrainTexLoadBusy` | - |
| 0x430 | 0x80137A40 | 0x4 | `gTerrainTexLoaderWorker` | - |
| 0x434 | 0x80137A44 | 0x2 | `gTerrainTexCacheSize` | - |
| 0x436 | 0x80137A46 | 0x2 | `gTerrainTexCacheSizeLow` | - |
| 0x438 | 0x80137A48 | 0x4 | `gLevelTexAsset` | - |
| 0x43C | 0x80137A4C | 0x4 | `gGridNormalBlockStack` | grid_cell_mesh |
| 0x440 | 0x80137A50 | 0x4 | `gGridLitColorBufsFrame` | not used by owner; grid_cell_mesh, terrain_grid_raster |
| 0x444 | 0x80137A54 | 0x4 | `gGridCellNormals` | grid_cell_mesh |
| 0x448 | 0x80137A58 | 0x4 | `gGridNormalBlockStackCount` | grid_cell_mesh |
| 0x44C | 0x80137A5C | 0x4 | `gGridCells` | grid_cell_mesh |
| 0x450 | 0x80137A60 | 0x8 | `gGridLitColorBufCount` | terrain_grid_raster |
| 0x458 | 0x80137A68 | 0x8 | `gGridLitColorBufs` | terrain_grid_raster |
| 0x460 | 0x80137A70 | 0x2 | `gGridNormalBlockCount` | - |
| 0x462 | 0x80137A72 | 0x2 | `gGridNormalBlockCountLow` | - |
| 0x464 | 0x80137A74 | 0xC | `gGridLitColorBufsLeft` | not used by owner; grid_cell_mesh, terrain_grid_raster |

### effect_objects

`asm/data/main/80136FD0.bss.o` 0xAB0-0xAE0 (0x80137A80-0x80137AB0, 0x30 bytes, 1 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80137A80 | 0x30 | `gNpcTrackCameraEyeMtx` | - |

### resource_tracking

`asm/data/main/80136FD0.bss.o` 0xAE0-0xCB0 (0x80137AB0-0x80137C80, 0x1D0 bytes, 5 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80137AB0 | 0x20 | `gEnvMapNormalCacheIds` | - |
| 0x20 | 0x80137AD0 | 0x20 | `gEnvMapViewDirCacheIds` | - |
| 0x40 | 0x80137AF0 | 0xC0 | `gEnvMapNormalCache` | - |
| 0x100 | 0x80137BB0 | 0xC0 | `gEnvMapViewDirCache` | - |
| 0x1C0 | 0x80137C70 | 0x10 | `gEnvMapTextureId` | - |

### animation_phase_pools

`asm/data/main/80136FD0.bss.o` 0xCB0-0xD10 (0x80137C80-0x80137CE0, 0x60 bytes, 3 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80137C80 | 0x4 | `gAnimationPhasePoolCount` | - |
| 0x4 | 0x80137C84 | 0xC | `gAnimationPhasePool` | - |
| 0x10 | 0x80137C90 | 0x50 | `gTextureAnimSlots` | - |

### player_struct_init

`asm/data/main/80136FD0.bss.o` 0xD10-0x1E90 (0x80137CE0-0x80138E60, 0x1180 bytes, 44 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80137CE0 | 0x4 | `gMissionFirstAttempt` | not used by owner; main_game_loop; **mission_overlay x1** |
| 0x4 | 0x80137CE4 | 0x4 | `gMissionDifficulty` | not used by owner; craft_npc_spawning, dat_file_loading, explosion_effects, npc_cues_emitters, world_devastator; **cinematic_overlay x1**; **mission_overlay x19** |
| 0x8 | 0x80137CE8 | 0xC | `gLevelCenter` | not used by owner; **mission_overlay x2** |
| 0x14 | 0x80137CF4 | 0x8 | `gMissionPaused` | effect_objects; **mission_overlay x1** |
| 0x1C | 0x80137CFC | 0x4 | `gDataManifestSlot` | not used by owner; 15 main files; **cinematic_overlay x1**; **menu_overlay x2**; **mission_overlay x1** |
| 0x20 | 0x80137D00 | 0x8 | `gHudHighResVariant` | not used by owner; main_game_loop; **mission_overlay x2** |
| 0x28 | 0x80137D08 | 0xB0 | `D_main_bss_80137D08` | not used by owner; effect_objects |
| 0xD8 | 0x80137DB8 | 0x4 | `gPlayers` | craft_npc_spawning, effect_objects; **mission_overlay x16** |
| 0xDC | 0x80137DBC | 0xB6 | `D_main_bss_80137DBC` | not used by owner |
| 0x192 | 0x80137E72 | 0xCA | `gPlayerNpcSlot` | not used by owner; npc_spawn_groups |
| 0x25C | 0x80137F3C | 0xD0 | `gPlayer0FlagWord` | not used by owner; debris_npcs; **mission_overlay x3** |
| 0x32C | 0x8013800C | 0x30 | `gPlayerCraftMatrices` | effect_objects; **mission_overlay x14** |
| 0x35C | 0x8013803C | 0x1C | `gPlayerCraftAngles` | not used by owner; **mission_overlay x1** |
| 0x378 | 0x80138058 | 0x4 | `D_main_bss_80138058` | not used by owner; 8 main files; **mission_overlay x14** |
| 0x37C | 0x8013805C | 0x4 | `gHighResTextureVariant` | not used by owner; main_game_loop, mesh_objects; **mission_overlay x1** |
| 0x380 | 0x80138060 | 0x200 | `gObjectiveCounts` | not used by owner; dat_npc_setup, shield_ripple_npcs, world_devastator; **mission_overlay x11** |
| 0x580 | 0x80138260 | 0x8 | `gUseActiveViewSlot` | not used by owner; effect_objects; **mission_overlay x1** |
| 0x588 | 0x80138268 | 0xF8 | `gPlayerViewCameras` | not used by owner; effect_objects; **mission_overlay x2** |
| 0x680 | 0x80138360 | 0xF8 | `gPlayerCloseViewCameras` | not used by owner; effect_objects |
| 0x778 | 0x80138458 | 0x2E8 | `D_main_bss_80138458` | not used by owner |
| 0xA60 | 0x80138740 | 0xF8 | `D_main_bss_80138740` | not used by owner |
| 0xB58 | 0x80138838 | 0x1 | `gDebugFreeCameraActive` | effect_objects, terrain_grid_raster; **mission_overlay x3** |
| 0xB59 | 0x80138839 | 0x7 | `D_main_bss_80138839` | **mission_overlay x1** |
| 0xB60 | 0x80138840 | 0x50 | `gDebugPositionText` | not used by owner; **mission_overlay x1** |
| 0xBB0 | 0x80138890 | 0x4 | `D_main_bss_80138890` | **mission_overlay x1** |
| 0xBB4 | 0x80138894 | 0x4 | `gActiveViewSlot` | not used by owner; effect_objects |
| 0xBB8 | 0x80138898 | 0x4 | `gSceneViSetFlags` | not used by owner; terrain_grid_raster; **cinematic_overlay x1**; **mission_overlay x1** |
| 0xBBC | 0x8013889C | 0x4 | `gFrameCounter` | not used by owner; craft_npc_spawning, mesh_objects, npc_cues_emitters, resource_tracking, terrain_grid_raster; **cinematic_overlay x1**; **menu_overlay x4**; **mission_overlay x1** |
| 0xBC0 | 0x801388A0 | 0x80 | `gObjectiveBooleans` | not used by owner; dat_npc_setup, shield_ripple_npcs, world_devastator; **mission_overlay x11** |
| 0xC40 | 0x80138920 | 0x4 | `gMainLoopWorkerId` | not used by owner; 15 main files; **cinematic_overlay x1**; **menu_overlay x5**; **mission_overlay x1** |
| 0xC44 | 0x80138924 | 0x1 | `D_main_bss_80138924` | **mission_overlay x1** |
| 0xC45 | 0x80138925 | 0x1 | `gPauseRequested` | effect_objects; **mission_overlay x1** |
| 0xC46 | 0x80138926 | 0x1 | `D_main_bss_80138926` | not used by owner; effect_objects; **mission_overlay x2** |
| 0xC47 | 0x80138927 | 0x1 | `D_main_bss_80138927` | **mission_overlay x1** |
| 0xC48 | 0x80138928 | 0x8 | `gSceneViClearFlags` | not used by owner; terrain_grid_raster; **cinematic_overlay x1**; **mission_overlay x1** |
| 0xC50 | 0x80138930 | 0xF8 | `gPlayerAuxCameras` | not used by owner; effect_objects |
| 0xD48 | 0x80138A28 | 0xF8 | `gCrashCameras` | not used by owner; effect_objects; **mission_overlay x1** |
| 0xE40 | 0x80138B20 | 0xF8 | `gLevelDatCameras` | not used by owner; effect_objects |
| 0xF38 | 0x80138C18 | 0xF8 | `gNpcTrackCameras` | not used by owner; effect_objects |
| 0x1030 | 0x80138D10 | 0x8 | `gMissionLoopFrameCount` | not used by owner; **mission_overlay x1** |
| 0x1038 | 0x80138D18 | 0x4 | `gSceneViewSlots` | not used by owner; effect_objects, terrain_grid_raster; **mission_overlay x17** |
| 0x103C | 0x80138D1C | 0x4 | `gPrimaryViewCamera` | not used by owner; 7 main files; **cinematic_overlay x1**; **mission_overlay x8** |
| 0x1040 | 0x80138D20 | 0x4 | `gPrimaryViewSetup` | not used by owner; **mission_overlay x1** |
| 0x1044 | 0x80138D24 | 0x13C | `gPrimaryViewLights` | not used by owner; terrain_grid_raster |

### mesh_objects

`asm/data/main/80139020.bss.o` 0x0-0x540 (0x80139020-0x80139560, 0x540 bytes, 10 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80139020 | 0x474 | `hobObjectListItems` | - |
| 0x474 | 0x80139494 | 0xC | `hobObjectListTailNextIndex` | - |
| 0x480 | 0x801394A0 | 0x10 | `numHobObjectsLoaded` | - |
| 0x490 | 0x801394B0 | 0x32 | `hobObjectHashMap` | - |
| 0x4C2 | 0x801394E2 | 0x2 | `gVisibilityBucketEvenCount` | - |
| 0x4C4 | 0x801394E4 | 0x4 | `gVisibilityBucketOddCount` | - |
| 0x4C8 | 0x801394E8 | 0x8 | `gMeshInstancePool` | - |
| 0x4D0 | 0x801394F0 | 0x60 | `gMeshInstancePoolFreeList` | - |
| 0x530 | 0x80139550 | 0x4 | `gMeshInstancePoolFreeCount` | - |
| 0x534 | 0x80139554 | 0xC | `gMeshInstancePoolUsedCount` | - |

### npc_cues_emitters

`asm/data/main/80139020.bss.o` 0x540-0x730 (0x80139560-0x80139750, 0x1F0 bytes, 27 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80139560 | 0x2 | `gNpcCategoryHeads` | 11 main files; **cinematic_overlay x1**; **mission_overlay x34** |
| 0x2 | 0x80139562 | 0x4 | `gNpcCategoryHeadPlayers` | not used by owner; **mission_overlay x3** |
| 0x6 | 0x80139566 | 0x2 | `D_main_bss_80139566` | guided_effect_npcs |
| 0x8 | 0x80139568 | 0xC | `D_main_bss_80139568` | guided_effect_npcs |
| 0x14 | 0x80139574 | 0x2 | `D_main_bss_80139574` | not used by owner |
| 0x16 | 0x80139576 | 0x6 | `gNpcCategoryHeadHud` | not used by owner; **mission_overlay x1** |
| 0x1C | 0x8013957C | 0x2 | `gNpcCategoryHeadCollidables` | craft_npc_spawning, effect_objects, guided_effect_npcs; **cinematic_overlay x1**; **mission_overlay x3** |
| 0x1E | 0x8013957E | 0x2 | `D_main_bss_8013957E` | not used by owner; **mission_overlay x1** |
| 0x20 | 0x80139580 | 0x2 | `gNpcCategoryHeadTowableAtAts` | not used by owner; **mission_overlay x1** |
| 0x22 | 0x80139582 | 0x2 | `gNpcCategoryHeadGroundTroops` | not used by owner; **mission_overlay x2** |
| 0x24 | 0x80139584 | 0x10 | `gNpcCategoryHeadWingmen` | not used by owner; **mission_overlay x1** |
| 0x34 | 0x80139594 | 0x2 | `D_main_bss_80139594` | not used by owner; craft_npc_spawning, resource_tracking |
| 0x36 | 0x80139596 | 0x2 | `gNpcCategoryHeadPointLights` | not used by owner; grid_cell_mesh |
| 0x38 | 0x80139598 | 0x4 | `gNpcCategoryHeadSoundEmitters` | not used by owner; **mission_overlay x1** |
| 0x3C | 0x8013959C | 0x2 | `gNpcCategoryHeadMusicZones` | not used by owner; **mission_overlay x1** |
| 0x3E | 0x8013959E | 0x2 | `gNpcCategoryHeadChildNpcs` | not used by owner; npc_slots |
| 0x40 | 0x801395A0 | 0x10 | `gRayProbeStep` | - |
| 0x50 | 0x801395B0 | 0x30 | `gRayProbeHit` | - |
| 0x80 | 0x801395E0 | 0x3C | `gWeaponHobObjects` | - |
| 0xBC | 0x8013961C | 0x4 | `gWeaponInfo` | - |
| 0xC0 | 0x80139620 | 0x110 | `gCueAudioNodes` | - |
| 0x1D0 | 0x80139730 | 0x4 | `gCueAudioFreeCount` | - |
| 0x1D4 | 0x80139734 | 0x4 | `gCueAudioFreeStack` | - |
| 0x1D8 | 0x80139738 | 0x2 | `gTieBombSprite` | - |
| 0x1DA | 0x8013973A | 0x2 | `gCueCollisionPhase` | - |
| 0x1DC | 0x8013973C | 0x4 | `gHomingShotMaxSpeed` | **mission_overlay x2** |
| 0x1E0 | 0x80139740 | 0x10 | `gLightsPalette` | explosion_effects, guided_effect_npcs |

### random_effect_npcs

`asm/data/main/80139870.bss.o` 0x0-0xF0 (0x80139870-0x80139960, 0xF0 bytes, 7 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80139870 | 0x28 | `gExplosionTextures` | debris_npcs, explosion_effects; **cinematic_overlay x1** |
| 0x28 | 0x80139898 | 0x28 | `gExplosionHiTextures` | - |
| 0x50 | 0x801398C0 | 0x40 | `gSmokeColorRampAlt` | explosion_effects, world_devastator; **mission_overlay x1** |
| 0x90 | 0x80139900 | 0xC | `gIonExplosionTextures` | debris_npcs |
| 0x9C | 0x8013990C | 0x4 | `gSmokeExplosionTextures` | - |
| 0xA0 | 0x80139910 | 0x10 | `gIonExplosion2Textures` | explosion_effects |
| 0xB0 | 0x80139920 | 0x40 | `gSmokeColorRamp` | explosion_effects, world_devastator; **mission_overlay x1** |

### dat_npc_setup

`asm/data/main/80139990.bss.o` 0x0-0x70 (0x80139990-0x80139A00, 0x70 bytes, 13 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80139990 | 0x32 | `gDatSubtypeAssetsLoaded` | - |
| 0x32 | 0x801399C2 | 0x9 | `gShieldAssetsLoaded` | - |
| 0x3B | 0x801399CB | 0x1 | `gTrooperAssetsLoaded` | - |
| 0x3C | 0x801399CC | 0x1 | `gRebelPilotAssetsLoaded` | - |
| 0x3D | 0x801399CD | 0x13 | `gCivilianAssetsLoaded` | - |
| 0x50 | 0x801399E0 | 0x8 | `gBlackSoldierAssetsLoaded` | - |
| 0x58 | 0x801399E8 | 0x2 | `gGroundTroopAnimSlots` | **mission_overlay x1** |
| 0x5A | 0x801399EA | 0x2 | `gTrooperShootAnimSlot` | not used by owner; **mission_overlay x1** |
| 0x5C | 0x801399EC | 0x4 | `gRebelPilotRunAnimSlot` | not used by owner; **mission_overlay x1** |
| 0x60 | 0x801399F0 | 0x4 | `gCivilianRunAnimSlot` | not used by owner; **mission_overlay x1** |
| 0x64 | 0x801399F4 | 0x4 | `gBlackSoldierRunAnimSlot` | not used by owner; **mission_overlay x1** |
| 0x68 | 0x801399F8 | 0x3 | `gTurretFireEnabled` | **mission_overlay x2** |
| 0x6B | 0x801399FB | 0x5 | `gRadarDishAimEnabled` | not used by owner; **mission_overlay x1** |

### audio_listener_snd_load

`asm/data/main/80139990.bss.o` 0x70-0x1E0 (0x80139A00-0x80139B70, 0x170 bytes, 10 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80139A00 | 0x80 | `gLoadedSongFiles` | - |
| 0x80 | 0x80139A80 | 0x90 | `gAudioListener` | - |
| 0x110 | 0x80139B10 | 0x10 | `gAudioListenerPrevPos` | - |
| 0x120 | 0x80139B20 | 0x10 | `gAudioListenerVelocity` | - |
| 0x130 | 0x80139B30 | 0x10 | `gAudioListenerHeading` | - |
| 0x140 | 0x80139B40 | 0xC | `gAudioListenerUp` | - |
| 0x14C | 0x80139B4C | 0x4 | `gSndSdirData` | **mission_overlay x1** |
| 0x150 | 0x80139B50 | 0x4 | `gSndPoolData` | **mission_overlay x1** |
| 0x154 | 0x80139B54 | 0x4 | `gSndProjData` | **mission_overlay x1** |
| 0x158 | 0x80139B58 | 0x18 | `gAudioListenerPos` | guided_effect_npcs, npc_cues_emitters |

### speech_playback

`asm/data/main/80139990.bss.o` 0x1E0-0xB90 (0x80139B70-0x8013A520, 0x9B0 bytes, 23 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80139B70 | 0x4 | `gSpeechAssetDma` | - |
| 0x4 | 0x80139B74 | 0xC | `gSpeechAssetBuffer` | - |
| 0x10 | 0x80139B80 | 0x20 | `gSpeechVoiceHandles` | - |
| 0x30 | 0x80139BA0 | 0x8 | `gSpeechSlotVolumes` | - |
| 0x38 | 0x80139BA8 | 0x1 | `gSpeechRingIndex` | - |
| 0x39 | 0x80139BA9 | 0x7 | `gSpeechRingIndexLowByte` | - |
| 0x40 | 0x80139BB0 | 0xC0 | `gSpeechClipQueue` | - |
| 0x100 | 0x80139C70 | 0x1 | `gSpeechClipQueueHead` | - |
| 0x101 | 0x80139C71 | 0x1 | `gSpeechClipQueueTail` | - |
| 0x102 | 0x80139C72 | 0x1 | `gSpeechClipQueueFree` | - |
| 0x103 | 0x80139C73 | 0x1 | `gCurrentSpeechSlot` | - |
| 0x104 | 0x80139C74 | 0x4 | `gCurrentSpeechClip` | - |
| 0x108 | 0x80139C78 | 0x4 | `gSpeechQueueTimer` | - |
| 0x10C | 0x80139C7C | 0x4 | `gSpeechFadeOutLevel` | - |
| 0x110 | 0x80139C80 | 0x4 | `gSpeechBaseVolume` | - |
| 0x114 | 0x80139C84 | 0x4 | `gSpeechEffectiveVolume` | - |
| 0x118 | 0x80139C88 | 0x4 | `gSpeechVolumeScale` | - |
| 0x11C | 0x80139C8C | 0x1 | `gSpeechQueueLocked` | - |
| 0x11D | 0x80139C8D | 0x1 | `gSpeechQueueHeld` | - |
| 0x11E | 0x80139C8E | 0x1 | `gSpeechDisabled` | - |
| 0x11F | 0x80139C8F | 0x801 | `gSpeechMusicDucked` | **mission_overlay x1** |
| 0x920 | 0x8013A490 | 0x8 | `gMeshInstanceIdFreeTop` | not used by owner; mesh_objects |
| 0x928 | 0x8013A498 | 0x88 | `gMeshInstanceIdFreeList` | not used by owner; mesh_objects |

### craft_npc_spawning

`asm/data/main/80139990.bss.o` 0xB90-0xBC0 (0x8013A520-0x8013A550, 0x30 bytes, 3 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A520 | 0x4 | `gShadowOcclusionTestCount` | - |
| 0x4 | 0x8013A524 | 0x4 | `gShadowOcclusionTestFrame` | - |
| 0x8 | 0x8013A528 | 0x28 | `gCraftShadowTextureIds` | **menu_overlay x1** |

### game_settings_save

`asm/data/main/80139990.bss.o` 0xBC0-0xCE0 (0x8013A550-0x8013A670, 0x120 bytes, 11 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A550 | 0x20 | `gAccountDataScratch` | - |
| 0x20 | 0x8013A570 | 0x40 | `gUnlockString` | - |
| 0x60 | 0x8013A5B0 | 0x1 | `gSaveReformatRequested` | - |
| 0x61 | 0x8013A5B1 | 0xF | `D_main_bss_8013A5B1` | - |
| 0x70 | 0x8013A5C0 | 0x14 | `gSaveDataBody` | - |
| 0x84 | 0x8013A5D4 | 0x3C | `D_main_bss_8013A5D4` | not used by owner |
| 0xC0 | 0x8013A610 | 0x1 | `D_main_bss_8013A610` | not used by owner |
| 0xC1 | 0x8013A611 | 0x1 | `D_main_bss_8013A611` | not used by owner |
| 0xC2 | 0x8013A612 | 0x50 | `D_main_bss_8013A612` | not used by owner |
| 0x112 | 0x8013A662 | 0x7 | `D_main_bss_8013A662` | not used by owner |
| 0x119 | 0x8013A669 | 0x7 | `D_main_bss_8013A669` | not used by owner |

### debris_npcs

`asm/data/main/80139990.bss.o` 0xCE0-0xF20 (0x8013A670-0x8013A8B0, 0x240 bytes, 5 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A670 | 0x224 | `gTrailRenderNodeTemplate` | - |
| 0x224 | 0x8013A894 | 0x4 | `gActiveTrailCount` | - |
| 0x228 | 0x8013A898 | 0x4 | `gGlowMatrixFreeCount` | - |
| 0x22C | 0x8013A89C | 0x4 | `gGlowMatrixFreeList` | - |
| 0x230 | 0x8013A8A0 | 0x10 | `gGlowMatrixCache` | - |

### explosion_effects

`asm/data/main/80139990.bss.o` 0xF20-0xFC0 (0x8013A8B0-0x8013A950, 0xA0 bytes, 7 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A8B0 | 0x4 | `gGroundHitMarkerTime` | - |
| 0x4 | 0x8013A8B4 | 0x4 | `gNextSullustBurstTime` | - |
| 0x8 | 0x8013A8B8 | 0x8 | `gNextCraftWakeTime` | - |
| 0x10 | 0x8013A8C0 | 0x30 | `gDebrisBurstForceField` | - |
| 0x40 | 0x8013A8F0 | 0x30 | `gUnusedBurstForceField` | - |
| 0x70 | 0x8013A920 | 0x24 | `gSparkBurstForceField` | - |
| 0x94 | 0x8013A944 | 0xC | `gWaterSprayLoaded` | - |

### controller_input

`asm/data/main/80139990.bss.o` 0xFC0-0xFE0 (0x8013A950-0x8013A970, 0x20 bytes, 2 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A950 | 0x10 | `gPreviousButtonsPressed` | - |
| 0x10 | 0x8013A960 | 0x10 | `gNewButtonsPressed` | - |

### shield_ripple_npcs

`asm/data/main/80139990.bss.o` 0xFE0-0xFF0 (0x8013A970-0x8013A980, 0x10 bytes, 1 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A970 | 0x10 | `gShieldPalette` | - |

### world_devastator

`asm/data/main/80139990.bss.o` 0xFF0-0x1000 (0x8013A980-0x8013A990, 0x10 bytes, 1 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A980 | 0x10 | `gVacuumTextureAnimsRegistered` | - |

### model_animation

`asm/data/main/80139990.bss.o` 0x1000-0x1290 (0x8013A990-0x8013AC20, 0x290 bytes, 7 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013A990 | 0x4 | `gActiveModelAnimSlots` | - |
| 0x4 | 0x8013A994 | 0x4 | `gModelAnimSlotNodeCounts` | - |
| 0x8 | 0x8013A998 | 0x4 | `gModelAnimSlotHeaders` | - |
| 0xC | 0x8013A99C | 0x4 | `gModelAnimSlotChannels` | - |
| 0x10 | 0x8013A9A0 | 0x1 | `gModelAnimSlotActiveFlags` | - |
| 0x11 | 0x8013A9A1 | 0x26F | `gModelAnimSlotOwnsBuffer` | - |
| 0x280 | 0x8013AC10 | 0x10 | `gModelAnimFlattenCursor` | - |

### musyx_synth

`asm/data/main/80139990.bss.o` 0x1290-0xFAE0 (0x8013AC20-0x80149470, 0xE850 bytes, 194 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x8013AC20 | 0x4 | `dataGetMacroBase` | - |
| 0x4 | 0x8013AC24 | 0x4 | `dataGetMacroMain` | - |
| 0x8 | 0x8013AC28 | 0x4 | `dataGetMacroKey` | - |
| 0xC | 0x8013AC2C | 0x4 | `dataGetMacroKeyId` | - |
| 0x10 | 0x8013AC30 | 0x10 | `dataGetMacroResult` | - |
| 0x20 | 0x8013AC40 | 0x8 | `dataGetSampleKey` | - |
| 0x28 | 0x8013AC48 | 0x4 | `dataGetSampleKeyId` | - |
| 0x2C | 0x8013AC4C | 0x4 | `dataGetSampleResult` | - |
| 0x30 | 0x8013AC50 | 0x8 | `dataGetSampleHeader` | - |
| 0x38 | 0x8013AC58 | 0x4 | `dataGetCurveKey` | - |
| 0x3C | 0x8013AC5C | 0x4 | `dataGetCurveKeyId` | - |
| 0x40 | 0x8013AC60 | 0x8 | `dataGetCurveResult` | - |
| 0x48 | 0x8013AC68 | 0x4 | `dataGetKeymapKey` | - |
| 0x4C | 0x8013AC6C | 0x4 | `dataGetKeymapKeyId` | - |
| 0x50 | 0x8013AC70 | 0x8 | `dataGetKeymapResult` | - |
| 0x58 | 0x8013AC78 | 0x4 | `dataGetLayerKey` | - |
| 0x5C | 0x8013AC7C | 0x4 | `dataGetLayerKeyId` | - |
| 0x60 | 0x8013AC80 | 0x10 | `dataGetLayerResult` | - |
| 0x70 | 0x8013AC90 | 0x10 | `dataGetFXKey` | - |
| 0x80 | 0x8013ACA0 | 0x4 | `mcmdStartSampleNewSmp` | - |
| 0x84 | 0x8013ACA4 | 0x4 | `D_main_bss_8013ACA4` | not used by owner |
| 0x88 | 0x8013ACA8 | 0x4 | `D_main_bss_8013ACA8` | not used by owner |
| 0x8C | 0x8013ACAC | 0x4 | `D_main_bss_8013ACAC` | not used by owner |
| 0x90 | 0x8013ACB0 | 0x4 | `D_main_bss_8013ACB0` | not used by owner |
| 0x94 | 0x8013ACB4 | 0x4 | `D_main_bss_8013ACB4` | not used by owner |
| 0x98 | 0x8013ACB8 | 0x8 | `D_main_bss_8013ACB8` | not used by owner |
| 0xA0 | 0x8013ACC0 | 0x1 | `cstep` | - |
| 0xA1 | 0x8013ACC1 | 0x1 | `D_main_bss_8013ACC1` | not used by owner |
| 0xA2 | 0x8013ACC2 | 0x2 | `D_main_bss_8013ACC2` | not used by owner |
| 0xA4 | 0x8013ACC4 | 0x1 | `D_main_bss_8013ACC4` | not used by owner |
| 0xA5 | 0x8013ACC5 | 0x1 | `D_main_bss_8013ACC5` | not used by owner |
| 0xA6 | 0x8013ACC6 | 0x1 | `D_main_bss_8013ACC6` | not used by owner |
| 0xA7 | 0x8013ACC7 | 0x1 | `D_main_bss_8013ACC7` | not used by owner |
| 0xA8 | 0x8013ACC8 | 0x8 | `gSynthDeltaTime` | - |
| 0xB0 | 0x8013ACD0 | 0x20 | `synthTicksPerSecond` | - |
| 0xD0 | 0x8013ACF0 | 0x4 | `D_main_bss_8013ACF0` | - |
| 0xD4 | 0x8013ACF4 | 0x4 | `synthIdleWaitActive` | - |
| 0xD8 | 0x8013ACF8 | 0x8 | `vidCurrentId` | - |
| 0xE0 | 0x8013AD00 | 0x4 | `vidList` | - |
| 0xE4 | 0x8013AD04 | 0x1FC | `vidListPrev` | - |
| 0x2E0 | 0x8013AF00 | 0x4 | `vidRoot` | - |
| 0x2E4 | 0x8013AF04 | 0x4 | `vidFree` | - |
| 0x2E8 | 0x8013AF08 | 0x4 | `dataLayerNum` | - |
| 0x2EC | 0x8013AF0C | 0x8 | `dataCurveNum` | - |
| 0x2F4 | 0x8013AF14 | 0x124 | `D_main_bss_8013AF14` | - |
| 0x418 | 0x8013B038 | 0x4 | `synthInfoMaxSFX` | - |
| 0x41C | 0x8013B03C | 0x4 | `gSynthVoiceStartsThisFrame` | - |
| 0x420 | 0x8013B040 | 0x8 | `D_main_bss_8013B040` | - |
| 0x428 | 0x8013B048 | 0x4 | `dataSmpSDirs` | - |
| 0x42C | 0x8013B04C | 0x4 | `D_main_bss_8013B04C` | not used by owner |
| 0x430 | 0x8013B050 | 0x4 | `D_main_bss_8013B050` | not used by owner |
| 0x434 | 0x8013B054 | 0xBEC | `D_main_bss_8013B054` | not used by owner |
| 0x1020 | 0x8013BC40 | 0x8 | `D_main_bss_8013BC40` | not used by owner |
| 0x1028 | 0x8013BC48 | 0x4 | `dataKeymapTab` | - |
| 0x102C | 0x8013BC4C | 0x4 | `D_main_bss_8013BC4C` | not used by owner |
| 0x1030 | 0x8013BC50 | 0x7F8 | `D_main_bss_8013BC50` | not used by owner |
| 0x1828 | 0x8013C448 | 0x4 | `gSynthMacroStepsThisFrame` | - |
| 0x182C | 0x8013C44C | 0x4 | `dataSmpSDirNum` | - |
| 0x1830 | 0x8013C450 | 0x4 | `dataKeymapNum` | - |
| 0x1834 | 0x8013C454 | 0x4 | `gSynthVoiceStopsThisFrame` | - |
| 0x1838 | 0x8013C458 | 0x8 | `gSynthMacroVoicesThisFrame` | - |
| 0x1840 | 0x8013C460 | 0x20 | `fx_lastNote` | - |
| 0x1860 | 0x8013C480 | 0x2 | `dataMacMainTab` | - |
| 0x1862 | 0x8013C482 | 0x7F2 | `D_main_bss_8013C482` | not used by owner |
| 0x2054 | 0x8013CC74 | 0xC | `D_main_bss_8013CC74` | not used by owner |
| 0x2060 | 0x8013CC80 | 0x2 | `dataFXTab` | - |
| 0x2062 | 0x8013CC82 | 0x2 | `D_main_bss_8013CC82` | not used by owner |
| 0x2064 | 0x8013CC84 | 0x1 | `D_main_bss_8013CC84` | not used by owner |
| 0x2065 | 0x8013CC85 | 0x1 | `D_main_bss_8013CC85` | not used by owner |
| 0x2066 | 0x8013CC86 | 0x1 | `D_main_bss_8013CC86` | not used by owner |
| 0x2067 | 0x8013CC87 | 0x1 | `D_main_bss_8013CC87` | not used by owner |
| 0x2068 | 0x8013CC88 | 0x1 | `D_main_bss_8013CC88` | not used by owner |
| 0x2069 | 0x8013CC89 | 0x3 | `D_main_bss_8013CC89` | not used by owner |
| 0x206C | 0x8013CC8C | 0xBF4 | `D_main_bss_8013CC8C` | not used by owner |
| 0x2C60 | 0x8013D880 | 0x4 | `synthVoice` | - |
| 0x2C64 | 0x8013D884 | 0x4 | `synthVoiceCurAddr` | - |
| 0x2C68 | 0x8013D888 | 0x8 | `synthVoiceCallStackAddr` | - |
| 0x2C70 | 0x8013D890 | 0x4 | `synthVoiceChild` | - |
| 0x2C74 | 0x8013D894 | 0x4 | `synthVoiceParent` | - |
| 0x2C78 | 0x8013D898 | 0xC | `D_main_bss_8013D898` | not used by owner |
| 0x2C84 | 0x8013D8A4 | 0x4 | `synthVoiceCFlags` | - |
| 0x2C88 | 0x8013D8A8 | 0x4 | `synthVoiceAge` | - |
| 0x2C8C | 0x8013D8AC | 0x2 | `synthVoiceAgeSpeed` | - |
| 0x2C8E | 0x8013D8AE | 0x1 | `synthVoicePrio` | - |
| 0x2C8F | 0x8013D8AF | 0x1 | `synthVoiceTrack` | - |
| 0x2C90 | 0x8013D8B0 | 0x8 | `synthVoiceVolume` | - |
| 0x2C98 | 0x8013D8B8 | 0x4 | `synthVoicePanning` | - |
| 0x2C9C | 0x8013D8BC | 0x4 | `synthVoicePanDelta` | - |
| 0x2CA0 | 0x8013D8C0 | 0x4 | `synthVoiceWait` | - |
| 0x2CA4 | 0x8013D8C4 | 0x4 | `synthVoiceSweepOff0` | - |
| 0x2CA8 | 0x8013D8C8 | 0x4 | `synthVoiceSweepOff1` | - |
| 0x2CAC | 0x8013D8CC | 0x1 | `synthVoiceSweepNum0` | - |
| 0x2CAD | 0x8013D8CD | 0x1 | `synthVoiceSweepNum1` | - |
| 0x2CAE | 0x8013D8CE | 0x1 | `synthVoiceMidi` | - |
| 0x2CAF | 0x8013D8CF | 0x1 | `synthVoiceMidiSet` | - |
| 0x2CB0 | 0x8013D8D0 | 0x2 | `synthVoiceFxFlag` | - |
| 0x2CB2 | 0x8013D8D2 | 0x2 | `synthVoiceOrgNote` | - |
| 0x2CB4 | 0x8013D8D4 | 0x1 | `synthVoiceCurNote` | - |
| 0x2CB5 | 0x8013D8D5 | 0x1 | `D_main_bss_8013D8D5` | not used by owner |
| 0x2CB6 | 0x8013D8D6 | 0x1 | `synthVoiceSetupVol` | - |
| 0x2CB7 | 0x8013D8D7 | 0x1 | `synthVoiceSetupPan` | - |
| 0x2CB8 | 0x8013D8D8 | 0x1 | `synthVoiceSetupMidi` | - |
| 0x2CB9 | 0x8013D8D9 | 0x1 | `synthVoiceSetupMidiSet` | - |
| 0x2CBA | 0x8013D8DA | 0x6 | `synthVoiceSetupTrack` | - |
| 0x2CC0 | 0x8013D8E0 | 0x4 | `synthVoiceSInfo` | - |
| 0x2CC4 | 0x8013D8E4 | 0x4 | `synthVoiceId` | - |
| 0x2CC8 | 0x8013D8E8 | 0x4 | `synthVoiceMacroId` | - |
| 0x2CCC | 0x8013D8EC | 0x2 | `synthVoiceLoop` | - |
| 0x2CCE | 0x8013D8EE | 0x1 | `synthVoicePbLowerKeyRange` | - |
| 0x2CCF | 0x8013D8EF | 0x1 | `synthVoicePbUpperKeyRange` | - |
| 0x2CD0 | 0x8013D8F0 | 0x4 | `synthVoiceCurPitch` | - |
| 0x2CD4 | 0x8013D8F4 | 0x4 | `synthVoiceVibCurTime` | - |
| 0x2CD8 | 0x8013D8F8 | 0x4 | `synthVoiceVibPeriod` | - |
| 0x2CDC | 0x8013D8FC | 0x4 | `synthVoiceVibCurOffset` | - |
| 0x2CE0 | 0x8013D900 | 0x1 | `synthVoiceVibKeyRange` | - |
| 0x2CE1 | 0x8013D901 | 0xB | `synthVoiceVibCentRange` | - |
| 0x2CEC | 0x8013D90C | 0x4 | `synthVoiceEnvDelta` | - |
| 0x2CF0 | 0x8013D910 | 0x4 | `synthVoiceEnvTarget` | - |
| 0x2CF4 | 0x8013D914 | 0x8 | `synthVoicePortTime` | - |
| 0x2CFC | 0x8013D91C | 0x4 | `synthVoicePortStartPitch` | - |
| 0x2D00 | 0x8013D920 | 0x4 | `synthVoicePortType` | - |
| 0x2D04 | 0x8013D924 | 0x4 | `synthVoicePanTime` | - |
| 0x2D08 | 0x8013D928 | 0x8 | `synthVoicePanTarget` | - |
| 0x2D10 | 0x8013D930 | 0x4 | `synthVoiceEnvTime` | - |
| 0x2D14 | 0x8013D934 | 0x2 | `synthVoicePbLast` | - |
| 0x2D16 | 0x8013D936 | 0x3 | `synthVoiceAllocId` | - |
| 0x2D19 | 0x8013D939 | 0x1 | `synthVoiceBlock` | - |
| 0x2D1A | 0x8013D93A | 0x1 | `synthVoiceVGroup` | - |
| 0x2D1B | 0x8013D93B | 0x1 | `synthVoiceSetupVGroup` | - |
| 0x2D1C | 0x8013D93C | 0x1 | `synthVoiceCurDetune` | - |
| 0x2D1D | 0x8013D93D | 0x1 | `synthVoiceLastNote` | - |
| 0x2D1E | 0x8013D93E | 0xA6 | `synthVoiceCurOutputVolume` | - |
| 0x2DC4 | 0x8013D9E4 | 0x4 | `synthVoiceLfoTime` | - |
| 0x2DC8 | 0x8013D9E8 | 0x4 | `synthVoiceLfoPeriod` | - |
| 0x2DCC | 0x8013D9EC | 0x8 | `synthVoiceLfoValue` | - |
| 0x2DD4 | 0x8013D9F4 | 0x4 | `synthVoiceLfo1Period` | - |
| 0x2DD8 | 0x8013D9F8 | 0x2E08 | `synthVoiceLfo1Value` | - |
| 0x5BE0 | 0x80140800 | 0x8 | `dataFXNum` | - |
| 0x5BE8 | 0x80140808 | 0x4 | `synthInfoPbInfo` | - |
| 0x5BEC | 0x8014080C | 0x1 | `D_main_bss_8014080C` | not used by owner |
| 0x5BED | 0x8014080D | 0x101 | `D_main_bss_8014080D` | not used by owner |
| 0x5CEE | 0x8014090E | 0x102 | `D_main_bss_8014090E` | not used by owner |
| 0x5DF0 | 0x80140A10 | 0x7 | `fx_ctrl` | - |
| 0x5DF7 | 0x80140A17 | 0x3 | `D_main_bss_80140A17` | not used by owner |
| 0x5DFA | 0x80140A1A | 0x36 | `D_main_bss_80140A1A` | not used by owner |
| 0x5E30 | 0x80140A50 | 0x1 | `D_main_bss_80140A50` | not used by owner |
| 0x5E31 | 0x80140A51 | 0x1A | `D_main_bss_80140A51` | not used by owner |
| 0x5E4B | 0x80140A6B | 0x25 | `D_main_bss_80140A6B` | not used by owner |
| 0x5E70 | 0x80140A90 | 0x1 | `D_main_bss_80140A90` | not used by owner |
| 0x5E71 | 0x80140A91 | 0x2 | `D_main_bss_80140A91` | not used by owner |
| 0x5E73 | 0x80140A93 | 0x1 | `D_main_bss_80140A93` | not used by owner |
| 0x5E74 | 0x80140A94 | 0x1 | `D_main_bss_80140A94` | not used by owner |
| 0x5E75 | 0x80140A95 | 0x103B | `D_main_bss_80140A95` | not used by owner |
| 0x6EB0 | 0x80141AD0 | 0x1 | `synthInfoVoiceNum` | streamed_voices_3d_audio |
| 0x6EB1 | 0x80141AD1 | 0x7 | `synthInfoMaxMusic` | - |
| 0x6EB8 | 0x80141AD8 | 0x40 | `synthTrackVolume` | song_sequencer |
| 0x6EF8 | 0x80141B18 | 0x4 | `synthMasterFader` | - |
| 0x6EFC | 0x80141B1C | 0x4 | `synthMasterFaderTarget` | - |
| 0x6F00 | 0x80141B20 | 0x4 | `synthMasterFaderDelta` | - |
| 0x6F04 | 0x80141B24 | 0x4 | `synthMasterFaderTime` | - |
| 0x6F08 | 0x80141B28 | 0x4 | `synthMasterFaderSeqId` | - |
| 0x6F0C | 0x80141B2C | 0x1 | `synthMasterFaderType` | - |
| 0x6F0D | 0x80141B2D | 0x3 | `synthMasterFaderSeqMode` | - |
| 0x6F10 | 0x80141B30 | 0x4 | `synthMasterFaderPauseVol` | - |
| 0x6F14 | 0x80141B34 | 0x4 | `synthMasterFaderPauseTarget` | - |
| 0x6F18 | 0x80141B38 | 0x4 | `synthMasterFaderPauseDelta` | - |
| 0x6F1C | 0x80141B3C | 0x324 | `synthMasterFaderPauseTime` | - |
| 0x7240 | 0x80141E60 | 0x28 | `synthMasterFaderMusicVolume` | - |
| 0x7268 | 0x80141E88 | 0x17C | `synthMasterFaderSfxVolume` | - |
| 0x73E4 | 0x80142004 | 0x14 | `D_main_bss_80142004` | - |
| 0x73F8 | 0x80142018 | 0x20 | `fx_portstate` | - |
| 0x7418 | 0x80142038 | 0x8 | `synthInfoNumSamples` | song_sequencer |
| 0x7420 | 0x80142040 | 0x78 | `midi_lastNote` | - |
| 0x7498 | 0x801420B8 | 0x8 | `D_main_bss_801420B8` | not used by owner |
| 0x74A0 | 0x801420C0 | 0x4 | `dataMacSubTabmem` | - |
| 0x74A4 | 0x801420C4 | 0x4 | `D_main_bss_801420C4` | not used by owner |
| 0x74A8 | 0x801420C8 | 0x1FF8 | `D_main_bss_801420C8` | not used by owner |
| 0x94A0 | 0x801440C0 | 0x8 | `synthInfoMixFrq` | song_sequencer, streamed_voices_3d_audio |
| 0x94A8 | 0x801440C8 | 0x4300 | `midi_ctrl` | - |
| 0xD7A8 | 0x801483C8 | 0x8 | `synthIsMono` | - |
| 0xD7B0 | 0x801483D0 | 0x78 | `midi_portstate` | - |
| 0xD828 | 0x80148448 | 0x8 | `D_main_bss_80148448` | not used by owner |
| 0xD830 | 0x80148450 | 0x4 | `dataLayerTab` | - |
| 0xD834 | 0x80148454 | 0x2 | `D_main_bss_80148454` | not used by owner |
| 0xD836 | 0x80148456 | 0x2 | `D_main_bss_80148456` | not used by owner |
| 0xD838 | 0x80148458 | 0x7F8 | `D_main_bss_80148458` | not used by owner |
| 0xE030 | 0x80148C50 | 0x2 | `dataMacTotal` | - |
| 0xE032 | 0x80148C52 | 0x6 | `D_main_bss_80148C52` | not used by owner |
| 0xE038 | 0x80148C58 | 0x8 | `synthGlobalVariable` | - |
| 0xE040 | 0x80148C60 | 0x7 | `D_main_bss_80148C60` | not used by owner |
| 0xE047 | 0x80148C67 | 0x1 | `D_main_bss_80148C67` | not used by owner |
| 0xE048 | 0x80148C68 | 0x4 | `dataCurveTab` | - |
| 0xE04C | 0x80148C6C | 0x4 | `D_main_bss_80148C6C` | not used by owner |
| 0xE050 | 0x80148C70 | 0x800 | `D_main_bss_80148C70` | not used by owner |

### song_sequencer

`asm/data/main/801499F0.bss.o` 0x0-0x8FE0 (0x801499F0-0x801529D0, 0x8FE0 bytes, 29 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x801499F0 | 0x4 | `seq_next_id` | - |
| 0x4 | 0x801499F4 | 0x4 | `gSeqActivePatternCount` | - |
| 0x8 | 0x801499F8 | 0x4 | `curFadeOutState` | - |
| 0xC | 0x801499FC | 0x4 | `gSeqUsedNoteCount` | - |
| 0x10 | 0x80149A00 | 0x110 | `seqInstance` | - |
| 0x120 | 0x80149B10 | 0x4 | `D_main_bss_80149B10` | not used by owner |
| 0x124 | 0x80149B14 | 0x414 | `D_main_bss_80149B14` | not used by owner |
| 0x538 | 0x80149F28 | 0x998 | `seqInstanceTrackVolGroup` | - |
| 0xED0 | 0x8014A8C0 | 0x1 | `seqInstancePlaying` | - |
| 0xED1 | 0x8014A8C1 | 0x1 | `seqInstanceFree` | - |
| 0xED2 | 0x8014A8C2 | 0x2 | `D_main_bss_8014A8C2` | not used by owner |
| 0xED4 | 0x8014A8C4 | 0x1 | `seqInstanceDefVGroup` | - |
| 0xED5 | 0x8014A8C5 | 0x1 | `D_main_bss_8014A8C5` | not used by owner |
| 0xED6 | 0x8014A8C6 | 0x2 | `D_main_bss_8014A8C6` | not used by owner |
| 0xED8 | 0x8014A8C8 | 0x18 | `seqInstanceSyncCrossInfo` | - |
| 0xEF0 | 0x8014A8E0 | 0x4 | `seqInstanceSyncVol2` | - |
| 0xEF4 | 0x8014A8E4 | 0x4 | `D_main_bss_8014A8E4` | not used by owner |
| 0xEF8 | 0x8014A8E8 | 0x4 | `D_main_bss_8014A8E8` | not used by owner |
| 0xEFC | 0x8014A8EC | 0x2 | `D_main_bss_8014A8EC` | not used by owner |
| 0xEFE | 0x8014A8EE | 0x2 | `seqInstanceSyncFlags` | - |
| 0xF00 | 0x8014A8F0 | 0x4 | `seqInstanceSyncSeqIdPtr` | - |
| 0xF04 | 0x8014A8F4 | 0x68CC | `seqInstanceSyncActive` | - |
| 0x77D0 | 0x801511C0 | 0x4 | `seqNote` | - |
| 0x77D4 | 0x801511C4 | 0x17FC | `D_main_bss_801511C4` | not used by owner |
| 0x8FD0 | 0x801529C0 | 0x4 | `gCurrentSong` | - |
| 0x8FD4 | 0x801529C4 | 0x4 | `noteFree` | - |
| 0x8FD8 | 0x801529C8 | 0x3 | `curSeqId` | - |
| 0x8FDB | 0x801529CB | 0x1 | `curSeqIdByte` | - |
| 0x8FDC | 0x801529CC | 0x4 | `gSeqKeyOffNoteCount` | - |

### snd_file_parsing

`asm/data/main/801499F0.bss.o` 0x8FE0-0x9030 (0x801529D0-0x80152A20, 0x50 bytes, 2 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x801529D0 | 0x40 | `gSndGroupStack` | - |
| 0x40 | 0x80152A10 | 0x10 | `gSndGroupStackDepth` | - |

### streamed_voices_3d_audio

`asm/data/main/801499F0.bss.o` 0x9030-0x9A30 (0x80152A20-0x80153420, 0xA00 bytes, 26 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80152A20 | 0x4 | `streamInfo` | - |
| 0x4 | 0x80152A24 | 0x4 | `streamInfoUpdateFunction` | - |
| 0x8 | 0x80152A28 | 0x4 | `streamInfoBuffer` | - |
| 0xC | 0x80152A2C | 0x4 | `streamInfoSize` | - |
| 0x10 | 0x80152A30 | 0x4 | `streamInfoLast` | - |
| 0x14 | 0x80152A34 | 0x2EC | `streamInfoUser` | - |
| 0x300 | 0x80152D20 | 0x50 | `tmp_em` | - |
| 0x350 | 0x80152D70 | 0x4 | `startGroup` | - |
| 0x354 | 0x80152D74 | 0x4 | `D_main_bss_80152D74` | not used by owner |
| 0x358 | 0x80152D78 | 0x178 | `D_main_bss_80152D78` | not used by owner |
| 0x4D0 | 0x80152EF0 | 0x10 | `startGroupNum` | - |
| 0x4E0 | 0x80152F00 | 0x4 | `startListNum` | - |
| 0x4E4 | 0x80152F04 | 0x4 | `D_main_bss_80152F04` | not used by owner |
| 0x4E8 | 0x80152F08 | 0x4 | `D_main_bss_80152F08` | not used by owner |
| 0x4EC | 0x80152F0C | 0x4 | `D_main_bss_80152F0C` | not used by owner |
| 0x4F0 | 0x80152F10 | 0x4 | `D_main_bss_80152F10` | not used by owner |
| 0x4F4 | 0x80152F14 | 0x4 | `D_main_bss_80152F14` | not used by owner |
| 0x4F8 | 0x80152F18 | 0x368 | `D_main_bss_80152F18` | not used by owner |
| 0x860 | 0x80153280 | 0x10 | `startListNumnum` | - |
| 0x870 | 0x80153290 | 0x4 | `runList` | - |
| 0x874 | 0x80153294 | 0x4 | `D_main_bss_80153294` | not used by owner |
| 0x878 | 0x80153298 | 0x178 | `D_main_bss_80153298` | not used by owner |
| 0x9F0 | 0x80153410 | 0x4 | `runListNum` | - |
| 0x9F4 | 0x80153414 | 0x4 | `s3dEmitterRoot` | - |
| 0x9F8 | 0x80153418 | 0x4 | `s3dListenerRoot` | - |
| 0x9FC | 0x8015341C | 0x4 | `gS3dEmitterCount` | - |

### voice_pool

`asm/data/main/80153420.bss.o` 0x0-0x1270 (0x80153420-0x80154690, 0x1270 bytes, 26 labels)

| Off in file | VRAM | Splat size | Symbol | Other users |
|---|---|---|---|---|
| 0x0 | 0x80153420 | 0x11A0 | `gSpeechStreams` | - |
| 0x11A0 | 0x801545C0 | 0x60 | `gSpeechStreamFramesLeft` | - |
| 0x1200 | 0x80154620 | 0x1 | `gSpeechSlots` | - |
| 0x1201 | 0x80154621 | 0x1 | `gSpeechSlotVol` | - |
| 0x1202 | 0x80154622 | 0x1 | `gSpeechSlotPan` | - |
| 0x1203 | 0x80154623 | 0x1 | `gSpeechSlotSpan` | - |
| 0x1204 | 0x80154624 | 0x4 | `gSpeechSlotPrio` | - |
| 0x1208 | 0x80154628 | 0x4 | `gSpeechSlotSampleRate` | - |
| 0x120C | 0x8015462C | 0x4 | `gSpeechSlotStreamId` | - |
| 0x1210 | 0x80154630 | 0x4 | `gSpeechSlotPcmBuffer` | - |
| 0x1214 | 0x80154634 | 0x4 | `gSpeechSlotPcmBufferSamples` | - |
| 0x1218 | 0x80154638 | 0x1 | `gSpeechSlotStopCountdown` | - |
| 0x1219 | 0x80154639 | 0x3 | `gSpeechSlotFxVol` | - |
| 0x121C | 0x8015463C | 0x4 | `gSpeechSlotSamplesPlayed` | - |
| 0x1220 | 0x80154640 | 0x4 | `gSpeechSlotDuration` | - |
| 0x1224 | 0x80154644 | 0x4 | `gSpeechSlotHandle` | - |
| 0x1228 | 0x80154648 | 0x8 | `gSpeechNextHandle` | - |
| 0x1230 | 0x80154650 | 0x18 | `gSpeechMutexQueue` | - |
| 0x1248 | 0x80154668 | 0x4 | `gSpeechMutexMsg` | - |
| 0x124C | 0x8015466C | 0x4 | `gSpeechServiceStartTime` | - |
| 0x1250 | 0x80154670 | 0x4 | `numSpeechSamples` | - |
| 0x1254 | 0x80154674 | 0x4 | `gSpeechPcmBuffer` | - |
| 0x1258 | 0x80154678 | 0x4 | `gSpeechServiceTime` | - |
| 0x125C | 0x8015467C | 0x4 | `speechSampleOffsets` | - |
| 0x1260 | 0x80154680 | 0x4 | `gSpeechServiceEndTime` | - |
| 0x1264 | 0x80154684 | 0xC | `speechFile` | - |

