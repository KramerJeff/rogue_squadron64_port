// The bridge level select screen. A 3D "frontend/bridge"
// scene with a hologram of the level picture, the level name between arrows with its medal, the blueprints of
// the crafts the level allows (green unlocked, red locked), a typewriter briefing with its voice line, and lights.
// State: bridgeMenuState / bridgeTransitionState and the bridge* globals; BridgeLight / BridgeRenderCtxFull mirror
// display_list_builder's SceneLight / CameraSetup. Entry points: initLevelSelectScreen, tickLevelSelectScreen
// (returns 0xFFFFFF while running, the level, or 0xFFFFFE on cancel), shutdownLevelSelectScreen.
#include <stddef.h>
#include <stdint.h>
#include "rs64_native.h"
#include "common.h"
#include "common_types.h"

#include "PR/os.h"

#include "game_settings.h"
#include "hud.h"
#include "mission_state.h"
#include "textures.h"

#include "main/main_heap.h"
#include "main/string_utils.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/texture_loader.h"
#include "main/asset_subchunk_loading.h"
#include "main/text_files.h"
#include "main/font_and_player_anim.h"
#include "main/controller_si_polling.h"
#include "main/controller_input.h"
#include "main/video_scheduler.h"
#include "main/lookup_tables_asset_load.h"
#include "main/model_projection_helpers.h"
#include "main/speech_playback.h"
#include "main/musyx_synth.h"
#include "menu_overlay/bridge_level_select.h"
#include "menu_overlay/format_text_elements.h"
#include "menu_overlay/menu_init_and_unlocks.h"
#include "main/random_numbers.h"
#include "menu_overlay/menu_voice_lines.h"
#include "main/mesh_objects.h"
#include "main/display_list_builder.h"
#include "main/snd_file_parsing.h"
#include "main/song_sequencer.h"
#include "main/audio_listener_snd_load.h"
#include "main/dat_file_loading.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/grid_cell_cache.h"


struct rgba bridgeYellowColor = {
    0xE1, 0xAF, 0x00, 0xFF
};
struct rgba bridgeWhiteColor = {
    0xD7, 0xD8, 0xD7, 0xFF
};
struct rgba bridgeGreenColor = {
    0x91, 0xFF, 0x91, 0x00
};
struct rgba bridgeRedColor = {
    0xFF, 0x6E, 0x6E, 0x00
};

s32 bridgeTypingSfxHandle = -1;

f32 bridgeShipBlueprintWidthScales[9] = {
    1.0f, 1.0f, 0.9f,
    1.1f, 0.9f, 1.1f,
    0.9f, 1.0f, 1.0f,
};
f32 bridgeShipBlueprintHeightScales[9] = {
    1.0f, 1.0f, 0.9f,
    0.9f, 0.9f, 1.1f,
    0.7f, 0.9f, 1.0f,
};

struct xy_offset bridgeShipBlueprintScreenPositions[8][8] = {
    {{   0, -16}, {  0,   0}, {   0,   0}, {   0,   0}, {   0,  0}, {  0,  0}, {  0,  0}, {  0,  0}},
    {{   0, -64}, {  0,  64}, {   0,   0}, {   0,   0}, {   0,  0}, {  0,  0}, {  0,  0}, {  0,  0}},
    {{   0, -64}, {-64,  64}, {  64,  64}, {   0,   0}, {   0,  0}, {  0,  0}, {  0,  0}, {  0,  0}},
    {{ -64, -64}, { 64, -64}, { -64,  64}, {  64,  64}, {   0,  0}, {  0,  0}, {  0,  0}, {  0,  0}},
    {{ -64, -64}, { 64, -64}, {-128,  64}, {   0,  64}, { 128, 64}, {  0,  0}, {  0,  0}, {  0,  0}},
    {{-128, -64}, {  0, -64}, { 128, -64}, {-128,  64}, {   0, 64}, {128, 64}, {  0,  0}, {  0,  0}},
    {{-128, -64}, {  0, -64}, { 128, -64}, {-192,  64}, { -64, 64}, { 64, 64}, {192, 64}, {  0,  0}},
    {{-192, -64}, {-64, -64}, {  64, -64}, { 192, -64}, {-192, 64}, {-64, 64}, { 64, 64}, {192, 64}},
};

// DO NOT DELTE ME I AM REQUIRED FOR MATCHING
u32 data_pad_115E00 = 0x27C30020;

// Local externs / prototypes for functions decompiled below
u32 getControllerNewButtonsPressed(u8);
void playExitSoundAndToggleScreenMeshes(void);
struct MeshListNode {
    struct MeshListNode *next;
    struct MeshListNode *prev;
};

struct MeshListObj {
    u8 pad00[offsetof(struct MeshInstance, meshdef0)];
    struct MeshListNode node;
};

struct BridgeRenderCtx {
    struct MeshListNode *head;
    void *lights;
    void *late;
};

#define gBridgeRenderCtx (*(struct BridgeRenderCtx *) bridgeCameraSetup)

void handleLevelSelectInput(void);
void updateBridgeHologram(f32);
void updateBridgeBlueLightHobs(void);
void updateLevelArrowsAndMedals(u8, u8, f32);
void tickBriefingVoiceLine(f32);
void updateBriefingTextAndVoice(f32);
void tickBridgeHologramFade(void);
void handleLevelSelectBackButton(void);

struct BridgeLight {
    struct BridgeLight *next; /* 0x00 */
    struct BridgeLight *prev; /* 0x04 */
    u8 type;                  /* 0x08 */
    Vec3f pos;                /* 0x0C */
    f32 dirX;                 /* 0x18 */
    f32 dirY;                 /* 0x1C */
    f32 dirZ;                 /* 0x20 */
    Vec3f color;              /* 0x24 */
    f32 range;                /* 0x30 */
    f32 coneAngle;            /* 0x34 */
    u8 pad38[0x20];
}; // size = 0x58

struct BridgeVec3 {
    f32 v[3];
};

struct BridgeDatItem {
    u8 pad00[0x10];
    struct BridgeVec3 pos; /* 0x10 */
    u8 rot[0xC];          /* 0x1C */
    f32 scale;             /* 0x28 */
};

struct BridgeSceneEntry {
    char *name;                 /* 0x00 */
    struct MeshInstance *mesh; /* 0x04 */
    struct BridgeDatItem *dat;  /* 0x08 */
    struct BridgeVec3 pos;      /* 0x0C */
    void *datRot;               /* 0x18 */
    f32 scale;                  /* 0x1C */
}; // size = 0x20

struct BridgeRenderCtxFull {
    struct MeshListNode *head;  /* 0x00 */
    struct BridgeLight *lights; /* 0x04 */
    void *late;                 /* 0x08 */
    void *early;                /* 0x0C */
    s32 width;                  /* 0x10 */
    s32 height;                 /* 0x14 */
    s32 centerX;                 /* 0x18 */
    s32 centerY;                 /* 0x1C */
    f32 fov;                    /* 0x20 */
    f32 nearPlane;                 /* 0x24 */
    f32 farPlane;                 /* 0x28 */
    Mat4x3 mtx;                 /* 0x2C */
}; // size = 0x5C

extern OSId gMainLoopWorkerId;
char *extractTextBeforeFmtChar(char *);

#define gBridgeRenderCtxFull (*(struct BridgeRenderCtxFull *) bridgeCameraSetup)
#define gBridgeScenes bridgeSceneObjects

char bridgeLevelImageName[0x28];
u8 bridgeIntroPending;
u8 bridgeLevelConfirmed;
u8 bridgeSkipLevelImageLoad;
u8 bridgeBriefingTextShown;
u8 bridgeBriefingTextClosing;
u8 bridgeBriefingReopenRequest;
u8 bridgeBackRequested;
u8 bridgeBriefingVoiceStarted;
s8 bridgeHologramFadeDir;
u8 bridgeMenuDesiredLevel;
u8 bridgeMenuDisplayLevel;
u8 bridgeMenuPreviousLevel;
u8 bridgeMenuState;
u8 bridgeTransitionState;
u8 D_menu_overlay_800CDAC6;
u8 bridgeCraftViewActive;
u8 bridgeControllerIndex;
s32 bridgeSelectResult;
u32 bridgeUnlockedLevelMask;
f32 bridgeCameraY;
f32 bridgeCameraZ;
f32 bridgeCameraPitch;
f32 bridgeRotationAngle;
f32 bridgeLight3PosY;
f32 bridgeStateTimer;
f32 bridgeCameraBobAmount;
f32 bridgeHologramVisibility;
f32 D_menu_overlay_800CDAF4;
f32 bridgeDisplayFlickerTimer;
f32 bridgeTextAlpha;
f32 bridgeTransitionProgress;
f32 bridgeHologramBrightness;
f32 bridgeLevelImageFade;
f32 bridgeVoiceDelayTimer;
f32 bridgeRotationVelocityMultiplier;
f32 bridgeAnimClock;
f32 bridgeGlowClock;
struct BridgeLight bridgeLights[4];
u8 bridgeCameraSetup[sizeof(struct BridgeRenderCtxFull)] __attribute__((aligned(8)));
struct UiLookupTable *bridgeUiList;
s32 bridgeMusicHandle;
s32 bridgeInitSfxHandle;
void *bridgeDatFilePointer;
s32 D_menu_overlay_800CDCEC;
struct BridgeSceneEntry bridgeSceneObjects[4];
struct TextureContext *bridgeLevelImageText;
struct ui_element *bridgeLevelImage;
struct ui_element *bridgeLevelImageGhost;
s32 D_menu_overlay_800CDD7C;
struct ui_element bridgeLevelImageGhostElem;
struct ui_element bridgeShipBlueprints[9];
u16 bridgeShipBlueprintTextureIds[16];
struct xy_offset bridgeShipBlueprintBasePositions[9];
void *bridgeLevelNameText;
void *bridgePromptText;
void *bridgeBriefingText;
void *bridgeBriefingVoiceLine;
u8 D_menu_overlay_800CDFB8[8];
struct bridge_mini_hob bridgeBlueLightHobs[7];
f32 bridgeLevelArrowsAlpha;
f32 bridgeLevelArrowsFadeRate;

void initLevelSelectScreen(s32 controllerIndex, s32 startLevelMask, s32 unlockedLevelMask) {
    char buf[0x28];
    struct BridgeLight *light;
    struct BridgeSceneEntry *scene;
    struct BridgeDatItem *dat;
    struct ui_element *elem;
    struct ui_element *copy;
    f32 one;
    u32 i;

    bridgeUnlockedLevelMask = unlockedLevelMask;
    if (!(startLevelMask & unlockedLevelMask)) {
        startLevelMask = 1;
    }
    bridgeMenuDesiredLevel = 0xFF;
    for (i = 0; i < 19; i++) {
        if (startLevelMask & (1 << i)) {
            bridgeMenuPreviousLevel = bridgeMenuDisplayLevel = bridgeMenuDesiredLevel = i;
            break;
        }
    }
    one = 1.0f;
    bridgeCraftViewActive = 0;
    bridgeSelectResult = 0xFFFFFF;
    bridgeBriefingTextShown = 0;
    bridgeBriefingTextClosing = 0;
    bridgeHologramFadeDir = 0;
    bridgeBackRequested = 0;
    bridgeLevelArrowsAlpha = 0.0f;
    bridgeLevelArrowsFadeRate = 0.0f;
    bridgeHologramBrightness = one;
    bridgeVoiceDelayTimer = 2.0f;
    initSpeechSubsystem(0, gGameSettings.speechVolume);
    bridgeBriefingVoiceLine = NULL;
    bridgeBriefingVoiceStarted = 0;
    pushSndGroup(3);
    loadSongFileById(gMainLoopWorkerId, 5);
    sndVolume(0x74, 0, 0xFD);
    sndVolume(0x7F, 0, 0xFE);
    bridgeMusicHandle = sndSeqPlay(3, 5, findLoadedSongFile(5), 0);
    bridgeInitSfxHandle = sndFXStart(0x2B, 0x3C, 0x40);
    bridgeControllerIndex = controllerIndex;
    gFrameCounter = 0;
    gBridgeRenderCtxFull.lights = bridgeLights;
    gBridgeRenderCtxFull.width = 0x200;
    gBridgeRenderCtxFull.height = 0x154;
    gBridgeRenderCtxFull.centerX = 0x100;
    gBridgeRenderCtxFull.centerY = 0xAA;
    gBridgeRenderCtxFull.late = NULL;
    gBridgeRenderCtxFull.early = 0;
    bridgeAnimClock = bridgeGlowClock = 0.0f;
    gBridgeRenderCtxFull.fov = 45.0f;
    gBridgeRenderCtxFull.nearPlane = 0.1171875f;
    gBridgeRenderCtxFull.farPlane = 97.65625f;
    setMat34Identity(gBridgeRenderCtxFull.mtx);
    setClearEnabled(1);
    setClearDepth(1);
    setClearColorEnabled(0);
    bridgeUiList = allocateSlotTable(0x40);
    for (i = 0; i < 4; i++) {
        light = &bridgeLights[i];
        if (i != 0) {
            light->prev = &bridgeLights[i - 1];
        } else {
            light->prev = NULL;
        }
        if (i < 3) {
            light->next = &bridgeLights[i + 1];
        } else {
            light->next = NULL;
        }
        light->type = 1;
        light->pos[0] = 0.0f;
        light->pos[1] = 0.0f;
        light->pos[2] = 0.0f;
        light->dirX = 0.0f;
        light->dirY = one;
        light->dirZ = 0.0f;
        light->color[0] = 0.3f;
        light->color[1] = 0.3f;
        light->color[2] = 0.3f;
        light->range = 0.0f;
        light->coneAngle = one;
    }
    bridgeLights[1].type = 0;
    bridgeLights[2].type = 2;
    bridgeLights[2].pos[0] = 0.0f;
    bridgeLights[2].pos[2] = 0.0f;
    bridgeLights[3].type = 2;
    bridgeLights[3].pos[0] = 0.0f;
    bridgeLights[3].pos[1] = 0.0f;
    bridgeLights[3].pos[2] = 0.0f;
    bridgeLights[1].color[0] = 0.1f;
    bridgeLights[1].color[1] = 0.1f;
    bridgeLights[1].color[2] = 0.1f;
    bridgeLights[2].color[0] = 1.0f;
    bridgeLights[2].color[1] = 1.0f;
    bridgeLights[2].color[2] = 1.8f;
    bridgeLights[2].pos[1] = -8.0f;
    bridgeLights[2].range = 55.0f;
    bridgeLights[3].color[0] = 0.8f;
    bridgeLights[3].color[1] = 0.8f;
    bridgeLights[3].color[2] = 0.8f;
    bridgeLights[3].range = 250.0f;
    bridgeDatFilePointer = loadDatFile("frontend/bridge");
    gBridgeScenes[0].name = "+bridge";
    gBridgeScenes[1].name = "-console";
    gBridgeScenes[2].name = "-steps";
    gBridgeScenes[3].name = "-lights";
    initMeshObjectTables();
    load_hmt_and_hob("frontend/bridge/bridge", NULL, 0, 0);
    for (i = 0; i < 4; i++) {
        scene = &gBridgeScenes[i];
        scene->mesh = instantiateHobObjectByName((char *)extractTextBeforeFmtChar(scene->name));
        setMat34Identity(scene->mesh->meshdef0[0].mtx);
        setMeshInstanceFlags(scene->mesh, NULL, 0x14800000, 0);
        dat = getDatItemByName(bridgeDatFilePointer, scene->name + 1);
        scene->dat = dat;
        scene->pos = dat->pos;
        scene->datRot = dat->rot;
        scene->scale = dat->scale;
    }
    setMeshInstanceFlags(gBridgeScenes[0].mesh, NULL, 0x40000, 0);
    loadFontIcons(0);
    loadFont((u32) bridgeUiList, 0, 10, 0x80);
    loadFont((u32) bridgeUiList, 2, 2, 0x80);
    loadFont((u32) bridgeUiList, 6, 1, 0x200);
    setTextLayout(2, 0x200, 0);
    insertFontTextElements(0, 10);
    insertFontTextElements(2, 10);
    insertFontTextElements(6, 20);
    setFontTextColor(0, 0, &bridgeWhiteColor);
    setFontTextColor(0, 1, &bridgeWhiteColor);
    setFontTextColor(0, 2, &bridgeYellowColor);
    setFontTextColor(0, 3, &bridgeYellowColor);
    ((void (*)(u8, u8)) printLevelSelectUpgradeText)(0, 0);
    bridgeLevelNameText = createTextCrossFade(0, getGameOrFrontText(bridgeMenuDesiredLevel), 0x10, 0, -0x100, 0x75);
    bridgePromptText = createTextCrossFade(0, getGameOrFrontText(0x39), 0x10, 2, -0x100, -0xA3);
    setFontTextColor(2, 0, &bridgeWhiteColor);
    setFontText(2, getGameOrFrontText(0x36), 0, -0x100, 0x97);
    setFontTextColor(6, 0, &bridgeGreenColor);
    bridgeBriefingText = createTypewriterText(6, 0x3C, 0, -0x94, -0x5F, 0x96, 1.35f);
    sprintf(buf, "level%d", bridgeMenuDesiredLevel);
    bridgeLevelImageText = loadBackdropTextureContext(buf, 2, 0x40, 0x14, 4, gMainLoopWorkerId);
    elem = getTextureContextUiElement(bridgeLevelImageText);
    copy = &bridgeLevelImageGhostElem;
    bridgeLevelImage = elem;
    bridgeLevelImageGhost = copy;
    elem->flags |= 0x09000003;
    *copy = *elem;
    initBridgeBlueLightHobs();
    bridgeLoadShipBlueprints(bridgeUiList);
    ((void (*)(u8)) initLevelArrowsAndMedals)(bridgeMenuDesiredLevel);
    insertLookupEntry(bridgeUiList, bridgeLevelImage, 10);
    insertLookupEntry(bridgeUiList, bridgeLevelImageGhost, 10);
    setLookupEntryActive(bridgeUiList, bridgeLevelImage, 1);
    setLookupEntryActive(bridgeUiList, bridgeLevelImageGhost, 1);
    layoutBridgeShipBlueprints(bridgeUiList, bridgeMenuDesiredLevel);
    initBackdropDecodeWorker(5);
    bridgeTransitionState = 0;
    bridgeMenuState = 0;
}

#define BRIDGE_NODE(obj) (((struct MeshListObj *)(obj))->node)
#define BRIDGE_LIST_PUSH(obj)                                       \
    do {                                                            \
        if ((BRIDGE_NODE(obj).next = gBridgeRenderCtx.head) != NULL) { \
            BRIDGE_NODE(obj).next->prev = &BRIDGE_NODE(obj);         \
        }                                                           \
        BRIDGE_NODE(obj).prev = NULL;                               \
        gBridgeRenderCtx.head = &BRIDGE_NODE(obj);                  \
    } while (0)

s32 tickLevelSelectScreen(void) {
    s32 ret;

    bridgeRotationVelocityMultiplier = advanceFrameAndGetDeltaTime();
    copyPolledControllerPads();
    setNewAndPreviousButtonsPressed();
    bridgeAnimClock += bridgeRotationVelocityMultiplier * 30.0f;
    waitForPrevFrameDone();
    updateBriefingTextAndVoice(bridgeRotationVelocityMultiplier);
    handleLevelSelectInput();
    tickBridgeHologramFade();
    tickBriefingVoiceLine(bridgeRotationVelocityMultiplier);
    updateTextCrossFade(bridgeLevelNameText, bridgeTextAlpha, bridgeRotationVelocityMultiplier);
    updateTextCrossFade(bridgePromptText, bridgeTextAlpha, bridgeRotationVelocityMultiplier);
    bridgeLevelArrowsAlpha += bridgeLevelArrowsFadeRate * bridgeRotationVelocityMultiplier;
    if (bridgeLevelArrowsAlpha > 1.0f) {
        bridgeLevelArrowsAlpha = 1.0f;
    }
    if (bridgeLevelArrowsAlpha < 0.0f) {
        bridgeLevelArrowsAlpha = 0.0f;
    }
    updateLevelArrowsAndMedals(bridgeMenuDesiredLevel, bridgeMenuPreviousLevel, bridgeLevelArrowsAlpha);
    setFontTextAlpha(2, 0, (u32) (bridgeTextAlpha * 255.0f));
    updateBridgeHologram(bridgeRotationVelocityMultiplier);
    gBridgeRenderCtx.head = NULL;
    updateBridgeBlueLightHobs();
    BRIDGE_LIST_PUSH(gBridgeScenes[3].mesh);
    BRIDGE_LIST_PUSH(gBridgeScenes[1].mesh);
    BRIDGE_LIST_PUSH(gBridgeScenes[2].mesh);
    BRIDGE_LIST_PUSH(gBridgeScenes[0].mesh);
    frameStartReset();
    gBridgeRenderCtx.late = rebuildActiveDisplayObjectList(bridgeUiList);
    setupCameraMatrices((struct CameraSetup *)&gBridgeRenderCtx);
    drawFrameProfilerBars();
    submitGfxFrame();
    handleLevelSelectBackButton();
    if (stepScreenFade(bridgeUiList, (void *) &gBridgeRenderCtx, bridgeRotationVelocityMultiplier)) {
        ret = 0xFFFFFE;
        if (bridgeSelectResult != 0xFFFFFE) {
            ret = bridgeSelectResult;
        }
        return ret;
    }
    return 0xFFFFFF;
}

f32 sinf(f32);

static void rs64BridgeMilestones(void) {
    static const char *shown;
    const char *name = NULL;
    u8 ready = 0;

    switch (bridgeMenuState) {
    case 2:
        name = "bridge";
        ready = bridgeTransitionState == 0 && bridgeHologramFadeDir == 0 && !isScreenFadeActive() &&
                !isTextCrossFadeActive(bridgePromptText);
        break;
    case 3:
        name = "bridge_craft";
        ready = !isTextCrossFadeActive(bridgePromptText);
        break;
    }
    if (name != NULL && !ready) {
        return;
    }
    if (name != NULL && name != shown) {
        rs64_milestone(name);
    }
    shown = name;
}

void handleLevelSelectInput(void) {
    Mat4x3 mtx;
    u8 msg[8];
    f32 t;
    s32 next;

    bridgeRotationAngle += bridgeRotationVelocityMultiplier * 5.0f;
    if (bridgeRotationAngle >= 360.0f) {
        bridgeRotationAngle -= 360.0f;
    }
    switch (bridgeTransitionState) {
        case 0:
            if (bridgeMenuDisplayLevel != bridgeMenuDesiredLevel) {
                sndFXPitchBend(sndFXStart(0x2C, 0x51, 0x40), 0);
                bridgeTransitionProgress = 0.0f;
                bridgeTransitionState = 1;
            }
            break;
        case 1:
            bridgeTransitionProgress += bridgeRotationVelocityMultiplier * 1.2717f;
            if (bridgeTransitionProgress > 1.0f) {
                bridgeTransitionProgress = 1.0f;
            }
            bridgeHologramVisibility = 1.0f - quadraticEaseInOut(bridgeTransitionProgress);
            if (bridgeTransitionProgress >= 1.0f) {
                if (bridgeLevelConfirmed == 1) {
                    if (!isScreenFadeActive()) {
                        playExitSoundAndToggleScreenMeshes();
                    }
                    bridgeMenuState = 4;
                    bridgeSelectResult = bridgeMenuDesiredLevel;
                } else {
                    D_menu_overlay_800CDAC6 = 0;
                    bridgeTransitionState = 2;
                    bridgeMenuDisplayLevel = bridgeMenuDesiredLevel;
                    if (bridgeSkipLevelImageLoad == 0) {
                        sprintf(bridgeLevelImageName, "level%d", bridgeMenuDisplayLevel);
                        requestBackdropDecode(bridgeLevelImageText, bridgeLevelImageName);
                    }
                }
            }
            break;
        case 2:
            if ((u8) pollBackdropDecodeReply(msg) || bridgeSkipLevelImageLoad != 0) {
                if (bridgeSkipLevelImageLoad == 0) {
                    layoutBridgeShipBlueprints(bridgeUiList, bridgeMenuDisplayLevel);
                }
                sndFXPitchBend(sndFXStart(0x2C, 0x51, 0x40), 0x3000);
                bridgeTransitionProgress = 0.0f;
                bridgeSkipLevelImageLoad = 0;
                bridgeTransitionState = 3;
            }
            break;
        case 3:
            bridgeTransitionProgress += bridgeRotationVelocityMultiplier * 1.2717f;
            if (bridgeTransitionProgress > 1.0f) {
                bridgeTransitionProgress = 1.0f;
            }
            bridgeHologramVisibility = t = quadraticEaseInOut(bridgeTransitionProgress);
            if (bridgeIntroPending == 1) {
                bridgeLight3PosY = quadraticEaseInOut(bridgeTransitionProgress) * -300.0f;
                bridgeTextAlpha = t;
                bridgeCameraPitch = (1.0f - t) * -8.0f + t * -1.6f;
                bridgeCameraY = (1.0f - t) * -6.1f + t * -3.6f;
                bridgeCameraZ = (1.0f - t) * -43.0f + t * -36.5f;
            }
            if (bridgeTransitionProgress == 1.0f) {
                if (bridgeIntroPending == 1) {
                    bridgeLights[2].next = NULL;
                    setMeshInstanceFlags(gBridgeScenes[2].mesh, NULL, 0x20000000, 0);
                    setMeshInstanceFlags(gBridgeScenes[3].mesh, NULL, 0x20000000, 0);
                    releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)gBridgeScenes[2].mesh);
                    releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)gBridgeScenes[3].mesh);
                    requestViFlagsSet(1);
                    bridgeIntroPending = 0;
                }
                bridgeTransitionProgress = 0.0f;
                bridgeMenuState = (bridgeCraftViewActive == 1) ? 3 : 2;
                bridgeBriefingVoiceStarted = 0;
                bridgeTransitionState = 0;
            }
            break;
    }
    if ((u32) (bridgeMenuState - 2) < 2U && bridgeTransitionState == 0 && bridgeHologramFadeDir == 0 &&
        ((getControllerNewButtonsPressed(bridgeControllerIndex) & 0xF) || bridgeBriefingReopenRequest != 0)) {
        bridgeBriefingReopenRequest = 0;
        if (bridgeBriefingTextShown == 0) {
            if (isTypewriterIdle(bridgeBriefingText)) {
                bridgeBriefingTextShown = 1;
                setTextLayout(5, 0, 0x128);
                startTypewriterText(bridgeBriefingText, getGameOrFrontText(bridgeMenuDesiredLevel + 0x21), 8);
                setTextLayout(2, 0x200, 0);
                bridgeHologramFadeDir = -1;
            }
        } else {
            startTypewriterScroll(bridgeBriefingText);
            if (bridgeTypingSfxHandle != -1) {
                sndFXKeyOff(bridgeTypingSfxHandle);
                bridgeTypingSfxHandle = -1;
            }
            bridgeBriefingTextClosing = 1;
            bridgeBriefingVoiceStarted = 1;
            bridgeVoiceDelayTimer = -10.0f;
        }
    }
    switch (bridgeMenuState) {
        case 0:
            bridgeStateTimer = 0.0f;
            bridgeCameraBobAmount = 0.0f;
            bridgeLight3PosY = 0.0f;
            bridgeIntroPending = 1;
            bridgeLevelConfirmed = 0;
            bridgeHologramVisibility = 0.0f;
            D_menu_overlay_800CDAF4 = 0.0f;
            bridgeTextAlpha = 0.0f;
            bridgeMenuState = 1;
            bridgeSkipLevelImageLoad = 0;
            bridgeBriefingReopenRequest = 0;
            bridgeDisplayFlickerTimer = 5.0f;
            bridgeCameraPitch = -8.0f;
            bridgeCameraY = -6.1f;
            bridgeCameraZ = -43.0f;
            bridgeLevelImageFade = 0.8f;
            /* fallthrough */
        case 1:
            bridgeStateTimer += bridgeRotationVelocityMultiplier;
            if (bridgeStateTimer >= 0.5f) {
                bridgeStateTimer = 0.0f;
                bridgeMenuState = 2;
                bridgeTransitionProgress = 0.0f;
                bridgeTransitionState = 3;
                sndFXPitchBend(sndFXStart(0x2C, 0x51, 0x40), 0x3000);
                bridgeLevelArrowsFadeRate = 1.0f;
            }
            break;
        case 2:
            bridgeStateTimer += bridgeRotationVelocityMultiplier;
            bridgeCameraBobAmount = bridgeStateTimer / 5.0f;
            if (bridgeCameraBobAmount >= 0.3f) {
                bridgeCameraBobAmount = 0.3f;
            }
            if (getControllerNewButtonsPressed(bridgeControllerIndex) & 0x800200) {
                bridgeMenuPreviousLevel = bridgeMenuDesiredLevel;
                if (bridgeMenuPreviousLevel) {
                    bridgeMenuDesiredLevel = bridgeMenuPreviousLevel - 1;
                }
            levelChanged:
                if (bridgeMenuPreviousLevel != bridgeMenuDesiredLevel) {
                    sndFXStart(0x17, 0x64, 0x40);
                    crossFadeToText(bridgeLevelNameText, getGameOrFrontText(bridgeMenuDesiredLevel));
                    if (bridgeBriefingVoiceLine != NULL) {
                        requestVoiceLineFadeOut(bridgeBriefingVoiceLine);
                    }
                    bridgeVoiceDelayTimer = 1.0f;
                    if (bridgeBriefingTextShown) {
                        startTypewriterScroll(bridgeBriefingText);
                        if (bridgeTypingSfxHandle != -1) {
                            sndFXKeyOff(bridgeTypingSfxHandle);
                            bridgeTypingSfxHandle = -1;
                        }
                        bridgeBriefingTextClosing = 1;
                        bridgeBriefingTextShown = 0;
                        bridgeBriefingReopenRequest = 1;
                    }
                }
            } else if (getControllerNewButtonsPressed(bridgeControllerIndex) & 0x400100) {
                next = bridgeMenuPreviousLevel = bridgeMenuDesiredLevel;
                next++;
                if ((1 << next) & bridgeUnlockedLevelMask) {
                    bridgeMenuDesiredLevel = next;
                }
                goto levelChanged;
            } else {
                if ((getControllerNewButtonsPressed(bridgeControllerIndex) & 0x9000) &&
                    !isTextCrossFadeActive(bridgePromptText) && bridgeTransitionState == 0) {
                    if (bridgeBriefingTextShown) {
                        startTypewriterScroll(bridgeBriefingText);
                        if (bridgeTypingSfxHandle != -1) {
                            sndFXKeyOff(bridgeTypingSfxHandle);
                            bridgeTypingSfxHandle = -1;
                        }
                        bridgeBriefingTextShown = 0;
                        bridgeBriefingTextClosing = 1;
                    }
                    sndFXStart(0x18, 0x5F, 0x40);
                    crossFadeToText(bridgePromptText, getGameOrFrontText(0x3A));
                    ((void (*)(u8, u8)) printLevelSelectUpgradeText)(bridgeMenuDesiredLevel, 0);
                    bridgeMenuState = 3;
                    bridgeCraftViewActive = 1;
                    bridgeLevelArrowsFadeRate = -1.0f;
                }
                break;
            }
            break;
        case 3:
            if ((getControllerNewButtonsPressed(bridgeControllerIndex) & 0x9000) &&
                !isTextCrossFadeActive(bridgePromptText) && bridgeLevelConfirmed == 0) {
                if (bridgeBriefingTextShown) {
                    startTypewriterScroll(bridgeBriefingText);
                    if (bridgeTypingSfxHandle != -1) {
                        sndFXKeyOff(bridgeTypingSfxHandle);
                        bridgeTypingSfxHandle = -1;
                    }
                    bridgeBriefingTextShown = 0;
                    bridgeBriefingTextClosing = 1;
                }
                sndFXStart(0x18, 0x5F, 0x40);
                sndSeqVolume(0, 1000, bridgeMusicHandle, 1);
                sndVolume(0, 1000, 0xFE);
                bridgeLevelConfirmed = 1;
                bridgeSkipLevelImageLoad = 1;
                bridgeMenuDisplayLevel = 0xFF;
                bridgeMenuState = 4;
            }
            break;
        case 4:
            break;
    }
    rs64BridgeMilestones();
    setMat34Identity(mtx);
    rotateMat34X(mtx, bridgeCameraPitch);
    translateMat34(mtx, 0.0f, bridgeCameraY,
                  bridgeCameraZ + sinf(bridgeAnimClock / 10.0f) * bridgeCameraBobAmount * 0.1f + 0.2f);
    rotateMat34Y(mtx, bridgeRotationAngle);
    mat3x3InverseInto(gBridgeRenderCtxFull.mtx, mtx);
}

f32 sinf(f32);

#define HOB_LIST_PUSH(hob)                                                                    \
    do {                                                                                      \
        if ((((struct MeshListNode *) (hob))->next = gBridgeRenderCtx.head) != NULL) {        \
            ((struct MeshListNode *) (hob))->next->prev = (struct MeshListNode *) (hob);      \
        }                                                                                     \
        ((struct MeshListNode *) (hob))->prev = NULL;                                         \
        gBridgeRenderCtx.head = (struct MeshListNode *) (hob);                                \
    } while (0)

void updateBridgeBlueLightHobs(void) {
    f32 angles[3] = { -67.0f, 9.37f, 82.82f };
    Vec3f positions[3] = {
        { -11.31f, 3.39f, 4.71f },
        { -1.47f, 3.39f, -12.15f },
        { 12.27f, 3.39f, 1.59f },
    };
    Vec3f up = { 0.0f, 1.0f, 0.0f };
    Vec3f dir;
    Vec3f axis;
    Vec4f quat;
    u8 i;
    uintptr_t pbase;
    f32 *src;

    buildScaleMat34(bridgeBlueLightHobs[0].mini_meshdef0.mtx, quadraticEaseInOut(bridgeHologramVisibility) * 11.0f + 1.0f, 4.0f, 8.0f);
    rotateMat34Y(bridgeBlueLightHobs[0].mini_meshdef0.mtx, bridgeRotationAngle);
    translateMat34(bridgeBlueLightHobs[0].mini_meshdef0.mtx, 0.0f, 5.8f, 0.0f);
    bridgeBlueLightHobs[0].face.vertex_colors[2].a = (u32) (sinf(bridgeGlowClock * 0.125f) * 100.0f + 155.0f);
    bridgeBlueLightHobs[0].mini_meshdef1.flags |= 0x20;
    HOB_LIST_PUSH(&bridgeBlueLightHobs[0]);

    for (i = 1; i < 4; i++) {
        buildScaleMat34(bridgeBlueLightHobs[i].mini_meshdef0.mtx, 0.2f,
                                (1.0f - bridgeHologramVisibility) * 4.0f + 2.5f + (rand() & 0x1F) / 64.0f, 8.0f);
        rotateMat34Z(bridgeBlueLightHobs[i].mini_meshdef0.mtx,
                                   ((bridgeHologramVisibility * 0.9f + 0.1f) * ((rand() & 0x7F) - 0x40)) / 1.3f);
        rotateMat34Y(bridgeBlueLightHobs[i].mini_meshdef0.mtx, bridgeRotationAngle);
        translateMat34(bridgeBlueLightHobs[i].mini_meshdef0.mtx, 0.0f, 5.8f, 0.0f);
        bridgeBlueLightHobs[i].mini_meshdef1.flags |= 0x20;
        HOB_LIST_PUSH(&bridgeBlueLightHobs[i]);
    }

    /* The target hoists the address of positions[-4] as a loop invariant and adds i * 12 for the negation
     * (positions[i - 4] does not match). It is kept as an integer address so that no pointer outside the
     * array is ever formed; the pointer made from it is always &positions[i - 4]. Assumes 32-bit pointers. */
    for (i = 4, pbase = (uintptr_t) positions - 4 * sizeof(Vec3f); i < 7; i++) {
        buildScaleMat34(bridgeBlueLightHobs[i].mini_meshdef0.mtx, bridgeHologramVisibility * 8.0f + 0.1f,
                                bridgeHologramVisibility * 8.0f + 0.1f, bridgeHologramVisibility * 8.0f + 0.1f);
        rotateMat34Y(bridgeBlueLightHobs[i].mini_meshdef0.mtx, angles[i - 4]);
        src = (f32 *) (pbase + i * sizeof(Vec3f));
        dir[0] = -src[0];
        dir[1] = -src[1];
        dir[2] = -src[2];
        vec3Cross(axis, dir, up);
        quatFromAxisAngleSafe(quat, axis, 40.0f);
        rotateMat34ByQuat(bridgeBlueLightHobs[i].mini_meshdef0.mtx, quat);
        translateMat34(bridgeBlueLightHobs[i].mini_meshdef0.mtx, positions[i - 4][0], positions[i - 4][1], positions[i - 4][2]);
        bridgeBlueLightHobs[i].face.vertex_colors[2].a = (u32) (sinf(bridgeGlowClock * 0.125f) * 40.0f + 95.0f);
        bridgeBlueLightHobs[i].mini_meshdef1.flags |= 0x20;
        HOB_LIST_PUSH(&bridgeBlueLightHobs[i]);
    }
}

void handleLevelSelectBackButton(void) {
    u8 backPressed = 0;

    if ((u32) (bridgeMenuState - 2) < 2U && bridgeTransitionState == 0 && bridgeHologramFadeDir == 0 &&
        (getControllerNewButtonsPressed(bridgeControllerIndex) & 0x4000)) {
        backPressed = bridgeBackRequested == 0;
    }
    if ((backPressed || bridgeBackRequested) && !isTextCrossFadeActive(bridgePromptText)) {
        if (bridgeBriefingTextShown) {
            startTypewriterScroll(bridgeBriefingText);
            if (bridgeTypingSfxHandle != -1) {
                sndFXKeyOff(bridgeTypingSfxHandle);
                bridgeTypingSfxHandle = -1;
            }
            bridgeBriefingTextShown = 0;
            bridgeBriefingTextClosing = 1;
        }
        if (bridgeCraftViewActive == 1) {
            crossFadeToText(bridgePromptText, getGameOrFrontText(0x39));
            sndFXStart(0x19, 0x5F, 0x40);
            bridgeMenuState = 2;
            bridgeCraftViewActive = 0;
            bridgeLevelArrowsFadeRate = 1.0f;
        } else if (!isScreenFadeActive()) {
            playExitSoundAndToggleScreenMeshes();
            bridgeMenuState = 4;
            bridgeTransitionState = 0;
            bridgeSelectResult = 0xFFFFFE;
        }
    }
}

void tickBridgeHologramFade(void) {
    if (bridgeBriefingTextClosing != 0 && isTypewriterIdle(bridgeBriefingText)) {
        bridgeHologramFadeDir = 1;
        bridgeBriefingTextClosing = 0;
    }
    if (bridgeHologramFadeDir == -1) {
        if (bridgeHologramBrightness <= 0.3f) {
            bridgeHologramBrightness = 0.3f;
            bridgeHologramFadeDir = 0;
        } else {
            bridgeHologramBrightness -= bridgeRotationVelocityMultiplier;
            if (bridgeHologramBrightness <= 0.0f) {
                bridgeHologramBrightness = 0.0f;
            }
        }
    } else if (bridgeHologramFadeDir == 1) {
        if (bridgeHologramBrightness >= 1.0f) {
            bridgeHologramBrightness = 1.0f;
            bridgeHologramFadeDir = 0;
            bridgeBriefingTextShown = 0;
        } else {
            bridgeHologramBrightness += bridgeRotationVelocityMultiplier;
            if (bridgeHologramBrightness >= 1.0f) {
                bridgeHologramBrightness = 1.0f;
            }
        }
    }
}

void updateBridgeHologram(f32 dt) {
    f32 glow;
    f32 base;
    f32 wave;
    f32 w;
    f32 h;
    f32 a;
    f32 b;
    f32 t;
    f32 b04;
    u32 i;

    bridgeLevelImage->rgba.a = 0xD2;
    bridgeLevelImageGhost->rgba.a = 0x8C;
    if (bridgeMenuState == 2 || bridgeMenuState == 3) {
        bridgeDisplayFlickerTimer = bridgeDisplayFlickerTimer - dt;
        if (bridgeDisplayFlickerTimer < 0.0f) {
            if (bridgeDisplayFlickerTimer + dt >= 0.0f) {
                sndFXStart(0x2D, 0x50, 0x40);
            }
            bridgeLevelImageGhost->rgba.a = (s16) rand() % 63 + 0x50;
            if (bridgeDisplayFlickerTimer < -0.4f) {
                bridgeDisplayFlickerTimer = (rand() & 7) + 2.0f;
            }
        }
    }
    glow = sinf(bridgeGlowClock * 0.125f) * 0.3f + 0.6f;
    if ((bridgeTransitionState == 1 || bridgeTransitionState == 3) && bridgeMenuState != 4) {
        glow *= bridgeHologramVisibility;
    }
    bridgeLights[2].color[2] = glow;
    bridgeLights[3].pos[1] = bridgeLight3PosY;
    bridgeLights[2].color[0] = glow * 0.25f;
    bridgeLights[2].color[1] = glow * 0.4f;
    if (bridgeTransitionState != 2 && bridgeMenuState != 4) {
        setMeshInstanceFlags(gBridgeScenes[0].mesh, NULL, 0x20, 0x100000);
        setMeshInstanceFlags(gBridgeScenes[1].mesh, NULL, 0x20, 0x100000);
        setMeshInstanceFlags(gBridgeScenes[2].mesh, NULL, 0x20, 0x100000);
        setMeshInstanceFlags(gBridgeScenes[3].mesh, NULL, 0x20, 0x100000);
        bridgeGlowClock += dt * 30.0f;
    } else {
        setMeshInstanceFlags(gBridgeScenes[0].mesh, NULL, 0, 0x20);
        setMeshInstanceFlags(gBridgeScenes[1].mesh, NULL, 0, 0x20);
        setMeshInstanceFlags(gBridgeScenes[2].mesh, NULL, 0, 0x20);
        setMeshInstanceFlags(gBridgeScenes[3].mesh, NULL, 0, 0x20);
    }
    wave = sinf(bridgeAnimClock / 3.0f);
    base = (quadraticEaseInOut(bridgeHologramVisibility) * 0.85f + 0.15f) * 0.9f;
    bridgeLevelImage->rgba.r = wave * 24.0f + 200.0f;
    bridgeLevelImage->rgba.g = wave * 24.0f + 200.0f;
    bridgeLevelImage->rgba.b = wave * 25.0f + 230.0f;
    w = sinf(bridgeAnimClock / 13.0f) * 0.03f + base;
    h = sinf(bridgeAnimClock / 19.0f) * 0.03f + base;
    bridgeLevelImage->width_scale = w;
    bridgeLevelImage->xpos = w * -160.0f;
    bridgeLevelImage->height_scale = h;
    bridgeLevelImage->ypos = h * -105.0f - 45.0f;
    if (bridgeDisplayFlickerTimer < 0.0f) {
        w += (rand() & 0xF) / 100.0f;
        h += (rand() & 0xF) / 100.0f;
        wave = (rand() & 0xF) / 15.0f;
    }
    bridgeLevelImageGhost->rgba.r = wave * 25.0f + 230.0f;
    bridgeLevelImageGhost->rgba.b = wave * 24.0f + 200.0f;
    bridgeLevelImageGhost->rgba.g = wave * 24.0f + 200.0f;
    bridgeLevelImageGhost->xpos = w * -160.0f + (rand() & 3);
    bridgeLevelImageGhost->ypos = h * -105.0f - 45.0f + (rand() & 1);
    bridgeLevelImageGhost->width_scale = w;
    bridgeLevelImageGhost->height_scale = h;
    if (bridgeCraftViewActive == 1) {
        if (bridgeLevelImageFade > 0.09f) {
            bridgeLevelImageFade = bridgeLevelImageFade - dt;
            if (bridgeLevelImageFade < 0.09f) {
                bridgeLevelImageFade = 0.09f;
            }
        }
    } else {
        if (bridgeLevelImageFade < 0.8f) {
            bridgeLevelImageFade = bridgeLevelImageFade + dt;
            if (bridgeLevelImageFade > 0.8f) {
                bridgeLevelImageFade = 0.8f;
            }
        }
    }
    t = bridgeLevelImageFade;
    bridgeLevelImage->rgba.a = bridgeLevelImage->rgba.a * bridgeHologramVisibility * quadraticEaseInOut(bridgeHologramBrightness) * t;
    bridgeLevelImageGhost->rgba.a = bridgeLevelImageGhost->rgba.a * bridgeHologramVisibility * quadraticEaseInOut(bridgeHologramBrightness) * t;
    b04 = bridgeHologramBrightness;
    {
        // unused max(bridgeLevelImageFade, b04); gcc deletes it, but the block boundary is needed to match
        f32 x = bridgeLevelImageFade;

        if (x < b04) {
            x = b04;
        }
    }
    if (bridgeCraftViewActive != 1) {
        wave = 0.0f;
    } else {
        wave = bridgeHologramVisibility * 245.0f * b04;
        if (bridgeDisplayFlickerTimer < 0.0f) {
            wave = bridgeHologramVisibility * ((s16) rand() % 63 + 0x50);
        }
    }
    for (i = 0; i < 9; i++) {
        if (getAvailablePlayerCraftFlagsIgnoreUnlocks(bridgeMenuDesiredLevel) & (1 << i)) {
            bridgeShipBlueprints[i].rgba.a = wave;
            bridgeShipBlueprints[i].width_scale = w * bridgeShipBlueprintWidthScales[i];
            bridgeShipBlueprints[i].height_scale = h * bridgeShipBlueprintHeightScales[i];
            bridgeShipBlueprints[i].xpos = bridgeShipBlueprintBasePositions[i].x - (bridgeShipBlueprints[i].width_scale * 64.0f - 64.0f) * 0.5f;
            bridgeShipBlueprints[i].ypos = bridgeShipBlueprintBasePositions[i].y - (bridgeShipBlueprints[i].height_scale * 64.0f - 64.0f) * 0.5f;
            setLookupEntryActive(bridgeUiList, &bridgeShipBlueprints[i], wave != 0.0f);
        }
    }
    a = 1.0f - (bridgeLevelImageFade - 0.09f) * 1.4084506f;
    if (a < 0.0f) {
        a = 0.0f;
    }
    if (a > 1.0f) {
        a = 1.0f;
    }
    if (bridgeMenuState == 4) {
        a *= bridgeHologramVisibility;
    }
    b = (bridgeHologramBrightness - 0.3f) * 1.4285715f;
    if (b < 0.0f) {
        b = 0.0f;
    }
    if (b > 1.0f) {
        b = 1.0f;
    }
    a *= b;
    setFontTextAlpha(2, 1, (u8) (a * 255.0f));
}

void initBridgeBlueLightHobs(void) {
    u32 v;
    u32 i;
    Vec3f *verts;
    struct bridge_mini_hob *hob;

    for (i = 0; i < 7; i++) {
        hob = &bridgeBlueLightHobs[i];
        hob->mini_meshdef1.flags = 0x09000009;
        hob->mini_meshdef0.next_meshdef0_pointer = \
        hob->mini_meshdef0.prev_meshdef0_pointer = \
        hob->mini_meshdef0.parent = \
        hob->mini_meshdef0.firstChild = NULL;
        hob->mini_meshdef0.meshdef1_pointer = &hob->mini_meshdef1;
        hob->mini_meshdef1.vertex_counts[0] = 3;
        hob->mini_meshdef0.two_floats[0] = 0.0f;
        hob->mini_meshdef1.prev_meshdef1_pointer = NULL;
        hob->mini_meshdef1.next_meshdef1_pointer = NULL;
        hob->mini_meshdef1.facegroup_pointer = &hob->facegroup;
        hob->mini_meshdef1.sourceMesh = 0;
        hob->mini_meshdef1.some_float = 0.0f;
        hob->mini_meshdef1.unk10 = 0;
        hob->mini_meshdef1.vertex_counts[1] = 0;
        hob->mini_meshdef1.vertex_pointers[0] = (struct vertex *)hob->vertices;
        hob->mini_meshdef1.vertex_pointers[1] = NULL;
        resetMeshFrameStamp(&hob->mini_meshdef1);
        hob->facegroup.face_offset = (struct face *) &hob->face;
        hob->face.flags = 0x10;
        hob->facegroup.prev_facegroup = NULL;
        hob->facegroup.next_facegroup = NULL;
        hob->facegroup.face_count = 1;
        hob->face.stuffed_data = 0x080C5000;
        hob->face.material_index = 0;
        hob->face.flags |= 0x82;
        hob->face.material_index = 0;
        for (v = 0; v < 3; v++) {
            hob->face.vertex_indices[v] = v;
        }
        if (i == 0) {
            hob->face.vertex_colors[0].r = 0xB4;
            hob->face.vertex_colors[0].g = 0xB4;
            hob->face.vertex_colors[0].b = 0xF5;
            hob->face.vertex_colors[0].a = 0;
            hob->face.vertex_colors[1].r = 0xB4;
            hob->face.vertex_colors[1].g = 0xB4;
            hob->face.vertex_colors[1].b = 0xF5;
            hob->face.vertex_colors[1].a = 0;
            hob->face.vertex_colors[2].r = 0;
            hob->face.vertex_colors[2].g = 0;
            hob->face.vertex_colors[2].b = 0xA0;
            hob->face.vertex_colors[2].a = 0;
        } else {
            if (i < 4U) {
                hob->face.vertex_colors[0].r = 0xFF;
                hob->face.vertex_colors[0].g = 0xFF;
                hob->face.vertex_colors[0].b = 0xFF;
                hob->face.vertex_colors[0].a = 0;
                hob->face.vertex_colors[1].r = 0xFF;
                hob->face.vertex_colors[1].g = 0xFF;
                hob->face.vertex_colors[1].b = 0xFF;
                hob->face.vertex_colors[1].a = 0;
                hob->face.vertex_colors[2].r = 0x50;
                hob->face.vertex_colors[2].g = 0x50;
                hob->face.vertex_colors[2].b = 0xFF;
                hob->face.vertex_colors[2].a = 0xC8;
            } else {
                hob->face.vertex_colors[0].r = 0;
                hob->face.vertex_colors[0].g = 0;
                hob->face.vertex_colors[0].b = 0x37;
                hob->face.vertex_colors[0].a = 0;
                hob->face.vertex_colors[1].r = 0;
                hob->face.vertex_colors[1].g = 0;
                hob->face.vertex_colors[1].b = 0x37;
                hob->face.vertex_colors[1].a = 0;
                hob->face.vertex_colors[2].r = 0x1E;
                hob->face.vertex_colors[2].g = 0x1E;
                hob->face.vertex_colors[2].b = 0xE1;
                hob->face.vertex_colors[2].a = 0x9B;
            }
        }
        verts = (Vec3f *)hob->mini_meshdef1.vertex_pointers[0];
        verts[0][0] = 1.0f;
        verts[0][1] = -2.0f;
        verts[0][2] = 0;
        verts[1][0] = -1.0f;
        verts[1][1] = -2.0f;
        verts[1][2] = 0;
        verts[2][0] = 0;
        verts[2][1] = 0;
        verts[2][2] = 0;
    }
}

void bridgeLoadShipBlueprints(struct UiLookupTable *uiList) {
    char path[0x20];
    char *bridgeShipBlueprintNames[9] = {
        "xwing",
        "ywing",
        "awing",
        "vwing",
        "speeder",
        "falcon",
        "interceptor",
        "t16",
        "xwing",
    };
    struct material_entry material;
    u32 i;
    struct full_image_header *image;
    struct texture_entry *texture;

    for (i = 0; i < 9; i++) {
        sprintf(path, "blueprints/%s", bridgeShipBlueprintNames[i]);
        image = rs64_image_single_replace(load_asset(path));
        texture = &image->ent;
        material.material_type = 1;
        rs_strcpy(material.material_name, (char *) texture->texture_name_offset);
        texture->flags_type = 0x2004;
        bridgeShipBlueprintTextureIds[i] = registerHmtTextureInTable(&material, texture, 1U);
        rs_memset(&bridgeShipBlueprints[i], 0U, sizeof(bridgeShipBlueprints[i]));
        bridgeShipBlueprints[i].texture_id_pointer = &bridgeShipBlueprintTextureIds[i];
        bridgeShipBlueprints[i].tileRows = 1;
        bridgeShipBlueprints[i].texture_count = 1;
        bridgeShipBlueprints[i].width_scale = bridgeShipBlueprintWidthScales[i];
        bridgeShipBlueprints[i].height_scale = bridgeShipBlueprintHeightScales[i];
        bridgeShipBlueprints[i].flags = 3;
        bridgeShipBlueprints[i].rgba.r = 0;
        bridgeShipBlueprints[i].rgba.g = 0;
        bridgeShipBlueprints[i].rgba.b = 0;
        bridgeShipBlueprints[i].rgba.a = 0xFF;
        insertLookupEntry(uiList, &bridgeShipBlueprints[i], 0xAU);
        rs_free(image);
    }
}

void layoutBridgeShipBlueprints(struct UiLookupTable *uiList, u8 levelId) {
    f32 pos;
    s32 shownCrafts;
    s32 unlockedCrafts;
    s32 shownCount;
    s32 k;
    u32 craftId;

    unlockedCrafts = getAvailablePlayerCraftFlagsConsiderUnlocks(levelId);
    shownCrafts = getAvailablePlayerCraftFlagsIgnoreUnlocks(levelId);
    shownCount = 0;
    for (craftId = 0; craftId < 9; craftId++) {
        if (shownCrafts & (1 << craftId)) shownCount++;
    }
    k = 0;
    for (craftId = 0; craftId < 9; craftId++) {
        if (shownCrafts & (1 << craftId)) {
            pos = (((bridgeShipBlueprintScreenPositions[shownCount - 1][k].x / 1.5f) - 32.0f) * 512.0f) / 512.0f;
            bridgeShipBlueprints[craftId].xpos = pos;
            bridgeShipBlueprintBasePositions[craftId].x = pos;
            pos = (((bridgeShipBlueprintScreenPositions[shownCount - 1][k].y / 1.1f) - 75.0f) * 340.0f) / 340.0f;
            k++;
            bridgeShipBlueprints[craftId].ypos = pos;
            bridgeShipBlueprintBasePositions[craftId].y = pos;
        }
        if (unlockedCrafts & (1 << craftId)) {
            bridgeShipBlueprints[craftId].rgba = bridgeGreenColor;
        } else {
            bridgeShipBlueprints[craftId].rgba = bridgeRedColor;
        }
        setLookupEntryActive(uiList, &bridgeShipBlueprints[craftId], (shownCrafts & (1 << craftId)) != 0);
    }
}

void printLevelSelectUpgradeText(u8 levelId) {
    char text[0x100];
    u16 textY;
    s32 craftFlags;
    s32 craftCount;
    u8 craftId;
    char *shieldLabel;
    char *blasterTail;
    char *blasterLabel;
    char *shieldUpgrade;
    char *blasterUpgrade;

    craftCount = 0;
    craftFlags = getAvailablePlayerCraftFlagsIgnoreUnlocks(levelId);
    for (craftId = 0; craftId < 9; craftId++) {
        if (craftFlags & (1 << craftId)) {
            craftCount += 1;
        }
    }
    blasterLabel = getGameOrFrontText(0x48);
    if (ADVANCED_BLASTERS_UNLOCKED) {
        blasterUpgrade = getGameOrFrontText(0x4B);
    } else {
        blasterUpgrade = "";
    }
    blasterTail = getGameOrFrontText(0x4D);
    shieldLabel = getGameOrFrontText(0x4A);
    if (ADVANCED_SHIELD_UNLOCKED) {
        shieldUpgrade = getGameOrFrontText(0x4B);
    } else {
        shieldUpgrade = "";
    }
    sprintf(text, "%s%s%s\n%s%s%s", blasterLabel, blasterUpgrade, blasterTail, shieldLabel, shieldUpgrade, getGameOrFrontText(0x4C));
    if (craftCount == 1) {
        textY = -3;
    } else {
        textY = -0x30;
    }
    setFontText(2U, text, 1U, -0x100, textY);
    setFontTextColor(2U, 1U, &bridgeWhiteColor);
}

void updateBriefingTextAndVoice(f32 dt) {
    u16 voiceIds[2] = { 0, 0xFFFF };
    s32 typewriterEvent;

    typewriterEvent = updateTypewriterText(bridgeBriefingText, dt) & 0xFF;
    switch (typewriterEvent) {
        case 1:
            if (bridgeBriefingVoiceLine == NULL) {
                voiceIds[0] = bridgeMenuDesiredLevel + 0x279;
                bridgeBriefingVoiceLine = mallocVoiceLineStruct(voiceIds, 0.7f, 0x6E);
                bridgeBriefingVoiceStarted = typewriterEvent;
                bridgeVoiceDelayTimer = -10.0f;
            }
            bridgeTypingSfxHandle = sndFXStart(0x43, 0x32, 0x40);
            break;
        case 2:
            sndFXKeyOff(bridgeTypingSfxHandle);
            bridgeTypingSfxHandle = -1;
            break;
        case 3:
            if (bridgeBriefingVoiceLine != NULL) {
                requestVoiceLineFadeOut(bridgeBriefingVoiceLine);
            }
            sndFXKeyOff(bridgeTypingSfxHandle);
            /* fallthrough */
        case 4:
            sndFXStart(0x42, 0x55, 0x40);
            break;
    }
    if (bridgeTransitionState == 0) {
        bridgeVoiceDelayTimer -= dt;
        if (bridgeVoiceDelayTimer > -5.0f && bridgeVoiceDelayTimer < 0.0f && bridgeBriefingVoiceStarted == 0 &&
            bridgeBriefingVoiceLine == NULL && bridgeMenuState != 4) {
            voiceIds[0] = bridgeMenuDesiredLevel + 0x279;
            bridgeBriefingVoiceLine = mallocVoiceLineStruct(voiceIds, 0.7f, 0x6E);
            bridgeBriefingVoiceStarted = 1;
            bridgeVoiceDelayTimer = -10.0f;
        }
    }
}

void initLevelArrowsAndMedals(void) {
    u8 slot;

    setFontText(0U, "XX", 6U, -0x100, 0x72);
    setFontText(0U, "XX", 9U, -0x100, 0x72);
    scaleFontTextAboutCenter(0U, 6U, 1.0f);
    scaleFontTextAboutCenter(0U, 9U, 1.0f);
    setLookupEntryPriority(bridgeUiList, getFontTextElement(0U, 6U), 0x19U);
    setLookupEntryPriority(bridgeUiList, getFontTextElement(0U, 9U), 0x19U);
    setFontText(0U, "{", 4U, -0x100, 0x76);
    setFontText(0U, "{", 7U, -0x100, 0x76);
    setFontText(0U, "}", 5U, -0x100, 0x76);
    setFontText(0U, "}", 8U, -0x100, 0x76);
    for (slot = 4; slot < 0xA; slot++) {
        setFontTextAlpha(0U, slot, 0U);
        setFontTextColor(0U, slot, &bridgeWhiteColor);
        scaleFontTextAboutCenter(0U, slot, 1.0f);
    }
}


/* Expanded twice. Matching artifacts: block-scoped locals per copy, and a statement expression for the second pulse. */
#define SLOT_CHANNEL_BLOCK(GET, K0, K1, K2, IDX)                                                         \
    {                                                                                                    \
        struct ui_element_mk2 *p;                                                                        \
        struct ui_element_mk2 *q;                                                                        \
        s32 first;                                                                                       \
        s32 last;                                                                                        \
        u8 a;                                                                                            \
        u8 m;                                                                                            \
                                                                                                         \
        e = GET(bridgeLevelNameText);                                                                \
        first = (u16) e->xy_offset_pointer[0].x;                                                         \
        last = (u16) e->xy_offset_pointer[e->texture_count - 1].x;                                       \
        q = (struct ui_element_mk2 *) getFontTextElement(0, K1);                                     \
        x = first - 0x22;                                                                                \
        y = last + 0x1C;                                                                                 \
        first -= 0x20;                                                                                   \
        q->xy_offset_pointer->x = first;                                                                 \
        q = (struct ui_element_mk2 *) getFontTextElement(0, K2);                                     \
        q->xy_offset_pointer->x = last + 0x1A;                                                           \
        p = (struct ui_element_mk2 *) getFontTextElement(0, K0);                                     \
        m = gMissionState.medalPerLevel[IDX];                                                            \
        p->texture_id_pointer[0] = p->texture_id_pointer[1] =                                            \
            getGlyphTextureIdA(0, m ? (u8) (m + 1) : -1);                                        \
        p->xy_offset_pointer[0].x = x - 2;                                                               \
        p->xy_offset_pointer[1].x = y - 7;                                                               \
        if (e->rgba.a < 0xFF) {                                                                          \
            a = (u32) (e->rgba.a * alpha);                                                             \
        } else {                                                                                         \
            a = (u32) (alpha * 254.0f);                                                                \
        }                                                                                                \
        setFontTextAlpha(0, K0, a);                                                             \
        setLookupEntryActive(bridgeUiList, (void *) p, p->texture_id_pointer[0] != 0xFFFF); \
        setFontTextAlpha(0, K1,                                                                 \
            showLeft ? (u8) (u32) (a * (sinf(bridgeAnimClock / 9.0f) * 0.5f + 0.5f)) : 0);       \
        setFontTextAlpha(0, K2,                                                                 \
            showRight ? ({ f32 t = sinf(bridgeAnimClock / 9.0f) * 0.5f + 0.5f; (u8) (u32) (a * t); }) : 0); \
    }

void updateLevelArrowsAndMedals(u8 level, u8 previousLevel, f32 alpha) {
    struct ui_element_mk2 *e;
    s32 x;
    s32 y;
    u8 showLeft;
    u8 showRight;

    showLeft = level != 0;
    showRight = (bridgeUnlockedLevelMask & (1 << (level + 1))) != 0;
    SLOT_CHANNEL_BLOCK(getCrossFadeCurrentElement, 6, 4, 5, level)
    SLOT_CHANNEL_BLOCK(getCrossFadePreviousElement, 9, 7, 8, previousLevel)
}

void shutdownLevelSelectScreen(void) {
    sndSilence();
    do {

    } while (!(sndIsIdle()));
    bufferArbiterProducerScanWait();
    endScreenFade(bridgeUiList, &bridgeCameraSetup);
    shutdownBackdropDecodeWorker();
    finalizeCurrentSpeechBuffer();
}


void tickBriefingVoiceLine(f32 dt) {
    if (bridgeBriefingVoiceLine != NULL) {
        if (tickMultiPartVoiceLine(bridgeBriefingVoiceLine, dt) == 1) {
            bridgeBriefingVoiceLine = NULL;
        }
    }
}

s32 requestViFlagsClear(s32);

void playExitSoundAndToggleScreenMeshes(void) {
    sndSeqVolume(0, 400, bridgeMusicHandle, 1);
    sndVolume(0, 400, 0xFE);
    if (bridgeBriefingVoiceLine != NULL) {
        requestVoiceLineFadeOut(bridgeBriefingVoiceLine);
    }
    setMeshInstanceFlags(gBridgeScenes[2].mesh, NULL, 0x10000000, 0);
    setMeshInstanceFlags(gBridgeScenes[3].mesh, NULL, 0x10000000, 0);
    releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)gBridgeScenes[2].mesh);
    releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)gBridgeScenes[3].mesh);
    requestViFlagsClear(1);
    startScreenFade(bridgeUiList, bridgeCameraSetup, 24.0f);
}

INCLUDE_ASM("asm/nonmatchings/menu_overlay/bridge_level_select", fake_func_800B2628);

const u32 D_menu_overlay_800A5C1C = 0xC4229840;
