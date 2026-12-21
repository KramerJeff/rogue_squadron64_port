#include "rs64_native.h"
// Sound data loading and the 3D audio listener. loadSndFiles loads proj_SND, pool_SND and sdir_SND, finds
// samp_SND in ROM and pushes the base sound group (0x24); pushSndGroup pushes further groups.
// loadSongFileById / findLoadedSongFile / freeLoadedSongFile keep up to 16 loaded SNG song files
// (gLoadedSongFiles, names in songAssetNames). The listener (gAudioListener) follows gSceneViewSlots[0].camera:
// initAudioListenerFromCamera adds it, updateAudioListenerVelocity updates it each frame.
#include "common.h"

#include "common_types.h"
#include "main/audio_listener_snd_load.h"
#include "common_variables.h"
#include "main/main_heap.h"
#include "main/musyx_synth.h"
#include "main/math_vec_trig.h"
#include "main/asset_dma_manifest.h"
#include "main/lookup_tables_asset_load.h"
#include "main/game_settings_save.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/snd_file_parsing.h"
#include "main/scene_slots.h"

struct SongAssetName {
    u32 songId;
    char *songName;
};

void *gSndSampleAsset = NULL;

struct SongAssetName songAssetNames[] = {
    {0x00000006, "c1l1_theme"},
    {0x00000007, "c1l1_spc01"},
    {0x00000008, "c1l1_spc02"},
    {0x00000009, "c1l1_prob1"},
    {0x0000000A, "c1l1_prob2"},
    {0x0000000B, "c1l2_theme"},
    {0x0000000C, "c1l2_spc01"},
    {0x0000000D, "c1l3_theme"},
    {0x0000000E, "c1l3_spc01"},
    {0x0000000F, "c1l4_theme"},
    {0x00000010, "c1l4_spc01"},
    {0x00000011, "c1l5_theme"},
    {0x00000012, "c1l5_spc01"},
    {0x00000013, "c1l5_act01"},
    {0x00000014, "c1l5_act02"},
    {0x00000015, "c2l1_theme"},
    {0x00000016, "c2l1_spc01"},
    {0x00000018, "c2l2_theme"},
    {0x00000019, "c2l2_spc01"},
    {0x0000001A, "c2l3_theme"},
    {0x0000001B, "c2l3_spc01"},
    {0x0000001C, "c2l5_theme"},
    {0x0000001E, "c3l1_theme"},
    {0x0000001F, "c3l2_theme"},
    {0x00000020, "c3l4_theme"},
    {0x00000021, "c3l4_spc01"},
    {0x00000022, "c3l5_theme"},
    {0x00000023, "c3l5_spc01"},
    {0x00000024, "c4l1_theme"},
    {0x00000025, "c5l1_start"},
    {0x00000026, "c5l1_1"},
    {0x00000027, "c5l1_2"},
    {0x00000028, "c5l1_3"},
    {0x00000029, "c5l2_theme"},
    {0x0000002A, "c5l2_spc01"},
    {0x0000002B, "c5l3_theme"},
    {0x0000002F, "action01b"},
    {0x0000002E, "action01"},
    {0x00000030, "action02"},
    {0x00000031, "action04"},
    {0x00000032, "action05"},
    {0x00000033, "action06"},
    {0x00000034, "action07"},
    {0x0000002C, "silent01"},
    {0x0000002D, "silent02"},
    {0x00000060, "addtl"},
    {0x00000035, "jingle01"},
    {0x00000036, "jingle02"},
    {0x00000037, "jingle03"},
    {0x00000038, "jingle04"},
    {0x00000039, "jingle05"},
    {0x0000003A, "jingle06"},
    {0x0000003B, "jingle07"},
    {0x0000003C, "jingle08"},
    {0x00000061, "empty"},
    {0x0000003D, "c1l1_cut1"},
    {0x0000003E, "c1l2_cut1"},
    {0x0000003F, "c1l3_cut1"},
    {0x00000040, "c1l4_cut1"},
    {0x00000041, "c1l5_cut1"},
    {0x00000042, "c2l1_cut1"},
    {0x00000043, "c2l2_cut1"},
    {0x00000044, "c2l3_cut1"},
    {0x00000045, "c2l5_cut1"},
    {0x00000046, "c2l6_cut1"},
    {0x00000047, "c3l1_cut1"},
    {0x00000048, "c3l2_cut1"},
    {0x00000049, "c3l3_cut1"},
    {0x0000004A, "c3l4_cut1"},
    {0x0000004B, "c3l5_cut1"},
    {0x0000004C, "c4l1_cut1"},
    {0x0000004D, "c5l1_cut1"},
    {0x0000004E, "c5l2_cut1"},
    {0x0000004F, "c5l3_cut1"},
    {0x00000050, "extr_cut1"},
    {0x00000051, "cut_seq1"},
    {0x00000052, "cut_seq2"},
    {0x00000053, "cut_seq3"},
    {0x00000054, "cut_seq4"},
    {0x00000055, "cut_seq5"},
    {0x00000056, "cut_seq6"},
    {0x00000057, "cut_seq7"},
    {0x00000058, "cut_seq8"},
    {0x00000059, "cut_jing1"},
    {0x0000005A, "cut_jing2"},
    {0x0000005C, "roguetheme"},
    {0x00000001, "roguetitle"},
    {0x0000005F, "imperial"},
    {0x00000002, "title"},
    {0x00000003, "hangar1"},
    {0x00000004, "hangar2"},
    {0x00000005, "hangar3"},
    {0x00000000, "logo1"},
    {0x0000005E, "credits"},
    {0x0000005D, "outro"},
    {0x0000005B, "kasan1"},
    {0xFFFFFFFF, 0x00000000},
};

// DO NOT DELETE ME I AM REQUIRED FOR MATCHING
u32 data_pad_66FB0 = 0x8FC20040;

struct LoadedSongFile {
    s32 songId;                   /* -1 when the slot is empty */
    struct SNG_file_header *file; /* the loaded song (arr) file */
};

struct LoadedSongFile gLoadedSongFiles[16];
u8 gAudioListener[0x90];
Vec3f gAudioListenerPrevPos;
Vec3f gAudioListenerVelocity;
Vec3f gAudioListenerHeading;
Vec3f gAudioListenerUp;
u8 *gSndSdirData;
u8 *gSndPoolData;
u8 *gSndProjData;
Vec3f gAudioListenerPos;

extern OSId gMainLoopWorkerId;
extern s32 gDataManifestSlot;

int sprintf(char *, const char *, ...);

void loadSndFiles(void) {
    s32 i;
    s32 none = -1;

    /* the named constant fixes the order of the two li instructions */
    for (i = 15; i >= 0; i--) {
        gLoadedSongFiles[i].songId = none;
    }
    gSndProjData = load_asset_with_malloc_flags("sound/proj_SND", 0);
    gSndPoolData = load_asset_with_malloc_flags("sound/pool_SND", 0);
    gSndSdirData = load_asset_with_malloc_flags("sound/sdir_SND", 0);
    rs64_snd_convert_proj(gSndProjData, get_asset_size_extra(gDataManifestSlot, "sound/proj_SND"));
    rs64_snd_convert_pool(gSndPoolData, get_asset_size_extra(gDataManifestSlot, "sound/pool_SND"));
    rs64_snd_convert_sdir(gSndSdirData, get_asset_size_extra(gDataManifestSlot, "sound/sdir_SND"));
    gSndSampleAsset = (void *)findAssetAcrossSegments(gMainLoopWorkerId, 0, gDataManifestSlot, "sound/samp_SND", 0);
    sndPushGroup(gSndProjData, 0x24, gSndSampleAsset, gSndSdirData, gSndPoolData);
    sndVolume(0, 0, 0xFE);
    sndVolume(0, 0, 0xFD);
    applyVolumeSettingsToMixer();
}

struct ListenerCameraView {
    u8 pad00[0x2C];
    f32 downX;
    f32 headingX;
    u8 pad34[4];
    f32 downY;
    f32 headingY;
    u8 pad40[4];
    f32 downZ;
    f32 headingZ;
    f32 posX;
    f32 posY;
    f32 posZ;
};


void initAudioListenerFromCamera(void) {
    struct ListenerCameraView *camera = (struct ListenerCameraView *)gSceneViewSlots[0].camera;

    gAudioListenerPos[0] = camera->posX;
    gAudioListenerPos[1] = camera->posY;
    gAudioListenerPos[2] = camera->posZ;
    gAudioListenerHeading[0] = camera->headingX;
    gAudioListenerHeading[1] = camera->headingY;
    gAudioListenerHeading[2] = camera->headingZ;
    gAudioListenerUp[0] = -camera->downX;
    gAudioListenerUp[1] = -camera->downY;
    gAudioListenerUp[2] = -camera->downZ;
    sndAddListener((struct SndListener *)gAudioListener, gAudioListenerPos, gAudioListenerHeading, gAudioListenerHeading, gAudioListenerUp, 2.0f, 2.0f, 50.0f, 0, 0x7F);
}

s32 loadSongFileById(OSId workerId, s32 songId) {
    char path[0x28];
    struct LoadedSongFile *entry;
    s32 i;
    s32 j;
    s32 size;
    s32 romAsset;

    i = 0;
    entry = gLoadedSongFiles;
    do {
        if (entry->songId == songId) {
            return 1;
        }
        i++;
        entry++;
    } while (i < 0x10);
    i = 0;
    do {
        if (gLoadedSongFiles[i].songId == -1) {
            for (j = 0; songAssetNames[j].songId != (u32)-1; j++) {
                if (songAssetNames[j].songId == (u32)songId) {
                    sprintf(path, "sound/%s_SNG", songAssetNames[j].songName);
                    size = get_asset_size_extra(gDataManifestSlot, path);
                    gLoadedSongFiles[i].file = rs_malloc(size, 0);
                    romAsset = findAssetAcrossSegments(workerId, 0, gDataManifestSlot, path, 0);
                    setupAssetDma(workerId, 0, (void *)romAsset, 0, size, (void *)gLoadedSongFiles[i].file);
                    teardownAssetDma(workerId, (void *)romAsset);
                    rs64_snd_convert_sng(gLoadedSongFiles[i].file, size);
                    gLoadedSongFiles[i].songId = songId;
                    return 1;
                }
            }
        }
        i++;
    } while (i < 0x10);
    return 0;
}

struct ListenerVec3Copy {
    f32 x;
    f32 y;
    f32 z;
};


void updateAudioListenerVelocity(f32 frameTime) {
    struct ListenerCameraView *camera = (struct ListenerCameraView *)gSceneViewSlots[0].camera;
    f32 len;
    f32 scale;

    gAudioListenerPos[0] = camera->posX;
    gAudioListenerPos[1] = camera->posY;
    gAudioListenerPos[2] = camera->posZ;
    if (frameTime > 0.0f) {
        gAudioListenerVelocity[0] = (gAudioListenerPos[0] - gAudioListenerPrevPos[0]) / frameTime;
        gAudioListenerVelocity[1] = (gAudioListenerPos[1] - gAudioListenerPrevPos[1]) / frameTime;
        gAudioListenerVelocity[2] = (gAudioListenerPos[2] - gAudioListenerPrevPos[2]) / frameTime;
    } else {
        gAudioListenerVelocity[0] = gAudioListenerVelocity[1] = gAudioListenerVelocity[2] = 0.0f;
    }
    len = vec3Length(gAudioListenerVelocity);
    if (len > 37.5f) {
        len /= 0.75f;
        scale = 50.0f / len;
        gAudioListenerVelocity[0] *= scale;
        gAudioListenerVelocity[1] *= scale;
        gAudioListenerVelocity[2] *= scale;
    }
    *(struct ListenerVec3Copy *)gAudioListenerPrevPos = *(struct ListenerVec3Copy *)gAudioListenerPos;
    gAudioListenerHeading[0] = camera->headingX;
    gAudioListenerHeading[1] = camera->headingY;
    gAudioListenerHeading[2] = camera->headingZ;
    gAudioListenerUp[0] = -camera->downX;
    gAudioListenerUp[1] = -camera->downY;
    gAudioListenerUp[2] = -camera->downZ;
    sndUpdateListener((struct SndListener *)gAudioListener, gAudioListenerPos, gAudioListenerVelocity, gAudioListenerHeading, gAudioListenerUp, 0x7F);
}


void teardownAudioListenerNode(void) {
    sndRemoveListener((struct SndListener *)gAudioListener);
}

void silenceAndFreeSndData(void) {
    sndSilence();
    while (!sndIsIdle()) {
    }
    if (gCinematicActive == 0) {
        rs_free((void *)gSndProjData);
        rs_free((void *)gSndPoolData);
        rs_free((void *)gSndSdirData);
    }
}

s32 pushSndGroup(s32 gid) {
    sndPushGroup(gSndProjData, gid, gSndSampleAsset, gSndSdirData, gSndPoolData);
    return 1;
}

void freeLoadedSongFile(s32 songId) {
    s32 i;

    if (songId == -1) {
        for (i = 0; i < 16; i++) {
            if (gLoadedSongFiles[i].songId != -1) {
                rs_free((void *)gLoadedSongFiles[i].file);
                gLoadedSongFiles[i].songId = -1;
            }
        }
    } else {
        for (i = 0; i < 16; i++) {
            if (gLoadedSongFiles[i].songId == songId) {
                rs_free((void *)gLoadedSongFiles[i].file);
                gLoadedSongFiles[i].songId = -1;
            }
        }
    }
}


struct SNG_file_header *findLoadedSongFile(s32 songId) {
    s32 i;

    for (i = 0; i < 16; i++) {
        if (gLoadedSongFiles[i].songId == songId) {
            return gLoadedSongFiles[i].file;
        }
    }
    return 0;
}


void resetAudioListenerPosition(void) {
    struct ListenerCameraView *camera = (struct ListenerCameraView *)gSceneViewSlots[0].camera;

    gAudioListenerPos[0] = gAudioListenerPrevPos[0] = camera->posX;
    gAudioListenerPos[1] = gAudioListenerPrevPos[1] = camera->posY;
    gAudioListenerPos[2] = gAudioListenerPrevPos[2] = camera->posZ;
}
