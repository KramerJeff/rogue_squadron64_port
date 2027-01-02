// Cheat codes: an 8-character code typed in the menus is hashed with rs_crc32 (a CRC-32 with seed 0xFAC5FAC5,
// table from make_crc32_lut) and looked up in gCheatCodeCrc32Table, whose index is the cheat's bit in
// gGameSettings.cheatCodeFlags. savedCheatCodeIndices lists the cheats that are kept in the save.
// Entry points: applyCheatCodeFromInput, isCheatCodeSaved.
#include "common.h"
#include "main/main_heap.h"

#include "cheat_codes.h"
#include "game_settings.h"

#include "main/overlay_loading.h"
#include "main/craft_npc_spawning.h"
#include "main/cheat_codes_crc.h"

static u32 gCheatCodeCrc32Table[] = {
    0xAF6FA05C, // rs_crc32("GAMEFLO!")
    0x63D0142E, // rs_crc32("KOELSCH-")
    0x393F8BBF, // rs_crc32("FARMBOY-")
    0xB66A9445, // rs_crc32("TIEDUP--")
    0x8FB7A6F2, // rs_crc32("HALIFAX?")
    0x2F696225, // rs_crc32("BLAMEUS-")
    0x40C19208, // rs_crc32("ACE-----")
    0x7DD0CC4B, // rs_crc32("ICHHELD-")
    0xA789B6ED, // rs_crc32("PSYLOCK-")
    0xC9278EE5, // rs_crc32("WUTZI---")
    0x3EBF0A20, // rs_crc32("BERGLOWE")
    0xE8A593FA, // rs_crc32("TIECK---")
    0x80080388, // rs_crc32("RUDIBUBI")
    0x0DCCDF98, // rs_crc32("CHIPPIE-")
    0x5CAE7F9F, // rs_crc32("TOBIASS-")
    0xCEB94078, // rs_crc32("SIRHISS-")
    0x654092D5, // rs_crc32("HARDROCK")
    0xE999EC85, // rs_crc32("THBPILOT")
    0x56289944, // rs_crc32("FLYDODGE")
    0xD842019E, // rs_crc32("MAESTRO-")
    0x0C687BEA, // rs_crc32("DIRECTOR")
    0x09B770C0, // rs_crc32("CREDITS-")
    0xA04A5DB4, // rs_crc32("IGIVEUP-")
    0x81A84CCA, // rs_crc32("RADAR---")
    0x9A58A558, // rs_crc32("TOUGHGUY")
    0x477AC2FB, // rs_crc32("CHICKEN-")
    0x557E6AD9, // rs_crc32("WOMPRAT!")
    0x494DAC91, // rs_crc32("WOISTHAN")
    0x3C0EF6F5, // rs_crc32("DEADDACK")
};

/* Cheat indices (19 MAESTRO-, 20 DIRECTOR) that serializeSettingsToSaveAndPersist keeps in the save, ended by 0xFF. */
static u8 savedCheatCodeIndices[] = {
    0x13,
    0x14,
    0xFF,
    // ALL VALUES BELOW THIS COMMENT ARE JUNK!!
    // DO NOT DELETE THEM, THEY ARE REQUIRED FOR MATCHING
    0xB0,
    0x24,
    0x62,
    0xFF,
    0xFC,
    0x2C,
    0x43,
    0x00,
    0x0E,
};

// Credit to this match goes to inspectredc
// https://decomp.me/scratch/PuezA
/* mode 0 sets the cheat, 1 clears it, anything else only looks it up. Returns 0 for an unknown code, for HALIFAX? (it
   arms the next code as a Naboo Starfighter code) and for that next code, else 1 when the cheat is now on and 2 when it is off;
   *outSaveable = 1 when the cheat is one that is kept in the save. */
u8 applyCheatCodeFromInput(char *code, u8 mode, u8 *outSaveable) {
    u8 found;
    u8 nowActive;
    u8 result;
    u32 *crc32LUT;
    u32 codeCrc;
    u32 other;
    u32 index;
    s32 one;
    u32 tableCrc;
    u32 byte UNUSED;
    u8 bit UNUSED;
    s32 blah2 UNUSED;
    

    nowActive = 0;
    found = 0;
    crc32LUT = make_crc32_lut();
    codeCrc = rs_crc32(crc32LUT, (u8 *)code, 8U);
    if (CHEAT_IS_ACTIVE(gGameSettings.cheatCodeFlags[0], CHEAT_BIT_HALIFAX)) {
        UNSET_CHEAT_FLAG(gGameSettings.cheatCodeFlags[0], CHEAT_BIT_HALIFAX);
        gGameSettings.nabooStarfighterCheatHash = load_naboo_starfighter(codeCrc);
        rs_free(crc32LUT);
        return 0;
    }

    for (index = 0; (index & 0xFF) < NUM_CHEAT_CODES; index++) {
        tableCrc = gCheatCodeCrc32Table[(index & 0xFF)];
        one = 1;
        if ((tableCrc == codeCrc) != one) continue;
        switch (mode) {
        case 0:
            SET_CHEAT_FLAG(gGameSettings.cheatCodeFlags[(index & 0xFF) / 32], index % 32);
            break;
        case 1:
            UNSET_CHEAT_FLAG(gGameSettings.cheatCodeFlags[(index & 0xFF) / 32], index % 32);
            break;
        default:
            break;
        }
        found = 1;
        nowActive = CHEAT_IS_ACTIVE(gGameSettings.cheatCodeFlags[(index & 0xFF) / 32], index % 32);
        if (CHEAT_IS_ACTIVE(gGameSettings.cheatCodeFlags[(index & 0xFF) / 32], index % 32) && ((index & 0xFF) >= CHEAT_BIT_ICHHELD) && ((index & 0xFF) <= CHEAT_BIT_FLYDODGE)) {
            for (other = CHEAT_BIT_ICHHELD; (other & 0xFF) <= CHEAT_BIT_FLYDODGE; other++) {
                UNSET_CHEAT_FLAG(gGameSettings.cheatCodeFlags[(other & 0xFF) / 32], other % 32);
            }
            SET_CHEAT_FLAG(gGameSettings.cheatCodeFlags[(index & 0xFF) / 32], index % 32);
        }
        break;
    }
    rs_free(crc32LUT);
    *outSaveable = 0;
    if (found) {
        index &= 0xFF;
        if (isCheatCodeSaved(index)) {
            *outSaveable = 1;
        }
        if (index == 4) {
            found = 0;
        }
        if (found) {
            result = 2;
            if (nowActive) {
                result = 1;
            }
        } else {
            result = 0;
        }
    } else {
        result = 0;
    }
    return result;
}

u8 isCheatCodeSaved(u8 cheatIndex) {
    u8 i;

    for (i = 0; ; i++) {
        if (savedCheatCodeIndices[i] == 0xFF) {
            return 0;
        }
        if (savedCheatCodeIndices[i] == cheatIndex) {
            return 1;
        }
    }
}

u32 rs_crc32(u32 *crc32LUT, u8 *input, u32 length) {
    u32 i;
    u32 crc;

    crc = 0xFAC5FAC5;
    for (i = 0; i < length; i++) {
        crc = crc32LUT[(crc ^ input[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc;
}

u32 *make_crc32_lut(void) {
    u32 bit;
    u32 i;
    u32 value;
    u32 *table;

    table = rs_malloc(0x00000400, 0U);
    for (i = 0; i < 0x100; i++) {
        value = i;
        for (bit = 0; bit < 8; bit++) {
            if ((value % 2) != 0) {
                value = (value >> 1) ^ 0xEDB88320;
            } else {
                value >>= 1;
            }
        }
        table[i] = value;
    }
    return table;
}

void noopHandler_800825C0(void) {
}

INCLUDE_ASM("asm/nonmatchings/main/cheat_codes_crc", fake_func_800825C8);
