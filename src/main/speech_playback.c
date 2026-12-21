// Speech playback: a 16-entry queue of pending speech clips (gSpeechClipQueue, SpeechQueueEntry) drained by
// tickSpeechSubsystem into 8 streamed voice slots (gSpeechVoiceHandles, numbered 1..8, 0 = none). Each started clip
// can show its subtitle through setActiveVoiceLine; music is ducked while speech plays. Entry points:
// initSpeechSubsystem, playSpeechClip / queueSpeechClipWithPriority (queue a clip), tickSpeechSubsystem (per frame),
// enqueueSpeechClip (play a clip now, used by menus), the volume setters and finalizeCurrentSpeechBuffer.
#include "common.h"
#include "game_settings.h"

#include "main/speech_playback.h"
#include "main/main_heap.h"
#include "main/asset_dma_manifest.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/musyx_synth.h"
#include "main/voice_pool.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"

u16 voiceIdtoTextIdMap[] = {
    0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007, 
    0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x000F, 
    0x0000, 0x0010, 0x0011, 0x0012, 0x0013, 0x0000, 0x0014, 0x0015, 
    0x0016, 0x0017, 0x0018, 0x0019, 0x001A, 0x0000, 0x001B, 0x001C, 
    0x001D, 0x001E, 0x001F, 0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 
    0x0025, 0x0026, 0x0000, 0x0000, 0x0000, 0x0027, 0x0000, 0x0028, 
    0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x0000, 0x0000, 0x002E, 
    0x002F, 0x0030, 0x0031, 0x0032, 0x0033, 0x0000, 0x0034, 0x0000, 
    0x0000, 0x0035, 0x0036, 0x0000, 0x0000, 0x0000, 0x0000, 0x0037, 
    0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x0000, 0x003E, 
    0x003F, 0x0040, 0x0000, 0x0041, 0x0000, 0x0042, 0x0043, 0x0044, 
    0x0045, 0x0046, 0x0047, 0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 
    0x0000, 0x004D, 0x004E, 0x004F, 0x0050, 0x0051, 0x0000, 0x0052, 
    0x0000, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 
    0x0000, 0x005A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F, 0x0060, 
    0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 
    0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F, 0x0070, 
    0x0071, 0x0072, 0x0073, 0x0074, 0x0000, 0x0075, 0x0076, 0x0077, 
    0x0078, 0x0000, 0x0079, 0x007A, 0x007B, 0x0000, 0x007C, 0x0000, 
    0x0000, 0x007D, 0x0000, 0x007E, 0x0000, 0x0000, 0x0000, 0x007F, 
    0x0000, 0x0000, 0x0000, 0x0000, 0x0080, 0x0081, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0082, 0x0083, 0x0000, 0x0084, 0x0000, 0x0085, 
    0x0000, 0x0086, 0x0000, 0x0000, 0x0000, 0x0087, 0x0088, 0x0089, 
    0x0000, 0x0000, 0x008A, 0x008B, 0x008C, 0x0000, 0x0000, 0x008D, 
    0x0000, 0x0000, 0x0000, 0x0000, 0x008E, 0x0000, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0000, 0x008F, 0x0090, 0x0000, 0x0000, 0x0000, 
    0x0000, 0x0091, 0x0092, 0x0093, 0x0094, 0x0000, 0x0095, 0x0096, 
    0x0097, 0x0098, 0x0000, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 
    0x009E, 0x009F, 0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 
    0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 
    0x00AE, 0x00AF, 0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0000, 0x0000, 
    0x0000, 0x00B4, 0x00B5, 0x0000, 0x0000, 0x00B6, 0x00B7, 0x0000, 
    0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x0000, 0x0000, 0x00BD, 
    0x00BE, 0x00BF, 0x00C0, 0x00C1, 0x0000, 0x00C2, 0x00C3, 0x00C4, 
    0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 
    0x00CD, 0x0000, 0x00CE, 0x00CF, 0x0000, 0x00D0, 0x00D1, 0x00D2, 
    0x0000, 0x0000, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 
    0x00D9, 0x0000, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF, 
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 
    0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF, 
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 
    0x00F8, 0x00F9, 0x0000, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x0000, 
    0x00FE, 0x0000, 0x00FF, 0x0100, 0x0000, 0x0101, 0x0102, 0x0000, 
    0x0103, 0x0104, 0x0105, 0x0106, 0x0107, 0x0108, 0x0109, 0x010A, 
    0x010B, 0x010C, 0x0000, 0x010D, 0x010E, 0x010F, 0x0000, 0x0110, 
    0x0000, 0x0111, 0x0112, 0x0113, 0x0114, 0x0115, 0x0116, 0x0117, 
    0x0118, 0x0119, 0x011A, 0x011B, 0x011C, 0x011D, 0x011E, 0x011F, 
    0x0120, 0x0121, 0x0122, 0x0000, 0x0123, 0x0124, 0x0125, 0x0126, 
    0x0127, 0x0128, 0x0129, 0x0000, 0x0000, 0x0000, 0x012A, 0x012B, 
    0x012C, 0x0000, 0x0000, 0x0000, 0x012D, 0x012E, 0x012F, 0x0130, 
    0x0131, 0x0132, 0x0133, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0134, 0x0135, 0x0136, 0x0000, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0137, 0x0138, 0x0139, 
    0x013A, 0x013B, 0x013C, 0x013D, 0x013E, 0x013F, 0x0000, 0x0140, 
    0x0000, 0x0000, 0x0141, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 
    0x0142, 0x0143, 0x0144, 0x0145, 0x0146, 0x0147, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 
    0x0148, 0x0149, 0x014A, 0x014B, 0x014C, 0x014D, 0x014E, 0x014F, 
    0x0150, 0x0151, 0x0152, 0x0000, 0x0153, 0x0154, 0x0155, 0x0000, 
    0x0000, 0x0156, 0x0000, 0x0157, 0x0158, 0x0000, 0x0159, 0x015A, 
    0x015B, 0x0000, 0x015C, 0x015D, 0x0000, 0x0000, 0x015E, 0x015F, 
    0x0160, 0x0000, 0x0000, 0x0161, 0x0000, 0x0162, 0x0163, 0x0164, 
    0x0165, 0x0000, 0x0000, 0x0000, 0x0166, 0x0167, 0x0168, 0x0169, 
    0x016A, 0x016B, 0x016C, 0x0000, 0x0000, 0x0000, 0x016D, 0x016E, 
    0x016F, 0x0170, 0x0000, 0x0000, 0x0171, 0x0000, 0x0172, 0x0173, 
    0x0174, 0x0175, 0x0176, 0x0177, 0x0178, 0x0000, 0x0000, 0x0179, 
    0x0000, 0x017A, 0x0000, 0x0000, 0x017B, 0x017C, 0x017D, 0x0000, 
    0x0000, 0x017E, 0x017F, 0x0000, 0x0180, 0x0181, 0x0182, 0x0000, 
    0x0183, 0x0184, 0x0185, 0x0000, 0x0186, 0x0000, 0x0187, 0x0000, 
    0x0188, 0x0000, 0x0000, 0x0189, 0x018A, 0x018B, 0x018C, 0x018D, 
    0x018E, 0x018F, 0x0190, 0x0191, 0x0192, 0x0193, 0x0194, 0x0195, 
    0x0196, 0x0000, 0x0197, 0x0198, 0x0199, 0x0000, 0x019A, 0x019B, 
    0x019C, 0x0000, 0x019D, 0x019E, 0x0000, 0x0000, 0x0000, 0x019F, 
    0x01A0, 0x01A1, 0x01A2, 0x01A3, 0x01A4, 0x01A5, 0x01A6, 0x01A7, 
    0x0000, 0x01A8, 0x01A9, 0x0000, 0x0000, 0x01AA, 0x0000, 0x0000, 
    0x01AB, 0x01AC, 0x01AD, 0x01AE, 0x01AF, 0x01B0, 0x01B1, 0x01B2, 
    0x01B3, 0x01B4, 0x01B5, 0x01B6, 0x01B7, 0x01B8, 0x01B9, 0x01BA, 
    0x01BB, 0x0000, 0x01BC, 0x0000, 0x01BD, 0x01BE, 0x01BF, 0x01C0, 
    0x01C1, 0x01C2, 0x01C3, 0x01C4, 0x01C5, 0x01C6, 0x01C7, 0x01C8, 
    0x01C9, 0x01CA, 0x01CB, 0x01CC, 0x01CD, 0x01CE, 0x01CF, 0x01D0, 
    0x01D1, 0x01D2, 0x01D3, 0x01D4, 0x0000, 0x01D5, 0x0000, 0x0000, 
    0x0000, 0x0000, 0x0000, 0x01D6, 0x0000, 0x0000, 0x01D7, 0x0000, 
    0x0000, 0x01D8, 0x0000, 0x01D9, 0x01DA, 0x0000, 0x01DB, 0x01DC, 
    0x0000, 0x01DD, 0x01DE, 0x01DF, 0x01E0, 0x01E1, 0x01E2, 0x0000, 
    0x01E3, 0x01E4, 0x01E5, 0x0000, 0x0000, 0x01E6, 0x01E7, 0x01E8, 
    0x01E9, 0x0000, 0x0000, 0x0000, 0x01EA, 0x01EB, 0x01EC, 0x0000, 
    0x01ED, 0x0000, 0x0000, 0x0000, 0x01EE, 0x01EF, 0x01F0, 0x01F1, 
    0x01F2, 0x01F3, 0x01F4, 0x01F5, 0x01F6, 0x01F7, 0x01F8, 0x01F9, 
    0x01FA, 0x01FB, 0x01FC, 0x01FD, 0x01FE, 0x01FF, 0x0200, 0x0201, 
    0x0202, 0x0203, 0x0204, 0x0205, 0x0206, 0x0207, 0x0208, 0x0209, 
    0x020A, 0x020B, 0x020C, 0x020D, 0x020E, 0x020F, 0x0210, 0x0211, 
    0x0212, 0x0213, 0x0214, 0x0215, 0x0216, 0x0217, 0x0218, 0x0219, 
    0x021A, 0x021B, 0x021C, 0x021D, 0x0000, 0x021E, 0x021F, 0x0000, 
    0x0000, 0x0000, 0x0220, 0x0221,
};

char *speechAssetNames[] = {
    "speech",
};

// DO NOT DELETE ME I AM REQUIRED FOR MATCHING
u32 data_pad_67690 = 0x10400019;


typedef struct SpeechQueueEntry {
    /* 0x0 */ f32 delay; /* seconds to wait before this clip starts */
    /* 0x4 */ u16 clip;
    /* 0x6 */ u16 flags;
    /* 0x8 */ u8 volume;
    /* 0x9 */ u8 pad9[3];
} SpeechQueueEntry; // size 0xC

void *gSpeechAssetDma;
void *gSpeechAssetBuffer;
u8 D_main_bss_80139B78[8];
s32 gSpeechVoiceHandles[8];
u8 gSpeechSlotVolumes[8];
s16 gSpeechRingIndex;
SpeechQueueEntry gSpeechClipQueue[16];
u8 gSpeechClipQueueHead;
u8 gSpeechClipQueueTail;
u8 gSpeechClipQueueFree;
u8 gCurrentSpeechSlot;
u16 gCurrentSpeechClip;
f32 gSpeechQueueTimer;
f32 gSpeechFadeOutLevel;
f32 gSpeechBaseVolume;
f32 gSpeechEffectiveVolume;
f32 gSpeechVolumeScale;
u8 gSpeechQueueLocked;
u8 gSpeechQueueHeld;
u8 gSpeechDisabled;
u8 gSpeechMusicDucked;
u8 D_main_bss_80139C90[0x800];
u16 gMeshInstanceIdFreeTop;
u8 gMeshInstanceIdFreeList[0x80];

static inline void stopSpeechHandleInline(u8 idx) {
    s32 *base = gSpeechVoiceHandles;
    s32 *handle = &base[idx];

    if (*handle != -1) {
        if (isVoiceHandleActive(*handle)) {
            stopVoiceByHandle(*handle);
        }
        *handle = -1;
    }
}

static inline void stopSpeechSlotInline(u8 slot) {
    if ((u8)(slot - 1) < 8) {
        stopSpeechHandleInline(slot - 1);
    }
}

static inline void resetSpeechStateInline(void) {
    gSpeechClipQueueTail = 0;
    gSpeechClipQueueHead = 0;
    gSpeechClipQueueFree = 16;
    gCurrentSpeechSlot = 0;
    gSpeechQueueTimer = 0.0f;
    gSpeechFadeOutLevel = 0.0f;
}

void *load_asset(char *);

static inline void clearSpeechHandlesInline(void) {
    s32 i;

    for (i = 0; i < 8; i++) {
        gSpeechVoiceHandles[i] = -1;
    }
}

u8 initSpeechSubsystem(u8 mode, u8 volume) {
    void *asset;
    u8 ret;

    initSpeechStreams();
    resetSpeechStateInline();
    gSpeechBaseVolume = gSpeechEffectiveVolume = volume / 127.0f;
    gSpeechVolumeScale = 1.0f;
    if (mode == 0) {
        asset = (void *)findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, speechAssetNames[0], 1);
        gSpeechAssetDma = asset;
        gSpeechAssetBuffer = NULL;
        ret = loadSpeechFile((s32)asset, gMainLoopWorkerId);
    } else {
        asset = load_asset(speechAssetNames[mode]);
        gSpeechAssetBuffer = asset;
        ret = loadSpeechFile((s32)asset, gMainLoopWorkerId);
    }
    clearSpeechHandlesInline();
    gSpeechRingIndex = 0;
    gSpeechMusicDucked = 0;
    gSpeechQueueLocked = 0;
    gSpeechQueueHeld = 0;
    gSpeechDisabled = 0;
    return ret;
}


u8 enqueueSpeechClip(u32 clip, u8 vol) {
    s32 handle;

    if (clip < 0x2F4) {
        gSpeechRingIndex = (gSpeechRingIndex + 1) % 8;
        /* the target reads the ring index's low byte (big-endian, +1) with lbu where it passes or returns a u8 */
        stopSpeechHandleInline((u8)gSpeechRingIndex);
        handle = allocAndConfigureNewVoice((s16)voiceIdtoTextIdMap[clip], 0, 0xFF,
                                           (u8)(gSpeechEffectiveVolume * vol), 0x40, 0, 0);
        if (handle != -1) {
            s32 *base = gSpeechVoiceHandles;
            s16 idx = gSpeechRingIndex;

            base[idx] = handle;
            gSpeechSlotVolumes[idx] = vol;
            return (u8)gSpeechRingIndex + 1;
        }
    }
    return 0;
}


static inline u8 isSpeechSlotActiveInline2(u8 slot) {
    s32 handle;

    if (slot != 0) {
        handle = gSpeechVoiceHandles[slot - 1];
        if (handle == -1) {
            return 0;
        }
        return isVoiceHandleActive(handle);
    }
    return 0;
}

static inline void setSpeechSlotMixInline(u8 slot, u8 vol) {
    s32 *base = gSpeechVoiceHandles;
    s32 idx = slot - 1;
    s32 *handle = &base[idx];

    if (*handle != -1) {
        setVoiceMixByKey(*handle, vol, 0x40, 0, 0);
    }
}

void applySpeechVolumeScalar(f32 scalar) {
    u8 i;

    gSpeechVolumeScale = scalar;
    gSpeechEffectiveVolume = gSpeechBaseVolume * scalar;
    for (i = 1; i < 9; i++) {
        if (isSpeechSlotActiveInline2(i) == 1) {
            setSpeechSlotMixInline(i, gSpeechSlotVolumes[i - 1] * gSpeechEffectiveVolume);
        }
    }
}


void playSpeechClip(s32 clip, u8 volume, f32 delay, u16 flags) {
    SpeechQueueEntry *entry;
    SpeechQueueEntry *base;

    if (clip < 0x2F4 && gSpeechDisabled == 0 && (gSpeechQueueLocked == 0 || (flags & 0x40)) &&
        (gSpeechClipQueueFree == 16 || !(flags & 8)) && !(gGameSettings.unlockAndSettingsFlags[1] & 8) && clip != 0x28C) {
        if (flags & 0x10) {
            stopSpeechSlotInline(gCurrentSpeechSlot);
            resetSpeechStateInline();
        }
        if (gSpeechClipQueueFree != 0) {
            if (gSpeechClipQueueFree == 16) {
                if (delay < 0.5f && gSpeechMusicDucked == 0 && (flags & 6)) {
                    delay = 0.5f;
                }
                gSpeechQueueTimer = delay;
            }
            base = gSpeechClipQueue;
            entry = &base[gSpeechClipQueueTail];
            entry->volume = volume;
            entry->clip = clip;
            entry->flags = flags;
            base[gSpeechClipQueueTail].delay = delay;
            gSpeechClipQueueTail = (gSpeechClipQueueTail + 1) % 16;
            gSpeechClipQueueFree--;
        }
        if (flags & 0x20) {
            gSpeechQueueLocked = 1;
        }
    }
}

void queueSpeechClipWithPriority(u32 clip, u8 volume, f32 delay, u16 flags) {
    s32 head;

    if (gSpeechDisabled == 0 && (gSpeechQueueLocked == 0 || (flags & 0x40)) &&
        (gSpeechClipQueueFree == 16 || !(flags & 8)) && !(gGameSettings.unlockAndSettingsFlags[1] & 8)) {
        if (flags & 0x10) {
            stopSpeechSlotInline(gCurrentSpeechSlot);
            resetSpeechStateInline();
        }
        if (gSpeechClipQueueFree != 0) {
            head = (gSpeechClipQueueHead + 15) % 16;
            if (delay < 0.5f && gSpeechMusicDucked == 0 && (flags & 6)) {
                delay = 0.5f;
            }
            gSpeechQueueTimer = delay;
            gSpeechClipQueue[head].clip = clip;
            gSpeechClipQueue[head].flags = flags;
            gSpeechClipQueue[head].volume = volume;
            gSpeechClipQueue[head].delay = delay;
            gSpeechClipQueueHead = head;
            gSpeechClipQueueFree--;
        }
        if (flags & 0x20) {
            gSpeechQueueLocked = 1;
        }
    }
}

void setActiveVoiceLine(u16, u32);
void clearActiveVoiceLine(void);

void tickSpeechSubsystem(f32 dt) {
    SpeechQueueEntry *entry;

    if (gSpeechClipQueueTail != gSpeechClipQueueHead || gSpeechClipQueueFree != 16) {
        if (!isSpeechSlotActiveInline2(gCurrentSpeechSlot)) {
            if (gSpeechQueueHeld == 0 ||
                (gSpeechFadeOutLevel <= 0.0f && (gSpeechClipQueue[gSpeechClipQueueHead].flags & 0x80))) {
                if (gSpeechQueueTimer <= 0.0f) {
                    // original game bug, kept to match: if enqueueSpeechClip fails (the one stream slot is still
                    // stopping after a stop in the same tick), the clip is dropped, not retried, and gCurrentSpeechSlot
                    // is 0, so the subtitle below is timed against gSpeechVoiceHandles[-1]
                    gCurrentSpeechSlot = enqueueSpeechClip(gSpeechClipQueue[gSpeechClipQueueHead].clip,
                                                        gSpeechClipQueue[gSpeechClipQueueHead].volume);
                    entry = &gSpeechClipQueue[gSpeechClipQueueHead];
                    gCurrentSpeechClip = entry->clip;
                    if ((entry->flags & 1) && !(gGameSettings.unlockAndSettingsFlags[1] & 0x10)) {
                        setActiveVoiceLine(voiceIdtoTextIdMap[entry->clip], gSpeechVoiceHandles[gCurrentSpeechSlot - 1]);
                    }
                    gSpeechClipQueueHead = (gSpeechClipQueueHead + 1) % 16;
                    gSpeechClipQueueFree++;
                    if (gSpeechClipQueueTail != gSpeechClipQueueHead) {
                        gSpeechQueueTimer = gSpeechClipQueue[gSpeechClipQueueHead].delay;
                    } else {
                        gSpeechQueueTimer = 0.0f;
                    }
                } else if (gSpeechMusicDucked == 0 && (gSpeechClipQueue[gSpeechClipQueueHead].flags & 6)) {
                    gSpeechQueueTimer -= dt;
                    if (gSpeechQueueTimer < 0.5f) {
                        sndPauseVolume(0x46, 0x258, 0xFD);
                        sndPauseVolume(0x5A, 0x258, 0xFE);
                        gSpeechMusicDucked = 1;
                    }
                } else {
                    gSpeechQueueTimer -= dt;
                    if (gSpeechQueueTimer < 0.0f) {
                        gSpeechQueueTimer = 0.0f;
                    }
                }
            }
        }
    } else if (gSpeechMusicDucked != 0 && !isSpeechSlotActiveInline2(gCurrentSpeechSlot)) {
        gSpeechQueueTimer += dt;
        if (gSpeechQueueTimer >= 0.25f) {
            sndPauseVolume(0x7F, 0x12C, 0xFF);
            gSpeechMusicDucked = 0;
        }
    }
    if (gSpeechFadeOutLevel > 0.0f) {
        gSpeechFadeOutLevel -= dt + dt;
        if (gSpeechFadeOutLevel < 0.0f) {
            gSpeechFadeOutLevel = 0.0f;
            stopSpeechSlotInline(gCurrentSpeechSlot);
            clearActiveVoiceLine();
        }
        if (isSpeechSlotActiveInline2(gCurrentSpeechSlot)) {
            setSpeechSlotMixInline(gCurrentSpeechSlot,
                                   gSpeechSlotVolumes[gCurrentSpeechSlot - 1] * gSpeechEffectiveVolume * gSpeechFadeOutLevel);
        }
    }
}

void resetSpeechSubsystem(void) {
    stopSpeechSlotInline(gCurrentSpeechSlot);
    resetSpeechStateInline();
    gSpeechDisabled = 1;
}


s32 finalizeCurrentSpeechBuffer(void) {
    shutdownSpeechStreams();
    if (gSpeechAssetBuffer != NULL) {
        rs_free(gSpeechAssetBuffer);
    } else {
        teardownAssetDma(gMainLoopWorkerId, gSpeechAssetDma);
    }
    return 1;
}

void fadeOutSpeechAndLockQueue(void) {
    u8 saved = gCurrentSpeechSlot;

    resetSpeechStateInline();
    gSpeechQueueLocked = 1;
    gCurrentSpeechSlot = saved;
    gSpeechFadeOutLevel = 1.0f;
}


void clearSpeechActiveFlags(void) {
    gSpeechQueueLocked = 0;
    gSpeechDisabled = 0;
}


void holdSpeechQueue(void) {
    gSpeechQueueHeld = 1;
    gSpeechFadeOutLevel = 1.0f;
}

void releaseSpeechQueue(void) {
    gSpeechQueueHeld = 0;
}


static inline u8 isSpeechSlotActiveInline(u8 slot) {
    s32 handle;

    if (slot != 0) {
        handle = gSpeechVoiceHandles[slot - 1];
        if (handle == -1) {
            return 0;
        }
        return isVoiceHandleActive(handle);
    }
    return 0;
}

s32 getSpeechPlaybackElapsedTime(f32 *out) {
    f32 total; /* original game bug, kept to match: unset if the voice slot is freed between the two calls below */

    if (!isSpeechSlotActiveInline(gCurrentSpeechSlot)) {
        return -1;
    }
    if (out != NULL) {
        /*
         * getVoicePlaybackProgressByKey writes total only if the handle's slot is still found. The check above
         * makes that true unless serviceVoicePoolFrame (an SI callback, another thread) frees the slot between
         * the two unlocked calls; total is then an unset stack value. The original never initialises it either
         * (initialising it adds a store); it stays unset here too.
         */
        f32 progress = getVoicePlaybackProgressByKey(gSpeechVoiceHandles[gCurrentSpeechSlot - 1], &total);

        *out = total - progress;
    }
    return gCurrentSpeechClip;
}


s32 isSpeechIdle(void) {
    if (gSpeechClipQueueTail == gSpeechClipQueueHead && !isSpeechSlotActiveInline(gCurrentSpeechSlot)) {
        return 1;
    }
    return 0;
}


void setSpeechVolume(u8 volume) {
    gSpeechBaseVolume = volume / 127.0f;
    applySpeechVolumeScalar(gSpeechVolumeScale);
}


u8 isSpeechSlotActive(u8 slot) {
    s32 handle;

    if (slot != 0) {
        handle = gSpeechVoiceHandles[slot - 1];
        if (handle == -1) {
            return 0;
        }
        return isVoiceHandleActive(handle);
    }
    return 0;
}

void stopSpeechSlotIfActive(u8 slot) {
    stopSpeechSlotInline(slot);
}


void stopAllSpeechSlots(void) {
    s32 *handle;
    u8 i;

    for (i = 0; i < 8; i++) {
        handle = &gSpeechVoiceHandles[i];
        if (*handle != -1) {
            if (isVoiceHandleActive(*handle)) {
                stopVoiceByHandle(*handle);
            }
            *handle = -1;
        }
    }
    gSpeechRingIndex = 0;
}

void stopNewestSpeechSlot(void) {
    stopSpeechHandleInline((u8)gSpeechRingIndex);
    if (--gSpeechRingIndex < 0) {
        gSpeechRingIndex += 8;
    }
}

extern u32 gMissionMode;

void playSpeechClipGated(u32 clip, u8 volume, f32 delay, u8 onlyWhenQueueEmpty) {
    if (gMissionMode == 0) {
        if (onlyWhenQueueEmpty == 0 || gSpeechClipQueueFree == 16) {
            playSpeechClip(clip, volume, delay, (onlyWhenQueueEmpty != 0) << 3);
        }
    }
}

const u32 D_main_8003C7C8[] = { 0x25290080, 0x240A00FF };
