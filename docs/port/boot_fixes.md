# Thor port: boot fixes

What the native build needed, beyond milestone 1's patches, to boot headless from the user's ROM through the main
loop, the first 32 frames and the save-data load (milestone 2a). Until the simplify plan's Task A1 (2026-12-20) every
game-code fix was a patch in `port/patches/`; A1 baked the patches into `src/` and `include/`, where game code is now
edited in place. Line numbers are in the unpatched `src/` as of each milestone.

This file is a record: "found and not fixed", "deferred" and "known gaps" lists below were true when written.
What is still open today is in [`../ISSUES.md`](../ISSUES.md).

The RDRAM arena (32 MiB; 8 MiB in milestone 2a) sits at `0x10000000` (`port/src/rdram.c`), so its addresses fit in 31 bits
and survive the game's `s32`/`u32` storage unchanged. Everything else in the low 4 GiB is reserved with no access, so a
pointer to a global, a `malloc` block or a stack that is cut to 32 bits faults at once. Most fixes below are such
pointers.

## Game code (patches)

| File | Line | What | Why |
|---|---|---|---|
| `src/main/boot_threads.c` | 69-110 | `partitionFramebufferMemory` and its callers keep addresses in `intptr_t`; RAM top is the arena end (or arena base + 4 MiB on the 4 MiB path); `mainBssEnd` returns the arena base | the N64 heap and framebuffers start after the game's bss in RDRAM; natively they live in the arena |
| `src/main/boot_threads.c` | 294, 329 | `initVideoBootWrapper` and `advanceVideoFrame` take `&gVideoBufferAddresses[0]` and `[6]` as `uintptr_t` | those two are addresses of game globals, cut to 32 bits by the `(s32)` casts |
| `include/main/display_list_builder.h`, `src/main/display_list_builder.c` | 93-94; 4116, 4145 | the same two parameters are `uintptr_t` in the prototypes and definitions | as above |
| `src/main/display_list_builder.c` | 3996-3997 | `initRenderSubsystem` reads the two matrix-buffer addresses as 32-bit words | `gVideoBufferAddresses` holds 32-bit arena addresses, read through a `Gfx **` |
| `src/main/main_heap.c` | throughout | pointer arithmetic through `(uintptr_t)` instead of `(u32)` | `(u32)` cuts a pointer before it is added to |
| `src/main/service_workers.c` | 26-60 | message and worker sizes use `sizeof`; the stack top and message buffer are computed in `uintptr_t` | the original sizes assume 4-byte pointers |
| `src/main/asset_dma_manifest.c` | 160-240 | swap the data block headers, block header and manifest entries to host order after DMA; read the headers from cart addresses `0xB0144340`/`0xB0144380` directly | the ROM is big-endian; the placeholders for the two linker symbols are not ROM addresses |
| `include/main/asset_dma_manifest.h` | 70 | `AssetRequest.loadState` is `uintptr_t[11]` | `struct asset_load` overlays it with pointers, which overran the `u32` area |
| `src/main/asset_dma_manifest.c` | 314, 730-744 | `asset_req.handle` is `intptr_t`; `svc_reply` and `svc_request` follow the native `ServiceMessage` layout | both view a `ServiceMessage` at its 32-bit offsets |
| `src/main/display_list_builder.c` | 1046 | `OS_CLOCK_RATE_LO` is the low word of `osClockRate` as a value | it read word 1 of the `u64`, the low word only on a big-endian host; natively it divided by 0 |
| `src/main/asset_dma_manifest.c` | 397 | `odd` is bit 0 of `req->size` | it read byte `0xB`, the low byte of `size` only on the N64 layout |
| `src/main/asset_dma_manifest.c` | 626 | the heap test reads byte 2 of `memoryConfig.dlPoolSize` as a value | it read byte `0x31` of `game_config`, which moves when pointers are 8 bytes and the host is little-endian |
| `src/main/game_settings_save.c` | 394 | the mono flag is bit 7 of `unlockAndSettingsFlags[1]` | it read byte `0x13`, that word's low byte only on a big-endian host |
| `src/main/display_list_builder.c` | 3720-3723 | the projection depth scale and offset decode elements 10 and 14 from their matrix words | `struct MtxHalves` reads them as big-endian half-words |
| `src/main/boot_threads.c` | 322 | `applyVideoConfig` rebuilds the main heap from the arena base | it started the heap at a global plus the low 32 bits of a placeholder's address |
| `src/main/scene_bss_clear.c` | 24 | `addOverlayGapToHeap` sets no gap heap | the gap between the overlay region and the heap exists only in the N64 memory map; the placeholders gave a host-address difference as its size |
| `src/main/overlay_loading.c` | 87 | `loadOverlay` skips `processOverlayDmaStruct` | overlay code and data are linked into the executable and their bss starts zeroed |
| `src/main/main_game_loop.c`, `src/main/game_settings_save.c` | 75; 116, 127 | `rs64_milestone("main_loop")`, `("first_frame")`, `("save_loaded")` | boot progress for `--exit-at` and the `boot_headless` test |
| `src/main/musyx_synth.c` | `SynthVoice`, `UnkChannelVoice`, `UnkSynthVoice`, `SdirTabRef` | the voice-id list pointer, macro step pointer, trap pointers and sample header pointer are 32-bit; the voice-id list is in the low block (2b Task 7) | the voice views of the 0x17C-byte pool and the 12-byte sample directory entries moved with 8-byte pointers; the first real synth frame crashed in `macHandleActive` |
| `src/main/musyx_synth.c` | `mcmdAddKey`, `mcmdStartSample` | the note for the pitch maths is `(u8)curNote` (2b Task 7) | they read byte 1 of the `u16`, the low byte only on a big-endian host; notes were 0 and 1 |
| `src/main/musyx_synth.c` | `sndIsIdle` | calls `osYieldThread` while a voice is active (2b Task 7) | the game busy-waits on it; natively the retrace thread that ends the voices never ran |

### Milestone 2c: to the legal screen

| File | Line | What | Why |
|---|---|---|---|
| `src/menu_overlay/menu_init_and_unlocks.c` | 144 | `menuOverlayInit` adds the mode table address as `uintptr_t` | `(u32)modeTable` cut a global's address to 32 bits |
| `src/main/boot_threads.c` | 310 | `applyVideoConfig`'s framebuffer branch also rebuilds the main heap from the arena base | it started the heap at a global plus the N64 bss size |
| `src/menu_overlay/format_text_elements.c` | 377 | `allocBlankTextureContext` names its texture in a writable array | it wrote a letter into the string literal `"P____"`, which is read-only natively |
| `src/main/display_list_builder.c` | 3476 | `SubtitleNode`'s second word is pointer-sized | it views a `ui_element`, whose second field is a pointer |
| `src/menu_overlay/menu_screens.c` | 164 | `MenuCameraSetup`'s `scene`, `lights`, `late` and `early` are `intptr_t`, and the 14 stores into them cast to `intptr_t` | they held pointers in `s32` fields, which `setupCameraMatrices` reads as pointers |
| `src/main/asset_subchunk_loading.c` | 46, 120, 211 | the three full-header image loaders rebuild the file with `rs64_image_file_replace` / `rs64_image_single_replace` and drop their offset adding | the files are big-endian, and their `texture_entry` holds 32-bit offsets where the native struct holds 8-byte pointers |
| `src/main/debug_text.c`, `src/main/font_and_player_anim.c`, `src/menu_overlay/format_text_elements.c` | 159, 168; 411; 291 | partial-header images are swapped in place with `rs64_image_fix_partial`; the debug font reads its flags as the high byte of `flags_type` | the 12-byte header is big-endian; its byte view of `flags_type` is the other byte on a little-endian host |
| `include/main/asset_dma_manifest.h` | 41 | `ServiceMessage.flagtype.as_struct` puts `type` before `flag` | the asset worker reads the request type from the second byte of the flag word, which is the other byte on a little-endian host; every read and close request fell through to the open branch and no asset data arrived |
| `src/main/save_eeprom_pak.c` | 374 | `initSaveData` swaps the save description record after copying it | the record is big-endian data from the blob |
| `src/main/text_files.c` | 41, 48, 63 | `loadTxtFile` swaps the header, the string offset table and the voice offset table after reading them | text files are big-endian |
| `src/main/mesh_objects.c` | 170-190 | `load_hmt_and_hob` rebuilds the HMT with `rs64_hmt_load` and drops its offset adding | the HMT is big-endian, and its texture section and `texture_entry` hold 32-bit file offsets where the native structs hold pointers |
| `include/hob.h` | 26, 67, 91, 100, 108 | `meshdef1.sourceMesh`, `meshdef1_prelude.meshdef1_offsets_mostly`, `object_entry.offs.hdr.namedEntryTables` and `header_end_offset` are `uintptr_t`; `face.material.as_pair` puts `unk0A` first | they hold pointers once loaded; the game writes the material as `index << 16` and reads it through the halfword view, which is the other half on a little-endian host |
| `src/main/mesh_objects.c` | 205-260, 1076-1150 | `load_hmt_and_hob` rebuilds the HOB with `rs64_hob_load`; `meshdef1_offset_convert` and `meshdef0_offset_convert` keep only the flags, the material remap and the node matrices | the HOB is big-endian and every link in it is a 32-bit file offset |
| `src/main/mesh_objects.c` | 421, 521-543 | instance sizes and the mesh offset inside an instance come from `sizeof` / `offsetof` | the code used the N64 sizes `0x4C`, `0x5C` and `0x58` |
| `src/menu_overlay/menu_screens.c` | 2078 | `drawTitleTrademarks` calls `rs64_milestone("title_screen")` the first time it draws the title | boot progress for `--exit-at` |

## Port code

| File | What | Why |
|---|---|---|
| `port/src/rdram.c` | the arena at `0x10000000`, the low-memory guard (it warns about any mapping that, cut to 32 bits, lands in the arena), a crash handler on its own signal stack (signal, address, pc, backtrace) | see above; WSL has no debugger |
| `port/src/byteswap.c` | `rs64_swap32`, `rs64_swap16`, `rs64_swap_manifest_entries` | byte order of ROM data after DMA |
| `port/src/hand_asm.c` | `swizzleTextureRowsToTmem` in C | hand-written assembly; the debug font textures need it |
| `build/native/port_include/PR/gbi.h` | generated from ultralib's with `Mtx_t` as `int[4][4]` | a native `Mtx` must be 64 bytes, the 16 words the game steps through its matrix pool by |
| `port/src/os/gu.c` | `guPerspective`, `guScale`, `guMtxCatL` | the boot frames set up a camera; the plan had them in milestone 2c |
| `port/src/audio/musyx_hw.c`, `musyx_voice.c` | the MusyX setup, audio thread, lock and voice functions in C (2b Task 6); `audio_stub.c` is gone; the shutdown waits yield, since native threads switch only at OS calls | — |
| `port/src/audio/musyx_frame.c`, `musyx_cpu_mix.c`, `port/src/debug/capture.c` | the per-frame synth (voice render, key-on records, stream and decode caches), the unused CPU mixer, and the audio task capture (2b Task 7) | the synth frame builds and submits real audio tasks; nothing runs them until Task 8 |
| `port/src/hand_asm.c` | `zmemcpy` in C | hand-written assembly; zlib and the menu use it |
| `port/src/assets/convert.c`, `port/src/assets/images.c`, `port/src/assets/hmt.c`, `port/src/assets/hob.c` | the field-table converter, and the image, HMT and HOB converters | asset files are big-endian with 32-bit offsets |
| `port/src/data_templates.c` | the four glyph material and texture templates as real structs | `INCLUDE_RODATA` data with pointers cannot be copied from the ROM; their name pointer was null |
| `port/src/os/pi.c` | prints a backtrace before aborting on a DMA past the ROM end | find the caller |
| `port/src/os/thread.c` | `RS64_OS_TRACE=1` prints every thread switch; `--timeout` dumps the threads from the watchdog thread; the watchdog also stops a thread that runs 10 s without an OS call, and sends `SIGABRT` to the stuck thread so the crash handler prints its stack; destroyed and finished threads free their slots and host threads | diagnose hangs; the save service destroys and recreates its worker |

## Known gaps

- On the N64, switching back to an overlay reloads its data and clears its bss. Natively an overlay keeps the state
  it had when the game last left it. The boot loads only the menu overlay, so nothing depends on this yet.
- With no overlay gap heap, allocations the menu and cinematic code would place in the gap come from wherever
  `rs_malloc` falls back to.
- If a mapping's addresses, cut to 32 bits, fall in the arena, `rs64` warns at start: a truncated pointer there writes
  game memory instead of faulting. Odd arena corruption on a run that printed the warning may be such a pointer;
  a rerun gets a new address layout.
- (Stale since 3b, rechecked in 3d Task 4) The six image readers outside the title path once relocated full-header
  images in place; every one now goes through the image converter.
- A native HOB keeps a raw copy of its file for the tables nothing converts yet (table 0, the attach points and the
  collision shapes, the last two swapped in place), so a loaded HOB takes about twice its file size. Every reader of those tables reads them at the widths the
  converter swaps (3d Task 4).
- `copyMode` HOBs no longer share the geometry of meshes outside the exclude table with the original file: each copy
  gets its own.
- `data_symbols.tsv` still lists `D_B0144340`, `D_B0144380` and `dataBlockHeaderSize`, which no patched code uses.

## Milestone 2c: legal screen, intro cutscene and main menu

What the boot needed to get from the save-data load to `milestone: title_screen` (CTest `boot_title`). Most fixes fall
into a few kinds; the table lists them by kind, then the one-off fixes.

The arena is now 32 MiB (`0x10000000`-`0x12000000`): the intro cutscene and menu need more than 8 MiB once native
structs are larger than the N64's.

### Port code

| File | What |
|---|---|
| `port/src/rdram.c` | 32 MiB arena; `rs64_low_alloc`, a 1 MiB block at `0x0F000000` for globals whose address the game keeps in 32 bits (`gExplosionTextures`) |
| `port/src/fn_handle.c` | `rs64_fn_handle` / `rs64_fn_ptr`: function pointers kept in 32-bit template fields are stored as small handles |
| `port/src/hand_asm.c` | `vec3Cross`, `rotateVec3ByMat3x3`, `transformVec3ByMat34`, `convertMat3x4ToN64Mtx`, `mat3x4Multiply` from `asm/main/192E0.s` |
| `PR/gbi.h` copy generated by `port/CMakeLists.txt` | `Gsetcolor.color` and `TexRect` words are `unsigned int`, so `Gfx` stays 8 bytes; before this the game built 16-byte display-list commands |
| `port/src/collider.c` | `transformObjectColliderCenter`, `intersectSegmentWithObjectSphere` from `asm/main/6B8B0_hasm.s` |
| `port/src/assets/` | animation, HMP, DAT and cutscene converters; HOB fixes (facegroup material halfwords, `unk10`, file tail) |

### Game code (patches), by kind

| Kind | Files | Fix |
|---|---|---|
| Hard-coded N64 struct sizes in `rs_malloc`, `rs_memset` and copies | `debris_npcs`, `explosion_effects`, `npc_cues_emitters`, `npc_spawn_groups`, `shield_ripple_npcs`, `world_devastator`, `game_settings_save`, `font_and_player_anim`, `jfif_handling`, `menu_screens`, `bridge_level_select`, `terrain_grid_raster`, `dat_file_loading`, `cutscene_player`, `menu_init_and_unlocks`, every `player_*` craft, `cockpit_model`, `hud_and_pause_menu`, `npc_debris_field`, `npc_probe_droid`, `npc_water_craft`, `tow_cable` | `sizeof` of the real type |
| Views with N64 byte offsets into native structs | `menu_screens` (MenuModelObject, menu mesh nodes, volume slider), `terrain_grid_raster` (TerrainRenderNode), `debris_npcs`, `explosion_effects`, `hangar_scene`, `npc_spawn_groups` (emitter views), `cutscene_player` (KeywordHolder, list nodes), `display_list_builder` (face and sort views), `format_text_elements` (backdrop, drop-shadow and JPEG size views), `jfif_handling` (MCU block owner), `mesh_objects` (node lookup by name) | offsets from `offsetof` on the native types, with `_Static_assert`s |
| Service-message headers | `grid_cell_cache`, `format_text_elements`, `menu_screens` | header padding is `offsetof(struct ServiceMessage, senderId)` |
| Pointers kept in `s32` | `menu_screens` and `cutscene_player` render lists, `terrain_grid_raster` near-face list, `grid_cell_mesh` light frames, `debris_npcs`/`guided_effect_npcs` trail arguments, `format_text_elements` tile entry | widened to `intptr_t` or pointers; arena-only addresses stay 32 bits and are widened on read |
| Emitter templates | `npc_spawn_groups`, `world_devastator`, `debris_npcs`, `explosion_effects`, `npc_at_at`, `cutscene_player` | sprite and palette fields are `u32` arena addresses; the child handler is a function handle |
| Particle records | `npc_spawn_groups` | native record is 0x78 bytes; `PO()` maps N64 field offsets |
| NPC data block | `npc_slots` | native header size, entries 0x100/0x200 |
| Byte order | `display_list_builder` (face halfwords), `include/hob.h` (material pair), `cutscene_player` (cuts flags read as `u8`) | read the field, not the N64 byte |
| N64 address tests | `texture_loader` | TLUT slot test is `< 0x10000`, not `0x80000000` |
| Mesh lists | `mesh_objects` | per-node mesh lists hold `uintptr_t` entries; the two walkers read them as `uintptr_t` |
| String literals the game writes to | `cutscene_player` (`createSolidBackdrop`) | a local `char[]` copy of the texture name |
| `TextureContext` | `include/textures.h` | the padding that holds a drop shadow is sized for the native shadow (3 pointers and a float) |
| Display-list chunk header | `include/main/video_types.h` | `DisplayListBuffer` is `prev, next, displayList`, so `next` is the slot just before the commands, as the microcode expects (see `f5_microcode.md`) |
| Triangle inline words | `display_list_builder` (`emitTexturedFaceDl`) | the colour-offset word and the s/t words are built with shifts, not as bytes and halfwords |
| Face-reference blocks | `display_list_builder` (`recordDeferredDrawRefA`-`D` and the two readers in the cached-mesh paths) | a chunk holds `FACE_REFS_PER_CHUNK` pointers (32 natively, 64 on the N64); 64 native pointers overran the next chunk's header and commands |

### Known gaps found on the way

- `bufferArbiterAllocSlot` (mode 2) can return with `gRetraceWaitActive` set; with audio tasks slower than a frame this deadlocks the boot in `waitForMusyXAudioTaskDone` (2b Task 7; see `decisions.md`).
- `display_list_builder.c` builds `(w & 0xFFFFFF) | 0x80000000` segment addresses in one display-list fixup.
- `voice_pool.c` tests `0x80000000` on the speech RAM path.
- `mesh_objects.c` `UnkHmtOwnerInner` still has N64 offsets for `meshdef0Prelude` (only `findMeshInstanceNodeByName`
  was fixed).
- Not yet checked: `GridMesh.pad00[0x14]`, the `pad4[0x14]` message structs (`DebrisSetMsg`, `WdTurretDeathMsg`,
  `LblCell`), `animation_phase_pools` header, `SndEmitter`/`SndListener` buffers, the `MenuSaveSlot` stride,
  `allocScreenWipeMesh`'s raw blob, mission NPC raw offsets, mission DAT views, AT-AT/AT-ST animation views, the
  flat-mesh `UnlitMat`, and `grid_cell_mesh.c` reading light colours as bytes of a 32-bit word.
- Still unimplemented hand assembly: `quaternionToMat3x4`, `normalizeVec3InPlace`, `projectPointToScreen`.
- `applyMeshDLPatches` rebuilds command addresses as `(w & 0xFFFFFF) | 0x80000000` (the fixup above). It has not run on
  the way to the title; it will crash when a mesh with changing vertices or colours is drawn.
- `texture_loader.c` `findOrCreateMaterial` calls `(Gfx *)mat->dl - 1`, the slot before the chunk, not its header.
  The same on the N64; harmless while material lists fit one chunk.

## Thor (Task 16)

- `rs64` crashed in the Adreno driver while linking the first textured shader ("INTERNAL ERROR: no main() function!", then a jump to address 0). `rs64` exported every symbol, including game functions named like C library functions. With `port/rs64.map` making every symbol local, the boot runs to the title and writes the screenshot.

## Milestone 3a: input and menus

### The title's frame rate (Task 1)

Once the title was up the game sent one graphics task about every 2.7 s (160 retraces), headless too. The main loop
sat in `waitForPostSwapAck`, waking on every retrace: the retrace thread's `postSwapRdpReset` found no free
framebuffer slot, because the frame on screen had to stay up for `gFbArbiter.minRetraces` = 160 retraces.
`menuOverlayInit` set the menu's video mode through two views with N64 offsets into `gBootConfig`
(`BootConfigView.u18` at 0x18, `.mixerParam` at 0x24, `BootConfigBytes.maxSfxVoices` at 0x22). On the N64
`videoMode` starts at 0x10, so those are `videoMode.minRetraces`, `soundConfig.mixerParam` and
`soundConfig.maxSfxVoices`. Natively the two function pointers at 0x04 and 0x08 are 8 bytes, so `videoMode` starts at
0x1C: the title's `mixerParam` 0xA0 landed in `videoMode.minRetraces`, `maxSfxVoices` in the high byte of
`videoMode.depth`, and the wanted `minRetraces` (1 on the title) in `periodicCallbackMs`. The intro was not hit
because its entries have `mixerParam` 0, so `minRetraces` was 0 there.

| File | Line | What | Why |
|---|---|---|---|
| `src/menu_overlay/menu_init_and_unlocks.c` | 52-64, 157-163 | the three stores write `gBootConfig.videoMode.minRetraces`, `soundConfig.maxSfxVoices` and `soundConfig.mixerParam`; the two views are gone | the views used N64 offsets of `struct game_config` |

CTest `title_rate` boots to the title and counts frames for 10 s with `--exit-at title_screen+10`: 3 before the fix,
301 after.

Found on the way, not fixed: `getScreenWidth` / `getScreenHeight` (`src/main/level_config.c:453-458`) read
`gBootConfig` at N64 offsets 0x12 and 0x14 (`videoMode.width` / `.height`); natively those bytes are inside
`bootWorkerEntry`. Callers: `sky.c`, `effect_objects.c`, `voice_subtitles.c`, `hud_and_pause_menu.c`,
`mission_flow.c`. `main_game_loop.c` passes `videoMode + 0x1C` and `+ 0xC` to `applyVideoConfig`, which happen to be
right natively too.

### The title to account select (Task 4)

`port/tests/scripts/to_account.txt` presses A on the title; CTest `menus_account` (`port/tests/menus.cmake`, one CTest
per script through `rs64_add_menus_test`) runs it headless with a fresh save in `build/native/` and fails on a crash,
a non-zero exit, `unimplemented:` or `input: still waiting`. Tests that compile a patched game file now go through
`rs64_add_game_test` in `port/CMakeLists.txt`.

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c` | the screen wipe's mesh is `struct ScreenWipeMeshBlob` (count, `meshdef0_inner`, `meshdef1`, `facegroup`, 48 quads, 192 vertices) built by name; the wipe handle and its three views (`ScreenWipeHandle`, `ScreenWipe`, `ScreenWipeState`) hold the images as pointers and the mesh as `struct ScreenWipeMeshBlob *`; `ScreenWipeGrid` / `ScreenWipeImage` pad to `ui_element` / `TextureContext` field offsets; the handle is allocated at its native size | `allocScreenWipeMesh` wrote 4-byte pointers at N64 offsets into a raw `0x137C`-byte block and `updateScreenWipeMesh` read `obj + 4` as an 8-byte pointer: the first A on the title crashed; the handle was allocated as 0x18 bytes | `test_game_screen_wipe` (crash, then 7 view mismatches and a handle overflow, before) |
| `src/menu_overlay/menu_screens.c` | `MenuSaveSlot.account` is `intptr_t`; the slot image requests and the "empty" check use `gMenuSaveSlots[i].pendingImage` | the account pointer points into `gSaveDataBody`, inside the PIE image above 4 GiB, and was cut to `s32`; `pendingImage` was read at N64 offset `0x21 + i * 0x48`, so the decode worker got empty names and crashed in `jfifReadTile` | `test_game_save_slots` |
| `src/menu_overlay/menu_screens.c` | `drawSaveSlotLogos` writes the logo matrix to `obj->mat` | it wrote at N64 offset 0x28, over the node's tree and mesh pointers; `processSceneNode` then crashed on a non-canonical pointer | `test_game_save_slots` |
| `src/menu_overlay/format_text_elements.c` | `pollBackdropDecodeReply` reads `(u8)reply->token`; `startScreenFade` finds the viewport at `offsetof(struct SceneViewCamera, width)` | the token's low byte was read at N64 offset 0x17 (a byte view of a big-endian word), so slot images never became ready; the fade read width and height from the camera's pointer fields | `test_game_format_text` |
| `src/menu_overlay/menu_screens.c` | milestone `account_select` once the account screen has faded in (input is read from then on) | the input scripts wait on it | `menus_account` |

Found on the way, not fixed (not on the path to level 0): `drawControllerModel` (`menu_screens.c`, controller
settings) links mesh nodes and copies their matrix at N64 offsets (`m + 0x1C`, `prev + 4`, `m + 4`).

### Account select to the bridge (Task 5)

`port/tests/scripts/to_bridge.txt` drives account select, three A presses on the name wheel ("AAA") and YES; CTest
`menus_bridge` exits at the `bridge` milestone. Name entry first stopped on `unimplemented: transformAndEmitFaceVertices`
(decisions.md, 3a Task 5); that routine and `applyMeshDLPatches` are now C (3a Task 5b). CTest
`test_game_save_readback` then reads the save `menus_bridge` wrote (`build/native/menus_bridge_save/eeprom.bin`, a CTest
fixture) back through the game's own `initSaveData` and `readSaveRecord` and checks that both copies hold account 0
named "AAA" with the save marker (on an empty EEPROM image it fails 8 checks).

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c` | `LetterWheel`, `LetterWheelMesh` and `LetterWheelFaceGroup` pad to `meshdef0_inner`, `meshdef1` and `facegroup` field offsets; `placeLetterWheelGlyph` writes vertices, normals and the mesh flag by name | the wheel's scene nodes were laid out at N64 offsets, so the renderer read pointers out of floats and crashed on the first name entry frame | `test_game_letter_wheel` (8 failures before) |
| `src/menu_overlay/bridge_level_select.c` | `bridgeCameraSetup` is sized and aligned for `struct BridgeRenderCtxFull`, whose `lights` and `early` are pointers, so its fields sit where `SceneViewCamera` has them; `MeshListObj` pads to `offsetof(struct MeshInstance, meshdef0)`; the bridge scene matrix is `scene->mesh->meshdef0[0].mtx`; `updateBridgeBlueLightHobs` keeps the stack array's address in a `uintptr_t` | the camera block was 0x5C bytes with `s32` pointer slots, so width, centre, far plane and matrix were read from the wrong place; `MeshListObj` and the scene matrix used N64 offsets; the blue lights cut a stack address to 32 bits and crashed on the first bridge frame | `test_game_bridge` (6 failures and a crash before) |
| `src/main/display_list_builder.c` | `sortLitMeshFaces` adds face and vertex offsets to `uintptr_t` pointers | it cut the face and vertex pointers to 32 bits, so lit meshes outside the arena crashed | `test_game_lit_faces` (crash before) |
| `port/src/lit_faces.c` (new) | `transformAndEmitFaceVertices` and `normalizeVec3InPlace` in C on native structs (`Rs64Light`, `Rs64LitMaterial`, `Rs64LitRenderCtx`), built with `-ffp-contract=off` | the hand-written routine (`asm/main/192E0.s:114`) was a stub; name entry is the first lit mesh | `difftest_lit_faces` against N64Recomp (228778 bytes differ with an empty body) |
| `src/main/display_list_builder.c` | the lit-face render context travels as `intptr_t` (`renderLitTexturedMeshFaces`, `emitTexturedFaceDl`, `emitTexturedFaceGeometry`, four call sites); `struct SceneLight` has `prev` where it had `pad04[4]` | the context pointer was cut to `s32`, so a context above 4 GiB crashed; the light list layout differed from the one the lighting code walks | `test_game_lit_faces` (layout failures and a crash before) |
| `src/menu_overlay/menu_screens.c` | `LetterWheelLight` and `MenuLight` hold the light type as a `u8` at offset 8 with the wheel at type 2 and the logo and medal lights at type 1 | the type was a `u32 flags` initialised `0x02000000` / `0x01000000`: a byte view of a big-endian word, so natively the type byte read 0 (ambient) | `test_game_letter_wheel` (3 failures before) |
| `src/main/display_list_builder.c` | `recordDLPatch` stores `(cmd - rs64_rdram_base()) >> 3` with the tag in the top byte; `applyMeshDLPatches` turns it back into `rs64_rdram_base() + (w & 0xFFFFFF) * 8` | the patch words held `cmd >> 3` of a 64-bit address and were turned back into `0x80000000 \| offset`: the first bridge frame crashed in `applyMeshDLPatches` | `test_game_lit_faces` (crash before) |
| `src/main/display_list_builder.c` | `gVideoThreadStack` (also the face and glyph bucket pool of three sorters) is `0x2000 / 4 * sizeof(void *)` bytes, in the header as well | the sorters treat it as 0x400 nodes of 8 bytes; natively a node is 16 bytes, so a big mesh ran past its end into `gPostSwapFlags` (the next symbol), wrote a pointer into `rdpResetPending`, and the game waited forever in `waitForPostSwapAck` after name entry | `test_game_lit_faces` (pool size checks failed before) |

### The bridge and hangar to the launch (Task 7)

`port/tests/scripts/to_launch.txt` continues `to_bridge.txt`: A on the bridge, A on the craft view, A in the hangar once
the fly-in has finished. CTest `menus_launch` exits at the new `hangar_launch` milestone. The hangar camera routes were
checked first: `findDatItemInTableByName` writes the anchor as the count, points and keys words `evalCubicSplineAtTime`
reads, and key *i* maps to point *i* + 1 on both sides (`test_game_dat_route`), so neither side needed a fix.

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/hangar_scene.c` | `HangarBayDescriptor.name` is `char *`; the name-copy loop indexes the descriptor array instead of `i * 0x278 + (u32)array`; `addHangarBayToDrawList` passes 0 for `projectModelBoundsToScreen`'s unused last argument | the bay names (string literals above 4 GiB) were stored as `s32`, and the loop stepped by the N64 descriptor size: `hangarInitialize` crashed on the first `strlen` | `test_game_hangar` (1 failure before) |
| `src/menu_overlay/hangar_scene.c` | `struct ShadowFace` and `struct ShadowHob` move above `HangarBayDescriptor`, whose `pad94` and `pad100` are sized from `ShadowHob` so `entries` sits on the shadow facegroup; `UnkByteList` pads by two pointers | each bay's shadow mesh is built in place over `node`, and the descriptor still had the N64 pads: `setByteAcrossEntryList` read the face list from the wrong place and crashed | `test_game_hangar` (4 failures before) |
| `src/menu_overlay/hangar_scene.c`, `src/main/math_vec_trig.c`, `src/main/model_projection_helpers.c` | `HangarView.lights` / `.early` are pointers; `ViewCullCamera` and `BoundsView` start with four pointers | all three are views of the scene camera (`SceneViewCamera`), whose first four fields are pointers; `drawGlyphGrid` followed a list pointer built from `early` and `width` and crashed, and the frustum and bounds tests read width, fov, near plane and matrix 16 bytes early | `test_game_hangar`, `test_game_view_layouts` (8 failures before) |
| `src/menu_overlay/hangar_scene.c` | `hangarShipShadowFaces` is a `struct ShadowFace[4]` initialiser (vertex indices as `u16 vtx[4]`) instead of 160 big-endian bytes | the template was a byte view of big-endian words copied raw into each shadow mesh: the face flags read `0x8E000000` and the index list offset pointed past the face, so `bindFaceVerticesToCache` indexed `gVtxCacheSlotOfVertex` with 0x1000 and wrote into `gFramePatchChunks` (the next symbol); the next `frameStartReset` crashed | `test_game_hangar` (28 failures before) |
| `src/menu_overlay/hangar_scene.c`, `src/menu_overlay/menu_init_and_unlocks.c` | milestones `hangar` (the camera has settled and A is read) and `hangar_launch` (`runHangarMenuFromOverlay` returns a craft) | the input script waits on them | `menus_launch` |

Found on the way, not fixed (not met on the path): `PauseLight` in `src/mission_overlay/hud_and_pause_menu.c` keeps
the light type as `u32 flags = 0x01000000`, the same byte view the menu lights had; `HangarLight` declares `next` as
`s32` but is only ever written 0, so it works. `getScreenWidth` / `getScreenHeight` (Task 1) and `drawControllerModel`
(Task 4) were not reached by the path to `hangar_launch`.

In the real run the hangar camera is sane at the `hangar` milestone: the eye (-9.2, 26.8, 8.7) looks at (-8.7, 29.3,
17.1), next to the X-wing bay at (-8.6, 28.3, 15.1), and all six routes hold 5-13 keys with pointers inside the arena.
The screenshot `build/golden/m3a_hangar.png` (`--exit-at hangar+2`) still shows the hangar black with one large blue
shape under correct text, and `m3a_name_entry.png` shows the account photo with a jagged blue band where the letter
wheel should be. Task 7b fixes both.

### The hangar and the letter wheel drawn (Task 7b)

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c` | `LetterWheelFace` stores each texture coordinate pair t first, then s | HOB faces keep a pair as one 32-bit word (s high, t low), which the loader swaps as a word and the renderer copies raw; the wheel builds its faces on the CPU as two 16-bit fields, so natively the word read t high and every glyph was sampled crossways | `test_game_letter_wheel` (4 failures before) |
| `src/menu_overlay/menu_screens.c` | `ScreenWipeQuad` stores each texture coordinate pair t first, then s, like `LetterWheelFace`; `updateScreenWipeMesh` writes the coordinates and alphas by field name instead of `*(s16 *)(rec + 0x14)` and `rec[0x27]`, and switches on `direction` instead of the N64 byte `state[0xC]` | the renderer reads each pair as one 32-bit word with s high, so the wipe's quads were sampled crossways; natively byte 0xC is inside the `oldImage` pointer, always 0, so a direction 1 wipe took the direction 0 coordinates and alphas | `test_game_screen_wipe` (3 pair words and 4 direction 1 checks failed before) |
| `port/src/gfx/geometry.c` | triangles are culled by the sign of the screen-space area (x, y and w of the three clip-space vertices) when the geometry mode asks for front or back culling | the renderer drew every face, so the far side of the letter wheel covered the near side | `test_gfx_geometry` (back, front, none and quad cases) |
| `src/main/model_projection_helpers.c` | `projectModelBoundsToScreen` reads the view matrix as `SceneViewCamera.mtx` | it read `view + 0x2C`, the N64 offset, so every hangar model failed the bounds test and the hangar stayed black | `test_game_view_layouts` (2 failures before) |
| `src/menu_overlay/hangar_scene.c` | `HangarModel.objectEntry` is a `struct object_entry *`; bounds and the ground shadow size come from `bfloat_list[0..5]` | the code read the corners at N64 offsets `+0x5C` / `+0x68` (`+0x64` / `+0x70` for the shadow) | `test_game_hangar` (5 failures before) |
| `src/menu_overlay/hangar_scene.c` | the 16-bit half of `HangarBayDescriptor.flags` is the high half of the word | the game tests the word with masks such as `0x08040000`, which on the N64 hit that 16-bit field; natively it was the low half, so the craft bays were never added to the draw list | `test_game_hangar` (1 failure before) |
| `src/menu_overlay/hangar_scene.c` | the audio listener is `void *link[2]; u8 bytes[0x80]`; the bay emitter area is a union of `struct SndEmitter` with the old `audio` / `hasEmitter` names, `hasEmitter` on the emitter flags | the N64 sizes (0x88 and 0x44) are smaller than the native structs (0x90 and 0x50): audio setup zeroed `gHangarTransport2BayIndex`, bay 0 joined the draw list twice, the list looped and the ordered-draw array overran into `gMtxBufferHead` | `test_game_hangar` (5 failures before) |
| `src/menu_overlay/hangar_scene.c` | `HangarMaterial` pads by four pointers and `HangarMaterialLink` by two, so `link` is the node's `meshdef1_pointer` and `link->meshdef1` the mesh's `sourceMesh` | with byte pads `link` read the node's `parent` and the flag write for the X-wing's wings (`setMeshdef1ListFlags`, clear 0x10000000, set 0x20000000) landed on another node's `firstChild`, which became `0x2007e7e8`; the next draw pass crashed in `traverseSceneGraphRecursive` | `test_game_hangar` (2 failures before) |

Now `m3a_hangar.png` shows the hangar with the X-wing under SELECT YOUR CRAFT and the X-WING name, and
`m3a_name_entry.png` shows the letter ring above the account photo, near letters lit blue and far letters showing
their black backs (open guess 48). The X-wing draws flat white and is seen from below, against the roof grid; the
picture is the same 90 s later, so the camera has settled. Without a real N64 capture it is not known whether that is
right (the craft should probably be textured).

Found on the way, not fixed: `sndEmitterVoiceID` (`src/main/streamed_voices_3d_audio.c`) reads the emitter at N64
offsets (flags at 8, voice id at 0x34; natively 0x10 and 0x3C), so the hangar engine pitch bend uses a wrong voice
id. The hangar's `ShadowFace` kept texture coordinates as 16-bit pairs, the same byte-order problem as the letter
wheel, so the ground shadows sampled with s and t swapped (fixed 2026-12-23). `updateHangarShadows` and `updateHangarBayScene` still
cut the descriptor pointer to 32 bits with `(u32)gHangarBayDescriptorArrayPtr`; harmless while the arena sits below
4 GiB.

A crash used to leave a 550 MB dump in `%LOCALAPPDATA%\Temp\wsl-crashes` per run: WSL's `core_pattern` pipes every
core to `/wsl-capture-crash`, which ignores `ulimit -c 0` (a test program that faults under `ulimit -c 0` still left
a dump). `rs64_install_crash_handler` now calls `rs64_stop_core_dumps()` (`prctl(PR_SET_DUMPABLE, 0)`) after
printing the backtrace and before the signal is re-raised, and `test_os_thread`'s deliberate-abort children switch
dumps off the same way. A crashing hangar run and a full `test_rdram` / `test_os_thread` pass left no new file there.
Tested by `test_rdram` ("core dumps can be switched off").

Under CPU load the title stopped after A: the menu loop kept running, but `runBackdropDecodeWorker` (priority 5)
never ran, so the transition waited forever in `pollBackdropDecodeReply`. Graphics tasks were drawn synchronously
inside `osSpTaskStartGo` on the priority-122 scheduler thread, so the time the N64 CPU spends idle while the RDP draws
was busy time natively; once frames ran longer than their retraces, the game thread never waited and nothing below it
ran. Graphics tasks now run on a host render thread (`port/src/os/sp.c`) and post SP and DP when they finish. With six
busy loops on the same CPU from the title on, the `to_account.txt` script now reaches `account_select`. Tested by
`test_os_sp` (a priority-5 thread runs while a task draws; events after the task; one task in flight).

The render thread then exposed an older fault: from the title's transition on, `audio mixer: task data outside
memory` lines appeared, with the audio task's `data_size` holding a host pointer and "font" in its padding.
`musyx_hw.c` took the task from `rs_malloc` once and kept the pointer, but the heap is rebuilt on screen changes, so
the block was handed to the menu text code; both wrote it every frame, and with drawing off the scheduler thread the
menu now wrote between the submit and the mixer. The task now comes from `rs64_low_alloc`, like the original's bss
`aspTask`. Tested by the `menus_*` CTests, which fail on that message.

### Overlays restart from their initial data (Task 8)

Each overlay's data and bss now sit in their own sections; `loadOverlay` restores the data and zeroes the bss on each
real switch, as the N64's DMA does (`port/src/overlay_state.c`, decisions 3a Task 8). `port/tests/scripts/back_to_menu.txt`
continues `to_bridge.txt`: B on the bridge, A on the title, A on account select, A on the bridge again. CTest
`menus_back` exits at `bridge_craft`, which only the re-entered bridge reaches. The path met three faults:

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/bridge_level_select.c` | the `bridge` milestone also waits for the hologram fade and the screen fade | headless, B sent at the old milestone was dropped by `handleLevelSelectBackButton`, the bridge idled into the demo, and the demo's level cutscene crashed in `instantiateHobObjectByName` (cutscene levels are 3b) | `menus_back` |
| `src/menu_overlay/menu_screens.c` | `title_screen` fires on each entry to the title | it fired once per run, so a script could not wait for the title after B | `menus_back` |
| `src/menu_overlay/menu_screens.c` | `cycleAccountLabelText` keeps the slot's account pointer in an `intptr_t` | it copied `MenuSaveSlot.account` into an `s32`, and `parseAccountDataBytes` crashed on the sign-extended half pointer the first time account select came back after the bridge | `test_game_save_slots` (an account above 4 GiB), `menus_back` |

## Milestone 3b: the demo mission

### The demo harness (Task 1)

`--exit-at` takes `name[#count][+seconds]` (`port/src/exit_at.c`, `test_exit_at`). New milestones: `demo_start`
(the bridge idles into the attract demo, `menu_screens.c`), `level_cutscene` (a level's opening cutscene starts,
`cutscene_player.c`), `mission_start` (end of `initMission`) and `mission_frame` (every 60th mission frame, after
`rs64_frame_note` prints `frame N pos x y z` with the player's position; `mission_flow.c`). CTest `boot_demo` runs to
`mission_frame#(FRAMES / 60)`; with `-DREPEAT=1` it runs twice and compares the last frame lines. It is `WILL_FAIL`
until the mission runs (decisions, 3b Task 1). Before Task 3 it stops after `level_cutscene`: `instantiateHobObjectByName`
← `updateDestructionDebrisNpc` ← `spawnNpcOfType` ← `setupNpcUpdateFunctions` ← `updateActiveGridCellState` ←
`cinematicLoopBody`, because `struct DebrisParams` reads its `char *name` 4 bytes past the u32 the DAT loader keeps
at item + 0x5C (Task 3).

### Mission code views (Task 2)

The sweep looked for byte and halfword views of big-endian words, raw N64 offsets into structs that hold pointers,
pointers kept in 32-bit integers, and the zero stand-ins `data_symbols.tsv` gives N64 linker aliases. Fixed, each
patched by field name; the four stand-ins they replace are gone from `data_symbols.tsv`:

| File | What | Why | Test |
|---|---|---|---|
| `include/main/scene_slots.h`, `include/main/scene_slot_types.h` | `gPlayerCraftMatrices` is `&gPlayers[0].inner.craftMatrix`, its slot padded to `sizeof(struct player_struct)` | on the N64 it is the alias `gPlayers + 0x254`; natively it was a 256-byte zero stand-in, so every craft matrix write went nowhere | `test_game_craft` |
| `include/player.h` | `PlayerFlagWord` puts `flagsLow` first | the `flags` halfword is the high half of `word`, which `mission_flow.c` masks with `0x380000`; little-endian put it in the low half | `test_game_craft` |
| `src/mission_overlay/player_craft_physics.c` | `(u8)craft->playerIndex` and `gPlayers[i].inner.stateFlags.flags` | it read byte 3 of the big-endian `playerIndex` and a halfword at `craftMatrix - 0xD0` | `test_game_craft` (crash handling, rumble port) |
| `src/main/grid_cell_cache.c` | `(u16)gGridNormalBlockCount`, `(u16)gTerrainTexCacheSize` | the `...Low` names were N64 aliases `X + 2` (the low halfword) with zero stand-ins natively | `test_game_scene` |
| `src/main/level_config.c` | screen width and height read `gBootConfig.videoMode` by name | halfword views of the config | `test_game_scene` |
| `src/main/grid_cell_mesh.c` | light colour bytes are shifts of `frames` | byte views of a big-endian word | `test_game_scene` (build), `boot_demo` |
| `src/main/song_sequencer.c` | `curSeqIdByte` is `(u8)curSeqId`; pitch and modulation lanes read `(u8)value` | alias `curSeqId + 3` and byte 1 of halfwords | `test_game_sound` |
| `src/main/speech_playback.c` | `(u8)gSpeechRingIndex` | byte 1 of a halfword | `test_game_sound` |
| `src/main/streamed_voices_3d_audio.c` | `SndEmitterVoiceView` starts with `void *link[2]` | `u8 pad00[8]` put the voice id 8 bytes early | `test_game_sound` |
| `src/mission_overlay/npc_static_structure.c` | cull radius from `object_entry->afloat_list[2]` | raw `+ 0x44` into a struct with pointers | `test_game_npc` |
| `src/mission_overlay/hud_and_pause_menu.c` | `PauseLightNode` has `u8 type` where it had `u32 flags = 0x01000000` | the light type is the first byte of the word | `test_game_hud` |
| `src/main/grid_cell_cache.c`, `grid_cell_mesh.c`, `grid_layer.c` | `GridCellNode`, `GridCell`, `GridVariantSrc` and `LblCell` start the face view at 0x20 with `void *faceLinks[2]; s16 facePos[3]` | the `GridFace` / `UnlitMat` views of a cell (two links, then the position) were 0x10 bytes of padding; natively they ran into the level bytes | `test_game_grid` |
| `src/main/display_list_builder.c` | `UnlitMat` pads with a pointer; the flat-form test reads `b11`, `b12`, `b13` | its fields lined up with the cell only with 4-byte pointers; `*(u32 *)&b10 & 0xFFFFFF` is bytes 1-3 only on the N64 | `test_game_grid` (field offsets; flat form chosen only when the four corners match) |
| `src/mission_overlay/craft_animation_slots.c` | the craft is read as `struct inner_player_struct` (`craftType`, `npcSlot`, `flightParams[7]`, `frame.v.up`); glow nodes and meshes are laid out with pointers; trail colours are `struct Color4b`; face offsets come from `stuffed_data` | raw offsets `0xB4`, `0xB6`, `0xE8`, `0x1C`; byte views of big-endian colour words and face words | `test_game_craft` (X-wing glow quads, thrust trail) |
| `include/main/debris_npcs.h`, `src/main/debris_npcs.c` | `spawnAttachPointTrailNpc` takes `char *` and `void *` | the attach name and colour were passed as `s32`, cutting global addresses above 4 GiB | `test_game_craft` |

Found and not fixed (not on the attract demo's X-wing path, or left to Task 3):

- DAT item views (`DebrisParams`, `*(char **)(data + 0x5C)` in `npc_static_structure.c`, the halfword at item + 0x8A in
  `dat_npc_setup.c`, payload bytes 0x8F and 0x94 in `npc_wingman.c`): Task 3.
- `npc_wingman.c`: about 107 raw offsets into its own context, with 8-byte pointer reads at 0x30, 0x34 and 0x38.
- Raw offsets in `npc_probe_droid.c` (20), `npc_ground_troops.c` (10), `npc_tank_droid.c`, `npc_turret.c`, the HUD (18)
  and `dat_event_triggers.c`.
- `player_snow_speeder.c`: `SPEEDER_PLAYER_ADDR` keeps `&gPlayers` in an `s32`.
- Left as they are, since arena addresses fit in 32 bits: `dat_event_triggers.c` 143-148, `self->mesh = (u32)ctx->mesh`
  in the NPC files, `npc_ground_transport.c` 766, `(u32)gHangarBayDescriptorArrayPtr`. The hangar `ShadowFace` pairs are
  menu code (fixed 2026-12-23).

### DAT item bodies by item type (Task 3)

`rs64_dat_swap` (`port/src/assets/dat.c`) now looks each item up by list type and subtype in a table of the 75 pairs
found in the 24 DATs of the data blob, and fails the load with `dat: unknown item type 0x.. in list N` for any other.
Per pair the table names the words that hold string offsets (left byte for byte) and the halfword ranges; every other
body word is still swapped whole. Tested by `test_asset_dat` (unknown types, the zone list, hangar floats, the 0x46
variant, eleven string fields, spline events and commands). Fixed views of DAT items, each by name:

| File | What | Why | Test |
|---|---|---|---|
| `port/src/assets/dat.c` | type 0 zone list 0x34-0x4B as halfwords (not 0x06/0x07, whose 0x40 and 0x44 are floats); 0x46 halfwords at 0x8C; type 3 event entries (`u16` pair at +4) and command table (`u16` pairs, as many as the highest event command + 1); string offsets at 0x8C, 0x90, 0x94, 0x64/0x68, 0xE4-0xF4 (type 0), 0x58, 0x68/0x78/0x80, 0x4C, 0x2C, 0x44 (type 7) | whole-word swaps reversed each halfword pair and turned strings into garbage | `test_asset_dat` |
| `src/main/craft_npc_spawning.c` | `DebrisParams.name` is a `u32` read through `uintptr_t` | an 8-byte `char *` at 0x5C read the u32 arena address plus the next word, and moved every later field 4 bytes (the boot_demo crash in `instantiateHobObjectByName`) | `test_game_npc` (offsets) |
| `src/mission_overlay/npc_static_structure.c` | the mesh name is the `u32` at 0x5C | same 8-byte read | `test_game_npc` |
| `src/main/dat_npc_setup.c` | a building's detail level is `(u16)` of the `s32` at 0x88; `DatTriggerEffect.value` is the whole word at +0xC | halfword and byte views of big-endian words | `test_game_npc` |
| `src/mission_overlay/music_zones.c` | `TcSrc` song selectors and the bytes at 0x77, 0x97, 0x9B, 0x9F are whole words | halfword and byte views of words that `song_slots_cues.c` also reads whole | `test_game_sound` |

Found and not fixed, for Task 6:

- `npc_wingman.c`: `wm->type` reads byte 0x8F of the word at 0x8C (natively byte 0x8C), and `weaponMode` byte 3 of a
  copied type-7 parameter.
- `dat_event_triggers.c`: `parseDatEventTriggers(u8 **datItems, ...)` walks the u32 type-7 list as 8-byte pointers;
  `DatObjectList.objs` (header 0x3C) is an 8-byte pointer view of a u32.
- Other 8-byte pointer views of DAT words: `UnkType1Src.unk20` and `.events` (type 3, `scripted_actor_effects.c`),
  `UnkRegisteredObject.linkedItem` (7/0x3A, `radar_display.c`, which also writes a pointer into the item), and the
  header views `SceneObjectList.items` (`player_craft_physics.c`), `TrainDat.ptrs` (`npc_train_car.c`), `CmTable.refs`
  (`music_zones.c`), `SceneDat.items` (`song_slots_cues.c`) and `UnkType1LevelDat.cmds` (`scripted_actor_effects.c`).
- `music_zones.c` reads a `u16` at item + `refOff` + 0xA6; what `refOff` points at is not known.
- `dat_npc_setup.c` reads `**(u16 **)(item + 0xC)` on a native `DatSpawnParams` whose `target` is at 0x18.

With these, `boot_demo` passes `updateDestructionDebrisNpc` and stops in the level cutscene's first draw:
`addSkyHorizonScreenRects` (sky.c:787) ← `skyNpcHandler` ← `slotDispatcherIter` ← `terrainRenderNpcHandler` ←
`renderCutsceneNpcs` ← `cinematicLoopBody`. `struct SkyDrawCtx` views the render message (an array of pointers) with
`u8 pad04[0x10]`, so natively `clip` is read from the wrong slot.

### The demo reaches a stable mission frame (Task 6)

The attract demo cycles `gGameSettings.demoId` 0 to 5, so a 3600-frame `boot_demo` plays several demo missions in a
row. Each was run on its own until it played through; every stop below was fixed by name, with a test seen failing
first. The pattern behind almost all of them: a game view written for 4-byte pointers (a raw offset, a `u8 pad[N]`, an
`s32` holding an address) that natively lands on the wrong field.

Stops before the frame-300 checkpoint (in the order hit):

| File | What | Why | Test |
|---|---|---|---|
| `src/main/sky.c` | `SkyDrawCtx` and the sky `MeshInstance` read by name | `u8 pad04[0x10]` and raw mesh offsets put `clip` and the matrix in the wrong slots (the Task 3 stop) | `test_game_camera` |
| `port/src/gfx/addr.c` | `rs64_gfx_reexec_if_aliased` re-executes `rs64` when the image is loaded where its addresses alias the arena window | a segment address could fall inside the executable and be drawn from code | boot tests |
| `src/main/subtitles.c`, `src/main/mesh_objects.c` | the subtitle light loop and `findModelChildNodeByName` by name | raw node offsets | `test_game_camera` |
| `src/mission_overlay/music_zones.c` | the music-zone reference is the low halfword of the word at item + `refOff` + 0xA4 | a halfword view of a big-endian word | `test_game_sound` |
| `src/main/resource_tracking.c` | `OverlayMeshModel` copied with `zmemcpy` of its native size; `model` is `void *` | the N64 size cut the copy; `(s32)model` cut the address | `test_game_actor` |
| `src/main/cockpit*.c` | cockpit views and `nudgeCockpitSway` by name | raw offsets | `test_game_camera` |
| `src/main/song_slots_cues.c`, `src/mission_overlay/dat_event_triggers.c`, `player_craft_physics.c` | `SceneDat.items`, `DatObjectList.objs`, `SceneObjectList.items` are `u32` | 8-byte pointer views of 32-bit DAT words | `test_game_npc`, `test_game_sound` |
| `src/mission_overlay/object_context_pool.c` and actor views | actor pool slots are 2 x 0x1AC, the block header and the sub view at 0x10 are native, `unk006[0x10E]`, sub-view pointers `u32` | the N64 slot size could not hold the native actor; sub views landed 4 bytes early | `test_game_pool`, `test_game_actor` |
| `src/mission_overlay/npc_ground_troops.c`, phased and structure-spawn views | by name | raw offsets | `test_game_actor` |
| `port/src/assets/demo.c` | `rs64_demo_swap` byte-swaps the demo's recorded timesteps on load | they were read big-endian, so the demo ran on garbage frame times | `test_asset_demo` |
| `src/main/effect_objects.c` | `SegmentSphereHit.part` is `u32`; the hit buffer is `f32 hit[sizeof(struct SegmentSphereHit) / sizeof(f32)]` | the writer fills 0x28 bytes into a 4-float buffer: on the N64 the overflow lands in unused locals, natively it overwrote others | `test_game_camera_los` (ASan) |
| `port/src/assets/dat.c` | spline token strings kept (`mark_spline_tokens`) | the shipped data has string offsets in type 3 tokens (open guess 63) | `test_asset_dat` |

Stops after the checkpoint (frames 300 to 3600, demos 0 to 5):

| File | What | Why | Test |
|---|---|---|---|
| `src/mission_overlay/hud_and_pause_menu.c` | the HUD's shared head by name | raw offsets | `test_game_hud` |
| `src/mission_overlay/npc_ground_transport.c` | the transport payload by name | raw offsets | `test_game_ground_transport` |
| `npc_debris_field.c`, `npc_radar_dish.c`, `npc_shuttle.c`, `world_devastator.c` | emitter storage sized `sizeof(struct SndEmitter)` | the N64 size was too small, so emitter writes ran into the next field (a `CalcEmitter` hang) | `test_game_actor` |
| 16 files | every `findMeshInstanceNodeByName` out variable is zeroed before the call: `(X = 0, (s32 *)&X)` | the finder writes 4 bytes, so the top half of an 8-byte pointer kept stack garbage (`turretBoneBegin`) | `test_game_turret`, `test_game_player_render` |
| `npc_water_craft.c`, `npc_turret.c`, `npc_tank_droid.c` | turret and hull nodes by name; `(s32)model` truncations removed | raw `mesh + 0x28` and node offsets | `test_game_water_craft`, `test_game_turret`, `test_game_tank_droid` |
| `src/main/shield_ripple_npcs.c` | shield views by name | raw offsets | `test_game_shield` |
| `src/main/world_devastator.c` | the turret handler reads `NpcContext`, the mesh matrix, the object entry and the joint nodes by name; the turret init, vortex mesh and turret owner views take their offsets from the real structs | raw offsets | `test_game_actor` |
| `src/cinematic_overlay/cutscene_player.c` | the Y-wing cockpit and the missile mesh use `meshdef0[0]` by name | `pad[0xC]` and `+ 0x1C` put the node in the mesh header (demo 2's level cutscene crashed in `processSceneNode`) | `test_game_camera` |
| `player_ywing.c`, `player_awing.c`, `player_vwing.c`, `player_naboo_starfighter.c` | the render message read as `struct NpcRenderMsg` | `arg[0]` / `arg[2]` as `u32` read halves of pointers (demo 2) | `test_game_player_render` |
| `player_awing.c`, `player_falcon.c`, `player_tie_interceptor.c`, `player_vwing.c` | the craft state is allocated with `sizeof` of its type | `rs_malloc(sizeof(*state))` on an `s32 *` allocated 4 bytes, so state writes overwrote heap block headers (demo 3: the next `rs_malloc` failed and a DMA went to NULL) | `test_game_player_render` |
| `player_awing.c`, `player_vwing.c`, `player_xwing.c`, `player_ywing.c`, `player_snow_speeder.c`, `npc_radar_dish.c` | node matrices through `struct meshdef0_inner`; A-wing and V-wing state by field name; the speeder's player flags by name | `+ 0x1C` and raw state offsets | `test_game_player_render`, `test_game_actor` |
| `src/menu_overlay/menu_screens.c` | helmet, controller and medal models linked and posed by name | raw node offsets | `test_game_menu_models` (ASan) |
| `src/mission_overlay/npc_debris_field.c` | `NpcDebrisTemplate.meshName` is a `u32`; the slot view reads `NpcContext.ctx` and `.flags` by name | an 8-byte `char *` over a DAT word (demo 3, `instantiateHobObjectByName`); `flags` at 0x14 read half of `frame`, so the parent path ran on a NULL parent | `test_game_actor` |
| `npc_at_at.c`, `npc_at_st.c`, `src/main/mesh_objects.c` | AT-AT and AT-ST model, header and joint views take their offsets from `MeshInstance`, `object_entry` and `meshdef0_inner` | `animTree` at 0x18 read the mesh header (demo 4, `flattenAnimTreeAndAllocateSlot` on NULL) | `test_game_actor`, `test_game_camera` |
| `include/main/explosion_effects.h`, `explosion_effects.c`, `player_craft_physics.c`, `npc_water_craft.c` | the wake's trail offset and palette are `void *` | they went through `s32`, cutting stack addresses (demo 4, `attachEmitterToNpc`) | `test_game_wake` (built as PIE) |
| `include/main/random_effect_npcs.h`, `random_effect_npcs.c`, `port/src/smoke_ramps.c` | `gSmokeColorRamp` and `gSmokeColorRampAlt` live in the low block (`rs64_smoke_ramp`) | emitters keep their palette in a 32-bit word; a bss address above 4 GB faulted when the particles were drawn (demo 4, `spawnEmitterParticle`) | `test_game_wake` |
| `src/main/effect_objects.c`, `src/main/player_struct_init.c` | the view cameras anchor on `gPlayers[i].inner.craftMatrix` and read `inner.craftAngles` by name | `gPlayers + 0x254` / `+ 0x284` are the N64 offsets; natively they pointed into the middle of the player, so a chase camera's matrix held NaN and `raycastTerrain` indexed `tile_indices` by `(s32)NaN` (demo 0's second play) | `test_game_camera_los` |

With these, `boot_demo` runs to `mission_frame#60` (FRAMES 3600, `WILL_FAIL` removed; per-run timeout 1800 s, CTest
timeout 2400 s), about 650 s on this machine. Demo 5 plays only every fifth cycle (`cycleIdleDemoId`). Since 3b Task 6c
every demo plays its 840 recorded steps, so the 3600-frame run plays demos 0 to 3 in full and ends in the fifth
mission, demo 4, at its frame 240 (`frame 240 pos 76.2497 3.95165 45.3529`).

Found and not fixed (not reached by the six demos):

- `menu_screens.c`: `allocControllerLabelLines` / `drawControllerLabelLines` build a node, mesh and faces by hand at
  raw offsets (label + 0x38 node, + 0x48 / 0x84 meshdef1, + 0x54 matrix, faces at 0xE0 / 0xF0, stride 0x1B8).
- `npc_spawn_groups.c`: raw `s + 0x1C` views.
- Harmless while the arena sits below 4 GB: `(s32)group` in `snd_file_parsing.c`, the Naboo starfighter's `s32` node
  slots (written and read only as `s32`), the hangar's `s32 modelInstance`.

### The attract demos play through (Task 6c)

Each demo was run on its own (a probe set `gGameSettings.demoId`) with a per-frame trace of the player and of every
hit on a destructible structure. Before the fixes, after 3b Task 6b: demo 0 was failed at frame 298, demo 1 crashed at
frame 379, demo 2's player died at frame 771 and demo 4's at frame 480; demos 3 and 5 played through. Every enemy hit
did 3200 damage. After them every demo stays in the playing state for all 840 steps, ends with the demo's own end
(step 840, result 4) and the player alive. Recorded game time: demo 0 42.2 s, 1 44.8 s, 2 36.8 s, 3 31.5 s,
4 42.3 s, 5 48.6 s (840 frames; about 28 s at 30 frames a second).

| File | What | Why | Test |
|---|---|---|---|
| `port/src/assets/weapon_info.c`, `src/main/npc_cues_emitters.c` | `weapon_info` is swapped as halfwords after `load_asset` | the game reads it as a `u16` table per difficulty; read big-endian, the enemy blaster's 10 became 2560 (x 1.25 = 3200), so one shot destroyed any homestead and enemies killed the player in seconds (guesses 64, 68) | `test_asset_weapon_info` |
| `objective_tracking.c`, `slot_action_dispatch.c`, `npc_cues_emitters.c`, `scripted_actor_effects.c`, `npc_probe_droid.c`, `npc_shuttle.c`, `world_devastator.c`, `npc_wingman.c` | the hit pointer at 0x08 of each self-built message 5 is a pointer (`void *`, `f32 *`), stored as NULL | the field was `s32` or `f32`; receivers read 8 bytes there, so a zero became a garbage pointer (demo 1: a wingman's crash into an AT-PT sent `spawnNpcAnchoredEffectSlot`'s message, and `spawnNpcHitImpactEffects` faulted at `0xa00000000`) | `test_game_hit_msg` |
| `port/src/n64_libm.c` | game code links libultra's `sinf` and `cosf` | the host's differ in the last bit and for large or non-finite arguments, so a replayed demo drifts from the N64 flight | `difftest_libm` |

### The world draws in a mission frame (Task 6b)

Mission frames showed only the HUD on a near-white field (open guess 69). Every opcode was handled and no command
failed; a dump of one frame's draws showed two game views at fault:

| File | What | Why | Test |
|---|---|---|---|
| `src/main/effect_objects.c` | `registerSceneNodeInline` and `setViewCameraAndInvertRotation` write the view matrix into `SceneViewCamera.mtx` by name | `camBlock + 0x2C` is the matrix only with 4-byte pointers; natively it is `centerY`, so each frame the inverse camera rotation overwrote `centerY`, `fov`, `nearPlane` and `farPlane`, the viewport centre went to y 2825 and the world was drawn below the screen | `test_game_camera_los` |
| `src/main/display_list_builder.c` | `gDPSetDepthImage` takes `gDepthBuffer` itself | the game turns its KSEG0 address into a physical one by taking 0x80000000 off; natively the buffer's address has no such offset, so the depth image never matched the colour image of the depth clears, and the renderer drew the full-screen depth clear before the HUD (fill `0xFFFCFFFC`) as a near-white rectangle over the world | `test_game_grid` |
| `src/mission_overlay/mission_flow.c` | `PrimaryViewSetupView` lines up with `SceneViewCamera` (four pointers first) | `pad0[0x14]` put the cutscene bars' `height` in the late list pointer and `fov` in `width` | `test_game_camera` |

### Terrain, sky and radar (Task 6d)

Demo 0's frame 300 showed the HUD, a few terrain tiles, the clear colour where the ground and sky should be, a black
rectangle at the top right and an empty radar ring (guesses 71-73 in `../ISSUES.md`). A dump of the frame's draws
found these
causes:

| File | What | Why | Test |
|---|---|---|---|
| `src/main/terrain_grid_raster.c` | `buildVisibleTerrainGridAroundCamera` returns the farthest cell's `&mesh->face`, and `terrainRenderNpcHandler` stores it in `faceList` by name | `farthest + 0x14` is the cell's mesh pointer only with 4-byte pointers; natively it is `col`, so the far face list started at garbage and most visible tiles never drew | `test_game_camera` (2 failures before) |
| `port/src/gfx/geometry.c` | 0x05 quads are drawn A-B-C, A-C-D | the world is y down; A-C-B tiles faced down and `G_CULL_BACK` hid 411 of 428 | `test_gfx_geometry` (11 failures before) |
| `port/src/gles/shader.c`, `port/src/gfx/rect.c` | clip y maps down the screen; the sprite's texel row 0 is at the smaller clip y | the Factor 5 viewport does not negate y, so every 3D frame was drawn upside down, the camera seemingly below the terrain | `test_gles_draw` (`clip_y_grows_down`), `test_gfx_rect` |
| `port/src/gfx/geometry.c` | only `G_CULL_BACK` culls | the sky (0x3000) and radar (0x1000) were culled whole | `test_gfx_geometry` (2 failures before) |
| `include/hob.h` | the face material pair is `unk0A`, `material_index` natively | `meshdef1_offset_convert` read the word's low half, always 0, so every HOB face took its file's first material: the sky drew a 2x2 texture and the X-wing lost its markings | `test_asset_hob` |
| `src/mission_overlay/hud_and_pause_menu.c` | `PauseRenderCtx` pads with two pointers | its `u8 pad04[8]` put the radar in the world list (third camera list) instead of the overlay list (fourth), so it was drawn in world space behind the camera | `test_game_hud` (2 failures before) |
| `src/mission_overlay/radar_display.c` | `RadarFaceView` keeps each s/t pair t first | the renderer reads a pair as one word with s high, as `LetterWheelFace` does | `test_game_hud` |
| `port/src/assets/hob.c` | an unlit face's colours stay bytes when its normal offset equals its colour offset | the halfword swap of the normals region reordered the colour bytes: homesteads drew pale blue, other models yellow or olive | `test_asset_hob` |
| `port/src/gfx/geometry.c` | 0xBE writes other mode high | it wrote the low word, so no draw was ever bilinear and the render mode gained stray bits | `test_gfx_f5` |
| `port/src/gles/draw.c` | bilinear 3D draws sample half a texel on | GL puts texel centres at n + 0.5, the RDP at n; wrapped sky tiles showed seams | `test_gles_draw` |

## Milestone 3c: level 0 by hand

### The live-mission harness (Task 1)

`--complete-mission N` (desktop only, `port/src/mission_hooks.c`, `test_mission_hooks`) calls the game's own
`requestMissionComplete()` on the first mission frame at or after N in play mode (`mission_flow.c` patch). New
milestones: `pause_menu`, `player_respawn`, `mission_end` (after `mission result N`), `extro_cutscene` and
`results_screen` (decisions.md, 3c Task 1). `port/tests/mission.cmake` and `rs64_add_mission_test` add extra
arguments, a timeout and expected lines to the menu test script (`mission_cmake_cases`). `mission_demo_complete`
completes attract demo 0 at frame 120 and reaches the extro and the results screen with no fix needed.

Stops found, left to Tasks 3 and 4:

| File | What | Status |
|---|---|---|
| `src/menu_overlay/intro_crawl.c` | `buildIntroCrawlTextMesh` (line 624) crashes on the first launch from the hangar: it casts `gIntroCrawlGlyphFaces` and `&work` to 32-bit integers to index them, so natively the address loses its top 32 bits | fixed in Task 3 (below) |

### The picture placed as the N64 VI does (Task 1b)

The owner's title capture showed the port's picture 7% too tall and about 8 lines too high: the port stretched each
frame's rows over the whole output. Frames are now placed from the VI mode the game sets (decisions.md, 3c Task 1b).

| File | What | Status |
|---|---|---|
| `port/src/os/vi.c` | `osViModeTable` was 56 zeroed modes, so every mode the game built from it was empty, and `osViSetMode` kept only the pointer | fixed: ultralib's `vitbl.c` (2.0I, 42 modes) is compiled in; `osViSetMode` keeps a copy, `osViSetSpecialFeatures` records its flags (`test_vi_modes`) |
| `src/main/video_scheduler.c` | `initVideoSubsystem`, `swapBufferWithViMode` and `selectAndApplyViMode` write `vStart` by 16-bit halves; natively the halves are swapped, so the title's lines 51-493 came out as 19-525 | fixed by name: `VI_VSTART_FIRST`/`VI_VSTART_LAST` and swapped `VI_VSTART*_HI`/`_LO` in the `video_types.h` patch (`test_game_video`) |
| `port/src/gles/draw.c`, `shader.c` | frames stretched to the output by the last scissor's height | fixed: `vi_place.c` turns the mode into a top, a height and rows per line; the vertex shader maps y through `u_ymap`, scissors are clipped to the picture and the rest is cleared black (`test_vi_place`, `test_present`) |
| `port/src/hand_asm.c` | `floatToInt` (`asm/main/080E0.s`, the one `trunc.w.s`) was hand-written assembly with no native body; its only caller is `updateRumbleMotors` | fixed: written in C, truncation toward zero, `0x7FFFFFFF` for NaN and values outside the s32 range (`difftest_float_to_int`) |

### The audio clock under load

`test_os_ai` failed once in a full `ctest -j4` run. Under load (24 busy loops on 12 cores: 50 of 50 runs failed; 12
loops: 47 of 50; 6 loops: 4 of 50; the boot, menu and slow tests at `-j4` alongside: 7 of 50) its timing cases ran
long. The device was right: it chains each buffer's end from the last one, so late wakeups do not add up. The extra
time was the test's own thread refilling late, which empties the FIFO and restarts the clock as on the N64, plus
one late final wakeup (decisions.md, 3c audio clock).

| File | What | Status |
|---|---|---|
| `port/tests/test_os_ai.c` | the buffer-rate, drift, event and length cases checked wall-clock windows a few ms wide, narrower than scheduler delays under load | fixed: `rs64_ai_set_clock` (`port/src/os/ai.c`) lets the test drive a fake clock; the deadlines must chain exactly when every wakeup is 5 ms late, an underrun must restart from the time the buffer is queued, and one real-clock case only checks that 6 long buffers never finish early or take twice as long; 0 of 50 failures under each load above |
| `port/tests/test_os_ai.c` | the one real-clock case kept an upper bound of twice the expected time, which a busy machine broke in a full `ctest -j4` run on 2026-12-22 (1045.8 ms for 418.0) | fixed: the real clock is checked only for finishing early (`real_clock_never_finishes_early`). What the upper bound was for is proved without timing: on the fake clock every buffer waits once for the end of the last (`every_buffer_waits_for_its_end`) and ends at the exact time (`deadlines_chain_despite_late_wakeups`), and with the real clock the end time asked for lies between two readings taken around it (`real_clock_gives_the_end_time`). A case is stopped as hung after 60 s, not 5. With 600 busy loops on 12 cores, 4 at a time: 0 of 40 runs failed, 1 of 40 with the old test; held still for 1.5 s mid-run: 0 of 3 against 3 of 3. Devices that never wait, run at half or double speed, restart from the wakeup, read another clock or sleep too long all fail |

### Code first met when flying by hand (Task 3)

The sweep read the code a hand flight reaches that the attract demo did not: live controls, the craft's crash and
death paths, the cockpit view, weapons and the HUD frame, wingmen and scripted actors, the pause menu, the save and
high scores, the results screen, the extro and the bridge. Each fix is patched by field name and has a test that
failed against the old file.

| File | What | Status |
|---|---|---|
| `src/menu_overlay/intro_crawl.c` | the crawl text indexed its glyph faces as `face * 0x38 + (u32)gIntroCrawlGlyphFaces` and its vertices as `vbytes + (s32)&work` (a stack address cut to 32 bits: the crash on the first launch); the camera block kept `lights`, `lateList` and `earlyList` as `s32`; the line, mesh and face-group list views padded to N64 offsets; glyph texture coordinates were written as 8 halfwords | fixed: `&gIntroCrawlGlyphFaces[face]`, `work.verts + vbytes`, pointer fields, pads by `offsetof` into `meshdef0_inner`, `meshdef1` and the text mesh, uv as 4 words with u in the high half (`test_game_intro_crawl`); `menus_mission_start` now reaches `mission_frame#1` and is no longer `WILL_FAIL` |
| `src/mission_overlay/hud_targeting.c` | `struct HudCam` (the scene camera `updatePlayerHudFrame` draws into) had N64 offsets, so the crosshair and lock markers were linked into the camera's `lights` pointer; the first live mission frame then crashed in `transformLightByType` walking the light list | fixed: pointer-sized pads, fields line up with `SceneViewCamera` (`test_game_hud`) |
| `src/mission_overlay/player_craft_physics.c` | `PlayerCraftFlagsView` read `stateFlags.flags` at the N64 offset 0x184 of `gPlayers` (natively the low half of `unk170[1]`): hits, the death spiral, crashes, respawn and the ground wash read the wrong bits; `crashPlayerCraft` wrote health through `craft + 0xC0` (natively the shadow pointer); `PlayerNormalView`, `UnkPlayerSlotPos` (`setPlayerCraftPushVelocity`) and `PlayerHealthView` used N64 offsets; the 13 rumble patterns (24 bytes natively) were written into a `u8[13][12]` array | fixed: pads by `offsetof(struct player_struct, inner.stateFlags.flags)` and friends with the native stride, `craft->currentHealth = 0.0f`, `gRumblePatterns[13][sizeof(struct PlayerRumblePattern)]` (`test_game_craft`) |
| `src/mission_overlay/cockpit_model.c` | `accumulateVectorInObjectFrame` read the craft's forward and up axes as floats 4 and 7 of the player struct (natively inside `pos` and `fwd`): cockpit-view blaster muzzles of every craft and the Y-wing ion cannon | fixed: `craft->frame.v.fwd` and `.up` (`test_game_hud`) |
| `src/mission_overlay/hud_and_pause_menu.c` | `PauseRenderTarget` put `width`, `height` and `depth` 4 bytes early (depth read `fov`, not `nearPlane`); `PauseMedalObj` took the medal node at 0xC of the mesh instance; `PauseMedalModel` set the medal's lights at 0x10 of the `meshdef1` (natively `sourceMesh`) | fixed by `offsetof` and pointer pads (`test_game_hud`) |
| `src/mission_overlay/npc_wingman.c` | the TIE radius read `object_entry + 0x44` | fixed: `object_entry->afloat_list[2]` (`test_game_wingman`) |
| `src/mission_overlay/scripted_actor_effects.c` | `executeActorType1Effect` tested `waitBooleanIdx` and `waitCountIdx` as one big-endian word with mask `0xFF00FF00`, which natively picks the value and pad bytes, so scripted actors skipped their objective waits; the type-4 name message put `kind` at 0x1C where the TIE reads 0x18 | fixed: `TYPE1_WAITING(s)` ORs the two index bytes; the cursor pads to 0x18 (`test_game_hud`) |
| `include/save.h` | the high-score medal bitfield was laid out for big-endian allocation, so the high-score screen showed gold, silver and bronze counts from the wrong bits | fixed: fields listed from bit 0 (`test_game_save_slots`) |
| `src/menu_overlay/medals_and_rank.c`, `port/src/assets/medal_info.c` | `medal_info` was read in N64 byte order: every medal threshold on the results screen and every medal award was wrong | fixed: `rs64_medal_info_swap` swaps each 12-byte record (a float and four halfwords) after `load_asset` (`test_asset_medal_info`) |
| `src/menu_overlay/menu_screens.c`, `src/cinematic_overlay/cutscene_player.c`, `src/main/resource_tracking.c` | the env-map UV writers stored u and v as two halfwords where the HOB converter keeps each texture coordinate as one word with u in the high half, so u and v were swapped (craft canopies and chrome, the pause and results medals, the ending cutscene); the medal and cutscene face-group views padded to N64 offsets | fixed: one word per vertex, face-group and mesh views by `offsetof` (`test_game_camera`, `test_game_menu_models`) |
| `src/cinematic_overlay/cutscene_player.c` | cutscene culling read the radius at `object_entry + 0x44` and the view matrix at `view + 0x2C`; `applyInitialWingAngles` read the entry index from the high half of `param0`; the fade overlay's alpha was byte 0x2F of the ui element | fixed: `CUTSCENE_ENTRY_RADIUS`, `CUTSCENE_VIEW_MTX`, `param0Lo` first, `offsetof(struct ui_element_mk2, rgba.a)` (`test_game_camera`) |

Checked and not a view: `input_and_demo_playback.c` (control settings, `gPressOnlyButtonMask`, bindings); the pause
menu table, `savedPressOnlyMasks` and the flag 4/8 toggles (whole `u32` unlock words); `objective_tracking.c` and
`missionStats`; `endMissionCleanup`, `advanceRespawnSequence`, `calculateFriendliesSaved`; `syncMissionUnlockBitsToSettings`
and the save write (host order, self-consistent); `(u8 *)&gMissionState + 0xC` (`medalPerLevel`, no pointers before it);
`menuOverlayInit` screen 3; `bridge_level_select.c`; `menu_voice_lines.c`; `remapMeshFaceMaterial` (the native
`as_pair` order already keeps `unk0A` in the low half).

Left as they are: heap and DAT addresses kept in 32 bits (`loadFont((u32)table)`, `gMenuCameraSetup.scene` saved in
an `s32`, `xformA`/`xformB` and `burstPos` in the cutscene player, `(u32)curFace`), since the arena sits below 2 GiB.

Deferred, with why:

- `cutscene_player.c` event 15 (`CutsceneDebrisMsg`, `CutsceneDebrisObj`): views of a building NPC's message and
  context whose receiver is not found yet; only an extro with a debris field reaches it. Task 6 checks it if the
  level 0 extro uses event 15.
- `menu_init_and_unlocks.c` `DebugChooserCameraSetup`: the debug level chooser only.
- `UnkPlayerMtx` in `player_craft_physics.c` strides `gPlayerCraftMatrices` by the N64 player size: right for player
  0, the only player.

### Scripted flight to a stable mission frame (Task 4)

`mission_fly` (`fly_level0.txt`) launches level 0 from a fresh save and flies it from a script, with `--fixed-step`
since 2026-12-24 (decisions.md, "Fixed step for `mission_fly`"; the runs below had a varying frame time), on the
game's default controls (decisions.md, 3c Task 4): stick left, right, climb and dive (40 polls each), A (thrust) 90
polls, B (blasters) held 600 polls, C-left (torpedoes) pressed 14 times against 6 carried, Z and R held 30 polls,
C-up, C-down and C-right (S-foils) once, then idle; it exits at `mission_frame#60` (mission frame 3600). The first run
passed; the screenshot runs then hung, and 5 of the 7 runs that got past frame 900 hung.

| File | What | Status |
|---|---|---|
| `src/mission_overlay/object_orientation_steering.c`, `src/main/npc_cues_emitters.c` | the craft collision probe (`findProbeNpcHit`) and the weapon cue owner query send message 11 with a 4-byte query (`ProbeQueryMsg`, `CueTypeQuery`), and a destructible building answers with an s32 health at offset 4 (`DebrisInfoMsg`, `craft_npc_spawning.c`). On the N64 that word is a dead stack slot (the source notes it as an original bug); natively it overwrote the probe's chain iterator, so `deflectCraftFromCollisions` looped forever once the player flew near such a building and the watchdog aborted after 5 s (mission frames 900 to 2600, varying with the host clock) | fixed: both queries get the `health` field natively, so the answer lands inside them (`test_game_hit_msg`); after it, all 8 runs that passed frame 900 reached their exit frame (1800 or 3600), against 2 of 7 before |

### The pause menu, quitting and game over (Task 5)

`mission_roundtrip` (`pause_quit.txt`) launches level 0 from a fresh save, presses Start during the opening
cinematic, twice at `mission_start` and once during the dim-out after resuming, toggles auto roll (flag 4) and
subtitles (flag 8) in the pause menu, quits from the abort page and goes through the results screen to the bridge.
`test_game_pause_save` reads its save back through the game's loader and checks both bits in both copies.
`mission_game_over` (`game_over.txt`) dives into the ground three times, pressing Start during the first respawn,
and goes through the game-over results screen, the Elite Rogues table and account select to the bridge
(decisions.md, 3c Task 5). The pause menu, the quit, the respawns and both results screens needed no fix.

| File | What | Status |
|---|---|---|
| `src/menu_overlay/menu_screens.c` | `runMainMenu` reads `resetEliteRoguesState`'s return value as the Elite Rogues state (an original bug that works on the N64 because the function leaves `&gEliteRoguesState` in `v0`); natively the void function returned garbage, so the table shown after a game over crashed in `eliteRoguesMenuHandler` at address 0x4 | fixed: `resetEliteRoguesState` returns `&gEliteRoguesState` natively (`test_game_save_slots`) |

### Mission complete, the extro and the results screen (Task 6)

`mission_results` (`complete_level0.txt`) launches level 0 from a fresh save, turns and fires, has
`--complete-mission 600` call `requestMissionComplete()` (milestone `mission_complete`), presses Start twice during
the mission-complete phase, then waits for `mission_end` (`mission result 1`), the
extro on the cinematic overlay, the results screen on the restored menu overlay and the bridge, launches again (the
bridge now offers level 1) and exits 10 s into that second mission, which must print a `frame N pos` line. `test_game_results_save` reads its save back
through the game's loader: both copies have level 1 unlocked, no medal for level 0 (the results screen says no new
medal: 0:21, one kill, 0% accuracy against 5:00, 27 and 5% for bronze) and rank trainee. Against the
`menus_bridge` and `mission_roundtrip` saves it fails, as it should (decisions.md, 3c Task 6).

Nothing needed a fix: the exit fade, `endMissionCleanup`, the extro after the mission overlay, the results screen,
the save write, the bridge and the second launch all ran on the first try. Checked on the way:

- Level 0's extro runs cutscene event 15 three times, with `param0` 5, 6 and 7 (a probe build printed them). Those
  cases only fill native effect slots and spawn debris and smoke; the deferred `CutsceneDebrisMsg` and
  `CutsceneDebrisObj` views belong to cases 0 to 4 (named buildings in other levels), so they stay deferred.
- The black disc that grows over the results text after the second A is the game's own iris-out (`gMedalShSprite`,
  the soft `medal_sh` disc in black, scaled up in state 5), not a stray sprite.
- The gold medal's env-map shine matches the owner's video; guess 79 is confirmed for the medal. The diffuse light
  (guess 83) and the no-medal emblem's centre (guess 84) are open.

### The title frame rate under load

`title_rate` (at least 200 frames in the 10 s after the title) got about 300 frames alone but 139 in a full
`ctest -j4` run. With 12 busy loops on the 12 cores it got 98-136 frames, and two of six runs timed out before the
title. The cause was not the thread hand-off (each switch waited 40-190 µs) but the render thread's CPU time: 17 ms a
title frame, run at a third of its speed once every core was shared (decisions.md, 3c side: thread hand-off). Since the
fix, the title runs at 600 frames in 10 s alone, 477-552 with 12 busy loops and 499-532 with 24 (94 before).

| File | What | Status |
|---|---|---|
| `port/src/gfx/texture.c` | every frame decoded each texture again, and each texture lookup hashed 4 KiB of TMEM a byte at a time | fixed: decoded textures are kept across frames by key and copied into the frame; the hash reads 8 bytes at a time (`test_gfx_texture` `decode_reused_across_frames`, seen failing first) |
| `port/src/gfx/tmem.c` | LoadBlock copied each byte into TMEM through two function calls | fixed: whole words are copied as two 4-byte halves, swapped on odd rows (`loadtile_odd_row_swap`, `oversized_load_clamped`) |

### The stall under load

Under heavy CPU load, boot, menu and mission runs sometimes stopped until `--timeout`: before the title, in the level
cutscene, in a mission or at the Elite Rogues table. With 12 unoptimised `mission_game_over` runs and 12 busy loops on
the 12 cores, 11 of 12 stalled. Every dump showed `viRetraceHandlerThread` blocked sending to
`gRetraceWaitMesgQueue` (1 of 1) with no thread receiving, and the game thread either spinning in
`while (!sndIsIdle())` (the synth that would silence the voices runs as a retrace callback on that same blocked
thread) or waiting for `gGfxTaskDoneMesgQueue`. The retrace handler sends to that queue while
`gRetraceWaitActive` is set, and `waitOnVideoQueue` sets it, receives, then clears it. The handler blocks for good
only if it runs two retraces between the game thread's receive and its clear, which a few instructions on the N64
never allow. Natively it happened two ways: a retrace posted while the handler was still busy was queued and run
straight after the first, and when the host starved the game thread for more than a frame, the next retrace ran the
handler again before the game thread was back (decisions.md, 3c side: stall and mission speed). After the fix the same
12-run test stalls 0 of 12.

| File | What | Status |
|---|---|---|
| `port/src/os/vi.c`, `mesg.c`, `thread.c` | a retrace was queued whenever the VI queue had room, so a slow handler ran retraces back to back, and a starved game thread could miss the clear of `gRetraceWaitActive` | fixed: `rs64_vi_retrace` posts only when the handler waits on the queue and every lower thread that was ready when the handler started waiting has run since, unless a thread between them took the CPU (`test_os_thread` `retrace_dropped_while_handler_busy`, `retrace_held_until_preempted_thread_runs`, both seen failing first; `retrace_delivered_while_low_thread_starves` guards starved low threads) |
| `port/src/os/mesg.c` | a non-blocking send or receive that failed returned without switching, so a thread polling a queue never let a higher thread run that a host event had made ready | fixed: the failure path switches as the success path does (`noblock_recv_runs_woken_higher`, `noblock_send_runs_woken_higher`, seen failing first) |
| `port/src/os/thread.c` | the `--timeout` dump did not say what a waiting thread waits for | the dump names the queue (offset in `rs64`, for `nm`), the direction and its fill |

## Optimised build

Game code (`rs64_game` and the game-file tests) moved from no `-O` flag to `-O2` with `-ffp-contract=off` and
`-fno-delete-null-pointer-checks`, after the port's own code (3c side fix, two commits). The optimiser exposed no
failure: both full `ctest -j4` runs passed, and demo 0 run to mission frame 1200 by the old unoptimised `rs64` and the
new one gives the same player position on every mission-frame line and a byte-identical screenshot; so does demo 2.

| File | What | Status |
|---|---|---|
| `docs/port/undefined_symbols.md` | 28 undefined symbols became 12: the 15 overlay linker symbols were only read into `loadOverlay`'s local `dma`, which nothing reads natively, and the one `memset` call became inline stores | regenerated; no code change |

## Milestone 3d: every level loads

### The last hand-written routines (Task 1)

The two hand-written assembly routines the game objects still needed were generated stubs that stopped the run
through `rs64_unimplemented`. Both are now C in `port/src/hand_asm.c`, written from the target assembly, each with a
difftest against N64Recomp's translation of `build/tyler.elf`. `docs/port/undefined_symbols.md` lists no
hand-written symbol (12 to 10), and the CTest `undefined_symbols_no_hand_asm` keeps it so.

| File | What | Status |
|---|---|---|
| `asm/main/080E0.s` | `__udivdi3` (64-bit unsigned divide; only caller `computeElapsedMillis`, never called) | C in `hand_asm.c`; `difftest_udivdi3`; a zero divisor returns all ones (guess 87) |
| `asm/main/6B8B0_hasm.s` | `decrypt_ns_hmt` (the Naboo Starfighter HMT decryption; called before `rs64_hmt_load` in the `mesh_objects.c` patch) | C in `hand_asm.c`; `difftest_decrypt_ns_hmt`; returns at once for size 0 or less |

### The `--mission` harness (Task 2)

`--mission <level>` (desktop only) runs the level loop's calls from a `main_game_loop.c` patch right after the save
loads. Level 0 reached mission frame 60 and level 1 completed and returned to the title with no game fix; the stops
other levels meet are Task 5's. One start-up fix came out of a full run:

| File | What | Why | Test |
|---|---|---|---|
| `port/src/main.c`, `port/src/gfx/addr.c` | the 4 GiB crossing check runs through the re-exec (`rs64_gfx_image_placement`) instead of before it | about 1 start in 1000 loaded the image across a 4 GiB boundary and exited 2 at once, which failed a random test in a full run (`menus_mission_start` once) | `test_gfx_walk` `image_placement_retries_before_giving_up`; 3000 bare starts: 3 failures before, none after |
| `port/src/main.c`, `port/src/gfx/addr.c` | a re-exec that cannot start reports `could not re-run the program to move its image: <strerror>`; `RS64_IMAGE_TRIES` is unset once placement is settled (3d final review) | a failed `execv` was reported as the arena alias, and the try count leaked into programs `rs64` starts | `test_gfx_walk` |

### The Naboo Starfighter (Task 3)

`--cheat HALIFAX? --cheat !YNGWIE!` sets the key and the encrypted `pl_crafts/koelsch` HMT loads, in the hangar and
on level 0 with `--craft 8`. `--craft 8` without a key stops before loading.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/craft_npc_spawning.c` (`load_naboo_starfighter`) | the checks on the decrypted file go through `rs64_hmt_naboo_check` (`port/src/assets/hmt.c`), which reads the N64 layout big-endian and never past the file | the native reads took the big-endian offset and count words in host order, so every key was rejected; they also did `(u32)buf` pointer arithmetic | `test_asset_hmt` (`naboo_*` cases); `menus_hangar_naboo` |
| `src/main/main_game_loop.c` (`--mission` hook) | the `--cheat` codes run with the `data` manifest loaded | the save loader frees its manifest before the hook, and `load_naboo_starfighter` reads the HMT through `gDataManifestSlot`; `level_load_naboo` crashed with SIGSEGV | `level_load_naboo` |
| `src/main/main_game_loop.c` (`--mission` hook) | `--craft 8` with key 0 prints `rs64: --craft 8 needs the Naboo Starfighter cheat` and exits 1 (`rs64_mission_craft_ready`) | a zero key decrypts the HMT to garbage; the run would crash in the converter | `test_mission_hooks`; `level_load_naboo_nokey`, `level_load_naboo_wrongkey` |
| `src/main/main_game_loop.c` (`--mission` hook) | with `--mission`, the pass clears (`unlockAndSettingsFlags[1]` 0x20, 0x200, 0x400, `cheatCodeFlags[0]` 0x20) and the main menu's zeroing (`eliteRogueRank`, `showLegalScreen`, `unk22`, `unk23`) run before the cheats; `missionResult` is 0 after the run (3d final review) | the hook skipped what `mainGameLoop` and the main menu do before every mission, so a save with the demo bits took the demo path | `test_game_boot_mission` |
| `src/main/main_game_loop.c` (`--mission` hook) | a `--cheat` code the game does not take prints `rs64: cheat <code> not recognised`; `HALIFAX?` and the code after it are not reported (3d final review) | unknown codes were dropped silently | `test_game_boot_mission`, `test_mission_hooks` |

### Views and assets first met on other levels (Task 4)

Before any sweep run, the code no level-0 run reached was read for byte and halfword views of wider fields, raw N64
offsets into structs with pointers, pointers kept in 32-bit integers, N64 sizes and message layouts that differ
between sender and receiver: the twenty level scripts `lv_1.c` ... `lv_k.c`, `player_t16.c`, `npc_dat_item_actor.c`,
`heavy_mech_effects.c`, the player crafts other than the X-wing, the level NPCs (AT-AT and tow cable, AT-ST, AT-PT,
probe droids, trains, water craft, shuttles, power-ups, the Trench Run and Hoth checks), `dat_item_helpers.c`,
`objective_tracking.c` and the 3b leftovers. Each fix is patched by field name and has a test. Not every test was seen
failing against the old file when Task 4 landed: the tow cable, AT-AT and AT-ST camera, AT-ST shadow, A-wing gun yaw and
train gun tests checked a helper against itself, and the TIE Interceptor check was never run against the old
allocation. The 3d final review rewrote those to drive the real function through recording stubs and saw each fail with
its fix reverted in `build/native/patched` (marked "final review" below).

| File | What | Why | Test |
|---|---|---|---|
| `src/main/heavy_mech_effects.c`, `include/main/heavy_mech_effects.h` | the detached-part handler keeps its node as a 32-bit arena address in `struct HeavyMechPartState`, sets `npc->frame` by name, reads the spawn template as the shared native `struct HeavyMechPartTmpl` (owner slot, name, velocity, gravity, timer, bounce, pivot, spin) and the owner as `struct NpcContext`; `setRandomPartLaunch` writes the template by name; `HmNode` and `MeshParentNode` pad to `meshdef0_inner.mtx` | the node pointer at +4 ran into the frame at +8, the frame was written into `npc->ctx` (offset 8 natively), the name was read as an `s32` at +4, every template field 4 or 8 bytes off, the owner's slot and priority read from the frame pointer, and node matrices one float early: every detached AT-AT, AT-ST, devastator and generator part | `test_game_levels` (part detach, launch, spawn, node offsets); `test_game_actor` (the four callers' templates) |
| `src/mission_overlay/npc_at_st.c` | `AtStHeavyMechTmpl` pads to the shared template's velocity | its `pad00[8]` put the velocity where the name pointer is | `test_game_actor` |
| `src/mission_overlay/tow_cable.c` | each cable segment's matrix goes to `seg->mesh.meshdef0[0].mtx` | `seg + 0x68` is that matrix only with 4-byte pointers; natively it overwrote the node's parent, child and mesh pointers (Hoth) | `test_game_levels` (drives `renderTowCable`; final review) |
| `src/mission_overlay/npc_at_at.c` | the object init writes `AtAtActor.state` and `headTurnSpeed` through setters after the struct; the head and joint parts read `struct meshdef0` fields; the terrain test takes the camera's own matrix | the view's N64 pads wrote both fields 0x24 bytes early; the parts read the flags inside the node matrix; `AtAtModel.mtx` (0x48) is not `CameraObject.mtx` (0x28) | `test_game_actor` (camera: drives `npcAtAtUpdate` message 4 to the terrain ray; final review) |
| `src/mission_overlay/npc_at_st.c` | the head and chin parts read `struct meshdef0` fields; the camera matrix as for the AT-AT; the player AT-ST's shadow takes `NpcRenderMsg.path`; `gAtStCameraDefs` is six `struct UnkEffectPieceDef` | the parts and camera as above; the shadow read the message-5 view's word at 8 from a render message (path at 0x10); the camera table was 90 big-endian words, so each `u16` pair came out swapped and flags landed in `pad06` (the AT-ST level) | `test_game_actor` (camera and shadow: drive `npcAtStUpdate` and `playerAtStUpdate` message 4; final review) |
| `src/mission_overlay/npc_shuttle.c` | message 9 no longer has a `char *` in its first union (the kind-7 path name is read through `ShuttleNameMsg`, laid out like `UnkScriptCursor`); wing nodes and bones pad by `offsetof` | the 8-byte member moved every later field and the sub-kind to 0x1C, so every scripted message 9 (wings, waits, self-hit, path, detail level) read padding; node matrix and bone flags at N64 offsets | `test_game_actor` |
| `src/main/random_effect_npcs.c`, `include/main/random_effect_npcs.h`, `npc_shuttle.c`, `npc_train_car.c`, `npc_debris_field.c`, `world_devastator.c` | `spawnRandomScaleColoredEffectAltVariant` takes `f32 *pos` and fills a template laid out like `ColorFxParams`; the devastator vortex's hit is `f32 *` | callers passed a stack array cut to `s32`, and the template put the colour, scale and variant 4 to 8 bytes before where `ionExplosionNpcHandler` reads them | `test_game_levels`, `test_game_actor` |
| `src/mission_overlay/npc_train_car.c` | car links take the index from the low half of the whole word (`datLinkIndex`); car templates come from the type 0 list (`trainCarTemplate`); the guided gun is a `struct ActorGun` and the state is allocated with `sizeof` | `u16 idx` read the high half of a word `rs64_dat_swap` swaps whole; `TrainDat` read the type 1 count and list as an 8-byte pointer table; the gun state ran past the 0xE0 bytes asked for | `test_game_levels` (the gun: drives `npcTrainCarUpdate` message 1 to the allocation; final review) |
| `src/mission_overlay/dat_item_helpers.c` | `UnkTowardActor` places the spline argument and path speed after the native 16-byte pool header and the move type at `ActorObject.moveType` | N64 offsets: `initAnchoredActorTowardNamedDatItem` (`lv_4.c`, `lv_i.c`) read the move type from `waitCountMin` and did nothing | `test_game_actor` |
| `src/mission_overlay/player_tie_interceptor.c` | the state is allocated for the larger of its two views | `sizeof(TieState)` is 8 bytes, but the weapons view writes its lock target and position up to 0x18: 16 bytes past the block | `test_game_player_render` (separate flight-view and weapons-view checks; the weapons one fails against 8 bytes; final review) |
| `src/mission_overlay/player_awing.c` | the cockpit blaster correction reads `gunYawL` and `gunYawR` by name | `state + 0x40` and `0x44` were the halves of a node pointer natively | `test_game_player_render` (drives `playerAwingFireBlaster`; final review) |
| `src/mission_overlay/player_snow_speeder.c` | `gSnowSpeederState` is the speeder's own `struct SnowSpeederState` | an N64-offset view read `towing` from a pointer's high half, so a crash while towing never released the AT-AT | `test_game_player_render` |
| `src/mission_overlay/player_ywing.c`, `cockpit_model.c` | the cockpit-view secondary shot sets the cockpit timer through `setCockpitNpcTimer` | `ctx[5]` is `swayZ` natively | `test_game_hud` |

Checked and not a view: the level scripts (string literals and ints only), `objective_tracking.c`, `npc_dat_item_actor.c`,
`npc_power_up.c`, `npc_probe_droid.c`, `npc_at_pt.c`, `npc_water_craft.c`, `player_t16.c`, `player_falcon.c`,
`player_vwing.c`; message 9 kinds 5 and 8 from the level helpers against every receiver (kind at 0x18 everywhere but
the shuttle); `UnkNamedDatItem` (header bytes, halfword at 6, whole health words); the snowspeeder's leg points and
AT-AT messages; the Trench Run and Hoth level checks in `terrain_grid_raster.c`, `npc_turret.c`, `sky.c`,
`level_config.c` and `dat_npc_setup.c`.

The 3b leftovers: `npc_wingman.c` `wm->type` and `weaponMode`, `UnkType1Src.unk20` and `.events`,
`UnkType1LevelDat.cmds`, `UnkRegisteredObject.linkedItem`, `CmTable.refs`, the `refOff + 0xA4` halfword,
`DatSpawnParams.target` and `parseDatEventTriggers` were fixed in 3b Task 6 or 3c; `TrainDat.ptrs` is fixed above.

Left as they are, since arena addresses fit in 32 bits: the Naboo Starfighter's `s32` state words holding its node and
material pointers (`rs_malloc(0x24)` matches that layout), `(s32)&state->guidedGun` passed to `checkGunLineOfFire`
(an object-pool address), and the `findMeshInstanceNodeByName` out arguments zeroed first.

Deferred, with why: `menu_screens.c` `allocControllerLabelLines` / `drawControllerLabelLines` (menu code, the
controller screen, not a level); the raw emitter-template views in `npc_spawn_groups.c` (templates keep the N64 layout
by the 2c ruling, guess 12).

Assets (decisions.md, 3d Task 4): `part_pal`, `smkexp_PAL`, `shield_PAL` and `lights_PAL` are read only as bytes and
need no swap; `voice_pool.c` 133 and 532 are patched since 2b and the RAM branch at 337 is never taken; every reader of
the HOB tables kept as a raw copy reads them at the widths the converter swaps; all 24 DATs use only the 75 item types
`rs64_dat_swap` knows.

### Every level to its first frame (Task 5)

`level_load_01` ... `level_load_12` and `level_load_14` boot straight into each level with `--cutscene` and reach
mission frame 60 strict (no unhandled opcode, no `low block full`), as do `level_load_falcon` (level 0, craft 5) and
`level_load_tie` (level 0, craft 6). The first sweep stopped on two levels, both in the intro cutscene; level 0x0D then
stopped once more in the mission. Each fix is patched by field name and has a test that failed against the old file.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/explosion_effects.c` | the three water-spray templates (`UnkWaterSprayTemplate`, `UnkWaterSprayTemplate2`, `UnkWaterSprayTemplate3`) are laid out like the handler's `UnkWaterSprayArgs`: three pointers, four floats, the parent, then the kind as the byte the handler reads | `spawnWaterSprayNpc` padded to the parent at N64 offset 0x1C (0x20 natively, where the handler reads 0x28); the burst templates had an `f32` colour where the handler has a pointer; all three wrote the kind as a 16-bit value, whose low byte the handler reads at 0x1F on the N64 but at 0x1E natively, so the kind came out 0. The Kessel (0x0D) and Calamari (0x0F) cutscenes crashed in `npcWaterSprayUpdate` | `test_game_wake` (`checkWaterSprayTemplates`) |
| `src/main/world_devastator.c` | `struct WdNpcSelf` mirrors `struct NpcContext`: the mesh as a 32-bit arena address, then the object word, flags and slot | its 8-byte mesh pointer and 4-byte pad put `index` at 0x26, not at the slot (0x22), so each vortex spawned its spray with a wrong parent and `getNpcContextByIndex` returned NULL (Calamari cutscene) | `test_game_actor` (`devastator_npc_view_is_the_npc_context`) |
| `src/main/explosion_effects.c` | `initSpawnedNpcHealthAndDetail` reads its only caller's context, `struct PgCtx`, by name | `UnkSpawnedNpcCtx` pads to the N64 offset 0x68, so natively it read the beam mesh as the template and the template as the object, and `setObjectDetailLevel` crashed (Kessel, the power generator) | `test_game_actor` (`rs64t_actor_pg_health_init`) |

Levels 0x10, 0x11, 0x12 and 0x14 run no intro cutscene with `--cutscene`: `shouldShowCutsceneForLevelStage` returns 0
for type 0 on every level from 0x10 up, so the game goes straight to the mission, as from the menus.

## Milestone 5: pause and resume (Task 2)

Port-only fixes; no game file changed.

| File | What | Why | Test |
|---|---|---|---|
| `port/src/os/thread.c` | the watchdog's "no thread can run" check is skipped while the pause gate is closed, and the resume resets its progress stamps | a pause longer than 5 s with every game thread waiting on a queue aborted the run | `test_lifecycle_watchdog` |
| `port/src/os/eeprom.c` | the save is written to `eeprom.bin.tmp`, `fsync`ed and renamed into place | an app killed mid-write left a short `eeprom.bin`, which the next start treats as no save | `test_eeprom_atomic` |
| `port/src/os/vi.c` | no retrace while paused, and the 60 Hz schedule restarts at the resume | the absolute-time loop would have fired every missed tick at once after a pause | `test_lifecycle` (`pause_resume_100_times`) |

## Thor render fixes (2026-12-19)

| File | What | Why | Test |
|---|---|---|---|
| `port/src/gfx/geometry.c` | the triangle generator (0x05) gives grid row j the texture coordinate t = (n - 1 - j) times the step, so t runs against z; s still runs with x | every 64×64 terrain tile showed its texture upside down: the LucasArts logo in the boot cutscene (64×64 CI4 tiles on the Hoth terrain) read as mirrored letters with the gold figure broken at each tile seam, and the Hoth canyon's rock bands broke at every tile edge; desktop and Thor alike | `test_gfx_geometry` (`trigen full`, `trigen coarse`, `trigen flat`) |
| `src/mission_overlay/craft_animation_slots.c` (patch) | `scaleEngineGlowQuads` casts each rotated glow corner offset to `s32` before `u32` | a negative float cast to `u32` wraps on MIPS and x86 but clamps to 0 on arm64, so on the Thor every glow corner left or below the quad's centre collapsed onto it: level 0's X-wing engine glows were small red slivers instead of pink discs; Thor only | `test_game_craft` (`engine_glow_and_trails_read_the_craft`, built with `-fsanitize=float-cast-overflow`) |

## Thor cutscene fix: speech (2026-12-19)

No speech had ever played natively, on the desktop or the Thor: every cutscene and mission voice line was silent.
The GSM speech stream was broken four ways, so the decoder never ran (`RS64_AUDIO_STATS=1` now prints
`N speech frames`; it printed 0 for level 0's cutscene before the fix, 338 after; 244 on the Thor's demo-0 cutscene).

| File | What | Why | Test |
|---|---|---|---|
| `src/main/voice_pool.c` | `struct SpeechStream` lists the decoder's fields (the same list as `SpeechStreamDecoderSvc`), so `framesLeft` and `decodeState` sit where the decoder writes them; `advanceVoiceStateToPlaying` and `stopSpeechStreamDecode` write `decodeState` by name | the slot view padded to N64 offsets (0x11A0, 0x11DD), but natively the decoder's `OSMesgQueue` is 40 bytes, not 24, so the slot code read and wrote other fields | `test_game_speech` (layout checks) |
| `src/main/voice_pool.c` | `SpeechStreamDecoderSvc` keeps `dmaRead`, `srcAddr` and `pcmRing` as 32-bit words, like the `s32` view `initSpeechStream` writes; the DMA routine is a function handle (`rs64_fn_handle`), called through `rs64_fn_ptr` | the service view had 8-byte pointers where `initSpeechStream` wrote 4-byte words, so it read the decode state from the wrong place and would have called half a function pointer | `test_game_speech` (`the DMA routine is kept as a function handle`) |
| `src/main/voice_pool.c` | each decoded frame is swapped to N64 byte order (`rs64_swap16`, 160 samples) | the stream voice's samples go to the mixer as big-endian PCM, as the RSP reads them; the C decoder writes host order | `test_game_speech` (`N64 byte order`) |
| `src/main/voice_decode.c`, `port/src/audio/gsm.c` | the decoder state and output pass to the three GSM routines as `intptr_t`; `VoiceDecodeState.pos` sits after a native `OSMesgQueue` | `(s32)S` cut the stream's address (in the executable's bss) to 32 bits; `pos` was at the N64 offset 0x11C8 | `test_game_speech`, `difftest_gsm` |
| `src/main/streamed_voices_3d_audio.c` | `sndStreamAlloc`'s sample record keeps the buffer as a 32-bit address (`u32 addr`, the layout of `RS64SampleInfo`) and calls `rs64_musyx_voice_in_ram` after `musyxInitVoiceFromSample` | the record's 8-byte pointer shifted every field the port reads (the first speech stream crashed on a jump to `0x600100704a0`); and the port marks every address whose top nibble is not 8 as a ROM sample, which an arena address is, so the stream would have been fetched from ROM | `test_game_sound` (`stream_sample_is_a_ram_word_address`) |

## Watchdog fix (2026-12-19)

Three failures seen only in the full `ctest -j4` run after the 5 Task 4 fix: `mission_game_over` aborted by the
watchdog right after `mission_end`, `mission_fixed_repeat` aborted by it right after `save_loaded`, and
`test_os_services` counted 5 retraces where it wanted 13 to 17.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/voice_pool.c` (patch) | `shutdownSpeechStreams` and `waitForSpeechSlotsIdle` call `osYieldThread` while a speech slot is busy | the game busy-waits for the slot to reach 0, which only `serviceVoicePoolFrame` does, from the SI callback on the retrace thread (priority 117); natively a bare spin never lets that thread run, so a mission that ended while a voice line played spun for good (`endMissionCleanup` → `finalizeCurrentSpeechBuffer` → `shutdownSpeechStreams` in the abort's backtrace). New since speech plays; the same fix as `sndIsIdle` (2b Task 7) | `test_game_speech` (`check_shutdown_lets_the_retrace_stop_the_voice`, failed first by timing out in the spin) |
| `port/src/os/thread.c` | the watchdog counts a thread as spinning only for the 200 ms ticks in which its `/proc/self/task/<tid>/stat` state is `R`, and counts at most two ticks per wakeup of its own; the "no thread can run" check counts the same capped ticks | a game thread blocked in the kernel (state `D` in `p9_client_rpc` or `folio_wait_bit_common`: a page fault or file call on `/mnt/c`) or a process the host did not run was counted as spinning. The `save_loaded` aborts printed no backtrace for the running thread, which the `SIGABRT` handler always prints for a user-space spin, so that thread was still in the kernel a second after the 5 s mark | `test_os_thread_blocked_host_call` and `test_os_thread_process_stall` (label `slow`; both failed first) |
| `port/tests/test_os_services.c` | `vi_every_retrace` and `vi_every_second_retrace` tick the VI by hand (`rs64_vi_retrace`) each time the receiver waits, and expect exactly 30 and 15 messages of 30 ticks; `vi_never_ticks_early` checks the real 60 Hz thread takes at least 0.49 s for 30 ticks | the old cases counted messages in a 500 ms wall-clock window, but a retrace is dropped when the receiver is not waiting (3c stall fix), so a receiver the host ran late lost ticks: 2 of 120 runs failed with 6 `rs64` runs, 24 busy loops and an `fsync` loop on `/mnt/c`; 0 of 180 with the new cases | itself |

## Concert Hall and credits (Task A4, 2026-12-21)

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c` | `runConcertHallScreen` keeps the scene list in a `void *` over its first pass, not an `s32` | the list head is `gConcertHallGlowNode`, in the program image above 4 GiB, so the second pass drew from a cut address | `test_game_menu_extras` (`second_pass_draws_the_glow_scene`) |
| `src/menu_overlay/menu_screens.c` | the credits state is one struct, `CreditsState`, allocated at its native size | `allocCreditsState` stored the text's address (a string in the program image) in two `s32`s that the reader takes as one pointer, the line buffers went to N64 offsets, and the 0x64-byte block was too small for the 16 buffer pointers | `test_game_menu_extras` (`credits_*`) |
| `src/menu_overlay/menu_screens.c` | `runEraseAccountConfirm` writes `---` to `MenuSaveSlot.name` | offset 0x10 is the 8-byte `account` pointer natively, so an erased slot kept its old name and got the characters as its account pointer | `test_game_menu_extras` (`erased_slot_has_no_account_and_a_blank_name`) |
| `src/menu_overlay/menu_screens.c` | `setPendingMenuTitle` takes the `struct MenuView`; `MenuTitleView`, a second view at N64 offsets, is gone | natively it tested `entry[2]` and wrote over `entry[4]` and `entry[5]`, so the title did not change when an account was started, erased or named | `test_game_menu_extras` (`pending_title_is_set_only_when_no_title_fades`) |
| `src/menu_overlay/menu_screens.c` | `resetMenuElementInputState` takes the `struct MenuView`; `MenuViewRowCounts` is gone | natively it wrote into `scale`; harmless so far, because `setupMenuData` follows every call | `test_game_menu_extras` (`row_reset_clears_the_count_and_the_active_rows`) |
| `src/menu_overlay/menu_screens.c` | `BackdropCraftState.glow` is a `struct GlowNode` | the node is 8 bytes larger natively than the room kept for it, so the Concert Hall's craft wrote past the end of its heap block | `test_game_menu_extras` (`backdrop_craft_has_room_for_its_glow_node`) |
| `src/menu_overlay/menu_screens.c` | the Concert Hall's song name goes to a writable array, `gConcertHallSongTitle` | `setupMenuData` copied it over the string literal `"MAY THE FORCE BE WITH YOU!!!!"`, which is read-only natively: the game crashed on entering the Concert Hall | `test_game_menu_extras` (`concert_hall_song_name_is_written_to_a_buffer`) |
| `src/main/font_and_player_anim.c` | `startTypewriterScroll` and `isTypewriterIdle` take the `struct TypewriterText`; `UnkInitOnceStruct` is gone | the view had N64 offsets and a big-endian flag mask, so the biography and the bridge briefing never scrolled out and always counted as idle | `test_game_typewriter` |
| `src/cinematic_overlay/cutscene_player.c` | `spawnCutsceneDebrisField` sends the coil name `cb_trns8` from a copy in low memory (`rs64_low_alloc`) | the power generator reads the name as a 32-bit address, and the string literal lies in the program image above 4 GiB, so the closing cutscene of level 13 crashed at its start with any display setting | `test_game_cutscene_debris` |
| `src/main/explosion_effects.c` | `spawnDebrisBurstFromTemplate` takes the `struct PgCtx`; `UnkDebrisBurstOwner`, a second view of it at N64 offsets, is gone | natively it read the burst's place and slot from the generator's coil fields and destroyed a wrong slot, so the closing cutscene of level 13 crashed a few seconds in, and a destroyed power generator in a mission never finished its bursts | `test_game_actor` (`generators_and_dishes_use_their_own_context`) |

## In-mission cutscene cameras (task FS10, 2026-12-22)

The owner saw a hill in place of the TIE bombers over Mos Eisley in level 0's mid-level cutscene. It showed at every
picture shape, widescreen off included.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/effect_objects.c` | `startLevelDatCamera`, `placeCameraNearTrackedNpc` and `startNpcTrackCamera` take the target's matrix as `meshdef0[0].mtx` of its `struct MeshInstance` | `mesh + 0x28` is the matrix only with 4-byte pointers; natively it points into the node's links, so the cutscene camera stood in the right place but looked 85 degrees away from its target. The snowspeeder's two tow-cable cameras had the same fault: `startNpcTrackCamera` follows the AT-AT being towed, and `placeCameraNearTrackedNpc` (also placed from that matrix) shows the wrapped AT-AT fall | `test_game_camera_los` (4 failures before), `mission_cutscene_mos_eisley` |
| `src/main/effect_objects.c` | `finishLevelDatCamera` ends the cutscene when its camera has no level item, and so does `startLevelDatCamera` (no known way to reach it) | the tow-cable camera is named `__cable_cam`, which no `level.dat` holds. The falling AT-AT normally ends it, but if something destroys the AT-AT first the camera runs its 7 seconds out and the item was read through NULL | `test_game_camera_los` (crash before) |
| `src/main/world_devastator.c` | `VacuumDebrisMesh` puts its matrix at `meshdef0[0].mtx` of `struct MeshInstance` | the 0x28 bytes of padding are right only with 4-byte pointers; natively each debris piece a World Devastator sucks up wrote its matrix over the mesh's parent, child and `meshdef1` pointers | `test_game_actor` (`devastator_debris_poses_its_mesh_matrix`) |

`RS64_MISSION_EVENT` (command-line `rs64` only, `port/src/debug/`) starts such a cutscene without playing up to it:
`300:count:1:21` sets objective count 1 to 21 at mission frame 300 (level 0's cutscene follows; other frame numbers
round up to a multiple of 60), and
`60:camera:Camera_Gen` starts the named `level.dat` camera. Every 60 mission frames it prints how many degrees the
cutscene camera is off its target.

## Lines in the menu wipe (2026-12-22)

The owner saw several vertical lines on the Thor (16:9, HD textures on) during the transition after START. On the
desktop at 1920x1080 a wipe from right to left (the game picks the direction at random) showed a line of the old
picture, one or two pixels wide, at one tile column after another, and a strip four pixels wide at the right edge.
The owner saw the fixed wipe on the Thor on 2026-12-22 (START transition, 16:9, HD textures on, build aa5a8022):
"everything there looks good".

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c`, `port/src/screen_area.c` | `rs64_fit_screen_wipe` puts the wipe's mesh on the backdrop's tiles to within 0.01 pixel, with widescreen on or a pack open | the game's own scale and offset (0.35664, -0.00168) make each column 63.91 pixels wide instead of 64 and end the last one at 511.34 instead of 512. The gap is less than one N64 pixel but up to two pixels at 1920x1080, and the old picture showed through it | `test_game_screen_area` (`the_wipe_lies_on_the_backdrop_tiles`), `backdrop_pack_wipe` (it forces the direction with `RS64_WIPE_DIRECTION=right_to_left` or `left_to_right`, command-line `rs64` only; the lines show only from right to left) |
| `port/src/gfx/texture.c`, `port/src/gles/draw.c` | triangles that draw a tile of a pack picture show the whole tile, as its rectangle does (`picture_fit_s`, `picture_fit_t`) | the game scales a triangle's texture coordinates to 63 of a tile's 64 texels, half a texel in from each side; in the pack's sharper picture that moved the art and left a seam at each tile edge | `test_gfx_backdrop`, `test_gles_draw` (`picture_tiles_drawn_as_triangles_match_the_rectangles`) |
| `port/src/gles/draw.c` | with widescreen on, the scissor does not cut the last column of the 4:3 picture off those triangles; it still keeps them off the sides, because the mesh runs past the picture | the backdrop's rectangles already reached that column, so the wipe left the old picture there | `test_gles_draw` (`picture_triangles_reach_the_last_column`, `picture_triangles_stay_off_the_sides`, `picture_triangles_cover_the_columns_of_the_rectangles`) |

## World Devastator collapse (2026-12-22)

Found by reading the code in a review; no run had reached it. A World Devastator whose parts were destroyed never
fell, so level 15 could not be won.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/world_devastator.c` | the tilt, fall, settle, vacuum and init views of `struct WdCtx` (`WdTiltCtx`, `WdFallCtx`, `WdSettleCtx`, `WdVacuumCtx`, `WdInitCtx`, `WdInitOwner`) size their padding from `offsetof(struct WdCtx, ...)`; the turret-list view (`WdTurretSpawnCtx`), defined before `WdCtx`, repeats its two sound nodes instead | their padding stood for 4-byte pointers and N64 sound nodes (each node is 12 bytes larger natively). The tilt read the dead-part count from the high half of a part's health (0, or 0xFFFF once that health is negative; no case matches either) and wrote `collapsing` 12 bytes below the byte the handler reads, so the handler never left state 1. The fall and the settle read the object, the scale, the part NPCs, the state and the turret list from wrong places; the turret spawner wrote its turret count, turret list and shield generator slot at wrong places; the vacuum kept its timer and force fields at wrong places; init wrote the state and the vacuum timer at wrong places | `test_game_actor` (`devastator_tilt_sees_the_dead_parts`, `devastator_fall_lands_through_its_context`, `devastator_vacuum_and_init_use_the_context`), static asserts in `game_actor_wd_view.c` |
| `src/main/world_devastator.c` | the turret aim view (`WdTurretAimCtx`) sizes its padding from `offsetof(struct WdTurretInitCtx, ...)`, the view of `struct WdTurretCtx` that declares every field and is defined before it | its padding stood for 4-byte pointers: natively `aimOrientNpcTowardTarget` took the turret's level item for its actor and read the scale, the angles, the turn rate and the type from wrong places, so a World Devastator's turrets could not have aimed (none spawned then, see the next section) | `test_game_actor` (`devastator_turret_draws_through_its_context`: 1 failure before), 6 static asserts failed before |

Every view of `struct WdCtx` is now held to it by static asserts in `port/tests/game_actor_wd_view.c`. The vortex
view was already right, because it declares its three pointers and stops before the sound nodes.

Seen in a run of level 15 with a debug edit that was not kept: three parts of the first World Devastator were marked
dead at its 120th update. Before the fix it stayed in state 1 for the next 780 updates. After the fix it went to
state 2 within 30 updates, fell from height 5.68 to the ground at 8.18 and settled in state 3. The parts were not
shot off by a player; that is still to be seen (`../ISSUES.md`).

## World Devastator turrets (2026-12-22)

Found by a review that read the code. A run of level 15 confirmed it: the World Devastator spawned 0 turrets.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/mesh_objects.c` | `UnkNameTreeOwnerInner` finds the attach-point table at `offs.hdr.namedEntryTables[2]` of `struct object_entry` | the 0x30 bytes of padding are right only with 4-byte pointers; natively `readFirstAttachPoint`, `findAttachPointByName` and `getAttachPointEntry` read `meshdef1_prelude_offsets[2]`, so a model had no attach points to list. `readFirstAttachPoint` is used only by the World Devastator; `findAttachPointByName` only by the glow lights (`addMeshGlowsAtAttachPoint`); `getAttachPointEntry` has no caller | `test_game_camera` (1 failure before) |
| `src/main/world_devastator.c` | `spawnWorldDevastatorTurrets` builds the attach point's tag from its first three bytes | it read the name as a 32-bit word and compared it with big-endian tags, so no name matched on a little-endian CPU | `test_game_actor` (`devastator_spawns_its_turrets_from_the_attach_points`: 3 failures before) |
| `src/main/world_devastator.c` | the turret handler reads its spawn message at the offsets of `struct WdTurretSpawn` | the message starts with a pointer, so the N64 offsets 4, 0x34, 0x38 and 0x3A are 8, 0x38, 0x3C and 0x3E natively; the type was read from the scale and the model name stayed NULL | `test_game_actor` (same test: crash before) |
| `src/main/world_devastator.c` | the two shot views (`WdTurretShotCtx`, `WdGuidedShotCtx`) size their padding from `offsetof(struct WdTurretInitCtx, ...)`, which moved above them; their owners and the debris owner find `ctx` through `struct NpcContext` | a shot wrote its recoil into the turret's mount matrix and took the low half of `yaw` for its type; a guided shot counted its shots in the radius and its muzzle in the turn rate | `test_game_actor` (`devastator_turret_shots_use_the_turret_context`), 5 static asserts failed before |

Seen in a run of level 15 with debug prints that were not kept, the player's craft flying straight on with no input,
for 2400 mission frames: the World Devastator spawned 26 turrets (4 of type 0, 10 of type 1, 7 of type 2, 2 of type 3,
3 of type 4); turrets of every type aimed (yaw and pitch within their limits) and fired, 242 shots in all; the
player was shot down once and respawned; no crash. In a second run three parts were marked dead by a debug edit: the
World Devastator went to state 2, fell, sent the kill message to its 26 turrets and settled in state 3, with no
crash for the 1100 frames after; a second World Devastator with 26 turrets appeared later in that run.

Not seen: a turret or a shot in a picture, a turret destroyed by the player, a part shot off by the player, the tilt
before the fall, and the level being won (`../ISSUES.md`).

## Water levels: missing sea and broken ground (2026-12-22)

On the levels with water (2, 3, 4 and 15: the only ones whose `level.dat` sets a water height) parts of the sea were
missing and the ground had hard dark shapes.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/grid_layer.c` | `SelCell`, the water code's view of a grid cell, has the cell's two list links, like `LblCell` and `GridVariantSrc` beside it | its padding was right only with 4-byte pointers: natively `applyWaterTileHeights` wrote the heights pointer at 0x48 instead of 0x50, over the cell's side and spacing. The renderer refused the tile (on level 4 it drew it wrong instead), and the cell stayed broken when it was used again for land | `test_game_grid` (`a_sea_cell_takes_the_water_heights`, `a_shore_cell_takes_land_below_the_water_level_and_waves_above`, `grid_cell_views_line_up`: 9 failures before) |
| `src/main/terrain_grid_raster.c` | the terrain debug view (bit 27 of the settings flags, which no code sets; it is not the WOISTHAN cheat) writes its corner colours through `GridMesh.litColors` | it used the N64 offsets 0x54 to 0xB6; natively the first ones are inside the heights pointer | `test_game_grid` (`debug_view_colours_the_corners_of_flat_cells`: 10 failures before) |
| `src/main/grid_layer.c` | the shore height buffers hold one entry per ground cell loaded, and Far and Max read the edge tile past the map edge | one entry per shore tile was too few where a tile on the map's edge is drawn again past it (level 4 at Far and Max) | `test_game_grid` (`shore_cells_have_room_for_every_drawn_cell`, `a_shore_cell_past_the_map_takes_the_edge_tile`: 5 failures before) |
| `src/main/display_list_builder.c` | each mesh is drawn only if the draw tables, the matrix buffer and the display list pool have room; the pool grows from the heap | nothing checked these limits: full tables were written past their end, and an empty pool with nothing to free read a null pointer | `test_game_draw_room` (4 failures and a crash before) |

## Cockpit screens, the settings panel and the skyline (2026-12-23)

Four faults, three of them reported by the owner.

| File | What | Why | Test |
|---|---|---|---|
| `src/mission_overlay/hud_and_pause_menu.c`, `include/hud.h` | `initCockpitPartFace` stores T before S for each corner, and `HudCockpitPart` names them in that order | the renderer reads each pair as one 32-bit word with S in the high half. Stored in N64 order, the two were swapped, so the weapon icon, its number and the ship picture on every cockpit's screens lay on their side. The TIE Interceptor's picture points sideways in the game's own art, as in the HUD | `test_game_hud` (`cockpit_part_corners_match_their_place_in_the_picture`: 2 failures before) |
| `src/menu_overlay/hangar_scene.c` | `struct ShadowFace` has T before S, and its data the same | the same fault: the ship shadows in the hangar were flipped across their diagonal | `test_game_hangar` (`shadow_pictures_run_across_the_ship`: 22 failures before) |
| `port/src/lifecycle.c`, `port/src/present.c` | only going away (background, minimise, hide) with the settings panel closed asks for the game's pause menu; `rs64_game_request_pause` just stops the game | the settings panel stops the game the same way, so its request brought up the pause menu once the panel closed | `test_lifecycle` (`the_panel_goes_straight_back_to_flight`: failed before), `test_present_window` (`going_away_asks_for_the_pause_menu`, `going_away_from_the_panel_asks_for_no_pause_menu`, `a_pause_menu_due_before_the_panel_opened_stays_due`) |
| `src/main/grid_layer.c`, `src/main/display_list_builder.c` | `updateWaterWaves` runs the new sky's clock and `setupCameraMatrices` writes its word | the clouds need game time, and the renderer needs to know when to draw them | `look_sky`, `test_game_wide_words` |
| `src/main/display_list_builder.c`, `port/src/screen_area.c` | every camera writes the far sky word, with 1 for the mission camera and for level cutscenes at every draw distance | at the N64 draw distance the sky kept the depth of its dome, 18 units, so far objects were cut along the skyline (`decisions.md`, "whole buildings against the sky") | `test_game_wide_words` (`flight_and_cutscenes_mark_the_far_sky`: failed before), `mission_draw_distance` (the sky is drawn at the far plane at N64, Far and Max) |

## Ground shadows, level 10's clouds and trails (2026-12-23)

The same fault as the cockpit's screens: game code stores pairs of 16-bit values in N64 order, and the renderer reads
each pair as one 32-bit word. The shadow template does the reverse: it holds two 16-bit vertex numbers in one word.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/craft_npc_spawning.c`, `include/npc_common.h` | `craftShadowQuadTemplate` has the two halves of its vertex number words swapped, and `struct CraftShadowQuad` names T before S | no craft, walker or troop had a shadow on the ground in a mission: the swapped numbers turned the faces over, and faces seen from behind are not drawn. For two shadow pictures (5, the Falcon's, and 12) the code also changed T where it means S | `test_game_npc` (`craft_shadows_face_up_and_run_across_the_craft`: 72 failures before) |
| `src/main/sky.c` | the cloud quads store T before S | each cloud tile was flipped across its diagonal | `test_game_camera` (`cloud_tiles_run_across_and_away`: 28 failures before) |
| `src/main/debris_npcs.c` | the trail quads store T before S | the picture ran across the trail, not along it, so engine and wing trails stayed wide to the end and had one soft side instead of thinning out | `test_game_trail` (37 failures before) |

Seen in pictures of the same frame before and after: shadows of the X-wing, the snowspeeder, wingmen, rebel troops and
an AT-ST; the player's shadow at Far and Max, and steady over 8 drawn frames at 60 fps on levels 0 and 18. Not seen in
a picture: shadows of AT-ATs, AT-PTs, trains, the Falcon and cutscene craft.

## Black triangles beside the horizon (2026-12-23)

Reported by the owner on level 2: a small black triangle at the left of the wide picture while the ship rolls.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/sky.c` | `addSkyHorizonScreenRects` first adds one rectangle over the whole view, before its own two | the frame is cleared only by these rectangles, and the sky and the ground are then drawn over them. The two rectangles follow three points of the sky's edge, 25 degrees apart, and meet at the middle one. That edge is a curve, so in a rolled, inverted or wide picture parts under it lay outside both. Looking down by more than 60 degrees there were no rectangles at all. What nothing draws keeps the last picture inside the 4:3 part, and is black at the wide sides, which the renderer blanks each frame | `test_game_camera` (`sky_and_fill_cover_the_picture_at_every_roll_and_pitch`: 5472 views each at 4:3 low-res and high-res, 16:9 and 20:9, 8 failures before), `wide_horizon_169`, `wide_horizon_fill` (level 3, mission frame 360: 145 and 3590 pixels not drawn before) |
| `src/main/sky.c` | `linkVisibleSkySectors` links all eight parts of the sky with widescreen on, and from a pitch of 41 degrees instead of 44 without | below that pitch it links five of the eight. A picture corner that looks past the top of the sky needs the others, and showed a hole (levels 0 and 10 at 20:9, pitch 40 degrees, rolled). With widescreen off the view is a little wider than 4:3 (1.43 low-res, 1.38 high-res), so a corner gets there from 42 degrees | the same `test_game_camera` case |

The rectangle is drawn before the sky, so it cannot cover the sky, the ground or an object. With widescreen off it
stops one column and one row short, where the 3D view ends: the last column stays as the N64 draws it (guess 80).
With widescreen off the filled places showed parts of the picture before; they now have the level's haze colour.

Level 10 is the exception: the game turns the frame clear off there, so the rectangles do nothing, and only the eight
parts of its closed sky fill the picture.

## Audio task still running at an audio restart (2026-12-23)

Seen once in a full test run with the fast clock: `mission_roundtrip` crashed in `recycleSampleStreamBlock` shortly
after `save_loaded`. The fault is older than the fast clock: with every audio task held back 40 ms, the game crashed at
normal speed at the same address.

| File | What | Why | Test |
|---|---|---|---|
| `port/src/audio/musyx_hw.c` | `stop_synth` lets a synth frame that is under way end (it takes the frame's mutex), then waits for the frame's sample load and audio task, before the sound buffers are freed (`finish_last_frame`) | `applyVideoConfig` stops the sound, rebuilds the whole heap and starts the sound again. A frame counts its blocks as done before it waits for the mixer, which runs on its own thread, so with a late task the sound was stopped in the middle of a frame, and the frame and the mixer went on using memory that was already in use again | `boot_audio_slow` (4 of 4 runs crashed or hung before) |

## Exit pictures counted queued frames (2026-12-23)

| File | What | Why | Test |
|---|---|---|---|
| `port/src/present.c` | an exit picture is the second frame the game sends after the milestone (at first: three shown frames, counted only from frames asked for after it) | frames already waiting for the present thread counted too, so on a busy machine a held screen was sometimes caught one frame before it stood still, and two equal runs gave different pictures (`look_n64_same_picture` failed at normal speed in a full run) | `test_present_lifecycle` (`exit_waits_for_the_picture_of_the_frame_it_was_asked_for`) |
| `src/main/display_list_builder.c` | `emitFrameClearDl` makes room before it notes where the colour image command goes | the original notes the place first, so when the chunk is full it notes the link to the next chunk, and the screen address written there later breaks the link (`chunk end without a next chunk`). It needs a camera set-up of just the wrong length; the water word (`decisions.md`, "Water") made one every frame | `test_game_wide_words` (`the_clear_keeps_its_place_at_the_end_of_a_chunk`), `look_water_*` |

## Reads past the end of game tables (2026-12-23)

Found with a `-fsanitize=array-bounds` build and an AddressSanitizer build of the whole game. The N64 values come from
the ROM.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/display_list_builder.c` | `gMaterialRenderPresetModeTable` and `gMaterialSecondaryPresetModeTable` have 8 entries, the words that follow them on the N64 | both had one entry and are read with a 3-bit index from the mesh flags. The desktop build gave 0 for secondary preset 1 (HUD text, craft shadows; N64 0x30) and 0x30 for preset 4 (explosions; N64 0x20), and render presets came from unrelated variables on the desktop and on Android. The results screen's emblem uses render preset 5 (0x400000 and 0x1000000 set together). The words pick the RDP dither, which the renderer does not draw, so nothing changes to see; a stray word could have set other mode bits for the rest of the frame | `test_game_lit_faces` (`material_presets_emit_the_n64_mode_bits`) |
| `src/mission_overlay/hud_and_pause_menu.c` | `missionObjectiveTextIds` has a row of zeros for level 0x14 | the hidden AT-ST level read the speech ids 0, 1, 2, 3, so its pause menu listed three objectives; the N64 reads the zero word that follows | `test_game_hud` (`hidden_at_st_level_lists_no_objectives`) |
| `src/menu_overlay/intro_crawl.c` | `SndListener` has two pointers and 0x80 bytes, as in `hangar_scene.c` | the native listener is 0x90 bytes, so its sound speed and volume were kept in the variables after it | `test_game_intro_crawl` (`crawl_listener_holds_the_native_sound_struct`) |
| `src/main/dat_npc_setup.c` | items of subtype 0xFFFF skip `gDatSubtypeAssetsLoaded` | every level wrote a 1 at 65535 bytes past its start: free space on the N64, a thread stack or thread struct here. Such items load nothing | `test_game_npc` (`items_without_a_subtype_leave_memory_alone`) |
| `src/main/craft_npc_spawning.c` | `spawnStaticShadowNpc` and `spawnFadingShadowNpc` fill the structs their handlers read | the handlers' structs have 8-byte float-or-pointer fields, the spawners packed 4-byte floats. Scorch marks got a wrong length and a random shadow picture (once index 14 of 14), and the marks of the player's shots landed at the wrong place | `test_game_npc` (`spawned_shadows_keep_their_size_place_and_picture`) |
| `src/menu_overlay/hangar_scene.c` | `gHangarCraftLodDistances` has a second entry, 0 | the TIE Interceptor has two more detail levels. No change to be seen: the N64 reads a number near 0 and the port read 0.5, both below the 100 needed to get there | `test_game_hangar` (`ship_lod_distances_end_like_the_n64`) |

## Spawn messages read at N64 places (2026-12-23)

Every spawner's start message was compared with the struct its handler reads, with the 64-bit offsets from clang, and
so were the structs of messages 4, 5, 9, 10 and 11, and the level items of `dat_npc_setup.c`. Three did not agree.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/npc_cues_emitters.c` | `struct EffectSource` leaves room for the six pointers at the start of `struct SprayState` | `damageNpcsInRadius` read a bomb's centre, radius and strength 24 bytes too early, so a blast lay near the map's origin, not at the bomb, with its fall speed as radius: a target 1 unit from the bomb took 0 damage | `test_game_hit_msg` (`bomb_blast_hurts_what_is_near_the_bomb`) |
| `src/main/npc_cues_emitters.c` | `SprayInitMsg.kind` is the 32-bit number the sender writes | it was read as the number's last byte, the high one here, so every bomb had kind 0 (N64 8 for the player and wingmen, 9 for TIEs). Bombs of kind 8 exploded with sound 0x6E instead of 0x21, and a direct hit drew the sparks and red shield flash of a laser | `test_game_hit_msg` (`bombs_know_whose_they_are`) |
| `src/main/npc_slots.c` | `ChildSpawnMsgView.attach` is the 32-bit number the sender writes | the handler read its high half, always 0, so the lock-on points of AT-ATs (body and head) and of the power generator's eight coils all sat at the model's first attach point | `test_game_child_npc` |

## Black picture after a lost GL context (2026-12-23)

| File | What | Why | Test |
|---|---|---|---|
| `port/src/gles/msaa.c`, `egl.c` | `rs64_gles_context_lost` also forgets the multisampled framebuffer | with ANTI-ALIASING on, the new context kept using the old one's framebuffer name, so the game picture was black until the setting or the picture size changed | `test_gles_rebuild` (`context_loss_rebuilds_the_anti_aliased_picture`) |

## Ground heights for the terrain look (2026-12-24)

| File | What | Why | Test |
|---|---|---|---|
| `src/main/terrain_grid_raster.c` | `load_level_hmp` calls `rs64_land_load` with the level's tiles | the renderer needs the heights to light the ground | `test_land`, `look_land` |

## Save-slot pictures missing

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/format_text_elements.c` | `runBackdropDecodeWorker` answers from a ring of 9 replies, one more than the main loop's queue holds | it reused one reply and only a pointer is queued, so when two pictures decoded before the menu read the first answer, both named the last slot and the other slots' pictures never faded in | `test_game_format_text` |

## Structs still at their N64 offsets (2026-12-25)

Found by comparing the clang layout of every struct for MIPS and for 64-bit with each view of the same memory.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/debris_npcs.c` | `UnkSfxMesh` finds the glow flags at `two_floats[1]` of `struct meshdef0_inner` | the flags went into the model's child pointer, so no model had its glow lights (building lamps, probe droid and shuttle lights) | `test_game_glow` (`a_loaded_model_gets_its_glow_lights`) |
| `src/main/debris_npcs.c` | `UnkDatAttachOwner` finds `flags` of `struct MeshInstance` | the low bits of the `lodDistances` pointer were read as the flags, so lights of moving models could stay where they were first drawn and those of still buildings were worked out again every frame | `test_game_glow` (`a_glow_follows_a_moving_model`, `the_glow_of_a_still_model_is_worked_out_once`) |
| `src/main/explosion_effects.c` | `UnkLimbModel` and `UnkLimbObject` find the bounds of `struct object_entry` and the matrix of `struct MeshInstance` | the size and middle of a model came out wrong, which places the effects on a falling AT-AT and World Devastator, the sparks on train cars and the debris field, and the shockwaves of large explosions | `test_game_extent` |
| `src/main/animation_phase_pools.c` | the frames start after `sizeof(struct AnimTextureDesc)` | the header is 0x18 bytes natively, not 0x14, so its pointer overwrote the first 4 bytes of the first frame (running troops, water spray) | `test_game_texture_anim` |
| `src/main/npc_slots.c` | `destroyNpcContextArrays` follows `next` of `struct NpcDataBlock` | it followed `prev`, so only the first block of each list was freed at the end of a mission | `test_game_npc_blocks` |

## Controller settings crashed (2026-12-28)

The owner opened it on the Thor and the app died. The sweep of 2026-12-25 compared structs, and this code had none: it
wrote to numbers. A search of `src/` for pointers read or written at a number found no other place that goes wrong.

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c` | `struct ControllerLabel` holds a label's text, scene node, mesh, faces and points; `allocControllerLabelLines`, `buildControllerButtonLabels` and `drawControllerLabelLines` use it by name | they built scene nodes at N64 offsets, so the renderer followed pointers read from the wrong bytes | `test_game_controller_labels`, `menus_controller_settings` |
| `src/menu_overlay/menu_screens.c` | leaving the screen sets the label text's alpha to 0 | the fade stopped just above 0, which left the names faintly on the Options menu | by eye |
| `src/main/display_list_builder.c` | `struct OrderedDrawRef` keeps a mesh's whole address | a mesh inside the program lost the top half of its address, so level 13 crashed with new ships on | `test_game_wide_words`, `look_ships_lava` |

## Radar map left of its ring in widescreen (2026-12-30)

| File | What | Why | Test |
|---|---|---|---|
| `src/mission_overlay/hud_and_pause_menu.c` | `rs64WidenHud` moves the radar map by 4/3 x `gDisplayFullHeight` / `gScreenHeight` instead of 4/3 | the projection uses that aspect, so the map moved 3.5% or 6.7% too little | `test_game_hud_top` |

## Shield dome colours (2026-12-31)

| File | What | Why | Test |
|---|---|---|---|
| `src/main/shield_ripple_npcs.c` | `transformMeshVerticesForNpc` puts each corner's colour together with red in the lowest byte | the renderer reads the bytes as red, green, blue, opacity; the number in PC byte order gave them backwards, so the faint pale blue haze was solid cyan and green | `test_game_shield` (`shield_colours_are_stored_red_first`) |

## Menu wipe over the side art (2027-01-01)

With backdrop pictures wider than the N64's, the wipe moved over the 4:3 picture only, and each side changed in one
step when the first or last column did. The owner saw the fixed wipe on the Thor the same day, and found a
flicker of the old picture on the last side to change, which is fixed too: the band went on drawing that side after its
tile had changed.

| File | What | Why | Test |
|---|---|---|---|
| `src/menu_overlay/menu_screens.c`, `port/src/screen_area.c` | with wide art showing, the wipe starts and ends up to four columns outside the picture (`rs64_wipe_side_columns`). The columns outside belong to the first or last tile, which changes only once the band has passed all of its side. The wipe takes as long as before | the sides are drawn by the first and last tile's rectangles, so they can only change together with those tiles | `test_game_screen_wipe` (`the_band_passes_over_the_side_art`), `test_game_screen_area`, `backdrop_pack_wipe` (shots `entering` and `leaving`) |
| `port/src/gfx/texture.c`, `port/src/gles/draw.c` | triangles that draw a pack picture may reach over that picture's own side art (`picture_side`) | the scissor cut them off at the 4:3 picture | `test_gles_draw` (`picture_triangles_reach_over_their_own_sides`) |

## Objective ticks (2027-01-01)

These are faults of the original game. Every level script was compared with its `level.dat`.

| File | What | Why | Test |
|---|---|---|---|
| `src/mission_overlay/level_objective_handling/lv_6.c` | LOCATE AND DESTROY THE AT-AT FACTORY is ticked when count 0x5A reaches 3 | it was ticked by boolean 0x7D, which the factory building alone sets; the hangar and the barracks of the same site are needed for the win too | `test_game_objective_ticks` |
| `src/mission_overlay/level_objective_handling/lv_f.c` | DESTROY THE WORLD DEVASTATORS is ticked when the third one is down | it was never ticked, also not while the last fighters kept the mission going | `test_game_objective_ticks` |

## High-priority bugs (2027-01-01)

The shot and speech rows are faults of the original game; the others are the port's.

| File | What | Why | Test |
|---|---|---|---|
| `src/cinematic_overlay/cutscene_player.c` | cutscene event 15, case 0 reads the building's radius from its `object_entry` | it read N64 offset 0x48, which natively is part of a pointer table, so the explosions of level 6's closing cutscene had a nonsense size | `test_game_cutscene_debris` (`the_factory_burns_as_big_as_it_is`) |
| `src/main/mesh_objects.c` | `releaseMeshInstance` tests `flags` itself (bits 0x1001) | it read `flags` and the bytes after it as one big-endian word, so models at an odd detail level were never freed and tow cable segments went to `rs_free` | `test_game_mesh_release` |
| `src/mission_overlay/npc_at_at.c`, `npc_at_st.c`, `npc_at_pt.c`, `port/src/far_props.c` | walkers outside the N64 view at Far and Max are drawn in their animated pose (`rs64_far_pose`); the pose the game reads does not change | their legs stood still and they slid | `test_game_far_view` (`a_far_walker_moves_its_legs`) |
| `port/src/host_memory.c` | the addresses that cut to the arena are blocked near every mapping found at start, also those whose sign bit is set | a later allocation there made a truncated pointer write game memory | `test_rdram` (`later_mappings_cannot_land_on_an_address_that_cuts_to_the_arena`) |
| `port/src/input/input.c`, `port/src/android/jni_bridge.c` | a pad named `Odin Controller` counts as built in | Android calls the Thor's own controls external, so a Bluetooth pad could take port 0 | `test_input_ports` |
| `src/main/npc_cues_emitters.c` | `findNpcHitAlongVelocity` and its inline copy keep the hit of the nearest target only | every target on the line wrote its hit into the caller's buffer, so the nearest one was sent another's part | `test_game_hit_msg` |
| `src/main/speech_playback.c`, `src/main/voice_pool.c` | a queued line waits while the voice stream is still stopping, and a line that cannot play shows no subtitle | the line was dropped when it cut off another in the same tick | `test_game_speech_queue` |

## High-priority bugs, second ten (2027-01-02)

The far vehicles, the right column, the watchdog and the app's guard are the port's; the others are faults of the original game.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/texture_loader.c` | `freeTextureDataSlot` frees the palette with the texture's own format | it read the format one entry past the table, so a wrong number of palette entries could be given back | `test_game_tlut` (`freeing_a_texture_gives_back_its_own_palette`) |
| `src/mission_overlay/npc_wingman.c`, `npc_at_pt.c` | a TIE's and an AT-PT's homing shot sets `steerPeriod` and `lifetime` to 0 and `avoidTerrain` to 1 | they were never set, so the shot flew by whatever was on the stack. 0 gives the receiver's own 12 s, and the other enemy shooters send 1 | `test_game_wingman` |
| `src/main/world_devastator.c` | the turret, shield generator and vortex do nothing for a tick once their ship is gone | they read its place through NULL | `test_game_actor` (`devastator_parts_wait_when_their_ship_is_gone`) |
| `port/src/host_memory.c`, `port/src/main.c` | the Android app blocks the addresses that cut to the arena too (`rs64_guard_arena_aliases`); the low 4 GiB stay free there | only the command-line program did | `test_rdram` (`the_app_guards_the_aliases_and_leaves_low_memory_free`) |
| `src/main/npc_slots.c` | a spawn with no free context, no free link or 16 links already makes nothing and returns 0xFFFF; slot 0xFFFF has no context and no frame | it wrote outside the pool. The pool does fill in play, on levels 9, 13 and 15 | `test_game_npc_blocks` |
| `port/src/far_props.c` | parked vehicles, probe droids, debris fields, and walkers, boats and tank droids at the start of their path get stand-ins at Far and Max | they popped in at the N64 distance | `test_far_props` |
| `src/mission_overlay/song_slots_cues.c` | a new level song replaces only the old level song in the saved music zones | it assigned instead of comparing, so leaving an inner zone played the wrong song | `test_game_sound` (`a_new_level_song_replaces_only_the_old_level_song`) |
| `src/menu_overlay/jfif_handling.c` | `freeJfifDecodeState` frees `rangeLimit5` | 1,408 bytes were lost for each backdrop | `test_game_jfif` (`ending_a_picture_frees_both_range_tables`) |
| `port/src/os/thread.c` | the watchdog counts only the processor time the running thread really used | it counted time spent waiting for a processor as spinning, so a healthy level load on an overloaded computer was stopped after 5 s (seen twice on level 15, 2027-01-02) | `test_os_thread_starved` (label `slow`; failed first) |
| `port/src/gles/draw.c` | a full-width scissor reaches the last column in widescreen also without an HD pack | the game's own scissor is one column short, so the title and the menus were too | `test_gles_draw` (`picture_triangles_reach_the_last_column`) |

## High-priority bugs, third list (2027-01-02)

The stand-ins, the script and the viewer are the port's; the others are faults of the original game.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/service_workers.c` | `unregisterServiceWorker` takes the heap lock before it ends the thread and gives it back after | the menu could stop its picture loader while that held the lock, and the next memory request waited for ever. Never seen in a run; with forced timing the lock was lost 10 times of 10 | `test_game_service_workers` |
| `src/main/cheat_codes_crc.c` | the code after HALIFAX? frees its CRC table | 1 KiB was lost each time | `test_game_boot_mission` (`the_code_after_halifax_frees_its_table`) |
| `src/menu_overlay/jfif_handling.c` | the chroma smoothing stops at the picture's last column, not at the tile's | at the right edge it read one byte past the buffer, so that column's colour was slightly off | `test_game_jfif` (`the_right_edge_takes_no_colour_from_beyond_the_picture`) |
| `src/mission_overlay/tow_cable.c` | a cable segment 1000 or more from every leg is not pulled | it used the direction of another segment | `test_game_tow_cable` |
| `port/src/input/script.c`, `port/tests/scripts/game_over.txt` | `stick <x> <y> until <milestone>`, used for the dives | on a busy computer the craft could miss the ground and `mission_game_over` waited for ever | `test_input_script` |
| `port/src/far_props.c` | troopers, rebel pilots and civilians get stand-ins at Far and Max | they popped in at the N64 distance | `test_far_props` |
| `port/src/debug/model_view.c` | people run in the model viewer only when a person is being viewed | a waiting civilian now stands behind a building and ran by the real clock, so two pictures of the building differed | `model_viewer_in_game` |

## Bugs 6 to 9 of the fourth list (2027-01-02)

All four are the port's.

| File | What | Why | Test |
|---|---|---|---|
| `port/src/draw_distance.c` | every level has room for 5120 ground cells, at every DRAW DISTANCE | a level loaded at N64 had room for 2048, so Far and Max chosen in flight did nothing until the next level. It costs about 1.2 MiB of the game's heap. At N64 the picture and the mission state did not change (levels 0, 2, 3, 4, 9 and 15, mission frame 300) | `test_draw_distance` (`a_level_loaded_at_any_distance_changes_at_once`) |
| `port/src/screen_area.c` | `rs64_fit_screen_wipe` fits the menu wipe also with widescreen off and no pack | a line of the old picture one or two pixels wide showed behind the moving band. Owner, 2027-01-02: fix it there too | `test_game_screen_area` (`the_wipe_lies_on_the_backdrop_tiles`) |
| `port/src/far_props.c`, `src/main/debris_npcs.c` | stand-ins at Far and Max have their blinking lights (`rs64_far_lights`, `createMeshGlowsFrom`) | they came on only when the real object took over | `test_far_props` (`a_stand_in_blinks_its_lights_where_it_stands`), `test_game_glow` (`a_glow_can_start_anywhere_without_a_random_number`) |
| `port/src/debug/model_view.c` | the model viewer answers only after no ground texture has been loading for four frames | a tile whose texture was still on its way was drawn plain, so the same view could differ | `model_viewer_in_game` (`test_the_view_is_exact_while_the_ground_loads_slowly`) |

## Seven bugs of the fifth list (2027-01-02)

At 4:3 and the N64 draw distance the picture and the mission state did not change on 18 of the 20 levels (mission frame
300, `fire.txt`). The other two, 10 and 17, differ only from the frame the death tune ends, which is the respawn fix.

| File | What | Why | Test |
|---|---|---|---|
| `src/mission_overlay/npc_at_at.c`, `npc_at_st.c`, `npc_at_pt.c`, `port/src/screen_area.c` | walkers beside the N64 view are drawn whenever the picture is wide (`rs64_past_n64_view`) | at the N64 draw distance with widescreen on they vanished at the sides. Seen on level 11, mission frames 120 and 240, and level 4, frame 720, at 20:9 | `test_game_far_view` (`walkers_outside_the_n64_view_are_drawn_without_being_posed`) |
| `port/src/object_reserve.c`, `src/mission_overlay/object_context_pool.c` | when the heap is full, the object pool takes spare blocks outside it, enough for all 192 characters | original bug: the pool wrote through NULL, and none of its callers check for a missing object. With the heap refused on purpose, levels 0, 2, 5, 9 and 13 play the same | `test_game_pool` (`a_full_heap_still_gives_every_character_its_object`) |
| `src/main/npc_slots.c` | a destroyed character hears no late message and goes back to the pool once (`linkCount` 0, flag 8 kept until the next spawn) | original bug: a late message destroyed it a second time and put it in the pool twice. Never seen in a run | `test_game_npc_blocks` (`a_destroyed_character_goes_back_to_the_pool_once`) |
| `src/main/npc_slots.c` | `spawnInheritedNpcVariantA` and `B` set every field they send | original bug, harmless: the unset fields were copied but never read | `test_game_child_npc` (`children_without_an_attach_point_say_so`) |
| `port/src/gfx/texture.c` | with widescreen on, the menu wipe shows whole tiles of the original pictures too | it showed 63 of 64 texels, a step of up to half a texel at tile edges. The change is hard to see | `test_gfx_backdrop` (`triangles_without_a_pack_picture_start_at_zero`) |
| `src/mission_overlay/mission_flow.c` | under `--fixed-step` the end of the death tune no longer hurries the respawn, so the 7 s timer decides | sound runs on real time. Level 17 now respawns at mission frame 401 at every `RS64_CLOCK_SPEED`; normal play still follows the tune | `test_game_exit_fade` (`the_end_of_the_death_tune_hurries_the_respawn_only_in_real_time`) |
| `port/tests/test_gfx_geometry.c` | `task_start_clears_segments` picks a segment whose address is not inside the program | test fault: the system loads the program at a random address, sometimes over segment 6. 35 of 12,000 runs failed before, none after | the test itself |

## The probe droid's size (2027-01-02)

| File | What | Why | Test |
|---|---|---|---|
| `src/main/mesh_objects.c`, `port/src/far_props.c` | a probe droid grows with its distance everywhere, not only inside the N64 view; its stand-in too | it jumped to 1.6 to 2.4 times its size when it crossed into the N64 view | `test_game_far_view` (`a_probe_droid_grows_to_the_n64_far_plane_and_stays_so`, `a_probe_droid_beside_the_n64_picture_grows_too`), `test_far_props` (`a_waiting_probe_droid_is_as_big_as_the_real_one`) |
| `tools/port/ships/probedroid.py`, `port/data/new_ships.bin` | the new droid's feet stand where the original's do | the new model was 17% narrower | `test_new_ships` (`the_probe_droid_reaches_as_far_as_the_original`), `test_probedroid.py` |

## Three checks run on screen (2027-01-02)

Filmed on the desktop with the longer `RS64_MISSION_EVENT`; nothing was looked at on the Thor.

- **Mid-level cutscenes** of levels 4, 5, 12, 13, 16 (won and lost) and 17: every camera stays within 1 degree of its
  target, the chained ones follow each other, and the player gets the controls back.
- **World Devastator** (level 15): with the shield down and two legs shot it tilts, falls, explodes and settles, and the
  level is won. Turrets sit on the hull, turn and fire, and debris flies into the vortexes.
- **Bombs and lock-on:** two Y-wing bombs on the ground took 18 health from the AT-AT above them, with sound 0x47 for the
  drop and 0x21 for the blast. An AT-AT has separate lock-on points for body and head. The power generator has eight, one
  at each coil, and a lock moves from one coil to the next as they turn.

| File | What | Why | Test |
|---|---|---|---|
| `src/main/main_game_loop.c` | `--mission` gives the craft its secondary weapon | only the menus set it, so a craft started this way could fire none. Test runs only; the game from its menus was right | `mission_bombs`, `test_game_boot_mission` (`mission_clears_the_pass_flags`) |
