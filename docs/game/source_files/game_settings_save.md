# main/game_settings_save.c

## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. All 8 tier A functions match under
the file's own settings (gcc 2.8.1 `-O2`). Only `fake_func_8006F4AC` is still `INCLUDE_ASM`. The old
`applyAccountUnlocksToSettings` draft is gone.

### What it took
- `persistSaveDataBody`, `serializeSettingsToSaveAndPersist`: the word store to `gSaveDataBody+0xAC` must be a struct
  member access (local `struct SaveCheatHashView`). With `*(u32 *)&gSaveDataBody.unkAC` the store is not scheduled
  as in the target (`persistSaveDataBody` scored 3). `setUnlockBitAndPersist` matches with the plain cast.
- `setUnlockBitAndPersist`: their shape, with a `save` pointer and a separate `byte` pointer for the test.
- `createAccountProfile`, `applySaveSlotToMissionState`: `i = 0; ms = &gMissionState;` with the store written as
  `(&ms->playerRank)[i]`. Writing `(&gMissionState.playerRank)[i]` relocates against `gMissionState+0x1` (score 3).
  The name and flags are reached through `D_main_bss_80130B47` (`gGameSettings.name`), and the flags through
  `(struct GameSettings *)(D_main_bss_80130B47 - 7)`. Using `gGameSettings` directly gives the same instructions,
  but `check_func.py` reports the relocation name as a difference.
- The same name-only difference needed `D_main_bss_8013A5D4` (`gSaveDataBody.accounts`), `D_main_bss_8013A669`
  (`gSaveDataBody.unlockBits[6]`), `gGameSettingsFlags0` (`gGameSettings.unlockAndSettingsFlags[0]`) and
  `gMissionStateActiveUnlockFlags` (`gMissionState.activeUnlockFlags`).
- `applyAccountUnlocksToSettings`: their `u32` counter truncated with `(u8)` at each use, and a `u8 idx` copy in the
  second loop.
- `runIdleFramesAndLoadSaveData`: their `goto`s reduced to one `goto reset` into the `if` branch. A single
  `a == 1 || !b() || c()` condition lays the blocks out differently (score 13). `isControllerConnected` needs a
  `(u8)` cast.
- The rodata (two strings, three floats) comes from the C literals. `generateUnlockString` owns its two format strings.

### Local declarations added
`struct SaveCheatHashView`, `struct IdleCameraArgs` (0x5C; `Mat4x3` at 0x2C), the `D_main_bss_*` externs, and
prototypes for `sprintf`, `writeSaveRecord` (previously implicit), `initSaveData`, `rs_free`,
`setClearColor`, `setupCameraMatrices` and a few functions of this file.

### Header fixes that would help (not made)
- `include/save.h`: `unkAC` should be `u32`. That would remove `SaveCheatHashView` and the `*(u32 *)` casts
  (re-check every user).
- `include/main/game_settings_save.h` lacks `createAccountProfile`, `loadAccountDataIntoStruct`, `triggerSaveMessage` and
  `generateUnlockString`.

## Legitimacy fixes

This replaces the notes above about `D_main_bss_80130B47 - 7`, `(&ms->playerRank)[i]` and the per-field externs.

- `createAccountProfile`, `applySaveSlotToMissionState`: the flags are `gGameSettings.unlockAndSettingsFlags[j]`. The
  name is `(u8 *)&gGameSettings + 7 + j * 4` and the rank `((u8 *)ms)[1 + j]`, both byte accesses inside the struct.
  The `-7` in the target is what the compiler produces from this code.
- Per-field externs removed: `D_main_bss_80130B47`, `..80130B4C`, `..80130B18`, `..8013A5D4`, `..8013A669`,
  `..80130B56` (`gGameSettings.unk16`) and `..80130B6C` (`gGameSettings.unk2C`). This also changes
  `runIdleFramesAndLoadSaveData`, `applyAccountUnlocksToSettings` and `generateUnlockString`.
- All five functions now differ only in relocation names. `check_func.py` shows `DIFF` (scores 2 to 4) until
  `reloc_addrs.txt` has these lines:
  ```
  rom:0x6E61C reloc:MIPS_HI16 symbol:gGameSettings addend:+0x2C
  rom:0x6E624 reloc:MIPS_LO16 symbol:gGameSettings addend:+0x2C
  rom:0x6E704 reloc:MIPS_HI16 symbol:gGameSettings addend:+0x16
  rom:0x6E714 reloc:MIPS_LO16 symbol:gGameSettings addend:+0x16
  rom:0x6E794 reloc:MIPS_HI16 symbol:gSaveDataBody addend:+0x14
  rom:0x6E798 reloc:MIPS_LO16 symbol:gSaveDataBody addend:+0x14
  rom:0x6E7BC reloc:MIPS_HI16 symbol:gGameSettings addend:+0x7
  rom:0x6E7C0 reloc:MIPS_LO16 symbol:gGameSettings addend:+0x7
  rom:0x6ED48 reloc:MIPS_HI16 symbol:gSaveDataBody addend:+0xA9
  rom:0x6ED5C reloc:MIPS_HI16 symbol:gSaveDataBody addend:+0xA9
  rom:0x6ED60 reloc:MIPS_LO16 symbol:gSaveDataBody addend:+0xA9
  rom:0x6ED78 reloc:MIPS_LO16 symbol:gSaveDataBody addend:+0xA9
  rom:0x6F248 reloc:MIPS_HI16 symbol:gGameSettings addend:+0xC
  rom:0x6F24C reloc:MIPS_HI16 symbol:gMissionState addend:+0x8
  rom:0x6F250 reloc:MIPS_LO16 symbol:gGameSettings addend:+0xC
  rom:0x6F254 reloc:MIPS_LO16 symbol:gMissionState addend:+0x8
  rom:0x6F510 reloc:MIPS_HI16 symbol:gGameSettings addend:+0x7
  rom:0x6F514 reloc:MIPS_LO16 symbol:gGameSettings addend:+0x7
  ```
- Header types that are still wrong (headers not edited):
  - `struct GameSettings`: `name[3]` plus `unk0A` is really a 4-byte, null-terminated name per player
    (`char name[1][4]`): the stride is 4 and `rs_strcpy` writes into it. Tried locally, `name[j]` with that type
    adds no instruction differences. `loadAccountDataIntoStruct` still passes the 3-byte `name` to `rs_strcpy`.
  - `struct MissionState`: `playerRank` is declared scalar but is indexed per player, like `numLives[1]`. Tried
    locally as `playerRank[1]`, `ms->playerRank[j]` swaps the operands of one `addu` in each of the two functions, so
    a header change needs another form there. `secondaryWeapon` and `secondaryWeaponMax` look like per-player
    arrays too (`initPlayerMissionStateFromSettings`).
  - `include/save.h` `unkAC` should be `u32`. `SaveCheatHashView` and the `*(u32 *)&...unkAC` accesses go through an
    incompatible type until then.

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Audit fixes, 2026-11-29

B2 (`loadAccountDataIntoStruct`, `rs_strcpy(acc->name, gGameSettings.name)`): no source change. The copy is not an
original-game bug: `name` really is 4 bytes at 0x07..0x0A with a terminator at 0x0A. Both writers store it with
`rs_strcpy` (`createAccountProfile` from the entered name, and the account-load loop near line 152 from an
`account_data.name[4]`), and nothing reads or writes `unk0A`. The rule break is only in `include/game_settings.h`,
which declares `char name[3]; // no null terminator` plus `u8 unk0A`. That header is shared by 20 files, so the fix
(`/* 0x07 */ char name[4];` and drop `unk0A`) is left to the orchestrator. Once it is made, the two
`(u8 *)&gGameSettings + 7 + i * 4` sites can become `gGameSettings.name`. Object match.

## Data and bss in C (2026-12-12)

bss 0x120 defined. Before the includes (save.h declares `gSaveDataBody` first): extern of the two struct objects with incomplete types, `D_main_bss_8013A568[8]` filler (account scratch is 0x18, `gUnlockString` is at +0x20), `gUnlockString[0x40]`, `gSaveReformatRequested`, `D_main_bss_8013A5B1`, `D_main_bss_8013A5B8[8]` filler (`gSaveDataBody` at +0x70). Tentative definitions of `gAccountDataScratch` and `gSaveDataBody` follow the includes.

## Aliases

`D_main_bss_8013A5D4`, `A610`, `A611`, `A612`, `A662`, `A669` are fields of `gSaveDataBody` (0xB0 bytes); none is referenced in C.
