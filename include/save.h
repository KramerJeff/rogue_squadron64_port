#ifndef SAVE_H
#define SAVE_H

#include "PR/ultratypes.h"

struct account_data {
    /* 0x00 */ char name[4]; // has a null-terminator (I think?)
    /* 0x04 */ u8  playerRank;
    /* 0x05 */ u8  maxUnlockedLevel;
    /* 0x06 */ u8  packedMedals[5];
    /* 0x0B */ u8  unk0B;
    /* 0x0C */ u32 unlockFlags;
    /* 0x10 */ u8  accountNumber;
    /* 0x11 */ u8  padding[3];
}; // size 0x14

struct EliteRogueData {
    /* 0x0 */ char name[3]; // really just 3 characters, no null terminator
    /* 0x3 */ u8 current_level; // should be an enum Level but enum entires are sized too big
    // Don't know if its a bit field, or if its just a u16 that they pick apart by hand
    /* 0x4 */ union {
        u16 as_short;
        struct {
            u16 bronzes : 5;
            u16 silvers : 5;
            u16 golds   : 5;
            u16 pad     : 1;
        } as_bit_field;
    } medals;
    /* 0x6 */ u8 accountNumber; // I think?
    /* 0x7 */ u8 padding;
}; // size 0x8

struct SaveDataBody {
    u32 settingsFlags1;                   /* 0x00 gGameSettings.unlockAndSettingsFlags[1] */
    u32 controlOptionFlags;               /* 0x04 gGameSettings.unlockAndSettingsFlags[0] & 0x8B (auto level, auto roll, HUD, crosshair) */
    u32 cheatCodeFlags[2];                /* 0x08 */
    u8  musicVolume;                      /* 0x10 */
    u8  soundFxVolume;                    /* 0x11 */
    u8  speechVolume;                     /* 0x12 */
    u8  controllerSetting;                /* 0x13 */
    struct account_data accounts[3];      /* 0x14 */
    u8 activeAccountsMask;                /* 0x50 has a value, unsure of purpose */
    u8 lastAccountIndex;                  /* 0x51 */
    // This stuff is aligned super weirdly, so being a proper struct may not work, only time will tell
    struct EliteRogueData highscores[10]; /* 0x52 */
    u8  saveMarker;                       /* 0xA2 */
    u8  unlockBits[8];                    /* 0xA3 */
    u8  unkAB;                            /* 0xAB */
    u32 nabooStarfighterCheatHash;        /* 0xAC gGameSettings.nabooStarfighterCheatHash */
}; // size 0xB0

struct gamesave_asset {
    /* 0x00 */ u32 game_code;
    /* 0x04 */ u32 save_file_size;
    /* 0x08 */ u32 save_data_size;
    /* 0x0C */ u16 company_code;
    /* 0x0E */ u16 data_copy_count;
    /* 0x10 */ char game_name[16]; // Not ASCII, its some N64 specific encoding. Translated its "RS64"
}; // size 0x20

extern struct SaveDataBody gSaveDataBody; // 0x8013A5C0
extern struct gamesave_asset gGamesaveAsset; // 0x801126C0

#endif
