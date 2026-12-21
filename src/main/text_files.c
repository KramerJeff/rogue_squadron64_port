// Language text files (front_TXT, game_TXT, voice_TXT), see docs/text_files/text_files.md.
// loadGameOrFrontTxtFile loads the current language's string block whole and unmasks it (XOR chain from 0xF5);
// getGameOrFrontText returns a string by id. loadVoiceTxtFile keeps only the offset table and the file handle;
// getVoiceText DMAs one subtitle into voiceTxtString, unmasks it and upper-cases it. freeTxtFile releases both.
#include "common.h"
#include "rs64_native.h"

#include "game_settings.h"

#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"

#include "main/main_heap.h"
#include "main/asset_dma_manifest.h"
#include "main/text_files.h"

struct text_header {
    u16 language_count;      /* 0x00 */
    u16 string_count;        /* 0x02 */
    u32 language_offsets[6]; /* 0x04 */
    // u32 filesize;         /* 0x18 The game treats this as part of the language_offsets */
}; // size 0x1C

struct text_header txtFileHeader;
u16 languageStringcount;
u16 bss_pad0_562A0;
u32 voiceTxtLanguageOffset;
u32 bss_pad1_562A0[2];
u8  voiceTxtString[0x180];

// This variable is weird.
// The data it points to is first an array of u16's, then an array of u8's (the actual string data)
// This is relevannt for matching certain functions (namely, `getGameOrFrontText`)
union {
    u16 *offsets;
    u8  *data;
} languageData = {NULL};
s32  gVoiceTxtFileHandle = -1;
u16 *languageStringOffsets = NULL;
// DO NOT DELETE ME I AM REQURIED FOR MATCHING
u32 data_pad_562A0 = 0x00431021;

/* The assignments inside the setupAssetDma argument lists, and the store through void ** (not .data), are needed to match. */
s32 loadTxtFile(char *name, u8 isVoice) {
    void *handle;
    s32 size;
    u8 *p;
    s32 key;
    s32 c;

    handle = (void *)findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, name, 1);
    setupAssetDma(gMainLoopWorkerId, NULL, handle, 0, sizeof(struct text_header), &txtFileHeader);
    rs64_swap16(&txtFileHeader, 2);
    rs64_swap32(txtFileHeader.language_offsets, 6);
    languageStringcount = txtFileHeader.string_count;
    if (gGameSettings.languageSelect >= txtFileHeader.language_count) {
        gGameSettings.languageSelect = 0;
    }
    if (!isVoice) {
        size = txtFileHeader.language_offsets[gGameSettings.languageSelect + 1] - txtFileHeader.language_offsets[gGameSettings.languageSelect];
        setupAssetDma(gMainLoopWorkerId, NULL, handle, txtFileHeader.language_offsets[gGameSettings.languageSelect], size, *(void **)&languageData.offsets = rs_malloc(size, 0));
        teardownAssetDma(gMainLoopWorkerId, handle);
        rs64_swap16(languageData.offsets, languageStringcount);
        key = 0xF5;
        size -= languageStringcount * 2;
        p = (u8 *)languageData.offsets + languageStringcount * 2;
        while (size != 0) {
            size--;
            c = *p ^ key;
            key ^= c;
            *p = c;
            p++;
        }
    } else {
        gVoiceTxtFileHandle = (s32) handle;
        size = txtFileHeader.string_count * 2;
        setupAssetDma(gMainLoopWorkerId, NULL, handle, txtFileHeader.language_offsets[gGameSettings.languageSelect], size, languageStringOffsets = rs_malloc(size, 0));
        rs64_swap16(languageStringOffsets, txtFileHeader.string_count);
        voiceTxtLanguageOffset = txtFileHeader.language_offsets[gGameSettings.languageSelect];
    }
    return 1;
}

void loadGameOrFrontTxtFile(char *name) {
    loadTxtFile(name, 0);
}

char *getGameOrFrontText(s32 textId) {
    if ((textId >= 0) && (textId < languageStringcount)) {
        return (char *)&languageData.data[languageData.offsets[textId]];
    }
    return NULL;
}

void freeTxtFile(void) {
    if (languageData.data != NULL) {
        rs_free(languageData.data);
    }
    if (languageStringOffsets != NULL) {
        rs_free(languageStringOffsets);
    }
    if (gVoiceTxtFileHandle != -1) {
        teardownAssetDma(gMainLoopWorkerId, (void *) gVoiceTxtFileHandle);
        gVoiceTxtFileHandle = -1;
    }
    languageData.data = NULL;
    languageStringOffsets = NULL;
}

void loadVoiceTxtFile(char *name) {
    loadTxtFile(name, 1);
}

void getVoiceText(s32 textId) {
    u8 key;
    u8 *p;
    u8 c;
    u8 letterIndex;
    u32 size;

    size = languageStringOffsets[textId + 1] - languageStringOffsets[textId];
    setupAssetDma(gMainLoopWorkerId, NULL, (void *) gVoiceTxtFileHandle,
        voiceTxtLanguageOffset + languageStringOffsets[textId],
        size,
        voiceTxtString
    );
    key = 0xF5;
    p = voiceTxtString;
    while (1) {
        c = *p ^ key;
        key ^= c;
        letterIndex = c - 0x61;
        if (letterIndex < 0x1AU) {
            c -= 0x20;
        }
        *p = c;
        if (c == 0) break;
        p++;
    }
}

/* The caller passes the text id; this function does not read it. */
char *getVoiceTxtStringPtr(u16 textId UNUSED) {
    return (char *)voiceTxtString;
}

INCLUDE_ASM("asm/nonmatchings/main/text_files", fake_func_80055A2C);
