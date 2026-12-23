# Source file reports

One report per game source file, written while the game was being decompiled. Each describes the original code in
that file: its structs, what its functions do, and things found out along the way. Much of the text is about getting
the C to compile to the same bytes as the ROM (scores, `OBJECT MATCH`, `INCLUDE_ASM`, permuter runs, compiler dumps,
the "build-check fork", scratch folders under `~/rs64_work/`). That refers to the decomp's matching build and does not
apply to this repository. Read the reports for the structs and behaviour.

A report is named after its source file: `<name>.md` covers `src/<segment>/<name>.c`. The summaries below are the
opening comment of each source file, shortened. Source files without a report are described only by that comment.

## `main`

| Report | Source file | What the file holds |
|---|---|---|
| [`animation_phase_pools.md`](animation_phase_pools.md) | `src/main/animation_phase_pools.c` | Texture animation: the animation phase pool and the eight palette-cycling texture anim slots |
| [`asset_dma_manifest.md`](asset_dma_manifest.md) | `src/main/asset_dma_manifest.c` | Asset loading from the ROM data blob: the asset service worker, the manifests and the eight chunked PI DMA slots |
| [`asset_subchunk_loading.md`](asset_subchunk_loading.md) | `src/main/asset_subchunk_loading.c` | Texture assets read from the data blob and registered in the texture table |
| [`audio_listener_snd_load.md`](audio_listener_snd_load.md) | `src/main/audio_listener_snd_load.c` | Sound data loading, loaded song files and the 3D audio listener |
| [`boot_threads.md`](boot_threads.md) | `src/main/boot_threads.c` | Boot: `rs_main`, the idle and video threads, framebuffer and heap setup, the bootstrap worker |
| [`cheat_codes_crc.md`](cheat_codes_crc.md) | `src/main/cheat_codes_crc.c` | Cheat codes: the CRC-32 hash of a typed code and its lookup table |
| [`controller_input.md`](controller_input.md) | `src/main/controller_input.c` | Per-frame controller input on top of the polled pads: buttons, newly pressed edges, the stick |
| [`controller_si_polling.md`](controller_si_polling.md) | `src/main/controller_si_polling.c` | The serial-interface thread: controller polling and the Rumble Pak motors |
| [`craft_npc_spawning.md`](craft_npc_spawning.md) | `src/main/craft_npc_spawning.c` | Craft shadows and destructible structures |
| [`dat_file_loading.md`](dat_file_loading.md) | `src/main/dat_file_loading.c` | Level DAT file loading and the DAT-item spawn grid |
| [`dat_npc_setup.md`](dat_npc_setup.md) | `src/main/dat_npc_setup.c` | Level DAT items to NPCs: asset loading per subtype, NPC handler spawning, objective conditions |
| [`debris_npcs.md`](debris_npcs.md) | `src/main/debris_npcs.c` | Effect NPCs (debris chunks, shockwaves, ribbon trails) and blinking mesh glows |
| [`debug_text.md`](debug_text.md) | `src/main/debug_text.c` | The debug text overlay and its bitmap font |
| [`display_list_builder.md`](display_list_builder.md) | `src/main/display_list_builder.c` | The renderer's display list builder: chunk lists, vertex cache, face buckets, scene graph walk, gfx task submission |
| [`effect_objects.md`](effect_objects.md) | `src/main/effect_objects.c` | Player cameras and the scene view slots |
| [`explosion_effects.md`](explosion_effects.md) | `src/main/explosion_effects.c` | Explosion, debris, water spray and wake effects, and the power generator NPC |
| [`font_and_player_anim.md`](font_and_player_anim.md) | `src/main/font_and_player_anim.c` | Fonts and text layout, text cross-fades and typewriter text |
| [`game_settings_save.md`](game_settings_save.md) | `src/main/game_settings_save.c` | Game settings and save data: loading at boot, accounts, unlock and cheat flags, persisting |
| [`grid_cell_cache.md`](grid_cell_cache.md) | `src/main/grid_cell_cache.c` | The pool of terrain grid cells and the streamed terrain texture cache |
| [`grid_cell_mesh.md`](grid_cell_mesh.md) | `src/main/grid_cell_mesh.c` | Terrain vertex normals and lighting for the visible grid cells |
| [`grid_layer.md`](grid_layer.md) | `src/main/grid_layer.c` | The animated water surface and animated terrain textures |
| [`guided_effect_npcs.md`](guided_effect_npcs.md) | `src/main/guided_effect_npcs.c` | Guided weapon effects (missiles, torpedoes) |
| [`heavy_mech_effects.md`](heavy_mech_effects.md) | `src/main/heavy_mech_effects.c` | Detached mesh parts that fly off and bounce on the terrain |
| [`image_downscale.md`](image_downscale.md) | `src/main/image_downscale.c` | Halves an RGB888 texture in place with a 2x2 box filter |
| [`level_config.md`](level_config.md) | `src/main/level_config.c` | Per-level settings (`gLevelConfigTable`); the report also covers `main/080E0` and `main/controller_input` |
| [`main_game_loop.md`](main_game_loop.md) | `src/main/main_game_loop.c` | The game's outer loop: menus, cinematics and missions, each in its overlay |
| [`main_heap.md`](main_heap.md) | `src/main/main_heap.c` | The game heap (`rs_malloc` / `rs_free`) and its three block lists |
| [`math_vec_trig.md`](math_vec_trig.md) | `src/main/math_vec_trig.c` | Vector, matrix and quaternion math, approximate trig, the view-frustum test |
| [`matrix_frame_math.md`](matrix_frame_math.md) | `src/main/matrix_frame_math.c` | Conversions between `Mat4x3` matrices, frames and Euler angles |
| [`mesh_objects.md`](mesh_objects.md) | `src/main/mesh_objects.c` | HOB/HMT model objects and their mesh instances |
| [`model_animation.md`](model_animation.md) | `src/main/model_animation.c` | Keyframed model animation slots |
| [`model_projection_helpers.md`](model_projection_helpers.md) | `src/main/model_projection_helpers.c` | Small model and path helpers: spline placement, bounding box projection, easing |
| [`musyx_synth.md`](musyx_synth.md) | `src/main/musyx_synth.c` | The MusyX synth core: data tables, voice allocator, sound macro interpreter, the `snd*` API |
| [`npc_cues_emitters.md`](npc_cues_emitters.md) | `src/main/npc_cues_emitters.c` | Weapon cues: the shots spawned as NPCs, weapon asset loading, collision queries |
| [`npc_slots.md`](npc_slots.md) | `src/main/npc_slots.c` | The NPC slot system: slot pool, category and reference chains, message dispatch |
| [`npc_spawn_groups.md`](npc_spawn_groups.md) | `src/main/npc_spawn_groups.c` | Particle emitters and the particle pool |
| [`object_collision.md`](object_collision.md) | `src/main/object_collision.c` | Segment-against-object collision for mesh instances |
| [`periodic_callback.md`](periodic_callback.md) | `src/main/periodic_callback.c` | A timer-driven callback thread |
| [`pi_dma_worker.md`](pi_dma_worker.md) | `src/main/pi_dma_worker.c` | The PI DMA worker thread and its request ring |
| [`player_struct_init.md`](player_struct_init.md) | `src/main/player_struct_init.c` | Resets the player structs at mission start |
| [`random_effect_npcs.md`](random_effect_npcs.md) | `src/main/random_effect_npcs.c` | Small sprite effects spawned as NPCs: explosion flashes, ion explosions, smoke puffs |
| [`render_mode_profiler.md`](render_mode_profiler.md) | `src/main/render_mode_profiler.c` | Material render modes and the frame profiler bars |
| [`resource_tracking.md`](resource_tracking.md) | `src/main/resource_tracking.c` | Craft environment mapping and engine flicker |
| [`rs_heap_blocks.md`](rs_heap_blocks.md) | `src/main/rs_heap_blocks.c` | A second, simple heap: a linked list of blocks in one buffer |
| [`save_eeprom_pak.md`](save_eeprom_pak.md) | `src/main/save_eeprom_pak.c` | Save storage: checksummed records on the cartridge EEPROM or a Controller Pak |
| [`scene_bss_clear.md`](scene_bss_clear.md) | `src/main/scene_bss_clear.c` | Lends the unused memory after the loaded overlay to the heap |
| [`service_workers.md`](service_workers.md) | `src/main/service_workers.c` | Service workers: game threads that each own a message queue |
| [`shield_ripple_npcs.md`](shield_ripple_npcs.md) | `src/main/shield_ripple_npcs.c` | Shields: rippling meshes lit by moving ripples |
| [`sky.md`](sky.md) | `src/main/sky.c` | The level sky, run as an NPC: dome sectors, horizon bands, sun or moon, cloud layers |
| [`snd_file_parsing.md`](snd_file_parsing.md) | `src/main/snd_file_parsing.c` | The MusyX sound-group stack and song start |
| [`song_sequencer.md`](song_sequencer.md) | `src/main/song_sequencer.c` | The MusyX song sequencer |
| [`speech_playback.md`](speech_playback.md) | `src/main/speech_playback.c` | Speech playback: the clip queue and the eight streamed voice slots |
| [`streamed_voices_3d_audio.md`](streamed_voices_3d_audio.md) | `src/main/streamed_voices_3d_audio.c` | MusyX sample streams and 3D sound (emitters and listeners) |
| [`string_utils.md`](string_utils.md) | `src/main/string_utils.c` | The game's own C string helpers (`rs_str*`, `rs_memset`) |
| [`terrain_grid_raster.md`](terrain_grid_raster.md) | `src/main/terrain_grid_raster.c` | Level terrain: loading the HMP height map and picking the grid cells to draw each frame |
| [`terrain_sampling.md`](terrain_sampling.md) | `src/main/terrain_sampling.c` | Terrain queries on the level HMP grid: height, surface normal, raycast |
| [`text_files.md`](text_files.md) | `src/main/text_files.c` | Language text files (`front_TXT`, `game_TXT`, `voice_TXT`): loading and unmasking |
| [`texture_loader.md`](texture_loader.md) | `src/main/texture_loader.c` | Texture memory and the material render-state cache |
| [`video_scheduler.md`](video_scheduler.md) | `src/main/video_scheduler.c` | Video and RSP scheduling: the VI retrace, SP task scheduler and DP interrupt threads |
| [`voice_decode.md`](voice_decode.md) | `src/main/voice_decode.c` | The GSM 06.10 full-rate speech decoder |
| [`voice_pool.md`](voice_pool.md) | `src/main/voice_pool.c` | GSM-compressed speech streams fed from the speech file and played through MusyX streams |
| [`voice_subtitles.md`](voice_subtitles.md) | `src/main/voice_subtitles.c` | Voice subtitles: the `voice_TXT` line for the speech clip that is playing |
| [`world_devastator.md`](world_devastator.md) | `src/main/world_devastator.c` | The World Devastator and the NPCs mounted on it |

## `menu_overlay`

| Report | Source file | What the file holds |
|---|---|---|
| [`bridge_level_select.md`](bridge_level_select.md) | `src/menu_overlay/bridge_level_select.c` | The bridge level select screen |
| [`format_text_elements.md`](format_text_elements.md) | `src/menu_overlay/format_text_elements.c` | Menu texture contexts, backdrop JPEG decoding, the screen fade and drop shadows |
| [`hangar_scene.md`](hangar_scene.md) | `src/menu_overlay/hangar_scene.c` | The hangar craft-selection scene |
| [`intro_crawl.md`](intro_crawl.md) | `src/menu_overlay/intro_crawl.c` | The mission intro crawl |
| [`jfif_handling.md`](jfif_handling.md) | `src/menu_overlay/jfif_handling.c` | The baseline JFIF (JPEG) decoder for the menu backdrops |
| [`medals_and_rank.md`](medals_and_rank.md) | `src/menu_overlay/medals_and_rank.c` | Medals and pilot rank |
| [`menu_init_and_unlocks.md`](menu_init_and_unlocks.md) | `src/menu_overlay/menu_init_and_unlocks.c` | Menu overlay entry, the front-end screen loop, and craft and level unlock rules |
| [`menu_screens.md`](menu_screens.md) | `src/menu_overlay/menu_screens.c` | The front-end screens: legal screen, main menu and its sub-screens, results, Concert Hall, credits |
| [`menu_voice_lines.md`](menu_voice_lines.md) | `src/menu_overlay/menu_voice_lines.c` | Menu voice lines: a list of speech clips played one after another |

## `mission_overlay`

| Report | Source file | What the file holds |
|---|---|---|
| [`attached_sound_emitter.md`](attached_sound_emitter.md) | `src/mission_overlay/attached_sound_emitter.c` | A 3D sound emitter that follows an NPC |
| [`cockpit_model.md`](cockpit_model.md) | `src/mission_overlay/cockpit_model.c` | The cockpit model NPC |
| [`craft_animation_slots.md`](craft_animation_slots.md) | `src/mission_overlay/craft_animation_slots.c` | Engine effects of the player craft: trails and engine glow |
| [`dat_event_triggers.md`](dat_event_triggers.md) | `src/mission_overlay/dat_event_triggers.c` | DAT trigger zones |
| [`dat_item_helpers.md`](dat_item_helpers.md) | `src/mission_overlay/dat_item_helpers.c` | Small helpers the level scripts call on DAT items named by string |
| [`hud_and_pause_menu.md`](hud_and_pause_menu.md) | `src/mission_overlay/hud_and_pause_menu.c` | The in-mission HUD and the pause menu |
| [`hud_targeting.md`](hud_targeting.md) | `src/mission_overlay/hud_targeting.c` | The targeting HUD and secondary weapons of the player craft |
| [`input_and_demo_playback.md`](input_and_demo_playback.md) | `src/mission_overlay/input_and_demo_playback.c` | Controller input, controller bindings and demo playback |
| [`lv_0.md`](lv_0.md) | `src/mission_overlay/level_objective_handling/lv_0.c` | The objective script for level 0, Ambush at Mos Eisley |
| [`mission_flow.md`](mission_flow.md) | `src/mission_overlay/mission_flow.c` | One mission, from set-up to teardown: the frame loop, event handlers and mission modes |
| [`music_zones.md`](music_zones.md) | `src/mission_overlay/music_zones.c` | Music zones |
| [`npc_actor_helpers.md`](npc_actor_helpers.md) | `src/mission_overlay/npc_actor_helpers.c` | Helpers shared by the armed NPC actors: targeting, guns, health |
| [`npc_at_at.md`](npc_at_at.md) | `src/mission_overlay/npc_at_at.c` | The AT-AT walker NPC |
| [`npc_at_pt.md`](npc_at_pt.md) | `src/mission_overlay/npc_at_pt.c` | The AT-PT walker NPC |
| [`npc_at_st.md`](npc_at_st.md) | `src/mission_overlay/npc_at_st.c` | The AT-ST walker, as an NPC and as the player-driven craft |
| [`npc_dat_item_actor.md`](npc_dat_item_actor.md) | `src/mission_overlay/npc_dat_item_actor.c` | The spawner NPC for a level DAT item |
| [`npc_debris_field.md`](npc_debris_field.md) | `src/mission_overlay/npc_debris_field.c` | The NPC handler for level DAT items of type 0x21: a static object with two hit-point pools |
| [`npc_ground_transport.md`](npc_ground_transport.md) | `src/mission_overlay/npc_ground_transport.c` | The ground transport NPC |
| [`npc_ground_troops.md`](npc_ground_troops.md) | `src/mission_overlay/npc_ground_troops.c` | Ground troop NPCs: stormtrooper, rebel pilot, civilian, black soldier |
| [`npc_phased_destruction.md`](npc_phased_destruction.md) | `src/mission_overlay/npc_phased_destruction.c` | The NPC handler for level DAT items of type 70: a craft with one of five variants |
| [`npc_power_up.md`](npc_power_up.md) | `src/mission_overlay/npc_power_up.c` | The power-up pickup NPC |
| [`npc_probe_droid.md`](npc_probe_droid.md) | `src/mission_overlay/npc_probe_droid.c` | The probe droid NPC |
| [`npc_radar_dish.md`](npc_radar_dish.md) | `src/mission_overlay/npc_radar_dish.c` | The radar dish NPC |
| [`npc_shuttle.md`](npc_shuttle.md) | `src/mission_overlay/npc_shuttle.c` | Shuttle NPCs |
| [`npc_static_structure.md`](npc_static_structure.md) | `src/mission_overlay/npc_static_structure.c` | The static-structure NPC handler |
| [`npc_tank_droid.md`](npc_tank_droid.md) | `src/mission_overlay/npc_tank_droid.c` | The tank droid NPC |
| [`npc_train_car.md`](npc_train_car.md) | `src/mission_overlay/npc_train_car.c` | The train car NPC |
| [`npc_turret.md`](npc_turret.md) | `src/mission_overlay/npc_turret.c` | Turret NPCs |
| [`npc_water_craft.md`](npc_water_craft.md) | `src/mission_overlay/npc_water_craft.c` | Water craft NPCs: the assault boat and the waveskimmer |
| [`npc_wingman.md`](npc_wingman.md) | `src/mission_overlay/npc_wingman.c` | The allied wingmen, and the TIE variants placed as level NPCs |
| [`object_context_pool.md`](object_context_pool.md) | `src/mission_overlay/object_context_pool.c` | The pooled object allocator for mission objects |
| [`object_orientation_steering.md`](object_orientation_steering.md) | `src/mission_overlay/object_orientation_steering.c` | Player craft collision response |
| [`objective_tracking.md`](objective_tracking.md) | `src/mission_overlay/objective_tracking.c` | Mission objective state and the per-level dispatch |
| [`player_awing.md`](player_awing.md) | `src/mission_overlay/player_awing.c` | The A-wing player craft, and the lock-on search every craft uses |
| [`player_craft_physics.md`](player_craft_physics.md) | `src/mission_overlay/player_craft_physics.c` | Player craft physics shared by every player craft file |
| [`player_falcon.md`](player_falcon.md) | `src/mission_overlay/player_falcon.c` | The Millennium Falcon player craft |
| [`player_naboo_starfighter.md`](player_naboo_starfighter.md) | `src/mission_overlay/player_naboo_starfighter.c` | The player's Naboo starfighter |
| [`player_snow_speeder.md`](player_snow_speeder.md) | `src/mission_overlay/player_snow_speeder.c` | The player's snowspeeder |
| [`player_t16.md`](player_t16.md) | `src/mission_overlay/player_t16.c` | The T-16 Skyhopper player craft |
| [`player_tie_interceptor.md`](player_tie_interceptor.md) | `src/mission_overlay/player_tie_interceptor.c` | The player's TIE interceptor |
| [`player_vwing.md`](player_vwing.md) | `src/mission_overlay/player_vwing.c` | The V-wing player craft |
| [`player_xwing.md`](player_xwing.md) | `src/mission_overlay/player_xwing.c` | The X-wing player craft |
| [`player_ywing.md`](player_ywing.md) | `src/mission_overlay/player_ywing.c` | The Y-wing player craft |
| [`radar_display.md`](radar_display.md) | `src/mission_overlay/radar_display.c` | The radar |
| [`scripted_actor_effects.md`](scripted_actor_effects.md) | `src/mission_overlay/scripted_actor_effects.c` | Scripted movement for mission actors |
| [`song_slots_cues.md`](song_slots_cues.md) | `src/mission_overlay/song_slots_cues.c` | The music director: which song plays when |
| [`tow_cable.md`](tow_cable.md) | `src/mission_overlay/tow_cable.c` | The snowspeeder tow cable |
| [`vector_angle_helpers.md`](vector_angle_helpers.md) | `src/mission_overlay/vector_angle_helpers.c` | Euler-angle and small vector helpers for the mission overlay |

## `cinematic_overlay`

| Report | Source file | What the file holds |
|---|---|---|
| [`cutscene_player.md`](cutscene_player.md) | `src/cinematic_overlay/cutscene_player.c` | The cutscene player |

## Other

| Report | Source file | What the report holds |
|---|---|---|
| [`94A80.md`](94A80.md) | none (`main/94A80`, hand-written assembly) | The MusyX audio math helpers, and why they are hand-written assembly |
| [`main_bss_split.md`](main_bss_split.md) | none | Which C file owns which byte range of `main`'s bss, with every owner's symbols in order |
