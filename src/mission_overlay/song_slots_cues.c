// Music director: which song plays when. A song is a SongDesc (MusyX group and song ids, volume, fade times); the
// candidates are the level song (gMusicLevelSong, from levelMusicSongIds / DAT items), music zones
// (applyMusicZoneRequest, from music_zones.c; a stack saves the base song), one-shot cues
// (stageSoundCueRequestByIdAndParam / initSoundCueRequest) and timer, loop-count and objective-condition switches.
// startLevelBackgroundMusic is the per-frame entry (mission_flow); updateMusicSwitches picks the next song and
// switchToPendingSong cross-fades to it, keeping up to 8 old songs in gMusicSongSlots for resuming.
#include "common.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "mission_overlay/mission_flow.h"

#include "mission_overlay/song_slots_cues.h"
#include "main/random_numbers.h"
#include "main/song_sequencer.h"
#include "main/dat_file_loading.h"
#include "main/snd_file_parsing.h"
#include "main/musyx_synth.h"
#include "levels.h"
#include "main/string_utils.h"
#include "main/audio_listener_snd_load.h"

/* 0x24-byte song descriptor (gMusicCurrentSong, gMusicRequestedSong, gMusicPendingSong, gMusicZoneSong, gMusicLevelSong,
   gMusicQueuedLevelSong, gMusicCueSong, gMusicBaseSong). songIndex: 0 = silence, 1 = the base song, n >= 2 =
   musicSongTable[n - 2]. stopOld / muteOld / resume / sync pick the sndSeqCrossFade flags in switchToPendingSong. */
struct SongDesc {
    /* 0x00 */ s32 seqId;
    /* 0x04 */ u16 groupId;
    /* 0x06 */ u16 songId;
    /* 0x08 */ u8 volume;
    /* 0x09 */ u8 pad9;
    /* 0x0A */ s16 songIndex;
    /* 0x0C */ u8 stopOld;
    /* 0x0D */ u8 muteOld;
    /* 0x0E */ u8 resume;
    /* 0x0F */ u8 sync;
    /* 0x10 */ s16 fadeOutMs;
    /* 0x12 */ s16 fadeInMs;
    /* 0x14 */ u8 pad14[0x10];
};

/* The same descriptor with groupId/songId read as one word: the song key ((groupId << 16) | songId) that the code
   compares with lw. */
struct SongDescKey {
    /* 0x00 */ s32 seqId;
    /* 0x04 */ s32 key;
    /* 0x08 */ u8 pad8[0x1C];
};
#define SONG_DESC_KEY(d) (((struct SongDescKey *)&(d))->key)

/* gMusicSongSlots: 8 songs kept (paused or muted) for a later resume; age counts the switches since */
struct SongSlot {
    s32 key;
    s32 seqId;
    s32 age;
    u8 muted;
    u8 padD[3];
};

/* gMusicZoneParams, 0x30 bytes: filled from a music zone's SongRequest by applyMusicZoneRequest */
struct MusicBankFull {
    /* 0x00 */ f32 switchTime;
    /* 0x04 */ f32 exitSwitchTime;
    /* 0x08 */ u8 pad8[0x10];
    /* 0x18 */ s32 loopCount;
    /* 0x1C */ s32 maxRandomLoops;
    /* 0x20 */ u16 afterSongIndex;
    /* 0x22 */ u16 condSongIndex;
    /* 0x24 */ u16 unk24;
    /* 0x26 */ u8 unk26;
    /* 0x27 */ u8 resetSwitches;
    /* 0x28 */ u8 entering;
    /* 0x29 */ u8 condBoolIndex;
    /* 0x2A */ u8 condBoolValue;
    /* 0x2B */ u8 condCountIndex;
    /* 0x2C */ s32 condCountThreshold;
};



struct MusicSongTableEntry {
    u16 groupId;
    u16 songId;
    u8 volume;
    u8 loadOrder;
};

struct MusicZoneStackEntry {
    s32 seqId;
    u16 groupId;
    u16 songId;
    u16 songIndex;
    u8 volume;
    u8 padB[0x11];
};

struct SongParams {
    f32 switchTime;
    u8 pad4[0x14];
    s32 loopCount;
    s32 maxRandomLoops;
    u16 afterSongIndex;
    u16 condSongIndex;
    u16 unk24;
    u8 unk26;
    u8 resetSwitches;
};

struct MusicSongTableEntry musicSongTable[50] = {
    { 0x0004, 0x0006, 0x78, 0x00 },
    { 0x0004, 0x0007, 0x78, 0x00 },
    { 0x0004, 0x0008, 0x78, 0x00 },
    { 0x0004, 0x0009, 0x78, 0x00 },
    { 0x0004, 0x000A, 0x78, 0x00 },
    { 0x0005, 0x000B, 0x76, 0x00 },
    { 0x0005, 0x000C, 0x76, 0x00 },
    { 0x0006, 0x000D, 0x78, 0x00 },
    { 0x0006, 0x000E, 0x78, 0x00 },
    { 0x0007, 0x000F, 0x7C, 0x00 },
    { 0x0007, 0x0010, 0x78, 0x00 },
    { 0x0008, 0x0011, 0x78, 0x00 },
    { 0x0008, 0x0012, 0x78, 0x00 },
    { 0x0008, 0x0013, 0x78, 0x00 },
    { 0x0008, 0x0014, 0x78, 0x00 },
    { 0x0009, 0x0015, 0x78, 0x00 },
    { 0x0009, 0x0016, 0x78, 0x00 },
    { 0x000A, 0x0018, 0x78, 0x00 },
    { 0x000A, 0x0019, 0x78, 0x00 },
    { 0x000B, 0x001A, 0x78, 0x00 },
    { 0x000B, 0x001B, 0x78, 0x00 },
    { 0x000C, 0x001C, 0x78, 0x00 },
    { 0x000C, 0x001D, 0x78, 0x00 },
    { 0x000D, 0x001E, 0x73, 0x00 },
    { 0x000E, 0x001F, 0x78, 0x00 },
    { 0x000F, 0x0020, 0x78, 0x00 },
    { 0x000F, 0x0021, 0x78, 0x00 },
    { 0x0010, 0x0022, 0x78, 0x00 },
    { 0x0010, 0x0023, 0x78, 0x00 },
    { 0x0011, 0x0024, 0x78, 0x00 },
    { 0x0012, 0x0025, 0x78, 0x00 },
    { 0x0012, 0x0026, 0x78, 0x00 },
    { 0x0012, 0x0027, 0x78, 0x00 },
    { 0x0012, 0x0028, 0x78, 0x00 },
    { 0x0013, 0x0029, 0x78, 0x00 },
    { 0x0013, 0x002A, 0x78, 0x00 },
    { 0x0014, 0x002B, 0x78, 0x00 },
    { 0x0015, 0x002C, 0x78, 0x00 },
    { 0x0016, 0x002D, 0x78, 0x00 },
    { 0x0017, 0x002E, 0x78, 0x00 },
    { 0x0017, 0x002F, 0x6E, 0x00 },
    { 0x0018, 0x0030, 0x78, 0x00 },
    { 0x0019, 0x0031, 0x78, 0x00 },
    { 0x001A, 0x0032, 0x78, 0x00 },
    { 0x001B, 0x0033, 0x78, 0x00 },
    { 0x001C, 0x0034, 0x78, 0x00 },
    { 0x001F, 0x005C, 0x78, 0x00 },
    { 0x0021, 0x005F, 0x78, 0x00 },
    { 0x0022, 0x0060, 0x78, 0x00 },
    { 0xFFFF, 0xFFFF, 0xFF, 0x00 },
};
u8 levelMusicSongIds[24] = { 0x06, 0x0C, 0x0D, 0x0F, 0x06, 0x15, 0x18, 0x1A, 0x1C, 0x0F, 0x1E, 0x1F, 0x11, 0x20, 0x22, 0x0F, 0x25, 0x29, 0x1F, 0x06, 0x5F, 0x00, 0x00, 0x00 };
u16 musicCueSongIds[8] = { 0x0035, 0x0036, 0x0037, 0x0059, 0x003C, 0x003A, 0x0039, 0x003B };
u32 D_mission_overlay_8010B314[3] = { 0xAC400014, 0x8FC30018, 0x24620010 };

struct SongDesc gMusicCurrentSong;
u8 D_mission_overlay_8010C108[8];
struct SongDesc gMusicRequestedSong;
u8 D_mission_overlay_8010C138[8];
struct SongDesc gMusicPendingSong;
u8 D_mission_overlay_8010C168[8];
struct SongDesc gMusicZoneSong;
u8 D_mission_overlay_8010C198[8];
struct SongDesc gMusicLevelSong;
u8 D_mission_overlay_8010C1C8[8];
struct SongDesc gMusicQueuedLevelSong;
u8 D_mission_overlay_8010C1F8[8];
struct SongDesc gMusicCueSong;
u8 D_mission_overlay_8010C228[8];
struct MusicBankFull gMusicZoneParams;
u8 gMusicSwitchInProgress;
u8 gMusicSwitchIsFadeOut;
u8 gMusicChangeRequested;
u8 gMusicHasCurrentSong;
u8 gMusicCuePlaying;
u8 gMusicCueStarting;
u8 gMusicCueFinished;
u8 gMusicZoneChangePending;
u8 gMusicCueRequested;
u8 gMusicLevelSongChangePending;
struct SongSlot gMusicSongSlots[8];
u8 gMusicSongSlotCount;
u8 gMusicCondActive;
u8 gMusicCondMet;
u8 gMusicCondMetPrev;
u8 gMusicCondChanged;
u8 gMusicCondBoolIndex;
u8 gMusicCondBoolValue;
u8 gMusicCondCountIndex;
s32 gMusicCondCountThreshold;
u8 gMusicTimerSwitchActive;
u8 gMusicCounterSwitchActive;
f32 gMusicTimerElapsed;
f32 gMusicTimerDuration;
s32 gMusicCounterSwitchTarget;
s32 gMusicCounterSwitchBase;
u8 gMusicZoneStackDepth;
u32 D_mission_overlay_8010C314;
u32 D_mission_overlay_8010C318;
struct MusicZoneStackEntry gMusicZoneStack[8];
struct SongDesc gMusicBaseSong;
u8 gMusicLevelSongStarted;
u32 D_mission_overlay_8010C428;
struct SongParams gMusicLevelParams;
u8 D_mission_overlay_8010C458[8];
u8 D_mission_overlay_8010C460;
u8 D_mission_overlay_8010C461;
u8 D_mission_overlay_8010C462;

void claimSongSlotForCurrentHandle(s32 muteOld) {
    s32 i;
    s32 key;

    for (i = 0; i < 8; i++) {
        key = gMusicSongSlots[i].key;
        if (key == ((gMusicCurrentSong.groupId << 16) | gMusicCurrentSong.songId)) {
            // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
            /* no-op branch (identical arms, merged by cross-jumping): it makes key span blocks so that global-alloc,
               not local-alloc, places the slot load, which leaves muteOld in a0 */
            if (key > 0 && key != i) {
                gMusicSongSlots[i].seqId = gMusicCurrentSong.seqId;
                gMusicSongSlots[i].muted = muteOld;
                gMusicSongSlots[i].age = 0;
            } else {
                gMusicSongSlots[i].seqId = gMusicCurrentSong.seqId;
                gMusicSongSlots[i].muted = muteOld;
                gMusicSongSlots[i].age = 0;
            }
            return;
        }
    }
    for (i = 0; i < 8; i++) {
        if (gMusicSongSlots[i].key == -1) {
            gMusicSongSlots[i].key = (gMusicCurrentSong.groupId << 16) | gMusicCurrentSong.songId;
            gMusicSongSlots[i].seqId = gMusicCurrentSong.seqId;
            gMusicSongSlots[i].muted = muteOld;
            gMusicSongSlots[i].age = 0;
            return;
        }
    }
}

/* switchToPendingSong: 0x28-byte argument block for sndSeqCrossFade (MusyX SND_CROSSFADE field names) */
struct SongPlayArgs {
    s32 seqId1;
    u16 time1;
    u16 pad6;
    s32 seqId2;
    u16 time2;
    u16 padE;
    struct SNG_file_header *arr2;
    u16 gid2;
    u16 sid2;
    u8 vol2;
    u8 pad19[0xD];
    u8 flags;
    u8 pad27;
};

/* gMusicSongSlotCount read as s8 */
#define MUSIC_SONG_SLOT_COUNT (*(s8 *)&gMusicSongSlotCount)


static inline struct SongSlot *findSongSlot(struct SongDesc *song) {
    s32 i;
    struct SongSlot *slot;
    s32 key;

    i = 0;
    slot = gMusicSongSlots;
    key = (song->groupId << 16) | song->songId;

    for (; i < 8; i++, slot++) {
        if (slot->key == key) {
            return slot;
        }
    }
    return NULL;
}

static inline void freeSongSlot(struct SongSlot *slot) {
    slot->key = -1;
    slot->seqId = 0;
    slot->age = 0;
    MUSIC_SONG_SLOT_COUNT--;
}

/* needed to match: the copy keeps cse from folding this NULL test into the caller's earlier one */
static inline void freeSongSlotIfAny(struct SongSlot *slot) {
    struct SongSlot *copy = slot;

    if (copy != NULL) {
        copy->key = -1;
        copy->seqId = 0;
        copy->age = 0;
        MUSIC_SONG_SLOT_COUNT--;
    }
}

static inline void evictOldestSongSlotIfFull(void) {
    s32 oldest;
    s32 i;
    u32 maxAge;

    if (MUSIC_SONG_SLOT_COUNT == 8) {
        oldest = 0;
        i = 0;
        maxAge = 0;
        for (; i < 8; i++) {
            if (maxAge < (u32)gMusicSongSlots[i].age) {
                maxAge = gMusicSongSlots[i].age;
                oldest = i;
            }
        }
        sndSeqStop(gMusicSongSlots[oldest].seqId);
        gMusicSongSlots[oldest].key = -1;
    }
}

void switchToPendingSong(void) {
    struct SongPlayArgs fade;
    s32 i;
    struct SongSlot *slot;
    u8 flags;

    for (i = 0; i < 8; i++) {
        if (gMusicSongSlots[i].key != -1) {
            gMusicSongSlots[i].age++;
        }
    }
    if (gMusicHasCurrentSong == 0) {
        if (gMusicPendingSong.songIndex == 0) {
            gMusicCurrentSong = gMusicPendingSong;
            gMusicCurrentSong.seqId = -1;
            return;
        }
        slot = findSongSlot(&gMusicPendingSong);
        if (slot != NULL && sndSeqGetValid(slot->seqId)) {
            sndSeqContinue(slot->seqId);
            sndSeqVolume(gMusicPendingSong.volume, gMusicPendingSong.fadeInMs, slot->seqId, 0);
            freeSongSlot(slot);
        } else {
            freeSongSlotIfAny(slot);
            evictOldestSongSlotIfFull();
            gMusicPendingSong.seqId = sndSeqPlay(gMusicPendingSong.groupId, gMusicPendingSong.songId, findLoadedSongFile(gMusicPendingSong.songId), 0);
            sndVolume(gMusicPendingSong.volume, 0, 0xFD);
        }
        gMusicCurrentSong = gMusicPendingSong;
        gMusicHasCurrentSong = 1;
        return;
    }
    if (gMusicPendingSong.songIndex == 0) {
        gMusicSwitchInProgress = 1;
        gMusicSwitchIsFadeOut = 1;
        gMusicPendingSong.seqId = -1;
        sndSeqVolume(0, gMusicPendingSong.fadeOutMs, gMusicCurrentSong.seqId, 1);
        return;
    }
    if (sndSeqGetValid(gMusicCurrentSong.seqId)) {
        if (gMusicPendingSong.stopOld == 0) {
            if (gMusicPendingSong.muteOld != 0) {
                flags = 0x40;
            } else {
                flags = 1;
            }
        } else {
            flags = 0;
        }
        if (gMusicPendingSong.sync == 1) {
            flags |= 4;
        }
        slot = findSongSlot(&gMusicPendingSong);
        if (gMusicPendingSong.resume == 1) {
            if (slot == NULL) {
                fade.arr2 = findLoadedSongFile(gMusicPendingSong.songId);
                fade.gid2 = gMusicPendingSong.groupId;
                fade.sid2 = gMusicPendingSong.songId;
                evictOldestSongSlotIfFull();
            } else if (sndSeqGetValid(slot->seqId)) {
                fade.seqId2 = slot->seqId;
                flags |= 2;
                if (slot->muted == 1) {
                    sndSeqMute(slot->seqId, -1, -1);
                }
                gMusicPendingSong.seqId = slot->seqId;
                freeSongSlot(slot);
            } else {
                freeSongSlot(slot);
                fade.arr2 = findLoadedSongFile(gMusicPendingSong.songId);
                fade.gid2 = gMusicPendingSong.groupId;
                fade.sid2 = gMusicPendingSong.songId;
                evictOldestSongSlotIfFull();
            }
        } else {
            if (slot != NULL) {
                sndSeqStop(slot->seqId);
                freeSongSlot(slot);
            }
            fade.arr2 = findLoadedSongFile(gMusicPendingSong.songId);
            fade.gid2 = gMusicPendingSong.groupId;
            fade.sid2 = gMusicPendingSong.songId;
            evictOldestSongSlotIfFull();
        }
        if (gMusicPendingSong.stopOld == 0) {
            evictOldestSongSlotIfFull();
            claimSongSlotForCurrentHandle(gMusicPendingSong.muteOld);
        }
        gMusicSwitchInProgress = 1;
        fade.flags = flags;
        gMusicSwitchIsFadeOut = 0;
        fade.seqId1 = gMusicCurrentSong.seqId;
        fade.time1 = gMusicPendingSong.fadeOutMs;
        fade.time2 = gMusicPendingSong.fadeInMs;
        fade.vol2 = gMusicPendingSong.volume;
        sndSeqCrossFade((struct SongCmd *)&fade, (s32 *)&gMusicPendingSong);
        return;
    }
    slot = findSongSlot(&gMusicPendingSong);
    if (gMusicPendingSong.resume == 1) {
        if (slot == NULL) {
            evictOldestSongSlotIfFull();
        } else if (sndSeqGetValid(slot->seqId)) {
            if (slot->muted == 1) {
                sndSeqMute(slot->seqId, -1, -1);
            }
            sndSeqContinue(slot->seqId);
            sndSeqVolume(gMusicPendingSong.volume, gMusicPendingSong.fadeInMs, slot->seqId, 0);
            gMusicPendingSong.seqId = slot->seqId;
            freeSongSlot(slot);
            goto copy;
        } else {
            freeSongSlot(slot);
            evictOldestSongSlotIfFull();
        }
    } else {
        if (slot != NULL) {
            if (sndSeqGetValid(slot->seqId)) {
                sndSeqStop(slot->seqId);
            }
            freeSongSlot(slot);
        }
        evictOldestSongSlotIfFull();
    }
    gMusicPendingSong.seqId = sndSeqPlay(gMusicPendingSong.groupId, gMusicPendingSong.songId, findLoadedSongFile(gMusicPendingSong.songId), 0);
    sndVolume(gMusicPendingSong.volume, 0, 0xFD);
copy:
    gMusicCurrentSong = gMusicPendingSong;
    gMusicSwitchInProgress = 0;
    gMusicSwitchIsFadeOut = 0;
}

extern s32 gObjectiveCounts[0x80];
extern u8 gObjectiveBooleans[0x80];

u8 isMusicConditionMet(void) {
    s32 threshold;

    if (gMusicCondActive == 1) {
        if (gMusicCondBoolIndex != 0) {
            if (gObjectiveBooleans[gMusicCondBoolIndex - 1] != gMusicCondBoolValue) {
                return 0;
            }
        } else if (gMusicCondCountIndex == 0) {
            goto ret0;
        }
        if (gMusicCondCountIndex != 0) {
            threshold = gMusicCondCountThreshold;
            if (threshold < 0) {
                if (gObjectiveCounts[gMusicCondCountIndex - 1] >= -threshold) {
                    return 0;
                }
            } else {
                if (gObjectiveCounts[gMusicCondCountIndex - 1] < threshold) {
                    return 0;
                }
            }
        }
        return 1;
    }
ret0:
    return 0;
}


u8 selectAndStageNextSong(void) {
    s32 songIndex;
    s32 met;

    met = isMusicConditionMet();
    if (met == 1) {
        songIndex = gMusicZoneParams.condSongIndex;
        gMusicCondMet = met;
        gMusicCondMetPrev = met;
        if (songIndex < 2) {
            songIndex = gMusicLevelParams.condSongIndex;
        }
        if (songIndex == met) {
            gMusicZoneSong = gMusicCurrentSong;
            return 1;
        }
        gMusicZoneSong.songIndex = songIndex;
        gMusicZoneSong.groupId = musicSongTable[songIndex - 2].groupId;
        gMusicZoneSong.songId = musicSongTable[songIndex - 2].songId;
        gMusicZoneSong.volume = musicSongTable[songIndex - 2].volume;
        gMusicZoneSong.resume = 0;
        gMusicZoneSong.stopOld = 0;
        gMusicZoneSong.muteOld = 0;
        gMusicZoneSong.sync = 0;
        return 1;
    }
    return 0;
}


void applyQueuedLevelSong(s32 requestChange) {
    s32 i;
    struct SongSlot *slot;
    struct MusicZoneStackEntry *entry;

    slot = findSongSlot(&gMusicLevelSong);
    if (slot != NULL) {
        sndSeqStop(slot->seqId);
        slot->key = -1;
    }
    // original game bug, kept to match: the two tests assign instead of compare (sh then beqz at 0x800EDE28),
    // so every one of the 8 zone stack entries, used or not, takes the new level song, including entries saved
    // for another music zone; the intent was to replace only entries that hold the old level song.
    for (i = 0; i < 8; i++) {
        entry = &gMusicZoneStack[i];
        if ((entry->groupId = gMusicLevelSong.groupId) != 0) {
            if ((entry->songId = gMusicLevelSong.songId) != 0) {
                entry->groupId = gMusicQueuedLevelSong.groupId;
                entry->songId = gMusicQueuedLevelSong.songId;
                entry->seqId = -1;
            }
        }
    }
    gMusicLevelSongChangePending = 0;
    gMusicRequestedSong = gMusicQueuedLevelSong;
    gMusicBaseSong = gMusicQueuedLevelSong;
    gMusicLevelSong = gMusicQueuedLevelSong;
    gMusicChangeRequested = requestChange;
}


void chooseRequestedSong(void) {
    struct SongDesc song;
    f32 seconds;
    s32 loops;
    s32 songIndex;

    if (gMusicCueRequested == 1) {
        if (gMusicCuePlaying == 0 && gMusicCueStarting == 0) {
            gMusicRequestedSong = gMusicCueSong;
            gMusicCueStarting = 1;
            gMusicCuePlaying = 0;
            gMusicCueFinished = 0;
            gMusicCounterSwitchActive = 0;
            gMusicTimerSwitchActive = 0;
        }
        gMusicCueRequested = 0;
    } else if (gMusicCuePlaying == 0 && gMusicCueStarting == 0) {
        if (gMusicZoneChangePending == 1) {
            if (gMusicZoneParams.entering == 0) {
                if (gMusicCondMet == 1) {
                    seconds = gMusicZoneParams.exitSwitchTime;
                    if (0.0f < seconds) {
                        gMusicTimerSwitchActive = 1;
                        gMusicCounterSwitchActive = 0;
                        gMusicTimerDuration = seconds;
                        gMusicTimerElapsed = 0.0f;
                        gMusicZoneParams.exitSwitchTime = 0.0f;
                        gMusicZoneChangePending = 0;
                        gMusicCondMetPrev = 0;
                        gMusicCondMet = 0;
                        goto clrF1;
                    }
                }
                gMusicCondMetPrev = 0;
                gMusicCondMet = 0;
                gMusicZoneChangePending = 0;
                if (gMusicTimerSwitchActive == 0 && gMusicCounterSwitchActive == 0) {
                    gMusicRequestedSong = gMusicZoneSong;
                }
            clrF1:
                gMusicCondActive = 0;
            } else {
                gMusicCondMetPrev = 0;
                gMusicCondMet = 0;
                gMusicCondActive = 1;
                gMusicCondBoolIndex = gMusicZoneParams.condBoolIndex;
                gMusicCondBoolValue = gMusicZoneParams.condBoolValue;
                gMusicCondCountIndex = gMusicZoneParams.condCountIndex;
                gMusicCondCountThreshold = gMusicZoneParams.condCountThreshold;
                if (gMusicZoneParams.resetSwitches == 1) {
                    gMusicCounterSwitchActive = 0;
                    gMusicTimerSwitchActive = 0;
                }
                if (selectAndStageNextSong() == 0) {
                    if (gMusicTimerSwitchActive == 0 && gMusicCounterSwitchActive == 0) {
                    gMusicZoneChangePending = 0;
                    seconds = gMusicZoneParams.switchTime;
                    if (seconds != 0.0f) {
                        gMusicTimerDuration = seconds;
                        gMusicTimerSwitchActive = 1;
                    } else {
                        loops = gMusicZoneParams.loopCount;
                        if (loops != 1) {
                            gMusicCounterSwitchActive = 1;
                            gMusicCounterSwitchBase = -1;
                            gMusicCounterSwitchTarget = loops;
                            if (loops == 0) {
                                gMusicCounterSwitchTarget = (s16)rand() % gMusicZoneParams.maxRandomLoops + 1;
                            }
                        }
                    }
                    gMusicRequestedSong = gMusicZoneSong;
                    } else {
                        gMusicRequestedSong = gMusicCurrentSong;
                    }
                } else {
                    gMusicZoneChangePending = 0;
                    gMusicRequestedSong = gMusicZoneSong;
                }
            }
        } else if (gMusicCueFinished != 0) {
            gMusicCueFinished = 0;
            if (gMusicCondMet == 0) {
                gMusicRequestedSong = gMusicBaseSong;
            } else {
                gMusicRequestedSong = gMusicZoneSong;
            }
            gMusicRequestedSong.songIndex = 1;
            gMusicRequestedSong.sync = 0;
            gMusicRequestedSong.fadeOutMs = 100;
            gMusicRequestedSong.fadeInMs = 100;
            gMusicRequestedSong.stopOld = 1;
            gMusicRequestedSong.muteOld = 0;
            gMusicRequestedSong.resume = 1;
        } else {
            if (gMusicCondChanged == 1) {
                if (gMusicCondMet == 0) {
                    gMusicRequestedSong = gMusicBaseSong;
                    seconds = gMusicZoneParams.switchTime;
                    if (seconds != 0.0f) {
                        gMusicTimerDuration = seconds;
                        gMusicTimerSwitchActive = 1;
                    } else {
                        loops = gMusicZoneParams.loopCount;
                        if (loops != 1) {
                            gMusicCounterSwitchActive = 1;
                            gMusicCounterSwitchBase = -1;
                            gMusicCounterSwitchTarget = loops;
                            if (loops == 0) {
                                gMusicCounterSwitchTarget = (s16)rand() % gMusicZoneParams.maxRandomLoops + 1;
                            }
                        }
                    }
                } else {
                    selectAndStageNextSong();
                    gMusicRequestedSong = gMusicZoneSong;
                }
            } else if (gMusicCounterSwitchBase != -1) {
                songIndex = gMusicZoneParams.afterSongIndex;
                gMusicCounterSwitchBase = -1;
                if (songIndex >= 2) {
                    song = gMusicCurrentSong;
                    song.songIndex = songIndex;
                    song.groupId = musicSongTable[songIndex - 2].groupId;
                    song.songId = musicSongTable[songIndex - 2].songId;
                    song.volume = musicSongTable[songIndex - 2].volume;
                    song.stopOld = 1;
                    song.muteOld = 0;
                    song.resume = 1;
                    song.sync = 0;
                    song.fadeOutMs = 0;
                    song.fadeInMs = 0;
                    gMusicRequestedSong = song;
                }
            } else {
                gMusicRequestedSong = gMusicBaseSong;
            }
            gMusicCondChanged = 0;
        }
    }
    if (gMusicLevelSongChangePending == 1 && SONG_DESC_KEY(gMusicRequestedSong) == SONG_DESC_KEY(gMusicLevelSong)) {
        applyQueuedLevelSong(0);
    }
}


void updateMusicSwitches(f32 dt) {
    u8 met;
    struct SongDesc *requested;
    s32 currentKey;

    if (gMusicTimerSwitchActive == 1) {
        gMusicTimerElapsed += dt;
        if (gMusicTimerDuration <= gMusicTimerElapsed) {
            gMusicChangeRequested = 1;
            gMusicTimerSwitchActive = 0;
            gMusicCondMet = 0;
        }
    } else if (gMusicCounterSwitchActive == 1) {
        if (gMusicCounterSwitchBase == -1) {
            gMusicCounterSwitchBase = sndSeqGetLoopCnt(gMusicCurrentSong.seqId);
            gMusicCounterSwitchTarget += gMusicCounterSwitchBase;
        }
        if (sndSeqGetLoopCnt(gMusicCurrentSong.seqId) >= gMusicCounterSwitchTarget) {
            gMusicChangeRequested = 1;
            gMusicCounterSwitchActive = 0;
            gMusicCondMet = 0;
        }
    }
    if (gMusicCuePlaying != 0) {
        if (!sndSeqGetValid(gMusicCurrentSong.seqId)) {
            gMusicCuePlaying = 0;
            gMusicChangeRequested = gMusicCueFinished = 1;
            gMissionEventRequests |= 0x100;
        }
    }
    if (gMusicCondActive == 1) {
        gMusicCondMetPrev = gMusicCondMet;
        met = isMusicConditionMet();
        gMusicCondMet = met;
        if (met != gMusicCondMetPrev) {
            gMusicCondChanged = 1;
            gMusicCondMetPrev = met;
            gMusicChangeRequested = 1;
        }
    }
    if (gMusicChangeRequested == 1) {
        chooseRequestedSong();
        if (gMusicSwitchInProgress == 0) {
            gMusicChangeRequested = 0;
            currentKey = SONG_DESC_KEY(gMusicCurrentSong);
            requested = &gMusicRequestedSong;
            if (currentKey != SONG_DESC_KEY(*requested)) {
                gMusicPendingSong = *requested;
                switchToPendingSong();
            }
        }
    } else if (gMusicLevelSongChangePending == 1) {
        if (SONG_DESC_KEY(gMusicCurrentSong) == SONG_DESC_KEY(gMusicLevelSong)) {
            applyQueuedLevelSong(1);
        }
    }
}

struct UnkActiveSoundDescriptor {
    s32 unk0;
    u16 unk4;
    u16 unk6;
    u8 unk8;
    u8 pad9;
    u16 unkA;
};


void pushMusicZoneStack(void) {
    struct MusicZoneStackEntry *base = gMusicZoneStack;
    struct MusicZoneStackEntry *entry = &base[gMusicZoneStackDepth];

    entry->seqId = gMusicBaseSong.seqId;
    entry->groupId = gMusicBaseSong.groupId;
    entry->songId = gMusicBaseSong.songId;
    entry->volume = gMusicBaseSong.volume;
    base[gMusicZoneStackDepth].songIndex = gMusicBaseSong.songIndex;
    gMusicZoneStackDepth++;
}


void popMusicZoneStack(void) {
    struct MusicZoneStackEntry *base = gMusicZoneStack;
    struct MusicZoneStackEntry *entry;

    gMusicZoneStackDepth--;
    entry = &base[gMusicZoneStackDepth];

    gMusicZoneSong.seqId = entry->seqId;
    gMusicZoneSong.groupId = entry->groupId;
    gMusicZoneSong.songId = entry->songId;
    gMusicZoneSong.volume = entry->volume;
    gMusicZoneSong.songIndex = entry->songIndex;
}

struct SceneSongItem {
    u8 pad0[0x34];
    u32 flags;
    u8 pad38[4];
    u32 songIndex0;
    u32 songIndex1;
    u32 songIndex2;
    u32 songIndex3;
};

struct SceneDat {
    u8 pad0[0x30];
    u32 count;
    u32 items;
};

struct SongNode {
    s16 index;
    s16 loadOrder;
    s16 groupId;
    s16 next;
};

extern s32 gMainLoopWorkerId;
void *rs_malloc(u32, u16);
void rs_free(void *);

void preloadSceneReferencedSongs(void) {
    s32 songCount;
    u8 *used;
    s32 i;
    s32 j;
    s32 usedCount;
    s32 total;
    s32 nextFree;
    struct SongNode *list;
    struct SongNode *node;
    struct SongNode *p;
    struct SceneSongItem *item;
    s32 level;

    for (songCount = 0; musicSongTable[songCount].groupId != 0xFFFF; songCount++) {
    }
    used = rs_malloc(songCount, 0);
    rs_memset(used, 0, songCount);
    for (i = 0; (u32)i < ((struct SceneDat *)gLevelDat.file)->count; i++) {
        item = (struct SceneSongItem *)RS64_DAT_ITEM(((struct SceneDat *)gLevelDat.file)->items, i);
        if (item->flags & 0x80) {
            if (item->songIndex0 >= 2) {
                used[item->songIndex0 - 2] = 1;
            }
            if (item->songIndex1 >= 2) {
                used[item->songIndex1 - 2] = 1;
            }
            if (item->songIndex2 >= 2) {
                used[item->songIndex2 - 2] = 1;
            }
            if (item->songIndex3 >= 2) {
                used[item->songIndex3 - 2] = 1;
            }
        }
    }
    level = gCurrentLevel;
    for (j = 0; musicSongTable[j].songId != levelMusicSongIds[level]; j++) {
    }
    used[j] = 1;
    usedCount = 0;
    for (i = 0; i < songCount; i++) {
        if (used[i]) {
            usedCount++;
        }
    }
    if (usedCount > 0) {
        total = usedCount + 1;
        list = rs_malloc(total * 8, 0);
        nextFree = 1;
        list[0].loadOrder = -1;
        list[0].next = -1;
        for (i = 0; i < usedCount + 1; i++) {
            list[i].index = i;
        }
        for (i = 0; i < songCount; i++) {
            if (used[i]) {
                node = &list[nextFree];
                node->loadOrder = musicSongTable[i].loadOrder;
                node->groupId = musicSongTable[i].groupId;
                nextFree++;
                p = list;
                while (p->next != -1) {
                    if (node->loadOrder < list[p->next].loadOrder) {
                        break;
                    }
                    p = &list[p->next];
                }
                node->next = p->next;
                p->next = node->index;
            }
        }
        p = list;
        if (list[0].next != -1) {
            do {
                p = &list[p->next];
                pushSndGroup(p->groupId);
            } while (p->next != -1);
        }
        for (i = 0; i < songCount; i++) {
            if (used[i]) {
                loadSongFileById(gMainLoopWorkerId, musicSongTable[i].songId);
            }
        }
        rs_free(list);
    }
    rs_free(used);
}

struct SongRequest {
    f32 switchTime;
    f32 exitSwitchTime;
    s32 loopCount;
    s32 maxRandomLoops;
    u8 pad10[0x10];
    u16 songIndex;
    u16 afterSongIndex;
    u16 condSongIndex;
    u16 unk26;
    u16 fadeInMs;
    u16 fadeOutMs;
    u16 unk2C;
    u8 entering;
    u8 stopOld;
    u8 unk30;
    u8 resetSwitches;
    u8 sync;
    u8 condBoolIndex;
    u8 condBoolValue;
    u8 condCountIndex;
    u8 pad36[2];
    s32 condCountThreshold;
    u8 pad3C[4];
};


void stageSongFromRequestDescriptor(struct SongRequest *req) {
    gMusicLevelSong.seqId = -1;
    gMusicLevelSong.songIndex = req->songIndex;
    if (req->songIndex >= 2) {
        gMusicLevelSong.groupId = musicSongTable[req->songIndex - 2].groupId;
        gMusicLevelSong.songId = musicSongTable[req->songIndex - 2].songId;
        gMusicLevelSong.volume = musicSongTable[req->songIndex - 2].volume;
    } else {
        gMusicLevelSong.groupId = 0xFFFF;
        gMusicLevelSong.songId = 0xFFFF;
        gMusicLevelSong.volume = 0;
    }
    gMusicLevelSong.stopOld = 0;
    gMusicLevelSong.muteOld = 0;
    gMusicLevelSong.resume = 0;
    gMusicLevelSong.sync = 0;
    gMusicLevelSong.fadeOutMs = 0;
    gMusicLevelSong.fadeInMs = 0;
    gMusicLevelParams.switchTime = req->switchTime;
    gMusicLevelParams.loopCount = req->loopCount;
    gMusicLevelParams.maxRandomLoops = req->maxRandomLoops;
    gMusicLevelParams.afterSongIndex = req->afterSongIndex;
    gMusicLevelParams.condSongIndex = req->condSongIndex;
    gMusicLevelParams.unk24 = req->unk26;
    gMusicLevelParams.unk26 = req->unk30;
    gMusicLevelParams.resetSwitches = req->resetSwitches;
    gMusicPendingSong = gMusicLevelSong;
    switchToPendingSong();
    gMusicLevelSong.seqId = gMusicCurrentSong.seqId;
    gMusicBaseSong = gMusicLevelSong;
}

extern f32 gRadarNearbyNpcRadius;

void resetMusicSubsystemState(u8 clearSongs) {
    s32 i;

    D_mission_overlay_8010C461 = 0;
    D_mission_overlay_8010C460 = 0;
    D_mission_overlay_8010C462 = 0;
    gRadarNearbyNpcRadius = 0.7225f;
    if (clearSongs) {
        gMusicRequestedSong.seqId = -1;
        gMusicCurrentSong.seqId = -1;
        gMusicSwitchInProgress = 0;
    }
    gMusicCuePlaying = 0;
    gMusicHasCurrentSong = 0;
    gMusicChangeRequested = 0;
    gMusicCueFinished = 0;
    gMusicCueStarting = 0;
    gMusicCueRequested = 0;
    gMusicZoneChangePending = 0;
    gMusicLevelSongChangePending = 0;
    gMusicSongSlotCount = 0;
    gMusicCounterSwitchActive = 0;
    gMusicTimerSwitchActive = 0;
    gMusicTimerElapsed = 0;
    gMusicCounterSwitchTarget = 0;
    gMusicCondActive = 0;
    gMusicCondChanged = 0;
    gMusicCondMetPrev = 0;
    gMusicCondMet = 0;
    for (i = 0; i < 8; i++) {
        gMusicSongSlots[i].key = -1;
        gMusicSongSlots[i].age = 0;
    }
    gMusicZoneStackDepth = 0;
    gMusicCounterSwitchBase = -1;
}

extern u8 *gSndSdirData;
extern u8 *gSndPoolData;
extern u8 *gSndProjData;
extern void *gSndSampleAsset;
extern s32 gMainLoopWorkerId;

s32 initLevelMusicBank(void) {
    resetMusicSubsystemState(1);
    gMusicLevelSongStarted = 0;
    gMusicZoneParams.switchTime = 0.0f;
    gMusicZoneParams.maxRandomLoops = 0;
    gMusicZoneParams.loopCount = 0;
    gMusicZoneParams.resetSwitches = 0;
    gMusicZoneParams.unk26 = 0;
    gMusicZoneParams.exitSwitchTime = 0.0f;
    sndPushGroup(gSndProjData, 0x1D, gSndSampleAsset, gSndSdirData, gSndPoolData);
    loadSongFileById(gMainLoopWorkerId, 0x35);
    loadSongFileById(gMainLoopWorkerId, 0x36);
    loadSongFileById(gMainLoopWorkerId, 0x37);
    loadSongFileById(gMainLoopWorkerId, 0x3C);
    switch ((s32)gCurrentLevel) {
        case 3:
            loadSongFileById(gMainLoopWorkerId, 0x3A);
            break;
        case 8:
            loadSongFileById(gMainLoopWorkerId, 0x39);
            break;
        case 9:
            loadSongFileById(gMainLoopWorkerId, 0x3A);
            loadSongFileById(gMainLoopWorkerId, 0x3B);
            break;
        case 0x12:
            loadSongFileById(gMainLoopWorkerId, 0x3B);
            break;
    }
    sndPushGroup(gSndProjData, 0x1E, gSndSampleAsset, gSndSdirData, gSndPoolData);
    loadSongFileById(gMainLoopWorkerId, 0x59);
    return 1;
}


void stopAllMusicWithFade(f32 fadeSeconds) {
    s32 i;

    for (i = 0; i < 8; i++) {
        if (gMusicSongSlots[i].key != -1) {
            gMusicSongSlots[i].key = -1;
            sndSeqStop(gMusicSongSlots[i].seqId);
        }
    }
    if (gMusicSwitchInProgress != 0) {
        sndSeqStop(gMusicCurrentSong.seqId);
        sndSeqVolume(0, (u32)(fadeSeconds * 1000.0f), gMusicPendingSong.seqId, 1);
    } else {
        sndSeqVolume(0, (u32)(fadeSeconds * 1000.0f), gMusicCurrentSong.seqId, 1);
    }
    resetMusicSubsystemState(1);
}


void startLevelBackgroundMusic(f32 dt) {
    struct SongRequest req;
    s32 j;
    s32 level;

    if (gMusicLevelSongStarted == 0) {
        req.switchTime = 0.0f;
        req.loopCount = 0;
        req.maxRandomLoops = 0;
        level = gCurrentLevel;
        for (j = 0; musicSongTable[j].songId != levelMusicSongIds[level]; j++) {
        }
        req.songIndex = j + 2;
        req.afterSongIndex = 1;
        req.condSongIndex = 1;
        req.unk26 = 1;
        req.fadeInMs = 0;
        req.fadeOutMs = 0;
        req.unk2C = 0xFFFF;
        req.entering = 1;
        req.stopOld = 1;
        req.unk30 = 0;
        req.resetSwitches = 0;
        gMusicLevelSongStarted = 1;
        stageSongFromRequestDescriptor(&req);
    }
    if (gMusicSwitchInProgress == 1) {
        if (gMusicSwitchIsFadeOut == 1) {
            if (!sndSeqGetValid(gMusicCurrentSong.seqId)) {
                gMusicSwitchIsFadeOut = 0;
                gMusicSwitchInProgress = 0;
                gMusicCurrentSong = gMusicPendingSong;
                gMusicHasCurrentSong = 0;
                gMusicTimerElapsed = 0;
            }
        } else if (sndSeqCrossFadeDone(&gMusicPendingSong.seqId)) {
            gMusicSwitchIsFadeOut = 0;
            gMusicSwitchInProgress = 0;
            gMusicCurrentSong = gMusicPendingSong;
            gMusicTimerElapsed = 0;
            if (gMusicCueStarting != 0) {
                gMusicCueStarting = 0;
                gMusicCuePlaying = 1;
                sndSeqLoop(gMusicCurrentSong.seqId, 0);
            }
        }
    } else {
        updateMusicSwitches(dt);
    }
}


s32 applyMusicZoneRequest(struct SongRequest *req) {
    s32 songIndex;

    if (gMissionMode != 0) {
        return 0;
    }
    if (req->entering == 1) {
        pushMusicZoneStack();
        if (req->songIndex == 0) {
            goto zero;
        }
        if (req->songIndex != 1) {
            goto table;
        }
        gMusicZoneSong.songIndex = 1;
        gMusicZoneSong.groupId = gMusicBaseSong.groupId;
        gMusicZoneSong.songId = gMusicBaseSong.songId;
        gMusicZoneSong.volume = gMusicBaseSong.volume;
    } else {
        popMusicZoneStack();
        songIndex = req->songIndex;
        if (songIndex == 0) {
        zero:
            gMusicZoneSong.songIndex = 0;
            gMusicZoneSong.songId = 0xFFFF;
            gMusicZoneSong.groupId = 0xFFFF;
        } else if (songIndex == 1) {
            gMusicZoneSong.songIndex = songIndex;
        } else {
        table:
            gMusicZoneSong.groupId = musicSongTable[req->songIndex - 2].groupId;
            gMusicZoneSong.songId = musicSongTable[req->songIndex - 2].songId;
            gMusicZoneSong.volume = musicSongTable[req->songIndex - 2].volume;
            gMusicZoneSong.songIndex = req->songIndex;
        }
    }
    gMusicZoneSong.stopOld = req->stopOld;
    gMusicZoneSong.muteOld = 0;
    gMusicZoneSong.resume = gMusicZoneSong.songIndex == 1;
    gMusicZoneSong.sync = req->sync;
    gMusicZoneSong.fadeOutMs = req->fadeOutMs;
    gMusicZoneSong.fadeInMs = req->fadeInMs;
    gMusicZoneChangePending = 1;
    gMusicBaseSong = gMusicZoneSong;
    gMusicZoneParams.entering = req->entering;
    gMusicZoneParams.switchTime = req->switchTime;
    gMusicZoneParams.exitSwitchTime = req->exitSwitchTime;
    gMusicZoneParams.loopCount = req->loopCount;
    gMusicZoneParams.maxRandomLoops = req->maxRandomLoops;
    gMusicZoneParams.afterSongIndex = req->afterSongIndex;
    gMusicZoneParams.condSongIndex = req->condSongIndex;
    gMusicZoneParams.unk24 = req->unk26;
    gMusicZoneParams.unk26 = req->unk30;
    gMusicZoneParams.condBoolIndex = req->condBoolIndex;
    gMusicZoneParams.condBoolValue = req->condBoolValue;
    gMusicZoneParams.condCountIndex = req->condCountIndex;
    gMusicZoneParams.condCountThreshold = req->condCountThreshold;
    gMusicZoneParams.resetSwitches = req->resetSwitches;
    gMusicChangeRequested = 1;
    return 0;
}

struct StageMusicDatItem {
    u8 pad0[0x3C];
    s32 songIndex[4];
    u8 pad4C[4];
    f32 fadeInTime;
    f32 fadeOutTime;
};


void triggerStageMusicForNamedDatItem(char *name, s32 which) {
    struct StageMusicDatItem *item;
    s32 tableIdx;
    s32 j;
    u16 groupId;
    u16 songId;

    if (gMissionMode != 0) {
        return;
    }
    item = getLevelDatItemByName(name);
    if (item == NULL) {
        return;
    }
    switch (which) {
        case 0:
            tableIdx = item->songIndex[0];
            tableIdx -= 2;
            break;
        case 1:
            tableIdx = item->songIndex[1];
            tableIdx -= 2;
            break;
        case 2:
            tableIdx = item->songIndex[2];
            tableIdx -= 2;
            break;
        case 3:
            tableIdx = item->songIndex[3];
            tableIdx -= 2;
            break;
        default:
            return;
    }
    if (tableIdx < 0) {
        return;
    }
    gMusicQueuedLevelSong.seqId = -1;
    gMusicQueuedLevelSong.groupId = groupId = musicSongTable[tableIdx].groupId;
    gMusicLevelSongChangePending = 1;
    gMusicQueuedLevelSong.songId = songId = musicSongTable[tableIdx].songId;
    gMusicQueuedLevelSong.volume = musicSongTable[tableIdx].volume;
    j = 0;
    while (musicSongTable[j].songId != songId) {
        if (musicSongTable[j].groupId == groupId) {
            break;
        }
        j++;
    }
    gMusicQueuedLevelSong.songIndex = j + 2;
    gMusicQueuedLevelSong.stopOld = 0;
    gMusicQueuedLevelSong.muteOld = 0;
    gMusicQueuedLevelSong.resume = 0;
    gMusicQueuedLevelSong.sync = 0;
    gMusicQueuedLevelSong.fadeOutMs = (u32)(item->fadeOutTime * 1000.0f);
    gMusicQueuedLevelSong.fadeInMs = (u32)(item->fadeInTime * 1000.0f);
}

void switchStageMusicForNamedDatItem(u8 *name, s32 which) {
    struct StageMusicDatItem *item;
    s32 tableIdx;
    s32 j;
    u16 groupId;
    u16 songId;

    item = getLevelDatItemByName((char *)name);
    if (item == NULL) {
        return;
    }
    switch (which) {
        case 0:
            tableIdx = item->songIndex[0];
            tableIdx -= 2;
            break;
        case 1:
            tableIdx = item->songIndex[1];
            tableIdx -= 2;
            break;
        case 2:
            tableIdx = item->songIndex[2];
            tableIdx -= 2;
            break;
        case 3:
            tableIdx = item->songIndex[3];
            tableIdx -= 2;
            break;
        default:
            return;
    }
    if (tableIdx < 0) {
        return;
    }
    gMusicQueuedLevelSong.seqId = -1;
    gMusicQueuedLevelSong.groupId = groupId = musicSongTable[tableIdx].groupId;
    gMusicLevelSongChangePending = 1;
    gMusicQueuedLevelSong.songId = songId = musicSongTable[tableIdx].songId;
    gMusicQueuedLevelSong.volume = musicSongTable[tableIdx].volume;
    j = 0;
    while (musicSongTable[j].songId != songId) {
        if (musicSongTable[j].groupId == groupId) {
            break;
        }
        j++;
    }
    gMusicQueuedLevelSong.songIndex = j + 2;
    gMusicQueuedLevelSong.stopOld = 0;
    gMusicQueuedLevelSong.muteOld = 0;
    gMusicQueuedLevelSong.resume = 0;
    gMusicQueuedLevelSong.sync = 0;
    gMusicQueuedLevelSong.fadeOutMs = (u32)(item->fadeOutTime * 1000.0f);
    gMusicQueuedLevelSong.fadeInMs = (u32)(item->fadeInTime * 1000.0f);
    applyQueuedLevelSong(1);
}



s32 stopMusicAndResetAudio(void) {
    if (gMusicSwitchInProgress != 0) {
        sndSeqStop(gMusicPendingSong.seqId);
    }
    sndSeqStop(gMusicCurrentSong.seqId);
    freeLoadedSongFile(-1);
    resetMusicSubsystemState(1);
    return 1;
}

s32 preloadSceneSongsWrapper(void) {
    preloadSceneReferencedSongs();
    return 1;
}

struct UnkStagedSong {
    s32 unk00;
    u8 pad04[0x20];
};


s32 commitStagedSongAndPlay(void) {
    if (gMusicLevelSongStarted == 0) {
        return 0;
    }
    gMusicPendingSong = gMusicLevelSong;
    gMusicBaseSong = gMusicLevelSong;
    switchToPendingSong();
    gMusicLevelSong.seqId = gMusicCurrentSong.seqId;
    return 1;
}

struct UnkSoundCueRequest {
    u8 pad0[4];
    s16 unk4;
    s16 unk6;
    u8 unk8;
    u8 pad9;
    s16 unkA;
    u8 unkC;
    u8 unkD;
    u8 unkE;
    u8 unkF;
    s16 unk10;
    s16 unk12;
};


void stageSoundCueRequestByIdAndParam(s32 groupId, s32 songId, s32 arg2 UNUSED, s32 arg3 UNUSED) {
    gMusicCueSong.songIndex = 1;
    gMusicCueSong.volume = 0x7F;
    gMusicCueSong.groupId = groupId;
    gMusicCueSong.songId = songId;
    gMusicCueSong.sync = 0;
    gMusicCueSong.fadeOutMs = 100;
    gMusicCueSong.fadeInMs = 100;
    gMusicCueSong.stopOld = 0;
    gMusicCueSong.muteOld = 0;
    gMusicCueSong.resume = 0;
    gMusicCueRequested = 1;
    gMusicChangeRequested = 1;
}


/* inlined copy of stageSoundCueRequestByIdAndParam (a non-static inline gets deferred and reorders .text) */
static inline void stageSoundCueRequestInline(s32 groupId, s32 songId) {
    gMusicCueSong.songIndex = 1;
    gMusicCueSong.volume = 0x7F;
    gMusicCueSong.groupId = groupId;
    gMusicCueSong.songId = songId;
    gMusicCueSong.sync = 0;
    gMusicCueSong.fadeOutMs = 100;
    gMusicCueSong.fadeInMs = 100;
    gMusicCueSong.stopOld = 0;
    gMusicCueSong.muteOld = 0;
    gMusicCueSong.resume = 0;
    gMusicCueRequested = 1;
    gMusicChangeRequested = 1;
}

void initSoundCueRequest(u32 cueType) {
    s32 groupId;

    if (cueType < 8) {
        groupId = 0x1D;
        if (cueType == 3) {
            groupId = 0x1E;
        }
        stageSoundCueRequestInline(groupId, musicCueSongIds[cueType]);
    }
}


u8 getCurrentMusicVolume(void) {
    return gMusicCurrentSong.volume;
}

void func_mission_overlay_800EFD64(s32 arg0 UNUSED, s32 arg1 UNUSED) {
}

void func_mission_overlay_800EFD6C(s32 arg0 UNUSED) {
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/song_slots_cues", fake_func_800EFD74);


/* trailing .rodata words after D_mission_overlay_800A8960 (not referenced by code) */
const u32 D_mission_overlay_800A8964[] = { 0x10600003, 0x00000000, 0x0802A263 };
