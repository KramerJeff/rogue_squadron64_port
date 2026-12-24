// The hangar craft-selection scene. hangarInitialize loads frontend/hangar.dat and fills the bay table
// (struct HangarBayDescriptor, 48 entries: crafts in bays 1-8, then props, transports, stars, planet),
// the camera routes and the 3D audio; runHangarSelectionFrame runs one frame and returns the chosen
// craft (0xFFFFFF while still choosing). updateHangarBayScene is the camera/selection state machine
// (hangarCameraState 0-8), updateHangarBays and updateHangarShadows animate the models and shadows.
// Also: the secondary-weapon text, the craft voice lines and gracefulMenuShutdown.
#include "hob.h"
#include "common.h"
#include "main/main_heap.h"
#include "common_variables.h"
#include "compiler/gcc/string.h"

#include "PR/ultratypes.h"
#include "game_settings.h"
#include "secondary_weapons.h"
#include "textures.h"

#include "main/math_vec_trig.h"
#include "main/texture_loader.h"
#include "main/asset_subchunk_loading.h"
#include "main/font_and_player_anim.h"
#include "main/text_files.h"
#include "main/lookup_tables_asset_load.h"
#include "main/model_projection_helpers.h"
#include "main/speech_playback.h"
#include "main/craft_npc_spawning.h"
#include "main/musyx_synth.h"
#include "main/audio_listener_snd_load.h"
#include "menu_overlay/hangar_scene.h"
#include "menu_overlay/format_text_elements.h"
#include "menu_overlay/menu_init_and_unlocks.h"
#include "menu_overlay/menu_voice_lines.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/display_list_builder.h"
#include "main/animation_phase_pools.h"
#include "main/mesh_objects.h"
#include "main/resource_tracking.h"
#include "main/song_sequencer.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "main/dat_file_loading.h"
#include "main/snd_file_parsing.h"


u32 getControllerNewButtonsPressed(u8);

struct HangarModelLink {
    struct HangarModelLink *next;
    struct HangarModelLink *prev;
};

struct HangarModel {
    struct object_entry *objectEntry;
    void *lodDistances;
    u8 pad08[offsetof(struct MeshInstance, meshdef0) - 2 * sizeof(void *)];
    struct HangarModelLink link; // 0x0C
    u8 pad14[offsetof(struct meshdef0_inner, mtx) - sizeof(struct HangarModelLink)];
    u8 mtx[1]; // 0x28 model matrix
};

struct UnkByteListEntry {
    u8 pad00[0x27];
    u8 shadowAlpha;
};

struct UnkByteList {
    u8 pad00[2 * sizeof(void *)];
    struct UnkByteListEntry *entries;
    u32 count;
};

struct HangarVec3 {
    f32 v[3];
};

struct HangarNode {
    struct HangarModelLink link;
    u8 pad08[offsetof(struct meshdef0_inner, mtx) - sizeof(struct HangarModelLink)];
    Mat4x3 mtx; // 0x1C
}; // size 0x4C

struct ShadowFace {
    s32 flags;
    s32 stuffedData;
    s32 materialWord;
    u16 vtx[4];
    s16 texT0;
    s16 texS0;
    s16 texT1;
    s16 texS1;
    s16 texT2;
    s16 texS2;
    s16 texT3;
    s16 texS3;
    u8 col[4];
}; // size 0x28

struct ShadowHob {
    struct meshdef0 *nextMeshdef0;
    struct meshdef0 *prevMeshdef0;
    struct meshdef0 *parent;
    struct meshdef0 *firstChild;
    void *meshdef1Ptr;
    s32 twoFloat0;
    u8 pad18[0x34];
    struct meshdef1 *meshdef1Next; // meshdef1
    struct meshdef1 *meshdef1Prev;
    struct meshdef1 *sourceMesh;
    s32 meshdef1Flags;
    void *meshdef1Unk10;
    s32 vertexCount0;
    s32 vertexCount1;
    s32 someFloat;
    void *facegroupPtr;
    Vec3f *vertexPtr0;
    Vec3f *vertexPtr1;
    u32 pad78;
    s32 pad7C;
    void *pad80[10];
    struct facegroup *facegroupNext; // facegroup
    struct facegroup *facegroupPrev;
    struct ShadowFace *faceList;
    s32 faceCount;
    Vec3f verts[9];
    struct ShadowFace faces[4];
};
_Static_assert(offsetof(struct ShadowHob, meshdef1Next) == sizeof(struct meshdef0_inner), "ShadowHob mesh");
_Static_assert(offsetof(struct ShadowHob, facegroupNext) == sizeof(struct meshdef0_inner) + sizeof(struct meshdef1), "ShadowHob facegroup");

struct HangarBayDescriptor {
    char *name;                // 0x00 bay name ("+xwing", "-roof"...)
    struct HangarModel *model;
    u8 *datItem;               // 0x08 struct HangarDatItem from frontend/hangar.dat
    struct HangarVec3 pos; // 0x0C
    struct HangarVec3 rot; // 0x18
    struct HangarVec3 vel;     // 0x24
    struct HangarVec3 prevPos; // 0x30
    f32 scale;                 // 0x3C
    union {
        struct {
            u16 hLow;
            u16 h;
        };
        u32 w;
    } flags; // 0x40
    u8 pad44[4];
    struct HangarNode node; // 0x48
    u8 pad94[offsetof(struct ShadowHob, facegroupNext) - sizeof(struct HangarNode)];
    struct UnkByteList entries; // 0xF0
    u8 pad100[sizeof(struct ShadowHob) - offsetof(struct ShadowHob, facegroupNext) - sizeof(struct UnkByteList)];
    s32 modelInstance; // 0x20C allocAndSetupModelInstance result
    u8 anchor[0xC]; // 0x210
    f32 timer;      // 0x21C
    f32 period;     // 0x220
    f32 rollGain;
    union {
        struct SndEmitter emitter;
        struct {
            u8 audio[2 * sizeof(void *)];
            s32 hasEmitter;
        };
    };
    u16 soundId;    // 0x26C
    u16 direction;  // 0x26E
    u8 isCopy;      // 0x270 name ends in 2-9: a copy of the "*1"/"#1" entry
    u8 visible;     // 0x271
    u8 pad272;
    u8 emitterVolume;
    u8 firstCopy[4]; // 0x274 [0]: index of the "*1"/"#1" entry this one copies
}; // size 0x278

// The hangar view (0x800CD670, 0x5C bytes): same layout as struct CameraSetup in display_list_builder.c
// (draw list head, viewport, fov, view matrix). setupCameraMatrices, the frustum/bounds tests and the screen
// fade all take the whole view.
struct HangarView {
    struct HangarModelLink *head; // 0x00 the hangar model draw list
    void *lights;
    void *late;
    void *early;
    s32 width;     // 0x10
    s32 height;
    s32 centerX;
    s32 centerY;
    f32 fov;       // 0x20
    f32 nearPlane;
    f32 farPlane;
    Mat4x3 mtx;    // 0x2C view matrix (0x800CD69C)
}; // size 0x5C

// Camera route slots filled from the "camroute_%ld" dat items
struct HangarCamRoute {
    u8 anchor[0xC];        // 0x00
    struct HangarVec3 *pos; // 0x0C
    f32 offset[3];         // 0x10
    f32 period;            // 0x1C
    f32 rollGain;          // 0x20
}; // size 0x24


// A light entry (gHangarLights); the same 0x58-byte layout as BridgeLight in bridge_level_select.c
struct HangarLight {
    s32 next;
    struct HangarLight *prev; // 0x04
    u8 type;
    s32 posX;
    s32 posY;
    s32 posZ;
    s32 dirX;
    s32 dirY;
    s32 dirZ;
    f32 colorR;
    f32 colorG;
    f32 colorB;
    s32 range;
    s32 coneAngle;
    u8 pad38[0x20];
}; // size 0x58


struct SndListener {
    void *link[2];
    u8 bytes[0x80];
};

struct HangarSongCmd {
    s32 handle;
    u8 pad04[0xC];
    struct SNG_file_header *song;
    u8 pad14[0x14];
};

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/hangar_scene", D_menu_overlay_800A5130);

f32 gHangarCraftLodDistances[2] = { 100.0f, 0.0f };
u8 hangarCameraState = 0;
f32 gHangarCraftWobbleAmp = 0.5f;
Vec3f gHangarCameraPos = { 1.0f, -27.0f, 1.0f };
u8 hangarMap1ToCraftIdMap[12] = { 0x00, 0x04, 0x00, 0x02, 0x01, 0x03, 0x05, 0x06, 0x08, 0x00, 0x00, 0x00 };
u8 hangarBaytoMap1Map[8] = { 0x02, 0x08, 0x05, 0x04, 0x06, 0x01, 0x03, 0x07 };
u8 hangarBaytoCraftNameMap[8] = { 0x00, 0x08, 0x03, 0x01, 0x05, 0x04, 0x02, 0x06 };
f32 hangarBayEyeRouteTimes[7] = { 0.828f, 0.8968f, 0.9953f, 0.1377f, 0.3001f, 0.5486f, 0.696f };
f32 hangarBayTargetRouteTimes[7] = { 0.7968f, 0.8972f, 0.0006f, 0.1605f, 0.3716f, 0.5319f, 0.6651f };
f32 hangarCraftLaunchRates[8] = { 0.5f, 0.3f, 0.3f, 0.5f, 0.5f, 0.25f, 0.5f, 0.15f };
struct HangarSongCmd gHangarLaunchSongCmd = { 0x00000000, { 0x13, 0x88, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xDC, 0x00, 0x00 }, NULL, { 0x00, 0x03, 0x00, 0x04, 0x7A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } };
Vec3f gHangarListenerPos = { 0.0f, 0.0f, 0.0f };
Vec3f gHangarListenerUp = { 0.0f, 1.0f, 0.0f };
Vec3f gHangarListenerFront = { 1.0f, 0.0f, 0.0f };
u16 hangarAWingVoiceClips[4] = { 0x0075, 0x0076, 0x0077, 0xFFFF };
u16 hangarVWingVoiceClips[6] = { 0x007D, 0x007E, 0x007F, 0x0080, 0xFFFF, 0x0000 };
u16 hangarXWingVoiceClips[4] = { 0x0081, 0x0082, 0xFFFF, 0x0000 };
u16 hangarYWingVoiceClips[4] = { 0x0086, 0x0087, 0x0088, 0xFFFF };
u16 hangarSnowspeederVoiceClips[4] = { 0x0078, 0x0079, 0xFFFF, 0x0000 };
u16 hangarFalconVoiceClips[4] = { 0x0083, 0x0084, 0x0085, 0xFFFF };
u16 hangarTieInterceptorVoiceClips[4] = { 0x007A, 0x007B, 0x007C, 0xFFFF };
u16 hangarKoelschVoiceClips[2] = { 0xFFFF, 0x0000 };
void *gCraftVoiceLineLists[8] = { hangarSnowspeederVoiceClips, hangarXWingVoiceClips, hangarAWingVoiceClips, hangarYWingVoiceClips, hangarVWingVoiceClips, hangarFalconVoiceClips, hangarTieInterceptorVoiceClips, hangarKoelschVoiceClips };
u8 hangarShadowBayOrder[8] = { 0x03, 0x05, 0x02, 0x04, 0x01, 0x06, 0x07, 0x08 };
u8 hangarBayShadowTextureIndex[12] = { 0x00, 0x04, 0x02, 0x00, 0x03, 0x01, 0x05, 0x09, 0x08, 0x00, 0x00, 0x00 };
Vec3f hangarCraftShadowScales[8] = {
    { 3.5f, 0.0f, 3.5f },
    { 6.0f, 0.0f, 5.0f },
    { 6.0f, 0.0f, 6.5f },
    { 4.5f, 0.0f, 8.0f },
    { 3.5f, 0.0f, 3.5f },
    { 16.5f, 0.0f, 14.5f },
    { 3.5f, 0.0f, 3.5f },
    { 4.8f, 0.0f, 6.5f }
};
struct dat_file_header *hangarDatFilePointer = NULL;
struct rgba hangarYellowColor = { 0xE1, 0xAF, 0x00, 0xFF };
struct rgba hangarWhiteColor = { 0xD7, 0xD8, 0xD7, 0xFF };
u8 hangarRedColor[4] = { 0xFF, 0x80, 0x80, 0x6E };
char *hangarLevelPlanetNames[19] = {
    "+e_tatooine",
    "+e_barkesh",
    "+e_chorax",
    "+e_corellia",
    "+e_kasan",
    "+e_jade",
    "+e_con",
    "+e_kile",
    "+e_kessel",
    "+e_kessel",
    "+e_taloraan",
    "+e_research",
    "+e_chandrila",
    "+e_volcano",
    "+e_bacta",
    "+e_calamari",
    "",
    "+e_dread",
    ""
};
u8 hangarLevelPlanetSide[20] = { 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x01, 0x00 };
f32 hangarLevelPlanetScales[19] = { 10.0f, 5.8f, 7.0f, 5.0f, 6.0f, 12.0f, 7.0f, 5.0f, 4.0f, 4.0f, 10.0f, 6.2f, 5.5f, 7.5f, 7.0f, 14.0f, 1.0f, 4.0f, 1.0f };
struct ShadowFace hangarShipShadowFaces[4] = {
    { 0x8E, 0x0A0C9005, 0x0, { 0, 3, 4, 1 }, 0x0, 0x0, 0x800, 0x0, 0x800, 0x1000, 0x0, 0x1000, { 0x00, 0x00, 0x00, 0x00 } },
    { 0x8E, 0x0A0C9005, 0x0, { 1, 4, 5, 2 }, 0x0, 0x1000, 0x800, 0x1000, 0x800, 0x0, 0x0, 0x0, { 0x00, 0x00, 0x00, 0x00 } },
    { 0x8E, 0x0A0C9005, 0x0, { 3, 6, 7, 4 }, 0x800, 0x0, 0x1000, 0x0, 0x1000, 0x1000, 0x800, 0x1000, { 0x00, 0x00, 0x00, 0x00 } },
    { 0x8E, 0x0A0C9005, 0x0, { 4, 7, 8, 5 }, 0x800, 0x1000, 0x1000, 0x1000, 0x1000, 0x0, 0x800, 0x0, { 0x00, 0x00, 0x00, 0x00 } }
};
struct {
    u8 index;
    u8 pad[7];
} hangarActiveSecondaryWeaponString = { 0, { 0xC2, 0x00, 0x28, 0x8F, 0xC3, 0x00, 0x2C } };

u8 gExtractedNameBuffer[0x20];
char hangarSecondaryWeaponStrings[4][0x30];
u8 gHangarFocusedBay;
f32 gHangarDeltaTime;
f32 gHangarElapsedFrames;
struct HangarLight gHangarLights[1];
struct UiLookupTable *gHangarUiElementTable;
struct TextCrossFade *gHangarCraftNameText;
struct HangarView gHangarView;
u8 gHangarSelectPending;
u8 hangarMilleniumFalconAvailable;
u8 hangarTieInterceptorAvailable;
u8 hangarNabooStarfighterAvailable;
u8 gHangarControllerIndex;
s32 gHangarSelectionResult;
s32 gHangarAvailableCraftFlags;
f32 gHangarCraftTextAlpha;
f32 gHangarWeaponTextAlpha;
u8 gHangarCurrentBayCraft;
u8 gHangarEyeRouteIndex;
u8 gHangarTargetRouteIndex;
u8 hangarSettledBay;
u8 hangarDesiredBay;
u8 gHangarTieReturnBay;
f32 gHangarCameraOrbitSpeed;
f32 gHangarTargetOrbitSpeed;
f32 gHangarCameraOrbitAccum;
f32 gHangarTargetOrbitAccum;
f32 gHangarTieRouteTime;
f32 gHangarTieRouteDir;
f32 gHangarTargetBlendTime;
f32 gHangarEyeBlendTime;
f32 gHangarEnvMapFlicker;
f32 gHangarCraftRestHeight;
f32 gHangarLaunchProgress;
u8 D_menu_overlay_800CD718[8];
struct HangarVec3 gHangarCamStartPositions[8];
struct HangarVec3 gHangarCamWatchPositions[9];
Vec3f gHangarWatchEyePos;
Vec3f gHangarCameraTarget;
Vec3f gHangarCameraEye;
Vec3f gHangarCameraAngles;
Vec3f gHangarLaunchStartPos;
Vec3f gHangarLaunchStartRot;
Vec3f gHangarTieEye;
Vec3f gHangarTieTarget;
Vec3f gHangarTieReturnEye;
Vec3f gHangarTieReturnTarget;
struct HangarCamRoute gHangarCamRoutes[6];
u8 gHangarListenerRegistered;
s32 gHangarSongHandle;
s32 gHangarLaunchSongHandle;
s32 gHangarAmbienceVoice;
u8 D_menu_overlay_800CD978[8];
struct SndListener gHangarAudioListener;
u8 gHangarCraftVoicePlayed[8];
u8 gHangarVoiceInterrupted;
u8 gHangarVoiceCraft;
f32 gHangarVoiceTimer;
void *gHangarVoiceLine;
f32 gHangarShadowLastHeight[8];
u16 gHangarBayAddCursor;
u16 gHangarBayCount;
u16 gHangarPilotRunAnim;
u16 gHangarBayIndexScratch;
u16 gHangarRoofBayIndex;
u16 gHangarTransport1BayIndex;
u16 gHangarTransport2BayIndex;
u16 gHangarStarsBayIndex;
u16 gHangarBuildingBayIndex;
u16 gHangarTieInterceptorBayIndex;
u16 gHangarPlanetBayIndex;
u16 gHangarNabooBayIndex;
u16 gHangarXwingBayIndex;
struct HangarBayDescriptor *gHangarBayDescriptorArrayPtr;
Vec3f gHangarBlendEyeStart;
Vec3f gHangarBlendTargetStart;
struct TextCrossFade *gHangarWeaponText;
u8 gHangarWeaponTextCraft;

#define HANGAR_HMT(owner, name) \
    ((struct HangarMaterial *)findMeshInstanceNodeByName((struct UnkHmtOwner *)(owner), (name), NULL))

void addHangarBayToDrawList(u16 index) {

    if ((gHangarBayDescriptorArrayPtr[index].flags.h & 8) ||
        projectModelBoundsToScreen((struct BoundsView *)&gHangarView, gHangarBayDescriptorArrayPtr[index].model->mtx, gHangarBayDescriptorArrayPtr[index].model->objectEntry->bfloat_list,
                                   &gHangarBayDescriptorArrayPtr[index].model->objectEntry->bfloat_list[3], (gHangarBayDescriptorArrayPtr[index].flags.h >> 4) & 1, 0)) {
        // needed to match: the head read through a pointer (a scalar mem, not gHangarView.head in-struct) is not reloaded after the link.next store
        struct HangarModelLink **head = &gHangarView.head;

        gHangarBayDescriptorArrayPtr[index].model->link.next = *head;
        if (*head != NULL) {
            gHangarBayDescriptorArrayPtr[index].model->link.next->prev = &gHangarBayDescriptorArrayPtr[index].model->link;
        }
        gHangarBayDescriptorArrayPtr[index].model->link.prev = NULL;
        *head = &gHangarBayDescriptorArrayPtr[index].model->link;
        gHangarBayDescriptorArrayPtr[index].visible = 1;
    } else {
        gHangarBayDescriptorArrayPtr[index].visible = 0;
    }
}

// A dat-file item as returned by getDatItemByName / findDatItemInTableByName
struct HangarDatItem {
    u8 pad00[0x10];
    struct HangarVec3 pos; // 0x10
    struct HangarVec3 rot; // 0x1C
    f32 scale;             // 0x28
    u8 pad2C[0x14];
    f32 period;            // 0x40 route period
    f32 rollGain;           // 0x44
};



struct ShadowHob;
void hangarInitializeShipShadowHob(struct ShadowHob *hob, u16 texture, u8 *color);
void hangarSetSecondaryWeaponDisplay(u8 level, u8 craft);
void updateHangarBayScene(u8);
extern OSId gMainLoopWorkerId;


static inline char *hangarExtractName(char *s) {
    s32 i = 0;
    s32 j = 1;

    while (s[j] != 0 && s[j] != '#' && s[j] != '*') {
        gExtractedNameBuffer[i++] = s[j++];
    }
    gExtractedNameBuffer[i] = 0;
    return (char *)gExtractedNameBuffer;
}

static inline u16 hangarAddBay(u16 flags, char *name) {
    gHangarBayDescriptorArrayPtr[gHangarBayAddCursor].name = name;
    gHangarBayDescriptorArrayPtr[gHangarBayAddCursor].flags.h = flags;
    return ++gHangarBayAddCursor;
}

void hangarInitialize(u8 controller, u8 craft, s32 craftFlags, u8 level) {
    char buf[128];
    char *planet;
    s32 n;
    struct HangarDatItem *item;
    struct HangarDatItem *route;
    struct HangarLight *light;
    u32 copySource;
    u32 i;

    if (gGameSettings.cheatCodeFlags[0] & 2) {
        hangarBayShadowTextureIndex[5] = 0xB;
        hangarCraftShadowScales[1][0] *= 0.5f;
    }
    gHangarVoiceInterrupted = 0;
    for (i = 0; i < 8; i++) {
        gHangarCraftVoicePlayed[i] = 0;
    }
    initSpeechSubsystem(0, gGameSettings.speechVolume);
    gHangarVoiceLine = NULL;
    gHangarControllerIndex = controller;
    gHangarAvailableCraftFlags = craftFlags;
    gHangarCurrentBayCraft = 0;
    gHangarFocusedBay = 0;
    if (craft == CRAFT_TIEINTER) {
        gHangarCurrentBayCraft = 0;
    }
    for (i = 0; i < 8; i++) {
        if (hangarMap1ToCraftIdMap[i + 1] == craft) {
            gHangarCurrentBayCraft = i + 1;
            break;
        }
    }
    for (i = 0; i < 8; i++) {
        if (hangarBaytoMap1Map[i] == gHangarCurrentBayCraft) {
            hangarSettledBay = i;
            hangarDesiredBay = i;
            break;
        }
    }
    hangarMilleniumFalconAvailable = ((u32)getAvailablePlayerCraftFlagsConsiderUnlocks(level) >> 5) & 1;
    hangarTieInterceptorAvailable = ((u32)getAvailablePlayerCraftFlagsConsiderUnlocks(level) >> 6) & 1;
    if ((hangarNabooStarfighterAvailable = (gGameSettings.nabooStarfighterCheatHash != 0)) && (dDefaultCraftForLevel[level] != CRAFT_SNOWSPEEDER)) {
        gHangarAvailableCraftFlags |= 0x100;
    }
    gFrameCounter = 0;
    gHangarElapsedFrames = 0.0f;
    gHangarView.width = 0x200;
    gHangarView.height = 0x154;
    gHangarView.centerX = 0x100;
    gHangarView.centerY = 0xAA;
    gHangarView.lights = 0;
    gHangarView.late = NULL;
    gHangarView.early = 0;
    gHangarWeaponTextAlpha = 1.0f;
    gHangarView.fov = 45.0f;
    gHangarView.nearPlane = 0.1171875f;
    gHangarView.farPlane = 93.75f;
    setMat34Identity(gHangarView.mtx);
    setClearEnabled(0);
    selectRenderPresetByIndex(1);
    selectSecondaryPresetByIndex(1);
    gHangarUiElementTable = allocateSlotTable(8);
    for (i = 0; i < 1; i++) {
        light = &gHangarLights[i];
        if (i != 0) {
            light->prev = &gHangarLights[i - 1];
        } else {
            light->prev = NULL;
        }
        gHangarLights[i].next = 0;
        gHangarLights[i].type = 0;
        gHangarLights[i].posX = 0;
        gHangarLights[i].posY = 0;
        gHangarLights[i].posZ = 0;
        gHangarLights[i].dirX = 0;
        gHangarLights[i].dirY = 0;
        gHangarLights[i].dirZ = 0;
        gHangarLights[i].colorR = 0;
        gHangarLights[i].colorG = 0;
        gHangarLights[i].colorB = 0;
        gHangarLights[i].range = 0;
        gHangarLights[i].coneAngle = 0;
    }
    gHangarLights[0].type = 0;
    gHangarLights[0].colorR = 3.9f;
    gHangarLights[0].colorG = 3.5f;
    gHangarLights[0].colorB = 3.1f;
    hangarDatFilePointer = loadDatFile("frontend/hangar");
    gHangarBayAddCursor = 0;
    gHangarBayDescriptorArrayPtr = rs_malloc(0x38 * sizeof(struct HangarBayDescriptor), 0);
    gHangarBayCount = 0x30;
    gHangarBuildingBayIndex = gHangarBayAddCursor;
    gHangarBayIndexScratch = hangarAddBay(0xE, "+hangar");
    gHangarXwingBayIndex = hangarAddBay(0x621, "+snowspeeder");
    gHangarBayIndexScratch = hangarAddBay(0x621, "+xwing");
    gHangarBayIndexScratch = hangarAddBay(0x621, "+awing");
    gHangarBayIndexScratch = hangarAddBay(0x621, "+ywing");
    gHangarBayIndexScratch = hangarAddBay(0x621, "+vwing");
    gHangarTieInterceptorBayIndex = hangarAddBay(0x221, "+falcon");
    gHangarNabooBayIndex = hangarAddBay(0x421, "+tie_inter");
    gHangarBayIndexScratch = hangarAddBay(0x621, "+koelsch");
    gHangarBayIndexScratch = hangarAddBay(0x180, "-r2d2*1");
    gHangarBayIndexScratch = hangarAddBay(0x180, "-r2d2*2");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*1");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*2");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*3");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*4");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*5");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*6");
    gHangarBayIndexScratch = hangarAddBay(0x1080, "-gt_rprun*7");
    gHangarBayIndexScratch = hangarAddBay(0x42, "-platform#1");
    gHangarBayIndexScratch = hangarAddBay(0x42, "-platform#2");
    gHangarBayIndexScratch = hangarAddBay(0x42, "-platform#3");
    gHangarBayIndexScratch = hangarAddBay(0x42, "-platform#4");
    gHangarBayIndexScratch = hangarAddBay(0x42, "-platform#6");
    gHangarBayIndexScratch = hangarAddBay(2, "-redbox#1");
    gHangarBayIndexScratch = hangarAddBay(2, "-redbox#2");
    gHangarBayIndexScratch = hangarAddBay(2, "-redbox#3");
    gHangarBayIndexScratch = hangarAddBay(2, "-redbox#4");
    gHangarBayIndexScratch = hangarAddBay(2, "-redbox#5");
    gHangarBayIndexScratch = hangarAddBay(2, "-redbox#6");
    gHangarBayIndexScratch = hangarAddBay(2, "-container#1");
    gHangarBayIndexScratch = hangarAddBay(2, "-container#2");
    gHangarBayIndexScratch = hangarAddBay(2, "-container#3");
    gHangarRoofBayIndex = hangarAddBay(2, "-container#4");
    gHangarBayIndexScratch = hangarAddBay(0, "-roof");
    gHangarBayIndexScratch = hangarAddBay(0x16, "-floor_fl");
    gHangarBayIndexScratch = hangarAddBay(0x16, "-floor_fr");
    gHangarBayIndexScratch = hangarAddBay(0x16, "-floor_bl");
    gHangarBayIndexScratch = hangarAddBay(0x16, "-floor_br");
    gHangarBayIndexScratch = hangarAddBay(0x16, "-ceiling");
    gHangarBayIndexScratch = hangarAddBay(0x12, "-int_ceiling");
    gHangarBayIndexScratch = hangarAddBay(0x12, "-int_front");
    gHangarBayIndexScratch = hangarAddBay(0x12, "-int_west");
    gHangarBayIndexScratch = hangarAddBay(0x12, "-int_east");
    gHangarTransport1BayIndex = hangarAddBay(0x12, "-int_south");
    gHangarTransport2BayIndex = hangarAddBay(0x820, "-transport*1");
    gHangarStarsBayIndex = hangarAddBay(0x820, "-transport*2");
    gHangarPlanetBayIndex = hangarAddBay(0x26, "-stars");
    planet = hangarLevelPlanetNames[level];
    do {
    } while (0); // needed to match: scheduling barrier between the planet name load and its bay entry
    n = gHangarBayAddCursor;
    gHangarBayDescriptorArrayPtr[n].flags.h = 0x822;
    gHangarBayAddCursor = n + 1;
    gHangarBayDescriptorArrayPtr[n].name = planet;
    allocAnimationPhasePool(0x10);
    load_full_header_image("frontend/ref_TM");
    hangarLoadShadows();
    initMeshObjectTables();
    load_hmt_and_hob("frontend/hangar/hangar", NULL, 0, 0);
    load_hmt_and_hob("pl_crafts/snowspeeder", NULL, 0, 0);
    load_hmt_and_hob("pl_crafts/falcon", NULL, 0, 0);
    load_hmt_and_hob((gGameSettings.cheatCodeFlags[0] & 2) ? "pl_crafts/rmobil" : "pl_crafts/vwing", NULL, 0, 0);
    load_hmt_and_hob("pl_crafts/xwing", NULL, 0, 0);
    load_hmt_and_hob("pl_crafts/ywing", NULL, 0, 0);
    load_hmt_and_hob("imp_stuff/tieinter", NULL, 0, 0);
    if (hangarNabooStarfighterAvailable) {
        // The original passes the cheat hash word in the animColors slot (as mission_flow.c does), and passes
        // 0x8000 unextended: this file called load_hmt_and_hob as if its flags were 32 bits, where the definition
        // and every other caller use s16 (C20 in docs/code_audit/ISSUES.md). The callee tests bits 0-2 only.
        ((void (*)(char *, f32 *, u32, u32))load_hmt_and_hob)("pl_crafts/koelsch", (f32 *)gGameSettings.nabooStarfighterCheatHash, 0x8000, 0);
    }
    load_hmt_and_hob("pl_crafts/awing", NULL, 0, 0);
    if (strlen(hangarLevelPlanetNames[level]) != 0) {
        sprintf(buf, "frontend/%s/%s", hangarLevelPlanetNames[level] + 1, hangarLevelPlanetNames[level] + 1);
        load_hmt_and_hob(buf, NULL, 0, 0);
    } else {
        gHangarBayCount--;
    }
    load_hmt_and_hob("reb_stuff/r_pilot", NULL, 0, 0);
    gHangarPilotRunAnim = loadAnimatedTextureFrames("rp_run", "reb_stuff/r_pilot_anm");
    setPoolEntryPhaseAndMarkActive(gHangarPilotRunAnim, 12.0f, 0);
    copySource = 0;
    for (i = 0; i < gHangarBayCount; i++) {
        u8 c;
        {
            struct HangarBayDescriptor *d = &gHangarBayDescriptorArrayPtr[i];
            c = ((char *)d->name)[strlen((char *)d->name) - 1];
        }
        if (c >= '2' && c <= '9') {
            gHangarBayDescriptorArrayPtr[i].isCopy = 1;
            gHangarBayDescriptorArrayPtr[i].firstCopy[0] = copySource;
        } else if (c == '1') {
            copySource = i;
        }
        gHangarBayDescriptorArrayPtr[i].model = (struct HangarModel *)instantiateHobObjectByName((char *)(
            ((i != gHangarNabooBayIndex) || hangarNabooStarfighterAvailable)
                ? hangarExtractName((char *)gHangarBayDescriptorArrayPtr[i].name)
                : "xwing"));
        gHangarBayDescriptorArrayPtr[i].model->lodDistances = gHangarCraftLodDistances;
        item = (struct HangarDatItem *)(gHangarBayDescriptorArrayPtr[i].datItem = getDatItemByName(hangarDatFilePointer, (i == gHangarPlanetBayIndex)
                                                          ? "planet"
                                                          : (char *)gHangarBayDescriptorArrayPtr[i].name + 1));
        gHangarBayDescriptorArrayPtr[i].pos = item->pos;
        gHangarBayDescriptorArrayPtr[i].rot = item->rot;
        gHangarBayDescriptorArrayPtr[i].scale = item->scale;
        gHangarBayDescriptorArrayPtr[i].vel.v[0] = 0.0f;
        gHangarBayDescriptorArrayPtr[i].vel.v[1] = 0.0f;
        gHangarBayDescriptorArrayPtr[i].vel.v[2] = 0.0f;
        if (i == gHangarPlanetBayIndex) {
            gHangarBayDescriptorArrayPtr[i].pos.v[0] = !hangarLevelPlanetSide[level] ? -18.0f : 18.0f;
            gHangarBayDescriptorArrayPtr[i].pos.v[1] = 22.0f;
            gHangarBayDescriptorArrayPtr[i].pos.v[2] = 55.0f;
            gHangarBayDescriptorArrayPtr[i].scale = hangarLevelPlanetScales[level];
        }
        gHangarBayDescriptorArrayPtr[i].direction = 0;
        sprintf(buf, "%s_route", (char *)gHangarBayDescriptorArrayPtr[i].name + 1);
        route = findDatItemInTableByName(hangarDatFilePointer, (u32 *)gHangarBayDescriptorArrayPtr[i].anchor, buf);
        if (route != NULL) {
            if ((gGameSettings.cheatCodeFlags[0] & 2) && (i == 5)) {
                route->pos.v[1] += 0.9f;
            }
            item->pos = route->pos;
            setupActorAnchorTransformType1(gHangarBayDescriptorArrayPtr[i].anchor, &item->pos,
                                           &gHangarBayDescriptorArrayPtr[i].pos,
                                           (struct UnkAnchorTransform *)gHangarBayDescriptorArrayPtr[i].rot.v, 0.0f);
        }
        gHangarBayDescriptorArrayPtr[i].period = (route != NULL) ? route->period : 0.0f;
        gHangarBayDescriptorArrayPtr[i].rollGain = (route != NULL) ? route->rollGain : 1.0f;
        gHangarBayDescriptorArrayPtr[i].timer = 0.0f;
        if (gHangarBayDescriptorArrayPtr[i].flags.h & 4) {
            setMeshInstanceFlags((struct MeshInstance *)gHangarBayDescriptorArrayPtr[i].model, NULL, 0x40000, 0);
        }
        if (gHangarBayDescriptorArrayPtr[i].flags.h & 2) {
            buildScaleMat34((void *)gHangarBayDescriptorArrayPtr[i].model->mtx, gHangarBayDescriptorArrayPtr[i].scale,
                                    gHangarBayDescriptorArrayPtr[i].scale, gHangarBayDescriptorArrayPtr[i].scale);
            rotateMat34X((void *)gHangarBayDescriptorArrayPtr[i].model->mtx, gHangarBayDescriptorArrayPtr[i].rot.v[0]);
            rotateMat34Y((void *)gHangarBayDescriptorArrayPtr[i].model->mtx, gHangarBayDescriptorArrayPtr[i].rot.v[1]);
            rotateMat34Z((void *)gHangarBayDescriptorArrayPtr[i].model->mtx, gHangarBayDescriptorArrayPtr[i].rot.v[2]);
            translateMat34((void *)gHangarBayDescriptorArrayPtr[i].model->mtx, gHangarBayDescriptorArrayPtr[i].pos.v[0],
                          gHangarBayDescriptorArrayPtr[i].pos.v[1], gHangarBayDescriptorArrayPtr[i].pos.v[2]);
        }
        if (gHangarBayDescriptorArrayPtr[i].flags.h & 0xC0) {
            hangarInitializeShipShadowHob((struct ShadowHob *)&gHangarBayDescriptorArrayPtr[i].node,
                                          gCraftShadowTextureIds[(gHangarBayDescriptorArrayPtr[i].flags.h & 0x80) ? 10 : 11],
                                          hangarRedColor);
        }
    }
    setMeshInstanceFlags((struct MeshInstance *)gHangarBayDescriptorArrayPtr[gHangarTransport1BayIndex].model, NULL, 0x60000, 0);
    setMeshInstanceFlags((struct MeshInstance *)gHangarBayDescriptorArrayPtr[gHangarTransport2BayIndex].model, NULL, 0x60000, 0);
    if (gHangarBayCount == 0x30) {
        setMeshInstanceFlags((struct MeshInstance *)gHangarBayDescriptorArrayPtr[gHangarPlanetBayIndex].model, NULL, 0x60000, 0);
    }
    for (i = 0; i < 6; i++) {
        sprintf(buf, "camroute_%ld", i);
        {
            struct HangarDatItem *r = findDatItemInTableByName(hangarDatFilePointer, (u32 *)gHangarCamRoutes[i].anchor, buf);
            applyDatItemWorldOffset(&gHangarCamRoutes[i], &(gHangarCamRoutes[i].pos = &r->pos)->v[0], gHangarCamRoutes[i].offset);
            gHangarCamRoutes[i].period = r->period;
            gHangarCamRoutes[i].rollGain = r->rollGain;
        }
    }
    for (i = 0; i < 9; i++) {
        if (i < 8) {
            sprintf(buf, "camstart_%ld", i);
            gHangarCamStartPositions[i] = ((struct HangarDatItem *)getDatItemByName(hangarDatFilePointer, buf))->pos;
        }
        if (i < 9) {
            sprintf(buf, "camwatch_%ld", i);
            gHangarCamWatchPositions[i] = ((struct HangarDatItem *)getDatItemByName(hangarDatFilePointer, buf))->pos;
        }
    }
    pushSndGroup(3);
    loadSongFileById(gMainLoopWorkerId, 3);
    loadSongFileById(gMainLoopWorkerId, 4);
    gHangarSongHandle = sndSeqPlay(3, 3, (struct SNG_file_header *)findLoadedSongFile(3), NULL);
    sndVolume(0x7A, 0xFA, 0xFE);
    sndVolume(0x7A, 0x1964, 0xFD);
    gHangarAmbienceVoice = sndFXStart(0x15, 0x50, 0x40);
    for (i = 1; i < 9; i++) {
        switch (hangarMap1ToCraftIdMap[i]) {
            case CRAFT_AWING:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0xF, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_SNOWSPEEDER:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0x13, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_VWING:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0x12, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_XWING:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0xE, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_YWING:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0x11, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_FALCON:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0x2E, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_KOELSCH:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 0x6F, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_TIEINTER:
                sndAddEmitter((struct SndEmitter *)gHangarBayDescriptorArrayPtr[i].audio,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].pos,
                                 (struct SndFVector *)&gHangarBayDescriptorArrayPtr[i].vel, 10.0f, 0.7f, 0xF, 7, 0x5A, 0);
                gHangarBayDescriptorArrayPtr[i].emitterVolume = 0x5A;
                break;
            case CRAFT_T16:
            default:
                gHangarBayDescriptorArrayPtr[i].hasEmitter = 0;
                break;
        }
        gHangarBayDescriptorArrayPtr[i].soundId = 0x100;
    }
    gHangarListenerRegistered = 0;
    hangarCameraState = 0;
    updateHangarBayScene(level);
    for (i = 1; i < 9; i++) {
        if (gHangarBayDescriptorArrayPtr[i].flags.h & 0x200) {
            gHangarBayDescriptorArrayPtr[i].modelInstance = (s32)allocAndSetupModelInstance(gHangarBayDescriptorArrayPtr[i].model);
        }
        hangarInitializeShipShadowHob((struct ShadowHob *)&gHangarBayDescriptorArrayPtr[i].node,
                                      gCraftShadowTextureIds[hangarBayShadowTextureIndex[i]], hangarRedColor);
        gHangarShadowLastHeight[i - 1] = 0.0f;
    }
    loadFontIcons(0);
    loadFont((u32)gHangarUiElementTable, 0, 3, 0x80);
    loadFont((u32)gHangarUiElementTable, 2, 3, 0x80);
    insertFontTextElements(0, 0xA);
    insertFontTextElements(2, 0xA);
    setTextLayout(2, 0x200, 0);
    setFontTextColor(0, 0, &hangarYellowColor);
    setFontTextColor(0, 1, &hangarWhiteColor);
    setFontTextColor(0, 2, &hangarWhiteColor);
    setFontText(0, getGameOrFrontText(0x38), 0, -0x100, -0xA3);
    gHangarCraftNameText = createTextCrossFade(0, getGameOrFrontText(hangarMap1ToCraftIdMap[gHangarCurrentBayCraft] + 0x18), 0x10, 1, -0x100, 0x75);
    setFontTextColor(2, 0, &hangarWhiteColor);
    setFontText(2, getGameOrFrontText(0x34), 0, -0x100, -0x82);
    hangarSetSecondaryWeaponDisplay(level, hangarMap1ToCraftIdMap[gHangarCurrentBayCraft]);
}

s32 copyPolledControllerPads(void);
void setNewAndPreviousButtonsPressed(void);
void hangarUpdateSecWeaponIfChanged(u8, u8, f32);
void updateHangarBayScene(u8);
void updateHangarShadows(void);
void updateHangarBays(void);

static void rs64HangarMilestones(void) {
    static u8 shown;
    u8 ready = hangarCameraState == 3;

    if (ready && !shown) {
        rs64_milestone("hangar");
    }
    shown = ready;
}

s32 runHangarSelectionFrame(u8 level) {
    s32 i;

    gHangarDeltaTime = advanceFrameAndGetDeltaTime();
    copyPolledControllerPads();
    setNewAndPreviousButtonsPressed();
    gHangarElapsedFrames += gHangarDeltaTime * 30.0f;
    waitForPrevFrameDone();
    frameStartReset();
    updateTextCrossFade(gHangarCraftNameText, gHangarCraftTextAlpha, gHangarDeltaTime);
    setFontTextAlpha(0, 0, gHangarCraftTextAlpha * 255.0f);
    setFontTextAlpha(2, 0, gHangarWeaponTextAlpha * gHangarCraftTextAlpha * 255.0f);
    if ((gHangarVoiceLine != NULL) && (tickMultiPartVoiceLine(gHangarVoiceLine, gHangarDeltaTime) == 1)) {
        gHangarVoiceLine = NULL;
        if (hangarBaytoMap1Map[hangarDesiredBay] != gHangarVoiceCraft) {
            gHangarVoiceTimer = (gHangarVoiceInterrupted != 0) ? 5.0f : 3.0f;
            gHangarVoiceInterrupted = 0;
        }
    }
    tickAnimatedTextures(gHangarDeltaTime);
    hangarUpdateSecWeaponIfChanged(level, hangarBaytoCraftNameMap[hangarDesiredBay], gHangarDeltaTime);
    updateHangarBayScene(level);
    gHangarView.head = NULL;
    gHangarView.late = NULL;
    updateHangarShadows();
    addHangarBayToDrawList(gHangarTransport1BayIndex);
    addHangarBayToDrawList(gHangarTransport2BayIndex);
    if (gHangarBayCount == 0x30) {
        addHangarBayToDrawList(gHangarPlanetBayIndex);
    }
    for (i = 0; i < gHangarBayCount; i++) {
        if ((gHangarBayDescriptorArrayPtr[i].flags.w & 0x08040000) == 0x40000) {
            addHangarBayToDrawList(i);
        }
    }
    setupCameraMatrices((struct CameraSetup *)&gHangarView);
    initRenderStateArrays();
    gHangarView.head = NULL;
    gHangarView.late = rebuildActiveDisplayObjectList(gHangarUiElementTable);
    updateHangarBays();
    for (i = 0; i < gHangarBayCount; i++) {
        if ((gHangarBayDescriptorArrayPtr[i].flags.w & 0x08060000) == 0x20000) {
            addHangarBayToDrawList(i);
        }
    }
    setupCameraMatrices((struct CameraSetup *)&gHangarView);
    drawFrameProfilerBars();
    submitGfxFrame();
    rs64HangarMilestones();
    if ((getControllerNewButtonsPressed(gHangarControllerIndex) & 0x4000) && !isScreenFadeActive()) {
        sndVolume(0, 0x190, 0xFD);
        sndVolume(0, 0x190, 0xFE);
        gHangarSelectionResult = 0xFFFFFE;
        if (gHangarVoiceLine != NULL) {
            requestVoiceLineFadeOut(gHangarVoiceLine);
        }
        startScreenFade(gHangarUiElementTable, &gHangarView, 24.0f);
    }
    if (stepScreenFade(gHangarUiElementTable, &gHangarView, gHangarDeltaTime)) {
        return gHangarSelectionResult;
    }
    return 0xFFFFFF;
}

void setByteAcrossEntryList(struct UnkByteList *, u8);


void updateHangarShadows(void) {
    struct HangarVec3 pos;
    f32 screenPos[2];
    struct HangarBayDescriptor *desc;
    struct HangarNode *node;
    f32 sx;
    f32 sz;
    f32 *bounds;
    u8 bay;
    u8 i;

    for (i = 0; i < 8; i++) {
        bay = hangarShadowBayOrder[i];
        { // needed to match: a block-local pointer, not the loop-2 desc (shared pseudo changes regalloc)
            struct HangarBayDescriptor *d = &gHangarBayDescriptorArrayPtr[bay];
            pos = d->pos;
            node = &d->node;
        }
        if (gHangarShadowLastHeight[i] != pos.v[1]) {
            setByteAcrossEntryList(&gHangarBayDescriptorArrayPtr[bay].entries, ((pos.v[1] - 26.0f) / 3.3500004f) * 128.0f + 130.0f);
            gHangarShadowLastHeight[i] = pos.v[1];
        }
        sx = hangarCraftShadowScales[i][0];
        sz = hangarCraftShadowScales[i][2];
        pos.v[1] = 29.35f;
        buildScaleMat34(node->mtx, sx, 1.0f, sz);
        rotateMat34Z(node->mtx, -gHangarBayDescriptorArrayPtr[bay].rot.v[2]);
        rotateMat34Y(node->mtx, gHangarBayDescriptorArrayPtr[bay].rot.v[1] + 180.0f);
        translateMat34(node->mtx, pos.v[0], pos.v[1], pos.v[2]);
        // needed to match: the ?: inside the call makes gcc precompute &gHangarView (hoisted into fp)
        if (isSphereInViewFrustum(&gHangarView, 0, &pos, (sz < sx) ? sx : sz, screenPos) &&
            ((hangarMap1ToCraftIdMap[bay] != 6) || hangarTieInterceptorAvailable) &&
            ((hangarMap1ToCraftIdMap[bay] != 8) || hangarNabooStarfighterAvailable)) {
            // needed to match: the head read through a pointer (a scalar mem, not gHangarView.head in-struct) is not reloaded after the link.next store
            struct HangarModelLink **head = &gHangarView.head;

            node->link.next = *head;
            if (*head != NULL) {
                (*head)->prev = &node->link;
            }
            node->link.prev = NULL;
            *head = &node->link;
        }
    }
    for (i = 0; i < gHangarBayCount; i++) {
        if (gHangarBayDescriptorArrayPtr[i].flags.h & 0xC0) {
            pos = gHangarBayDescriptorArrayPtr[i].pos;
            // needed to match: integer sum keeps the offset-first addu
            desc = (struct HangarBayDescriptor *)(i * sizeof(struct HangarBayDescriptor) + (u32)gHangarBayDescriptorArrayPtr);
            bounds = desc->model->objectEntry->bfloat_list;
            sx = fabsfAsm(bounds[3] - bounds[0]);
            sz = fabsfAsm(bounds[5] - bounds[2]);
            node = &desc->node;
            if (desc->flags.h & 0x100) {
                sx *= 2.5f;
                sz *= 2.5f;
            }
            if (desc->flags.h & 0x1000) {
                sx *= 0.35f;
                sz *= 0.35f;
            }
            buildScaleMat34(desc->node.mtx, sx, 1.0f, sz);
            rotateMat34X(desc->node.mtx, gHangarBayDescriptorArrayPtr[i].rot.v[0]);
            rotateMat34Y(desc->node.mtx, gHangarBayDescriptorArrayPtr[i].rot.v[1]);
            rotateMat34Z(desc->node.mtx, gHangarBayDescriptorArrayPtr[i].rot.v[2]);
            translateMat34(desc->node.mtx, pos.v[0], 29.35f, pos.v[2]);
            // needed to match: model->objectEntry written twice, not through the bounds local (target loads it into a3)
            if (projectModelBoundsToScreen((struct BoundsView *)&gHangarView, desc->node.mtx, gHangarBayDescriptorArrayPtr[i].model->objectEntry->bfloat_list, &gHangarBayDescriptorArrayPtr[i].model->objectEntry->bfloat_list[3], 0, 0)) {
                // needed to match: the head read through a pointer (a scalar mem, not gHangarView.head in-struct) is not reloaded after the link.next store
                struct HangarModelLink **head = &gHangarView.head;

                desc->node.link.next = *head;
                if (*head != NULL) {
                    (*head)->prev = &node->link;
                }
                node->link.prev = NULL;
                *head = &node->link;
            }
        }
    }
}

struct HangarMaterialLink {
    void *pad00[2];
    struct meshdef1 *meshdef1;
};
struct HangarMaterial {
    void *pad00[4];
    struct HangarMaterialLink *link;
};
void sndSeqVolume(u8, u16, s32, u8);
s32 requestViFlagsClear(s32);
s32 requestViFlagsSet(s32);
void rs_memset(void *, u8, u32);
void transformVec3ByMat34(Mat4x3, Vec3f, Vec3f);
void updateHangarVoiceLines(void);
s32 tickEasedCameraKeyframeBlend(Vec3f, Vec3f, f32);
struct UnkCraftVec3Words;
void beginHangarCameraBlend(struct UnkCraftVec3Words *, struct UnkCraftVec3Words *);
void placeOnSplineWithOrientation(void *, void *, void *, void *, f32, f32, f32);
f32 sinf(f32);

#define ABSDIFF(a, b) (((a) < (b)) ? ((b) - (a)) : ((a) - (b)))
#define V3(v) (*(struct HangarVec3 *)(v))
#define HBAY(i) gHangarBayDescriptorArrayPtr[i]
#define HDAT(i) ((struct HangarDatItem *)gHangarBayDescriptorArrayPtr[i].datItem)

// Used by updateHangarBayScene: the anchor copy goes through an inline so the destination
// address is evaluated before the route index (case 5).
static inline void hangarCopyVec3(void *dst, void *src) {
    *(struct HangarVec3 *)dst = *(struct HangarVec3 *)src;
}

void updateHangarBayScene(u8 level) {
    struct HangarVec3 diff;
    struct HangarVec3 dir;
    struct HangarVec3 pos;
    struct HangarVec3 rot;
    Mat4x3 mtx;
    Mat4x3 rotY;
    f32 delta;
    f32 dist;
    f32 speed;
    f32 step;
    f32 prevYaw;
    f32 roll;
    f32 t;
    u8 firstFrame;
    u16 i;
    u8 back;
    u16 render;
    u16 vi;

    rs_memset(&rot, 0, sizeof(rot));
    if (hangarCameraState == 2) {
        if ((ABSDIFF(gHangarCameraOrbitAccum, hangarBayEyeRouteTimes[hangarDesiredBay]) < 0.0002f) &&
            (ABSDIFF(gHangarTargetOrbitAccum, hangarBayTargetRouteTimes[hangarDesiredBay]) < 0.0002f)) {
            hangarCameraState = 3;
            hangarSettledBay = hangarDesiredBay;
            gHangarCurrentBayCraft = hangarBaytoMap1Map[hangarSettledBay];
            gHangarCraftRestHeight = HDAT(gHangarCurrentBayCraft)->pos.v[1];
        }
        delta = hangarBayEyeRouteTimes[hangarDesiredBay] - gHangarCameraOrbitAccum;
        dist = ABSDIFF(hangarBayEyeRouteTimes[hangarDesiredBay], gHangarCameraOrbitAccum);
        if (dist > 0.5f) {
            delta = -delta;
            dist = 1.0f - dist;
        }
        speed = dist + 0.005f;
        if (speed > 0.13f) {
            speed = 0.13f;
        }
        if (delta < 0.0f) {
            speed = -speed;
        }
        if (!(ABSDIFF(gHangarCameraOrbitSpeed, speed) > 0.004f)) {
            step = ABSDIFF(gHangarCameraOrbitSpeed, speed) * 0.5f;
        } else {
            step = 0.004f;
        }
        if (gHangarCameraOrbitSpeed < speed) {
            gHangarCameraOrbitSpeed += step;
        }
        if (speed < gHangarCameraOrbitSpeed) {
            gHangarCameraOrbitSpeed -= step;
        }
        if (ABSDIFF(gHangarCameraOrbitAccum, hangarBayEyeRouteTimes[hangarDesiredBay]) < 0.0002f) {
            gHangarCameraOrbitSpeed = 0.0f;
        }
        delta = hangarBayTargetRouteTimes[hangarDesiredBay] - gHangarTargetOrbitAccum;
        dist = ABSDIFF(hangarBayTargetRouteTimes[hangarDesiredBay], gHangarTargetOrbitAccum);
        if (dist > 0.5f) {
            delta = -delta;
            dist = 1.0f - dist;
        }
        speed = dist + 0.005f;
        if (speed > 0.17f) {
            speed = 0.17f;
        }
        if (delta < 0.0f) {
            speed = -speed;
        }
        if (!(ABSDIFF(gHangarTargetOrbitSpeed, speed) > 0.007f)) {
            step = ABSDIFF(gHangarTargetOrbitSpeed, speed) * 0.5f;
        } else {
            step = 0.007f;
        }
        if (gHangarTargetOrbitSpeed < speed) {
            gHangarTargetOrbitSpeed += step;
        }
        if (speed < gHangarTargetOrbitSpeed) {
            gHangarTargetOrbitSpeed -= step;
        }
        if (ABSDIFF(gHangarTargetOrbitAccum, hangarBayTargetRouteTimes[hangarDesiredBay]) < 0.0002f) {
            gHangarTargetOrbitSpeed = 0.0f;
        }
    }
    firstFrame = 0;
    updateHangarVoiceLines();
    switch (hangarCameraState) {
        case 0:
            gHangarCameraOrbitAccum = 0.0f;
            hangarCameraState = 1;
            firstFrame = 1;
            gHangarSelectPending = 0;
            gHangarVoiceTimer = 0.0f;
            gHangarVoiceCraft = 0;
            gHangarCraftTextAlpha = 0.0f;
            gHangarEyeRouteIndex = 0;
            gHangarTargetRouteIndex = 1;
            gHangarEnvMapFlicker = 3.0f;
            gHangarCraftWobbleAmp = 0.5f;
            gHangarCraftRestHeight = HDAT(gHangarCurrentBayCraft)->pos.v[1];
        case 1:
            gHangarCameraOrbitAccum += gHangarDeltaTime / 3.0f;
            for (i = 0; i < 8; i++) {
                if (hangarBaytoMap1Map[i] == gHangarCurrentBayCraft) {
                    break;
                }
            }
            if (gHangarCameraOrbitAccum >= 1.0f) {
                hangarDesiredBay = i;
                hangarSettledBay = i;
                gHangarCraftTextAlpha = 1.0f;
                gHangarCameraOrbitAccum = hangarBayEyeRouteTimes[i];
                hangarCameraState = 3;
                gHangarTargetOrbitAccum = hangarBayTargetRouteTimes[i];
                break;
            }
            gHangarCraftTextAlpha = quadraticEaseInOut(gHangarCameraOrbitAccum);
            evalCubicSplineAtTime(&gHangarCamRoutes[gHangarTargetRouteIndex], hangarBayTargetRouteTimes[i], gHangarCameraTarget);
            gHangarCameraTarget[0] += gHangarCamRoutes[gHangarTargetRouteIndex].pos->v[0];
            gHangarCameraTarget[1] += gHangarCamRoutes[gHangarTargetRouteIndex].pos->v[1];
            gHangarCameraTarget[2] += gHangarCamRoutes[gHangarTargetRouteIndex].pos->v[2];
            evalCubicSplineAtTime(&gHangarCamRoutes[gHangarEyeRouteIndex], hangarBayEyeRouteTimes[i], gHangarCameraEye);
            gHangarCameraEye[0] += gHangarCamRoutes[gHangarEyeRouteIndex].pos->v[0];
            gHangarCameraEye[1] += gHangarCamRoutes[gHangarEyeRouteIndex].pos->v[1];
            gHangarCameraEye[2] += gHangarCamRoutes[gHangarEyeRouteIndex].pos->v[2];
            if (hangarCameraState != 3) {
                lerpVec3(gHangarCameraEye, gHangarCamStartPositions[gHangarCurrentBayCraft - 1].v,
                         gHangarCameraEye, quadraticEaseInOut(gHangarCameraOrbitAccum));
            }
            break;
        case 2:
            gHangarCameraOrbitAccum += gHangarCameraOrbitSpeed * gHangarDeltaTime;
            gHangarTargetOrbitAccum += gHangarTargetOrbitSpeed * gHangarDeltaTime;
            if (gHangarCameraOrbitAccum < 0.0f) {
                gHangarCameraOrbitAccum += 1.0f;
            }
            if (gHangarCameraOrbitAccum >= 1.0f) {
                gHangarCameraOrbitAccum -= 1.0f;
            }
            if (gHangarTargetOrbitAccum < 0.0f) {
                gHangarTargetOrbitAccum += 1.0f;
            }
            if (gHangarTargetOrbitAccum >= 1.0f) {
                gHangarTargetOrbitAccum -= 1.0f;
            }
            evalCubicSplineAtTime(&gHangarCamRoutes[gHangarTargetRouteIndex], gHangarTargetOrbitAccum, gHangarCameraTarget);
            gHangarCameraTarget[0] += gHangarCamRoutes[gHangarTargetRouteIndex].pos->v[0];
            gHangarCameraTarget[1] += gHangarCamRoutes[gHangarTargetRouteIndex].pos->v[1];
            gHangarCameraTarget[2] += gHangarCamRoutes[gHangarTargetRouteIndex].pos->v[2];
            evalCubicSplineAtTime(&gHangarCamRoutes[gHangarEyeRouteIndex], gHangarCameraOrbitAccum, gHangarCameraEye);
            gHangarCameraEye[0] += gHangarCamRoutes[gHangarEyeRouteIndex].pos->v[0];
            gHangarCameraEye[1] += gHangarCamRoutes[gHangarEyeRouteIndex].pos->v[1];
            gHangarCameraEye[2] += gHangarCamRoutes[gHangarEyeRouteIndex].pos->v[2];
        case 3:
            gHangarWeaponTextAlpha += (hangarMap1ToCraftIdMap[gHangarCurrentBayCraft] == 8) ? gHangarDeltaTime * -1.0f : gHangarDeltaTime;
            if (gHangarWeaponTextAlpha > 1.0f) {
                gHangarWeaponTextAlpha = 1.0f;
            }
            if (gHangarWeaponTextAlpha < 0.0f) {
                gHangarWeaponTextAlpha = 0.0f;
            }
            if ((hangarCameraState == 3) && (gHangarSelectPending != 0)) {
                goto startSelect;
            }
            if (gHangarSelectPending != 0) {
                break;
            }
            if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x9000) {
                if (!(gHangarAvailableCraftFlags & (1 << hangarBaytoCraftNameMap[hangarDesiredBay]))) {
                    sndFXStart(0x19, 0x5F, 0x40);
                } else if (hangarCameraState == 3) {
                select:
                    sndFXStart(0x18, 0x5F, 0x40);
                startSelect:
                    beginHangarCameraBlend((struct UnkCraftVec3Words *)gHangarCameraEye, (struct UnkCraftVec3Words *)gHangarCameraTarget);
                    gHangarLaunchProgress = 0.0f;
                    setMeshInstanceFlags((struct MeshInstance *)HBAY(gHangarXwingBayIndex).model, NULL, 0x10000000, 0x20000000);
                    hangarCameraState = 5;
                    if (gHangarVoiceLine != NULL) {
                        requestVoiceLineFadeOut(gHangarVoiceLine);
                    }
                    gHangarLaunchSongCmd.handle = gHangarSongHandle;
                    gHangarLaunchSongCmd.song = findLoadedSongFile(4);
                    sndSeqCrossFade((struct SongCmd *)&gHangarLaunchSongCmd, &gHangarLaunchSongHandle);
                    if (gGameSettings.musicVolume >= 0x6F) {
                        sndFXKeyOff(gHangarAmbienceVoice);
                    }
                    for (i = 1; i < 9; i++) {
                        if ((HBAY(i).hasEmitter != 0) && (i != gHangarCurrentBayCraft)) {
                            sndRemoveEmitter((struct SndEmitter *)HBAY(i).audio);
                        }
                    }
                } else {
                    sndFXStart(0x18, 0x5F, 0x40);
                    gHangarSelectPending = 1;
                }
            }
            if (gHangarSelectPending != 0) {
                break;
            }
            if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x800200) {
                do {
                    hangarDesiredBay = (hangarDesiredBay == 6) ? 0 : hangarDesiredBay + 1;
                } while (((hangarBaytoCraftNameMap[hangarDesiredBay] == 5) && !hangarMilleniumFalconAvailable) ||
                         ((hangarBaytoCraftNameMap[hangarDesiredBay] == 8) && !hangarNabooStarfighterAvailable));
                goto moveSound;
            } else if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x400100) {
                do {
                    hangarDesiredBay = (hangarDesiredBay == 0) ? 6 : hangarDesiredBay - 1;
                } while (((hangarBaytoCraftNameMap[hangarDesiredBay] == 5) && !hangarMilleniumFalconAvailable) ||
                         ((hangarBaytoCraftNameMap[hangarDesiredBay] == 8) && !hangarNabooStarfighterAvailable));
            moveSound:
                sndFXStart(0x17, 0x64, 0x40);
            setState2:
                hangarCameraState = 2;
                gHangarVoiceTimer = 0.0f;
                crossFadeToText((struct TextCrossFade *)gHangarCraftNameText,
                                                getGameOrFrontText(hangarBaytoCraftNameMap[hangarDesiredBay] + 0x18));
            } else if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x200800) {
                if ((hangarBaytoCraftNameMap[hangarSettledBay] == 5) && hangarTieInterceptorAvailable) {
                    V3(gHangarTieReturnEye) = V3(gHangarCameraEye);
                    V3(gHangarTieReturnTarget) = V3(gHangarCameraTarget);
                    gHangarTieReturnBay = hangarSettledBay;
                    evalCubicSplineAtTime(&gHangarCamRoutes[4], 0.0f, gHangarTieEye);
                    gHangarTieEye[0] += gHangarCamRoutes[4].pos->v[0];
                    gHangarTieEye[1] += gHangarCamRoutes[4].pos->v[1];
                    gHangarTieEye[2] += gHangarCamRoutes[4].pos->v[2];
                    evalCubicSplineAtTime(&gHangarCamRoutes[5], 0.0f, gHangarTieTarget);
                    gHangarTieTarget[0] += gHangarCamRoutes[5].pos->v[0];
                    gHangarTieTarget[1] += gHangarCamRoutes[5].pos->v[1];
                    gHangarTieTarget[2] += gHangarCamRoutes[5].pos->v[2];
                    sndFXStart(0x17, 0x64, 0x40);
                    hangarDesiredBay = 7;
                    hangarSettledBay = 7;
                    gHangarTieRouteTime = 0.0f;
                    gHangarTieRouteDir = 1.0f;
                    beginHangarCameraBlend((struct UnkCraftVec3Words *)gHangarCameraEye, (struct UnkCraftVec3Words *)gHangarCameraTarget);
                    if (gHangarVoiceLine != NULL) {
                        gHangarVoiceCraft = hangarBaytoMap1Map[6];
                        requestVoiceLineFadeOut(gHangarVoiceLine);
                    }
                    hangarCameraState = 4;
                    gHangarVoiceTimer = 9.0f;
                }
            }
            break;
        case 4:
            back = 0;
            if ((gHangarTieRouteDir < 0.0f) && (gHangarTieRouteTime == 0.0f)) {
                back = 1;
            }
            if ((u8)tickEasedCameraKeyframeBlend(!back ? gHangarTieEye : gHangarTieReturnEye,
                                                 !back ? gHangarTieTarget : gHangarTieReturnTarget,
                                                 gHangarDeltaTime * 3.5f)) {
                f32 e = quadraticEaseInOut(gHangarTieRouteTime); // block-local (set once): orders mov.s $f20 after move a0,s1
                evalCubicSplineAtTime(&gHangarCamRoutes[4], e, gHangarTieEye);
                gHangarTieEye[0] += gHangarCamRoutes[4].pos->v[0];
                gHangarTieEye[1] += gHangarCamRoutes[4].pos->v[1];
                gHangarTieEye[2] += gHangarCamRoutes[4].pos->v[2];
                evalCubicSplineAtTime(&gHangarCamRoutes[5], e, gHangarTieTarget);
                gHangarTieTarget[0] += gHangarCamRoutes[5].pos->v[0];
                gHangarTieTarget[1] += gHangarCamRoutes[5].pos->v[1];
                gHangarTieTarget[2] += gHangarCamRoutes[5].pos->v[2];
                if (gHangarTieRouteDir > 0.0f) {
                    if (gHangarTieRouteTime < 1.0f) {
                        gHangarTieRouteTime += gHangarDeltaTime / 5.0f;
                        if (gHangarTieRouteTime > 1.0f) {
                            gHangarTieRouteTime = 1.0f;
                            crossFadeToText((struct TextCrossFade *)gHangarCraftNameText, getGameOrFrontText(0x1E));
                            gHangarCurrentBayCraft = 7;
                            gHangarCraftRestHeight = HDAT(7)->pos.v[1];
                            gHangarVoiceTimer = 4.0f;
                        }
                    } else if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x9000) {
                        goto select;
                    } else if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x100400) {
                        sndFXStart(0x17, 0x64, 0x40);
                        gHangarTieRouteDir = -1.0f;
                    }
                } else if (gHangarTieRouteTime == 0.0f) {
                    hangarDesiredBay = gHangarTieReturnBay;
                    hangarSettledBay = gHangarTieReturnBay;
                    goto setState2;
                } else {
                    gHangarTieRouteTime -= gHangarDeltaTime / 5.0f;
                    if (gHangarTieRouteTime < 0.0f) {
                        gHangarTieRouteTime = 0.0f;
                        beginHangarCameraBlend((struct UnkCraftVec3Words *)gHangarCameraEye, (struct UnkCraftVec3Words *)gHangarCameraTarget);
                    }
                }
            }
            break;
        case 5:
            if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x9000) {
            launch:
                if (!isScreenFadeActive()) {
                    gHangarSelectionResult = hangarMap1ToCraftIdMap[gHangarCurrentBayCraft];
                    startScreenFade(gHangarUiElementTable, &gHangarView, 24.0f);
                    sndSeqVolume(0, 0x15E, gHangarLaunchSongHandle, 1);
                    sndVolume(0, 0x15E, 0xFE);
                    hangarCameraState = 8;
                    break;
                }
            }
            if (gHangarCraftTextAlpha > 0.0f) {
                gHangarCraftTextAlpha -= gHangarDeltaTime * 200.0f / 255.0f;
                if (gHangarCraftTextAlpha <= 0.0f) {
                    gHangarCraftTextAlpha = 0.0f;
                }
            }
            if (hangarMap1ToCraftIdMap[gHangarCurrentBayCraft] == 6) {
                lerpVec3(gHangarWatchEyePos, gHangarCamWatchPositions[gHangarCurrentBayCraft - 1].v, gHangarCamWatchPositions[8].v,
                         quadraticEaseInOut(HBAY(gHangarCurrentBayCraft).timer / HBAY(gHangarCurrentBayCraft).period));
            } else {
                V3(gHangarWatchEyePos) = gHangarCamWatchPositions[gHangarCurrentBayCraft - 1];
            }
            tickEasedCameraKeyframeBlend(gHangarWatchEyePos, HBAY(gHangarCurrentBayCraft).pos.v, gHangarDeltaTime);
            gHangarLaunchProgress += gHangarDeltaTime / 3.4953814f;
            if (gHangarLaunchProgress > 1.0f) {
                gHangarLaunchProgress = 1.0f;
            }
            if (HDAT(gHangarCurrentBayCraft)->pos.v[1] != 26.0f) {
                HDAT(gHangarCurrentBayCraft)->pos.v[1] =
                    quadraticEaseInOut(1.0f - gHangarLaunchProgress) * (gHangarCraftRestHeight - 26.0f) + 26.0f;
                HBAY(gHangarCurrentBayCraft).soundId = gHangarLaunchProgress * 12032.0f + 256.0f;
            }
            if (HBAY(gHangarCurrentBayCraft).timer < HBAY(gHangarCurrentBayCraft).period) {
                if (HDAT(gHangarCurrentBayCraft)->pos.v[1] < 26.5f) {
                    HBAY(gHangarCurrentBayCraft).timer += gHangarDeltaTime * 4.5f;
                }
                t = HBAY(gHangarCurrentBayCraft).timer / HBAY(gHangarCurrentBayCraft).period;
                t = (t > 1.0f) ? 1.0f : quadraticEaseInOut(t);
                {
                    struct HangarBayDescriptor *d = &HBAY(gHangarCurrentBayCraft);
                    placeOnSplineWithOrientation(d->anchor, d->datItem + 0x10, &d->pos, d->rot.v, d->rollGain, d->scale, t);
                }
                if (t == 1.0f) {
                    u8 *tbl;
                    u8 *lp;
                    struct HangarCamRoute *rb;
                    struct HangarBayDescriptor *d;
                    struct HangarCamRoute *r;
                    s32 k;
                    gHangarLaunchProgress = 0.0f;
                    tbl = hangarLevelPlanetSide;
                    lp = &tbl[level];
                    // Integer address arithmetic (not &HBAY(...)): it puts the scaled index first in the
                    // addu, as in the target.
                    d = (struct HangarBayDescriptor *)(gHangarCurrentBayCraft * sizeof(struct HangarBayDescriptor) + (u32)gHangarBayDescriptorArrayPtr);
                    rb = gHangarCamRoutes;
                    k = *lp + 2;
                    r = &rb[k];
                    hangarCopyVec3(d->anchor, r->anchor);
                    HDAT(gHangarCurrentBayCraft)->pos = *r->pos;
                    V3(gHangarLaunchStartPos) = HBAY(gHangarCurrentBayCraft).pos;
                    V3(gHangarLaunchStartRot) = HBAY(gHangarCurrentBayCraft).rot;
                    if (gHangarLaunchStartRot[1] < -180.0f) {
                        gHangarLaunchStartRot[1] += 360.0f;
                    }
                    if (gHangarLaunchStartRot[1] > 180.0f) {
                        gHangarLaunchStartRot[1] -= 360.0f;
                    }
                    hangarCameraState = 6;
                }
            }
            break;
        case 6:
            if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x9000) {
                goto launch;
            }
            gHangarLaunchProgress += gHangarDeltaTime * hangarCraftLaunchRates[gHangarCurrentBayCraft - 1];
            if (gHangarLaunchProgress > 1.0f) {
                gHangarLaunchProgress = 1.0f;
            }
            setupActorAnchorTransformType1(HBAY(gHangarCurrentBayCraft).anchor, HBAY(gHangarCurrentBayCraft).datItem + 0x10, &pos,
                                           (struct UnkAnchorTransform *)&rot, 0.0f);
            lerpVec3(HBAY(gHangarCurrentBayCraft).pos.v, gHangarLaunchStartPos, pos.v, quadraticEaseInOut(gHangarLaunchProgress));
            lerpVec3(HBAY(gHangarCurrentBayCraft).rot.v, gHangarLaunchStartRot, rot.v, quadraticEaseInOut(gHangarLaunchProgress));
            if (gHangarLaunchProgress == 1.0f) {
                gHangarLaunchProgress = 0.0f;
                hangarCameraState = 7;
            }
            V3(gHangarCameraTarget) = HBAY(gHangarCurrentBayCraft).pos;
            break;
        case 7:
            if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0x9000) {
                goto launch;
            }
            gHangarLaunchProgress += gHangarDeltaTime / 4.2129f;
            if (gHangarLaunchProgress > 1.0f) {
                gHangarLaunchProgress = 1.0f;
            }
            if ((gHangarLaunchProgress > 0.95f) && !isScreenFadeActive()) {
                gHangarSelectionResult = hangarMap1ToCraftIdMap[gHangarCurrentBayCraft];
                startScreenFade(gHangarUiElementTable, &gHangarView, 24.0f);
                sndSeqVolume(0, 0x190, gHangarLaunchSongHandle, 1);
                sndVolume(0, 0x190, 0xFE);
            }
            if (gHangarCraftWobbleAmp < 3.0f) {
                gHangarCraftWobbleAmp += gHangarDeltaTime / 3.0f;
            }
            gHangarEnvMapFlicker = 8.0f;
            gHangarCameraEye[0] = gHangarWatchEyePos[0];
            gHangarCameraEye[1] = gHangarWatchEyePos[1] + quadraticEaseInOut(gHangarLaunchProgress);
            gHangarCameraEye[2] = gHangarWatchEyePos[2] + quadraticEaseInOut(gHangarLaunchProgress);
            V3(gHangarCameraTarget) = HBAY(gHangarCurrentBayCraft).pos;
            placeOnSplineWithOrientation(HBAY(gHangarCurrentBayCraft).anchor, HBAY(gHangarCurrentBayCraft).datItem + 0x10,
                                                &HBAY(gHangarCurrentBayCraft).pos, HBAY(gHangarCurrentBayCraft).rot.v,
                                                HBAY(gHangarCurrentBayCraft).rollGain, HBAY(gHangarCurrentBayCraft).scale,
                                                2.0f * quadraticEaseInOut(gHangarLaunchProgress * 0.5f));
            break;
        case 8:
            break;
    }
    diff.v[0] = gHangarCameraTarget[0] - gHangarCameraEye[0];
    diff.v[1] = gHangarCameraTarget[1] - gHangarCameraEye[1];
    diff.v[2] = gHangarCameraTarget[2] - gHangarCameraEye[2];
    dir = diff;
    dir.v[1] = 0.0f;
    prevYaw = gHangarCameraAngles[1];
    normalize_vector(dir.v);
    if ((dir.v[0] < 0.0f) && (dir.v[2] < 0.0f)) {
        gHangarCameraAngles[1] = fabsfAsm(asinfApprox(-dir.v[0]) * 57.29578f) - 180.0f;
    }
    if ((dir.v[0] >= 0.0f) && (dir.v[2] < 0.0f)) {
        gHangarCameraAngles[1] = -fabsfAsm(asinfApprox(dir.v[0]) * 57.29578f) - 180.0f;
    }
    if ((dir.v[0] < 0.0f) && (dir.v[2] >= 0.0f)) {
        gHangarCameraAngles[1] = -fabsfAsm(asinfApprox(-dir.v[0]) * 57.29578f);
    }
    if ((dir.v[0] >= 0.0f) && (dir.v[2] >= 0.0f)) {
        gHangarCameraAngles[1] = fabsfAsm(asinfApprox(dir.v[0]) * 57.29578f);
    }
    if (gHangarCameraAngles[1] < 0.0f) {
        gHangarCameraAngles[1] += 360.0f;
    }
    buildRotationMatrixY(rotY, -gHangarCameraAngles[1]);
    transformVec3ByMat34(rotY, diff.v, dir.v);
    dir.v[0] = 0.0f;
    normalize_vector(dir.v);
    if ((dir.v[1] < 0.0f) && (dir.v[2] < 0.0f)) {
        gHangarCameraAngles[0] = fabsfAsm(asinfApprox(-dir.v[2]) * 57.29578f) - 270.0f;
    }
    if ((dir.v[1] >= 0.0f) && (dir.v[2] < 0.0f)) {
        gHangarCameraAngles[0] = -fabsfAsm(asinfApprox(-dir.v[2]) * 57.29578f) - 90.0f;
    }
    if ((dir.v[1] < 0.0f) && (dir.v[2] >= 0.0f)) {
        gHangarCameraAngles[0] = -fabsfAsm(asinfApprox(dir.v[2]) * 57.29578f) - 270.0f;
    }
    if ((dir.v[1] >= 0.0f) && (dir.v[2] >= 0.0f)) {
        gHangarCameraAngles[0] = fabsfAsm(asinfApprox(dir.v[2]) * 57.29578f) - 90.0f;
    }
    roll = gHangarCameraAngles[1] - prevYaw;
    if (roll > 180.0f) {
        roll -= 360.0f;
    }
    if (roll < -180.0f) {
        roll += 360.0f;
    }
    if (hangarCameraState != 1) {
        roll = gHangarCameraAngles[2] + roll * 0.5f;
    } else {
        roll = 0.0f;
    }
    gHangarCameraAngles[2] = firstFrame ? 0.0f : roll * 337.5f / 360.0f;
    setMat34Identity(mtx);
    rotateMat34Z(mtx, gHangarCameraAngles[2]);
    rotateMat34X(mtx, gHangarCameraAngles[0]);
    rotateMat34Y(mtx, gHangarCameraAngles[1]);
    gHangarCameraPos[0] = gHangarCameraEye[0] + sinf(gHangarElapsedFrames / 21.0f) * 0.11f;
    gHangarCameraPos[1] = gHangarCameraEye[1];
    gHangarCameraPos[2] = gHangarCameraEye[2] + sinf(gHangarElapsedFrames / 27.0f) * 0.09f;
    translateMat34(mtx, gHangarCameraPos[0], gHangarCameraPos[1], gHangarCameraPos[2]);
    gHangarListenerPos[0] = gHangarCameraPos[0];
    gHangarListenerPos[1] = gHangarCameraPos[1];
    gHangarListenerPos[2] = gHangarCameraPos[2];
    gHangarListenerFront[0] = mtx[0][2];
    gHangarListenerFront[1] = mtx[1][2];
    gHangarListenerFront[2] = mtx[2][2];
    gHangarListenerUp[0] = -mtx[0][1];
    gHangarListenerUp[1] = -mtx[1][1];
    gHangarListenerUp[2] = -mtx[2][1];
    if (gHangarListenerRegistered == 0) {
        sndAddListener(&gHangarAudioListener, gHangarListenerPos, gHangarListenerFront, gHangarListenerFront,
                                    gHangarListenerUp, 2.0f, 2.0f, 200.0f, 0, 0x7F);
        gHangarListenerRegistered = 1;
    }
    sndUpdateListener(&gHangarAudioListener, gHangarListenerPos, gHangarListenerFront, gHangarListenerFront,
                         gHangarListenerUp, 0x7F);
    mat3x3InverseInto(gHangarView.mtx, mtx);
    render = 0;
    vi = 0;
    if ((gHangarCameraOrbitSpeed == 0.0f) && (gHangarTargetOrbitSpeed == 0.0f) && (hangarCameraState == 3)) {
        vi = 1;
        if (gHangarFocusedBay != gHangarCurrentBayCraft) {
            if (hangarMap1ToCraftIdMap[gHangarCurrentBayCraft] != 0) {
                setMeshInstanceFlags((struct MeshInstance *)HBAY(gHangarCurrentBayCraft).model, NULL, 0x20000000, 0x10000000);
                releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)HBAY(gHangarCurrentBayCraft).model);
                gHangarFocusedBay = gHangarCurrentBayCraft;
            } else {
                setMeshInstanceFlags(NULL, HANGAR_HMT(HBAY(gHangarXwingBayIndex).model, "wngrot_a")->link->meshdef1,
                                           0x20000000, 0x10000000);
                setMeshInstanceFlags(NULL, HANGAR_HMT(HBAY(gHangarXwingBayIndex).model, "wngrot_b")->link->meshdef1,
                                           0x20000000, 0x10000000);
                releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)HBAY(gHangarXwingBayIndex).model);
            }
        }
    } else {
        render |= 1;
        if (gHangarFocusedBay != 0) {
            if (hangarMap1ToCraftIdMap[gHangarFocusedBay] != 0) {
                setMeshInstanceFlags((struct MeshInstance *)HBAY(gHangarFocusedBay).model, NULL, 0x10000000, 0x20000000);
                releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)HBAY(gHangarFocusedBay).model);
                gHangarFocusedBay = 0;
            } else {
                setMeshInstanceFlags(NULL, HANGAR_HMT(HBAY(gHangarXwingBayIndex).model, "wngrot_a")->link->meshdef1,
                                           0x10000000, 0x20000000);
                setMeshInstanceFlags(NULL, HANGAR_HMT(HBAY(gHangarXwingBayIndex).model, "wngrot_b")->link->meshdef1,
                                           0x10000000, 0x20000000);
                releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)HBAY(gHangarXwingBayIndex).model);
                gHangarFocusedBay = 0;
            }
        }
    }
    requestViFlagsClear(render);
    requestViFlagsSet(vi);
}

void placeOnSplineWithOrientation(void *, void *, void *, void *, f32, f32, f32);
f32 sinf(f32);

static inline void hangarSubVec3(struct HangarVec3 *out, struct HangarVec3 *a, struct HangarVec3 *b) {
    out->v[0] = a->v[0] - b->v[0];
    out->v[1] = a->v[1] - b->v[1];
    out->v[2] = a->v[2] - b->v[2];
}

#define BAY(i) gHangarBayDescriptorArrayPtr[i]

static inline void hangarUpdateBayAudio(struct HangarBayDescriptor *d) {
    hangarSubVec3(&d->vel, &d->pos, &d->prevPos);
    sndUpdateEmitter((struct SndEmitter *)d->audio, (struct SndFVector *)d->pos.v, (struct SndFVector *)d->vel.v, d->emitterVolume);
}

void updateHangarBays(void) {
    f32 period;
    f32 t;
    f32 amp;
    u32 i;

    for (i = 0; i < gHangarBayCount; i++) {
        if (BAY(i).flags.h & 2) {
            continue;
        }
        BAY(i).prevPos = BAY(i).pos;
        buildScaleMat34((void *)BAY(i).model->mtx, BAY(i).scale, BAY(i).scale, BAY(i).scale);
        period = BAY(i).period;
        if (period > 0.0f) {
            if (!(BAY(i).flags.h & 1)) {
                t = BAY(i).timer / period;
                BAY(i).timer += gHangarDeltaTime;
                if (t >= 1.0f) {
                    BAY(i).timer -= BAY(i).period;
                    t = BAY(i).timer / BAY(i).period;
                    setupActorAnchorTransformType1(BAY(i).anchor, BAY(i).datItem + 0x10, &BAY(i).pos, BAY(i).rot.v, t);
                }
                { struct HangarBayDescriptor *d1 = &gHangarBayDescriptorArrayPtr[i];
                placeOnSplineWithOrientation(d1->anchor, d1->datItem + 0x10, &d1->pos, d1->rot.v, d1->rollGain,
                                                    d1->scale, t); }
            } else {
                if (i == gHangarCurrentBayCraft) {
                    amp = gHangarCraftWobbleAmp;
                } else {
                    amp = 0.5f;
                }
                if (BAY(i).flags.h & 0x400) {
                    rotateMat34Z((void *)BAY(i).model->mtx, amp * sinf(gHangarElapsedFrames / 9.0f));
                    rotateMat34X((void *)BAY(i).model->mtx, amp * sinf(gHangarElapsedFrames / 11.0f));
                }
            }
            rotateMat34Z((void *)BAY(i).model->mtx, BAY(i).rot.v[2]);
            rotateMat34X((void *)BAY(i).model->mtx, BAY(i).rot.v[0]);
            rotateMat34Y((void *)BAY(i).model->mtx, BAY(i).rot.v[1]);
        } else {
            if (i == gHangarRoofBayIndex) {
                struct HangarBayDescriptor *d2 = &BAY(i);
                d2->pos.v[0] += 2.0f * ((d2->direction != 0) ? -gHangarDeltaTime : gHangarDeltaTime);
                if (((BAY(i).pos.v[0] < -14.0f) && (BAY(i).direction != 0)) ||
                    ((BAY(i).pos.v[0] > 14.0f) && (BAY(i).direction == 0))) {
                    BAY(i).direction = ~BAY(i).direction;
                }
            } else if ((i == gHangarTransport1BayIndex) || (i == gHangarTransport2BayIndex)) {
                BAY(i).pos.v[0] -= gHangarDeltaTime / 1.2717f;
                if (BAY(i).pos.v[0] < -50.0f) {
                    BAY(i).pos.v[0] = 50.0f;
                }
            }
            rotateMat34X((void *)BAY(i).model->mtx, BAY(i).rot.v[0]);
            rotateMat34Y((void *)BAY(i).model->mtx, BAY(i).rot.v[1]);
            rotateMat34Z((void *)BAY(i).model->mtx, BAY(i).rot.v[2]);
        }
        translateMat34((void *)BAY(i).model->mtx, BAY(i).pos.v[0], BAY(i).pos.v[1], BAY(i).pos.v[2]);
        if (BAY(i).flags.h & 1) {
            if (BAY(i).flags.h & 0x200) {
                updateCraftEnvMapAndEngineFlicker((struct AnimTexState *)BAY(i).modelInstance, gHangarCameraPos,
                                               (i == gHangarCurrentBayCraft) ? gHangarEnvMapFlicker : 3.0f);
            }
            if (BAY(i).hasEmitter != 0) {
                sndFXPitchBend(sndEmitterVoiceID((struct SndEmitterVoiceView *)BAY(i).audio), BAY(i).soundId);
                hangarUpdateBayAudio(&BAY(i));
            }
        }
        if (((i != gHangarTieInterceptorBayIndex) || hangarTieInterceptorAvailable) &&
            ((i != gHangarNabooBayIndex) || hangarNabooStarfighterAvailable) &&
            !(BAY(i).flags.h & 0x800)) {
            addHangarBayToDrawList(i);
        }
    }
}

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/hangar_scene", strMenuShadowsTM);


void zmemcpy(void *, void *, u32);

void hangarInitializeShipShadowHob(struct ShadowHob *hob, u16 texture, u8 *color) {
    s32 i;
    s32 j;
    s32 v;
    struct ShadowFace *face;
    Vec3f *vert;

    hob->meshdef1Flags = 0x02860021;
    hob->vertexCount0 = 9;
    hob->facegroupPtr = &hob->facegroupNext;
    hob->firstChild = 0;
    hob->parent = 0;
    hob->prevMeshdef0 = 0;
    hob->nextMeshdef0 = 0;
    hob->meshdef1Ptr = &hob->meshdef1Next;
    hob->twoFloat0 = 0;
    hob->meshdef1Prev = 0;
    hob->meshdef1Next = 0;
    hob->sourceMesh = 0;
    hob->someFloat = 0;
    hob->meshdef1Unk10 = 0;
    hob->vertexCount1 = 0;
    hob->vertexPtr0 = hob->verts;
    hob->vertexPtr1 = 0;
    resetMeshFrameStamp((struct meshdef1 *)&hob->meshdef1Next);
    hob->facegroupPrev = 0;
    hob->facegroupNext = 0;
    hob->faceList = hob->faces;
    hob->faceCount = 4;
    zmemcpy((u8 *)hob->faces, hangarShipShadowFaces, sizeof(hob->faces));
    v = texture << 16;
    hob->faces[3].materialWord = v;
    hob->faces[2].materialWord = v;
    hob->faces[1].materialWord = v;
    hob->faces[0].materialWord = v;
    if (texture == gCraftShadowTextureIds[5] || texture == gCraftShadowTextureIds[12]) {
        hob->faces[3].texS1 = 0x800;
        hob->faces[3].texS0 = 0x800;
        hob->faces[2].texS3 = 0x800;
        hob->faces[2].texS2 = 0x800;
        hob->faces[1].texS1 = 0x800;
        hob->faces[1].texS0 = 0x800;
        hob->faces[0].texS3 = 0x800;
        hob->faces[0].texS2 = 0x800;
        hob->faces[3].texS3 = 0x1000;
        hob->faces[3].texS2 = 0x1000;
        hob->faces[1].texS3 = 0x1000;
        hob->faces[1].texS2 = 0x1000;
    }
    face = hob->faces;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            face->col[0] = 0;
            face->col[1] = 0;
            face->col[2] = 0;
            face->col[3] = color[3];
            face++;
        }
    }
    vert = hob->vertexPtr0;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            (*vert)[0] = (j - 1) * 0.5f;
            (*vert)[1] = 0.0f;
            (*vert)[2] = (i - 1) * 0.5f;
            vert++;
        }
    }
}


void updateHangarVoiceLines(void) {

    u8 craft;
    u8 craft2;

    if (getControllerNewButtonsPressed(gHangarControllerIndex) & 0xF) {
        craft = hangarBaytoMap1Map[hangarDesiredBay];
        gHangarCraftVoicePlayed[craft - 1] = 0;
        if (gHangarVoiceLine == NULL) {
            gHangarVoiceTimer = 5.0f;
        } else if (craft != gHangarVoiceCraft) {
            requestVoiceLineFadeOut(gHangarVoiceLine);
            gHangarVoiceInterrupted = 1;
        }
    }
    if (hangarCameraState < 5) {
        gHangarVoiceTimer += gHangarDeltaTime;
        if ((gHangarVoiceTimer > 5.0f) && (gHangarVoiceTimer < 6.0f)) {
            craft2 = hangarBaytoMap1Map[hangarDesiredBay];
            if (gHangarVoiceLine == NULL) {
                if (gHangarCraftVoicePlayed[craft2 - 1] == 0) {
                    gHangarVoiceLine = mallocVoiceLineStruct(gCraftVoiceLineLists[craft2 - 1], 0.7f, 0x78);
                    gHangarCraftVoicePlayed[craft2 - 1] = 1;
                    gHangarVoiceTimer = 6.0f;
                    gHangarVoiceCraft = craft2;
                }
            }
        }
    }
}

s32 tickEasedCameraKeyframeBlend(Vec3f eyeGoal, Vec3f targetGoal, f32 dt) {
    s32 done;

    if (gHangarEyeBlendTime < 1.0f) {
        gHangarEyeBlendTime += (dt / 7.5f);
        if (gHangarEyeBlendTime > 1.0f) {
            gHangarEyeBlendTime = 1.0f;
        }
    }
    if (gHangarTargetBlendTime < 1.0f) {
        gHangarTargetBlendTime += (dt / 5.0f);
        if (gHangarTargetBlendTime >= 1.0f) {
            gHangarTargetBlendTime = 1.0f;
        }
    }
    lerpVec3(gHangarCameraEye, gHangarBlendEyeStart, eyeGoal, quadraticEaseInOut(gHangarEyeBlendTime));
    lerpVec3(gHangarCameraTarget, gHangarBlendTargetStart, targetGoal, quadraticEaseInOut(gHangarTargetBlendTime));
    done = 0;
    if ((gHangarTargetBlendTime >= 1.0f) && (gHangarEyeBlendTime >= 1.0f)) {
        done = 1;
    }
    return done;
}

struct BridgeSecWeaponTextIds {
    u16 ids[10];
};

const struct BridgeSecWeaponTextIds bridgeSecondaryWeaponTextIds = {
    { 0x0000, 0x004E, 0x0050, 0x0051, 0x0052, 0x0053, 0x004F, 0x0054, 0x0055, 0x0056 }
};
const char strMenuFmtThreeStrings[] = "%s%s%s";
// "%s%s" followed by junk bytes that sit at the end of this file's .rodata in the ROM
const struct {
    char text[5];
    u8 pad[15];
} strMenuFmtTwoStrings = {
    "%s%s", { 0x04, 0x18, 0x80, 0x00, 0x62, 0x18, 0x21, 0x00, 0x03, 0x21, 0x00, 0x00, 0x82, 0x20, 0x21 }
};


char *hangarGenerateSecondaryWeaponString(enum Level level, enum PlayerCraft craft) {
    struct BridgeSecWeaponTextIds textIds = bridgeSecondaryWeaponTextIds;
    u8 isAdvanced;
    char *prefix;
    char *advancedText;
    u8 weapon;
    u8 slot;
    u8 missileIndex;

    isAdvanced = 0;
    slot = hangarActiveSecondaryWeaponString.index;
    weapon = getSecondaryWeaponForLevelAndCraft(level, craft, gHangarControllerIndex);
    if (weapon != SECONDARY_WEAPON_NONE) {
        missileIndex = weapon - 2;
        if ((missileIndex < 2U) && (gGameSettings.unlockAndSettingsFlags[0] & GAME_SETTING_MASK(GAME_SETTINGS_ADVANCED_MISSILES))) isAdvanced = 1;
        if ((weapon == SECONDARY_WEAPON_BOMBS) && (gGameSettings.unlockAndSettingsFlags[0] & GAME_SETTING_MASK(GAME_SETTINGS_ADVANCED_BOMBS))) isAdvanced = 1;
        if ((weapon == SECONDARY_WEAPON_PROTON_TORPEDOS) && (gGameSettings.unlockAndSettingsFlags[0] & GAME_SETTING_MASK(GAME_SETTINGS_ADVANCED_TORPEDOS))) isAdvanced = 1;
        weapon = textIds.ids[weapon];
        prefix = getGameOrFrontText(0x49);
        if (isAdvanced) {
            advancedText = getGameOrFrontText(0x4B);
        } else {
            advancedText = "";
        }
        sprintf(hangarSecondaryWeaponStrings[slot], strMenuFmtThreeStrings, prefix, advancedText, getGameOrFrontText(weapon));
    } else {
        sprintf(hangarSecondaryWeaponStrings[slot], strMenuFmtTwoStrings.text, getGameOrFrontText(0x49), getGameOrFrontText(0x57));
    }
    hangarActiveSecondaryWeaponString.index++;
    hangarActiveSecondaryWeaponString.index &= 3;
    return hangarSecondaryWeaponStrings[slot];
}


void gracefulMenuShutdown(void) {
    s32 i;

    sndSilence();
    do {

    } while (!(sndIsIdle()));
    bufferArbiterProducerScanWait();
    endScreenFade(gHangarUiElementTable, &gHangarView);
    for (i = 7; i >= 0; i--) {}
    finalizeCurrentSpeechBuffer();
}

char *extractTextBeforeFmtChar(char *s) {
    s32 i = 0;
    s32 j = 1;

    while (s[j] != 0 && s[j] != '#' && s[j] != '*') {
        gExtractedNameBuffer[i++] = s[j++];
    }
    gExtractedNameBuffer[i] = 0;
    return (char *)gExtractedNameBuffer;
}

struct HmtNodeTransform {
    u8 pad00[offsetof(struct meshdef0, flags)];
    u32 flags;   /* 0x4C */
    Vec3f pivot; /* 0x50 */
    Vec3f scale; /* 0x5C */
    Vec4f rot;   /* 0x68 */
    Vec3f pos;   /* 0x78 */
};

// Same code as rotateWingNodes in cinematic_overlay/cutscene_player.c
void composeInterpolatedNodeMatrices(u8 *nodeA, u8 *nodeB, s32 xformA, s32 xformB, f32 angle) {
    f32 (*mtx)[3];
    struct HmtNodeTransform *node;
    u16 i;

    if (nodeA == NULL || nodeB == NULL) {
        return;
    }
    for (i = 0; i < 2; i++) {
        mtx = (i == 0) ? ((struct meshdef0_inner *)nodeA)->mtx : ((struct meshdef0_inner *)nodeB)->mtx;
        node = (i != 0) ? (struct HmtNodeTransform *)xformB : (struct HmtNodeTransform *)xformA;
        setMat34Identity(mtx);
        if (node->flags & 1) {
            translateMat34(mtx, -node->pivot[0], -node->pivot[1], -node->pivot[2]);
        }
        if (node->flags & 2) {
            applyScaleToMat3x4(mtx, node->scale[0], node->scale[1], node->scale[2]);
        }
        if (node->flags & 4) {
            rotateMat34ByQuat(mtx, node->rot);
        }
        rotateMat34Z(mtx, (i == 0) ? angle : -angle);
        if ((node->flags & 9) == 9) {
            translateMat34(mtx, node->pos[0] + node->pivot[0], node->pos[1] + node->pivot[1], node->pos[2] + node->pivot[2]);
        } else if ((node->flags & 9) == 8) {
            translateMat34(mtx, node->pos[0], node->pos[1], node->pos[2]);
        } else if (node->flags & 1) {
            translateMat34(mtx, node->pivot[0], node->pivot[1], node->pivot[2]);
        }
    }
}

// "pl_crafts/shadows_TM"; stays in INCLUDE_RODATA because of its odd placement in .rodata
extern char strMenuShadowsTM[];
void hangarLoadShadows(void) {
    struct material_entry material;
    struct full_image_header *file;
    struct full_image_header *image;
    s32 i;
    s32 j;

    {
        extern s32 gDataManifestSlot;
        s32 get_asset_size_extra(s32, char *);
        u32 rs64_size = get_asset_size_extra(gDataManifestSlot, strMenuShadowsTM);
        file = rs64_image_file_replace(load_asset(strMenuShadowsTM), rs64_size, &rs64_size);
    }
    for (i = 0; i < 14; i++) {
        image = file;
        // I really, really do not like this loop. Its the wrong way to solve the problem
        for (j = 0; j < i; j++) {
            image = (struct full_image_header*)(((uintptr_t)image + image->image_size + 7) & ~(uintptr_t)3);
        }
        image->ent.flags_type |= 0x2000;
        material.material_type = 1;
        gCraftShadowTextureIds[i] = registerHmtTextureInTable(&material, &image->ent, 1U);
    }
    rs_free(file);
}

void setByteAcrossEntryList(struct UnkByteList *list, u8 value) {
    struct UnkByteListEntry *entry = list->entries;
    u32 i;

    for (i = 0; i < list->count; entry++, i++) {
        entry->shadowAlpha = value;
    }
}

struct UnkCraftVec3Words {
    s32 v[3];
};

void beginHangarCameraBlend(struct UnkCraftVec3Words *eye, struct UnkCraftVec3Words *target) {
    gHangarTargetBlendTime = 0.0f;
    gHangarEyeBlendTime = 0.0f;
    *(struct UnkCraftVec3Words *)gHangarBlendEyeStart = *eye;
    *(struct UnkCraftVec3Words *)gHangarBlendTargetStart = *target;
}


void hangarSetSecondaryWeaponDisplay(u8 level, u8 craft) {
    char *str = hangarGenerateSecondaryWeaponString(level, craft);

    gHangarWeaponText = createTextCrossFade(2, str, 0x10, 1, -0x100, 0x97);
    setFontTextColor(2, 1, &hangarWhiteColor);
    setFontTextColor(2, 2, &hangarWhiteColor);
    gHangarWeaponTextCraft = craft;
}


void hangarUpdateSecWeaponIfChanged(u8 level, u8 craft, f32 dt) {
    if (craft != gHangarWeaponTextCraft) {
        crossFadeToText(gHangarWeaponText, hangarGenerateSecondaryWeaponString(level, craft));
        gHangarWeaponTextCraft = craft;
    }
    updateTextCrossFade(gHangarWeaponText, gHangarCraftTextAlpha, dt);
}

INCLUDE_ASM("asm/nonmatchings/menu_overlay/hangar_scene", fake_func_800AEC54);
