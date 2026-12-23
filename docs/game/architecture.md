# Code architecture of the game

How the original game's code is laid out: the ROM and memory map, the systems in the `main` segment, the three
overlays and the assets. The source files named here are under `src/<segment>/`; each has a report in
[`source_files/`](source_files/README.md).

## ROM and memory map

| ROM range | Segment | RAM (vram) | Contents |
|---|---|---|---|
| `0x000000` | header | | ROM header |
| `0x000040` | boot | `0xA4000040` | IPL3 boot code |
| `0x001000` | entry | `0x80000400` | entry point |
| `0x001040`-`0x0A5D30` | **main** | `0x80000440` | The resident code: engine, game systems, audio, zlib and libultra |
| `0x0A5D30`-`0x10C2D0` | **mission_overlay** | `0x800A5130` | In-mission gameplay |
| `0x10C2D0`-`0x1346C0` | **menu_overlay** | `0x800A5130` | Front end: menus, hangar, craft select, intro crawl |
| `0x137580`-`0x142D90` | **cinematic_overlay** | `0x800A5130` | Cutscene playback |
| `0x144340`-`0x1000000` | the data blob | | All assets (see [`data_blob`](data_blob/data_blob.md)) |
| | main bss | `0x8010D200`, size `0x47490` | Main segment's zero-initialised data |

The three overlays share one region of RAM directly after `main` (splat's `exclusive_ram_id: 800A5130_overlay`).
Only one is loaded at a time. `loadOverlay` in `main/overlay_loading` DMAs the requested overlay (0 = mission, 1 = menu,
2 = cinematic) from ROM and clears its bss, using the `*_BASEROM_START` / `*_ROM_SIZE` / `*_BSS_*` symbols from
`provisional.ld`. Overlay code calls into `main` freely. `main` calls overlay code through function pointers, for
example the NPC update functions that `setupNpcUpdateFunctions` (`0x800653B4`) installs, and the per-level objective
tables.

## Systems in `main`

`main` is laid out roughly by subsystem. Many files mix several jobs, so the table groups them by what they do.
Names describe behaviour, not the original source names, except where the code is a known SDK (libultra, zlib,
Factor 5's MusyX, the IJG JPEG decoder, GSM 06.10), which keeps the SDK's names. The naming waves of 2026-12-06/07
(the decomp repository's `docs/HISTORY.md`) named nearly every global, function, parameter and header field; every
`.c` file opens with a comment saying what it does. A few file names are older than that and say less than the file's
top comment.

`192E0`, `8F970` and `080E0` are blocks of hand-written assembly. They have no `.c` file in `src/main/`; see
[`hand_written_asm`](hand_written_asm/hand_written_asm.md).

| Area | Files (examples) | What is there |
|---|---|---|
| Boot, threads, video | `overlay_loading`, `boot_threads`, `vi_mode_timing`, `video_scheduler`, `main_game_loop` | Overlay loading, idle and video threads, VI mode, the retrace and SP task scheduler threads, frame sync, `mainGameLoop` |
| Memory and DMA | `main_heap`, `asset_dma_manifest`, `pi_dma_worker`, `service_workers`, `display_list_builder` (part) | The game's heap allocator, the eight DMA "slots" that stream data from ROM in chunks, the PI DMA worker, a registry of service threads |
| Assets | `asset_dma_manifest`, `dat_file_loading`, `asset_subchunk_loading`, `text_files`, `mesh_objects`, `resource_tracking`, `texture_loader` | Finding entries in the data blob manifest, loading and relocating assets, DAT level files, HMT textures and HOB models, text files, images, the texture lookup tables |
| Rendering | `display_list_builder` (gcc 2.7.2 `-O3`), `192E0` (asm), `math_vec_trig`, `matrix_frame_math`, `vec3_matrix_utils` | Scene graph nodes, mesh and material display lists, scene lights, the vertex cache, matrix and vector math, fast sin/atan approximations |
| Terrain and grid | `terrain_grid_raster`, `grid_layer`, `grid_cell_cache`, `grid_cell_mesh` | The HMP height-map tile grid: streaming grid cells by distance, LOD, triangle scan conversion |
| NPCs and objects | `npc_slots`, `npc_spawn_groups`, `sky`, `lookup_tables_asset_load`, `craft_npc_spawning`, `world_devastator`, `heavy_mech_effects`, `debris_npcs` | NPC slot allocation and dispatch, particle pools, lookup tables of display objects, craft records, specific NPC behaviours (vortex, shield generator, water spray) |
| Players and crafts | `effect_objects`, `player_struct_init`, `font_and_player_anim`, `level_config`, `craft_npc_spawning` | Player and vehicle state, character and craft animation channels, fonts and texture sets |
| Animation | `animation_phase_pools`, `model_animation`, `model_projection_helpers` | Animation phase pools, texture animation, model animation slots, easing helpers |
| Input | `controller_si_polling`, `controller_input`, `cheat_codes_crc` | Controller polling, the Rumble Pak, button state, cheat code entry (CRC32 based) |
| Save data | `save_eeprom_pak`, `game_settings_save` | Controller Pak, settings, high scores, account unlocks |
| Audio (MusyX) | `audio_listener_snd_load`, `speech_playback`, `musyx_synth`, `8F970` (asm), `song_sequencer`, `snd_file_parsing`, `streamed_voices_3d_audio`, `voice_pool`, `voice_decode` | Factor 5's MusyX engine: synth voices, the sound macro interpreter, the song sequencer, 3D emitters and the listener; speech streamed from ROM and decoded with GSM 06.10 (`voice_decode`), and voice subtitles (`voice_subtitles`) |
| Debug | `render_mode_profiler`, `debug_text` | A profiler bar overlay and a debug text renderer |
| Libraries | `string_utils`, `080E0`, `src/zlib/` | `rs_str*` string helpers, integer and float helpers, zlib inflate |

## `mission_overlay`: in-level gameplay

Flight physics (`player_craft_physics` and one file per player craft, `player_xwing` to `player_naboo_starfighter`),
weapons and secondary weapons, targeting and turning (`npc_actor_helpers`), the HUD and radar (`hud_and_pause_menu`,
`radar_display`, `hud_targeting`), controller input and demo playback (`input_and_demo_playback`), the NPC types
(`npc_*`), in-level music cues and music zones (`song_slots_cues`, `music_zones`), mission flow and cleanup
(`mission_flow`: a mode plus event-request bits), and mission objectives. Each level has its own objective script in
`level_objective_handling/lv_*.c` (`lv_0` Mos Eisley to `lv_k` the AT-ST level; functions `lvN_*`, globals
`gLv<N>*`), reached through the per-level `LevelObjectiveScript` table (see
[`mission_objectives`](mission_objectives/mission_objectives.md), which lists the level of each file and how to read a
script).

## `menu_overlay`: the front end

The hangar and craft select (`hangar_scene`), the bridge level select (`bridge_level_select`), the menu screens
(`menu_screens`: main menu, settings, save slots and the letter wheel, the concert hall, credits, mission results), the
per-screen boot configs, unlocks and the level chooser (`menu_init_and_unlocks`), medals and rank (`medals_and_rank`),
the backdrop JPEG decode worker, screen fade and drop shadows (`format_text_elements`), the JFIF image decoder
(`jfif_handling`, with IJG names), and the mission intro crawl (`intro_crawl`). [`menus`](menus/menus.md) describes
them.

## `cinematic_overlay`: cutscenes

One file, `cutscene_player`: loading a cutscene file, spawning its objects, the per-frame loop, the X-wing wing moves,
particle emitters and the cutscene audio, plus two special cutscenes, the boot logos and the ending with its medal
tier. Cutscene files are described in [`cutscenses`](cutscenses/cutscenes.md).

## Assets

All assets are in one blob that the game reads through a manifest. It holds level DAT files (object placement and
level data), HMP height maps, HMT textures, HOB models, text, images, songs, and the `*_SND` sound banks. Many
entries are zlib-compressed, which is why zlib is in the game. The formats are documented in the topic folders listed
in [`README.md`](README.md); most of them match the PC version that [ReRogue](https://github.com/dpethes/rerogue)
describes.

## Notes on zlib

The game contains the **inflate** half of zlib only. It decompresses assets and never needs to compress anything.
It is in `src/zlib/`.

Which zlib release it came from is still unclear, because parts of the code point to different versions:

- `inflate_trees_free` has two `while` loops, as in zlib 0.99. Version 0.93 has one. So it can't be earlier
  than 0.99.
- `zcalloc` lacks an `if` statement that zlib 0.99 added. So it can't be later than 0.95.
- `inflate_blocks_reset` has been inlined heavily: there are far fewer calls to it than the zlib source would
  produce.
- The version string in the ROM, which `inflateInit2_` checks the caller's against, is `"f5"` rather than a zlib
  version number. Factor 5 seems to have kept its own copy.
