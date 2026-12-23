# Save Data

## Save File

There's some parts of this I don't fully understand yet, but I have a good grasp of the general shape.
Like most (all?) N64 games, Rogue Squadron uses a 256 byte blob for its save data.
The save file makes use of the `adler32` function from the `zlib` library for all its checksums.

```cpp
struct account_data {
    /* 0x00 */ char name[4]; // has a null-terminator (I think?)
    /* 0x04 */ u8 playerRank;
    /* 0x05 */ u8 maxUnlockedLevel; // Should really be an `enum Level` but enumerations are sized too large
    /*
    The next 5 bytes (at minimum) store the medals received for each level
    4 levels per byte (so two bits per level)
    Its not a struct, they pick the bytes apart by hand (see func_8006EB48)
    But if you were to use a struct it would look like:
    struct level_medals {
        u8 level3 : 2;
        u8 level2 : 2;
        u8 level1 : 2;
        u8 level0 : 2;
    };
    */
    /* 0x06 */ u8 unk06;
    /* 0x07 */ u8 unk07;
    /* 0x08 */ u32 unk08;
    /* 0x0C */ u32 unlockFlags; // the unlock bits of gGameSettings.unlockAndSettingsFlags[0] (& 0x7FFE00)
    /* 0x10 */ u8  accountNumber;
    /* 0x11 */ u8  padding[3];
}; // size 0x14

struct EliteRogueData {
    char name[3]; // really just 3 characters, no null terminator
    u8 current_level; // should be an enum Level but enum entires are sized too big
    // Don't know if its a bit field, or if its just a u16 that they pick apart by hand
    union {
        u16 as_short;
        struct {
            u16 pad     : 1;
            u16 golds   : 5;
            u16 silvers : 5;
            u16 bronzes : 5;
        } as_bit_field;
    };
    u16 accountNumber; // I think?
}; // size 0x8

struct SaveDataBody {
    /* 0x00 */ u32 settingsFlags1; // gGameSettings.unlockAndSettingsFlags[1]
    /* 0x04 */ u32 controlOptionFlags; // gGameSettings.unlockAndSettingsFlags[0] & 0x8B
    /* 0x08 */ u32 cheatCodeFlags[2];
    /* 0x10 */ u8  musicVolume;
    /* 0x11 */ u8  soundFxVolume;
    /* 0x12 */ u8  speechVolume;
    /* 0x13 */ u8  controllerSetting;
    // If an account is unused, its entry in this array will be zero'd out
    /* 0x14 */ struct account_data accounts[3];
    /*
     * I think this is a set of bit flags indicating if a given account slot has an active account
     * So, if this value is 0x05, accounts 1 and 3 are active but account 2 is inactive
    */
    /* 0x50 */ u8 activeAccountsMask;
    /* 0x51 */ u8 lastAccountIndex;
    // This stuff is aligned super weirdly, so being a proper struct may not work, only time will tell
    /* 0x52 */ struct EliteRogueData highscores[10];
    /* 0xA2 */ u8  saveMarker; // 0x3A once saved
    /* 0xA3 */ u8  unlockBits[8]; // isUnlockBitSet / setUnlockBitAndPersist; byte 5 (0xA8) holds the language, byte 6 (0xA9) the Expansion Pak flag
    /* 0xAB */ u8  unkAB;
    /* 0xAC */ u32 nabooStarfighterCheatHash; // gGameSettings.nabooStarfighterCheatHash
}; // size 0xB0

struct save_data_body {
    /* 0x00 */ u32 D_8013A5C0_checksum;
    /* 0x04 */ u32 unknown_checksum; // checksum of the unk08 section
    // This looks like a series of pointers(?) but I can't be certain
    /* 0x08 */ u32 unk08[4];
    /* 0x18 */ struct SaveDataBody body;
}; // size 0xC8

struct save_file_header {
    /* 0x000 */ u32 part1_checksum;
    /* 0x004 */ u32 part1[3];
    /* 0x010 */ u32 part2_checksum;
    /* 0x014 */ u32 part2[3];
}; // size 0x20

struct save_data {
    /* 0x000 */ struct save_file_header header;
    /* 0x020 */ struct save_data_body data[2];
    /* 0x1B0 */ u32 zeros[0x50]; // The game doesn't use all 256 bytes of the EEPROM, so there's a bunch of unused space at the bottom
}; // size 0x200
```

I don't know if the save data can really be represented as a single monolithic struct in the decompilation proper, but for documentation purposes it will do.

The `part1` and `part2` are used as part to sanity check the save file, and as such are expected to have really specific values (see `initSaveData`, [func_80006338.c](func_80006338.c)).

`getAccountDataPtr` (`func_8006EE5C`) returns a pointer to a `struct account_data` from `struct SaveDataBody`.

## Sanity Check and the `gamesave` asset

```cpp
struct gamesave_asset {
    /* 0x00 */ u32 game_code;
    /* 0x04 */ u32 save_file_size;
    /* 0x08 */ u32 save_data_size;
    /* 0x0C */ u16 company_code;
    /* 0x0E */ u16 data_copy_count;
    /* 0x10 */ char game_name[16]; // Not ASCII, its some N64 specific encoding. Translated its "RS64"
}; // size 0x20

struct gamesave_asset gGamesaveAsset; // 0x801126C0
```

`initSaveData` ([func_80006338.c](func_80006338.c), `src/main/save_eeprom_pak.c`) is the save data sanity check.
It load the top 32 bytes of the save data (its "header") and compares it to the `gamesave` asset from the [Data Blob](../data_blob/data_blob.md).
Its not a directy comparison, but data in the asset is used to construct the expected values.
If the comparison turns up a difference it reports code 8 to the error callback (`handleSaveError`); when that answers 2,
the entirety of the EEPROM is zero'd out (fresh checksums for each copy, then the header) thereby destroying all the save data,
and `gSaveReformatRequested` makes `runIdleFramesAndLoadSaveData` write default settings back.

Several variables are initialized here too.

- `gGamesaveAsset` (`0x801126C0`) is where the `gamesave` asset gets copied to after being DMA'd.
- `gSaveDataBodySize` (`0x80112728`) is the size of save data body, or more specifically, its the value of `struct gamesave_asset.save_data_size` (`0xB0`) plus the size of a header-like section (`0x18`) totalling `0xC8` bytes.
- `gSaveDataBuffer` (`0x80112724`) is a pointer to malloc'd memroy. The size of this memory block is oddly large (`0x1C8` bytes).
I don't get the size at all

`writeSaveRecord` ([func_80006798.c](func_80006798.c)) makes use of the `adler32` function from the `zlib` library to checksums for 2 blocks of data.
Then, those checksums and their respecitve data is written to the EEPROM (mode 1) or, through `writePakSaveRecord`, to a
Controller Pak (mode 2). The game always passes mode 1. `readSaveRecord` is the matching read.

`highScoreBubbleSort` ([func_8006DD50.c](func_8006DD50.c)) is a function involved with both the highscores and the save data.
It looks like it has a bubble sort implemented in it, so maybe its involved in adding/updating the scores and thus has to keep them sorted?

## Elite Rogue Screen

[func_800BEA00.c](func_800BEA00.c) appears to be the primary handler for the "Elite Rogues" menu screen (basically the high score list).
The named ranks (e.g Tainee, Cadet, Surpeme Alliance Commander) are decided by the "point" score.
Gold medals are worth 4 points, silvers are worth 2, and bronzes are worth 1 point.
Every 4 points increases the rank.

You can see the data used for this screen starting at ROM address `0x8013A5C0`.
In reality, this is a part of the save data that has been extracted (see `struct SaveDataBody`).

`loadDefaultHighScores` ([func_8006DCCC.c](func_8006DCCC.c)) loads the 10 default high scores.
This would indicate that the names of the default scores start at ROM address `0x8003CB10`.
Really, the names would be a list of `char*`s.
You can even find those pointers starting at ROM address `0x800A0A64`.

```cpp
char *defaultNames[] = {
    "FLO", "ABC", "ETC",...
}
```

## Mempak stuff

The Controller Pak side of `src/main/save_eeprom_pak.c` (mode 2; the game never selects it):

- `initMemoryPack` (`func_80005960`) initialises the Controller Pak in a port (`osPfsInitPak`).
- `writePakSaveRecord` (`func_80005B9C`) writes one checksummed copy of the save body to a Pak file.
- `readPakSaveRecord` (`func_80005F18`) reads one copy back from the Pak into `gSaveDataBody` (or any destination).
- `readPakSaveHeaders` (`func_80006198`) copies the 0x10-byte `unk08` header of every copy to a caller's buffer.

## Account Selection Screen

This is only tangentially related to save data, but since it has a pointer to `struct account_data` I felt it was appropriate to place here.

```cpp
struct D_800CF180_type {
    /* 0x00 */ void *some_pointer;
    /* 0x04 */ u16 xpos;
    /* 0x06 */ u16 ypos;
    /* 0x08 */ f32 level_preview_scale;
    /* 0x0C */ struct account_data *account;
    /* 0x10 */ char account_name[4];
    /* 0x14 */ u32 unk14;
    /* 0x18 */ f32 some_alpha_scale0;
    /* 0x1C */ f32 some_alpha_scale1;
    /* 0x20 */ u8 some_byte;
    // The size of this is VERY speculative, but big enough to fit the string "level#" where '#' can be a 2 digit number
    // Interestingly, if the account slot is unused, this becomes "empty"
    /* 0x21 */ char level_id_string[31];
    /* 0x24 */ ;
    /* 0x28 */ ;
    /* 0x2C */ ;
    /* 0x30 */ ;
    /* 0x34 */ ;
    /* 0x38 */ ;
    /* 0x3C */ ;
    /* 0x40 */ u32 unk40;
    /* 0x44 */ f32 some_float; // seems related to the spinning Rogue symbol shown for unused accounts
}; // size 0x48

struct D_800CF180_type D_800CF180[3];
```

[func_800B85B4.c](func_800B85B4.c) is really involved in reading account data for the account selection screen.
`getActiveAccountsBitmask` (`func_8006E8AC`) returns `activeAccountsMask` (bit n set: account n is in use) from `struct SaveDataBody`
`getLastSelectedAccount` (`func_8006E8BC`) returns `lastAccountIndex` (the last account selected) from `struct SaveDataBody`

## Mission Stats

`medals_and_rank.s` appears to be the segment of code responsible for deducing what medal you get for beating a level.
Medal level is determined by comparing 5 stats from the mission to the stats found in the `medal_info` asset.
You can use the [medal_info_parse](medal_info_parse.c) utility to print out the info in a human readable format.

```cpp
enum MEDAL_TYPE {
    /* 0x00 */ NO_MEDAL,
    /* 0x01 */ BRONZE,
    /* 0x02 */ SILVER,
    /* 0x03 */ GOLD,
};

enum PLAYER_RANK {
    /* 0x00 */ TRAINEE,
    /* 0x01 */ CADET,
    /* 0x02 */ ENSIGN,
    /* 0x03 */ OFFICER,
    /* 0x04 */ LIEUTENANT,
    /* 0x05 */ FLIGHT_LEADER,
    /* 0x06 */ CAPTAIN,
    /* 0x07 */ SQUAD_LEADER,
    /* 0x08 */ GOLD_LEADER,
    /* 0x09 */ MAJOR,
    /* 0x0A */ COMMANDER,
    /* 0x0B */ COLONEL,
    /* 0x0C */ GENERAL,
    /* 0x0D */ LINE_ADMIRAL,
    /* 0x0E */ FLEET_ADMIRAL,
    /* 0x0F */ SUPREME_ALLIED_COMMANDER,
};

// medal information as its stored in the `medal_info` asset
struct asset_medal_info {
    /* 0x00 */ f32 completion_time;
    /* 0x04 */ u16 enemies_destroyed;
    /* 0x06 */ u16 accuracy;
    /* 0x08 */ u16 friendlies_saved;
    /* 0x0A */ u16 bonus_collected;
}; // size = 0x0C;

// medal information as its stored in-memory
struct game_medal_info {
    /* 0x00 */ u32 completion_time;
    /* 0x04 */ u16 enemies_destroyed;
    /* 0x06 */ u8  accuracy;
    /* 0x07 */ u8  friendlies_saved;
    /* 0x08 */ u8  bonus_collected;
    // 3 bytes of padding
}; // size = 0x0C;

struct mission_stats {
    /* 0x00 */ u32 completion_time;
    /* 0x04 */ u32 shots_fired;
    /* 0x08 */ u32 shots_landed;
    /* 0x0C */ u16 enemies_destroyed;
    /* 0x0E */ u8  friendlies_saved;
    /* 0x0F */ u8  bonus_collected;
}; // size = 0x10;

struct mission_stats     missionStats;
struct game_medal_info   D_800D03D0;
struct asset_medal_info *medalInfo;
```
