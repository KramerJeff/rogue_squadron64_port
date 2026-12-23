# player_struct_init

## Data and bss (80136FD0 0xD10-0x1E90)

- 44 splat labels; those that are not field aliases are defined here. Definitions come before the headers' externs (a header declaring a symbol first fixes its place in the common order): simple ones before `player.h`, `gPlayers` and the rest after it, then `scene_slot_types.h`, then the camera arrays and `gSceneViewSlots` last. `scene_slots.h` declares `gSceneViewSlots` and `gActiveViewSlot`, so the file includes the types-only `main/scene_slot_types.h` (split out of `scene_slots.h` at the Task 8 flip) and never sees those externs.
- `gPlayers` is `struct player_struct[1]` (0x2A0), `gPlayerViewCameras` `CameraObject[1][6]` (0x5D0), `gPlayerAuxCameras` `CameraObject[1][4]` (0x3E0), `gSceneViewSlots` `SceneViewSlot[1]` (0x144). `D_main_bss_80137D08` is `u8[0xB0]` (its real type, `UnkSceneShakeState[1][2]`, is local to effect_objects.c).
- Filler: `D_main_bss_80137CF8` (u32) after `gMissionPaused`: `gDataManifestSlot` sits at +0x1C in the target, the tool would put it at +0x18.
- `D_main_bss_80138058` is `u8[4]` (splat size; 22 users index it as an array).

## Aliases

- Inside `gPlayers[0]`: `D_main_bss_80137DBC` (+0x4), `gPlayerNpcSlot` (+0xBA), `gPlayer0FlagWord` (+0x184), `gPlayerCraftMatrices` (+0x254), `gPlayerCraftAngles` (+0x284)
- Inside `gPlayerViewCameras[0]`: `gPlayerCloseViewCameras` (+0xF8, `[0][1]`), `D_main_bss_80138458` (`[0][2]`), `D_main_bss_80138740` (`[0][5]`)
- Inside `gPlayerAuxCameras[0]`: `gCrashCameras` (`[0][1]`), `gLevelDatCameras` (`[0][2]`), `gNpcTrackCameras` (`[0][3]`)
- Inside `gSceneViewSlots[0]`: `gPrimaryViewCamera` (+0x4, `.camera`), `gPrimaryViewSetup` (+0x8, `.cam.scene`), `gPrimaryViewLights` (+0xC, `.cam.lights`)
- At the Task 8 flip the users in other files were rewritten to the fields (`gSceneViewSlots[0].camera`, `gPlayers[0].inner.stateFlags`, `gPlayerAuxCameras[i][1..3]`, ...) and the names left the symbol files, except `gPlayerCraftMatrices`: `&gPlayers[i].inner.craftMatrix` adds an `addiu` in 14 files, so it stays an `extern` in `scene_slots.h`, assigned in `provisional.ld` (`gPlayerCraftMatrices = gPlayers + 0x254;`), as Ruling 18 does for `curSeqIdByte`.
