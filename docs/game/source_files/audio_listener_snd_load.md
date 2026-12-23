# src/main/audio_listener_snd_load.c report

## Port from build-check

Compiler: Makefile default. Final: OBJECT MATCH, 10 functions in C, none left in asm.

- loadSongFileById (88): MATCH with only name/type translation.
- loadSndFiles (66): MATCH. A plain `-1` in the loop gives the two `li` instructions in the wrong order (score 2);
  a named local `none = -1` fixes it. A `for` loop is enough (their version used `do`/`while`).
- Added includes main/asset_dma_manifest.h, main/lookup_tables_asset_load.h, main/game_settings_save.h; moved the local `UnkAudioChannelEntry` type and a few
  externs to the top. Local externs: gMainLoopWorkerId (OSId), gDataManifestSlot (s32), sprintf.

## Data and bss in C (2026-12-12)

bss 0x170 defined: `gLoadedSongFiles[16]`, `gAudioListener` (u8[0x90]), `gAudioListenerPrevPos`, `Velocity`, `Heading`, `Up`, `gSndSdirData`, `gSndPoolData`, `gSndProjData`, `gAudioListenerPos`. No aliases.
