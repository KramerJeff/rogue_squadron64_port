// One mission, from set-up to teardown: initMission (pools, text, level, crafts, audio), runMissionLoop (the frame
// loop, until gMissionFlags & 0x40) and endMissionCleanup, all called by mainGameLoop. Each frame the loop runs the
// handler in missionEventHandlers for each bit set in gMissionEventRequests (pause, resume, player killed, failed,
// complete, cutscene camera start / end, end mission), then the tick of gMissionMode: 0 play, 1 respawn,
// 3 complete, 4 failed, 5 paused, 6 exit fade, 7 cutscene camera. Then NPC updates, cameras and rendering.
#include "common.h"
#include "PR/ultratypes.h"
#include "main/craft_npc_spawning.h"
#include "main/video_scheduler.h"

static s32 rs64AppPause;

extern u32 gMissionEventRequests;
extern f32 gObjectiveElapsedTime;
extern s32 gBlackFramesLeft;
extern f32 gMissionModeTimer;
extern u8 gMissionModeStep;
extern u8 gPauseRaisedMissionFlag100;
extern f32 gObjectiveTimers[8];
extern u8 gDyingPlayerIndex;
extern u32 gMissionFlags;
extern u32 gMissionMode;

#include "mission_overlay/player_craft_physics.h"
#include "common_types.h"
#include "main/string_utils.h"

#include "mission_stats.h"

#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "main/musyx_synth.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/mission_flow.h"

// BSS stuff, for when its matchable
// f32 gMissionModeTimer;
// s32 gMissionMode;

#include "game_config.h"
#include "game_settings.h"
#include "levels.h"
#include "player.h"
#include "main/npc_slots.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/craft_npc_spawning.h"
#include "main/dat_file_loading.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/display_list_builder.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/speech_playback.h"
#include "main/effect_objects.h"
#include "main/terrain_grid_raster.h"
#include "main/npc_spawn_groups.h"
#include "main/audio_listener_snd_load.h"
#include "main/animation_phase_pools.h"
#include "mission_overlay/hud_and_pause_menu.h"
#include "mission_overlay/craft_animation_slots.h"
#include "mission_overlay/objective_tracking.h"
#include "main/grid_layer.h"
#include "main/text_files.h"
#include "main/voice_subtitles.h"
#include "main/npc_cues_emitters.h"
#include "main/dat_npc_setup.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/grid_cell_cache.h"

u32 gMissionEventRequests;
f32 gObjectiveElapsedTime;
s32 gBlackFramesLeft;
f32 gMissionModeTimer;
u8 gMissionModeStep;
u8 gPauseRaisedMissionFlag100;
f32 gObjectiveTimers[8];
u8 gDyingPlayerIndex;
u32 gMissionFlags;
u32 gMissionMode;

struct PlayerViewCameraRow {
    u16 flags;      /* CameraObject.flags */
    u16 motionMode; /* CameraObject.motionMode */
    u8 pad4[0x70];
    void *targetMtx; /* CameraObject.targetMtx */
    u8 pad78[0x5D0 - 0x78];
};
#define PLAYER_VIEW_CAMERAS ((struct PlayerViewCameraRow *)gPlayerViewCameras)

extern u16 gTerrainRenderNpcSlot;
extern f32 gMissionElapsedTime;
extern s32 gMissionDifficulty;

extern u8 gMissionPaused;
extern u8 gDebugFreeCameraActive;
extern u8 D_main_bss_80138839;
extern u8 D_main_bss_80138890;
extern u8 D_main_bss_80138924;
extern u8 gPauseRequested;
extern u8 D_main_bss_80138927;
extern s32 gMissionLoopFrameCount;
extern s32 gObjectiveCounts[0x80];
extern u8 gObjectiveBooleans[0x80];
void setRngSeed(u32);
void allocAllInitialNpcSlots(void);
void loadGameOrFrontTxtFile(char *);
void initVoiceSubtitleSystem(void);
void initPlayerMissionStateFromSettings(void);
void gatherActiveUnlockFlags(void);
void initPlayerStructs(void);
void initControllerBindings(void);
void loadWeaponsHobObjects(void);
s32 getLevelExpansionMemoryBudget(void);
void initWaterSprayEffectAndSfx(void);
void loadLevelTextureCache(s32);
void setSubtitleOverlayScreenPos(s16, s16);
void choosePlayerCraftAssets(enum PlayerCraft *);

void initMission(void) {
    u8 unused[0x50] UNUSED;
    enum PlayerCraft crafts[2];
    s32 i;

    if (gGameSettings.unlockAndSettingsFlags[1] & 0x60) {
        setRngSeed(1);
    }
    initNpcSlotList();
    allocNpcContextArrays();
    allocAllInitialNpcSlots();
    initMeshObjectTables();
    setFogEnabled(1);
    allocAnimationPhasePool(0x10);
    resetTextureAnimSlots();
    loadSndFiles();
    reset_model_animations();
    resetObjectContextPool();
    initializeObjectiveHandles();
    allocAndInitParticlePool();
    resetCraftShadowTextureIds();
    selectRenderPresetByIndex(1);
    if ((s16)gBootConfig.videoMode.depth > 0x10) {
        selectRenderPresetByIndex(0);
        selectSecondaryPresetByIndex(0);
    }
    loadGameOrFrontTxtFile("game_TXT");
    initVoiceSubtitleSystem();
    setSubtitleOverlayScreenPos(gGameSettings.vehicleId == 4 ? 0 : 0x24, -10);
    gMissionMode = 0;
    gMissionFlags = 0;
    gMissionEventRequests = 0;
    gBlackFramesLeft = 0;
    gMissionDifficulty = gGameSettings.difficulty;
    gCurrentLevel = gGameSettings.currentLevel;
    initPlayerMissionStateFromSettings();
    gatherActiveUnlockFlags();
    if (gCurrentLevel == 10) {
        gMissionFlags |= 0x200;
    }
    if (gCurrentLevel == 20) {
        gMissionFlags |= 0x800;
    }
    if (gGameSettings.unlockAndSettingsFlags[0] & 8) {
        gMissionFlags &= ~0x80;
    } else {
        gMissionFlags |= 0x80;
    }
    gMissionPaused = 0;
    D_main_bss_80138890 = 0;
    gPauseRequested = 0;
    gDebugFreeCameraActive = 0;
    D_main_bss_80138839 = 0;
    D_main_bss_80138927 = 0;
    D_main_bss_80138924 = 0;
    gMissionLoopFrameCount = 0;
    gFrameCounter = 0;
    rs_memset(gObjectiveCounts, 0, 0x200);
    rs_memset(gObjectiveBooleans, 0, 0x80);
    initPlayerStructs();
    initControllerBindings();
    for (i = 0; i < 1; i++) {
        gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.pause;
        gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.drop_camera;
        gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.switch_view;
        gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.fire_mode;
        if (gGameSettings.vehicleId != 1) {
            gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.special;
        }
    }
    resetSceneNodeShakeStateArray();
    initSceneViewSlots();
    for (i = 0; i < 1; i++) {
        struct SceneViewSlot *c = &gSceneViewSlots[i];
        if (c->active != 0) {
            PLAYER_VIEW_CAMERAS[i].flags &= ~1;
            PLAYER_VIEW_CAMERAS[i].targetMtx = &gPlayerCraftMatrices[i];
            initTransformNodeFromVectors((struct UnkTransformNode *)&PLAYER_VIEW_CAMERAS[i], (struct UnkSceneVec3Words *)gZeroVector, (struct UnkSceneVec3Words *)gZeroVector);
            PLAYER_VIEW_CAMERAS[i].motionMode = 2;
        }
    }
    loadWeaponsHobObjects();
    loadLevelAssets(rs64_mission_cells(getLevelExpansionMemoryBudget()));
    gTerrainRenderNpcSlot = spawnNpcOfType(terrainRenderNpcHandler, NULL, 4, 100);
    for (i = 0; i < 1; i++) {
        crafts[i] = gGameSettings.vehicleId;
    }
    choosePlayerCraftAssets(crafts);
    spawnHudNpc();
    initSpeechSubsystem(0, gGameSettings.speechVolume);
    initAudioListenerFromCamera();
    initLevelMusicBank();
    preloadSceneSongsWrapper();
    sndVolume(0x7A, 1000, 0xFE);
    gMissionElapsedTime = 0.0f;
    gObjectiveElapsedTime = 0.0f;
    for (i = 0; i < 8; i++) {
        gObjectiveTimers[i] = 0.0f;
    }
    missionStats.completion_time = 0;
    missionStats.shots_fired = 0;
    missionStats.shots_landed = 0;
    missionStats.enemies_destroyed = 0;
    missionStats.friendlies_saved = 0;
    missionStats.bonus_collected = 0;
    resetHudLivesAndRadar();
    getLevelDatItemByName("player_StartPosition");
    initializeObjectiveTracking();
    initWaterSprayEffectAndSfx();
    if (gCurrentLevel != 10) {
        loadLevelTextureCache(0x1000);
    }
    rs64_milestone("mission_start");
    rs64_app_pause_mission_start();
}

struct CamDispatchArgs {
    void *ptrs[6];
    Mat4x3 frame;
    void *meshPair;
};
struct MissionEventHandler {
    u8 id;               /* runs while bit 1 << id of gMissionEventRequests is set */
    s32 (*handler)(u8, f32); /* nonzero: done, the request bit is cleared */
};

extern s32 gUseActiveViewSlot;
extern struct MissionEventHandler missionEventHandlers[];
struct meshdef1;
s32 copyPolledControllerPads(void);
void tickVoiceSubtitleDisplay(f32);
void handleCameraViewButtons(void);
f32 getDemoRecordedTimestep(f32);
void updateControllerInputs(f32);
void loadDemoPlayback(s32);
typedef void (*DtFunc)(f32);
void tickMissionModePaused(void);
void tickMissionModeExitFade(f32);
void tickMissionModeRespawn(f32);
void tickMissionModeFailed(void);
void tickMissionModeComplete(void);
void tickMissionModePlay(void);

static void rs64FrameCutscene(void);

void runMissionLoop(void) {
    struct timeSnapshotFiller_arg0 snap;
    struct CamDispatchArgs args;
    f32 dtArg;
    f32 dt;
    f32 rem;
    struct meshdef0 *node;
    s32 j;
    f32 zero;
    struct SceneViewSlot *cam;
    s32 i;
    u8 gameRetraces = gFbArbiter.minRetraces;
    s32 wantRetraces;
    s32 overridden = 0;
    s32 frames;
    s32 whole;

    gBlackFramesLeft = 3;
    if (gGameSettings.unlockAndSettingsFlags[1] & 0x20) {
        loadDemoPlayback(gGameSettings.demoId);
    }
    rs64_frame_rate_mission_start();
    if (!(gMissionFlags & 0x40)) {
        zero = 0.0f;
        do {
        rs64_frame_rate_set_in_flight(gMissionMode == 0 && !(gMissionFlags & 0x101) &&
                                      !(gGameSettings.unlockAndSettingsFlags[1] & 0x20));
        wantRetraces = rs64_frame_rate_min_retraces(gameRetraces, rs64_frame_rate_in_flight());
        if (wantRetraces != gameRetraces || overridden) {
            gFbArbiter.minRetraces = wantRetraces;
            overridden = wantRetraces != gameRetraces;
        }
        timeSnapshotFiller(&snap);
        dt = snap.frameDeltaSec;
        rem = floatModulo(dt, snap.viPeriodSec);
        if (rem > zero) {
            if (rem / snap.viPeriodSec < 0.5f) {
                dt -= rem;
            } else {
                dt = dt + snap.viPeriodSec - rem;
            }
        }
        if (dt <= zero) {
            dt = 1.0f / 30.0f;
        }
        if (dt > 0.1f) {
            dt = 0.1f;
        }
        if (rs64_fixed_step()) {
            dt = rs64_frame_rate_fixed_step();
        }
        if (gGameSettings.unlockAndSettingsFlags[1] & 0x20) {
            dt = getDemoRecordedTimestep(dt);
        }
        dtArg = dt;
        copyPolledControllerPads();
        updateControllerInputs(dt);
        for (j = 0; missionEventHandlers[j].id != 0xFF; j++) {
            if ((gMissionEventRequests & (1 << missionEventHandlers[j].id)) && missionEventHandlers[j].handler(missionEventHandlers[j].id, dt) != 0) {
                gMissionEventRequests &= ~(1 << missionEventHandlers[j].id);
            }
        }
        // the tick of the current mode (2 is unused)
        rs64AppPause = rs64_app_pause_take(gMissionMode == 0 && !(gGameSettings.unlockAndSettingsFlags[1] & 0x20));
        switch (gMissionMode) {
            case 5:
                ((DtFunc)tickMissionModePaused)(dt);
                break;
            case 6:
                tickMissionModeExitFade(dt);
                break;
            case 1:
                tickMissionModeRespawn(dt);
                break;
            case 4:
                ((DtFunc)tickMissionModeFailed)(dt);
                break;
            case 3:
                ((DtFunc)tickMissionModeComplete)(dt);
                break;
            case 0:
                ((DtFunc)tickMissionModePlay)(dt);
                break;
        }
        if (!(gMissionFlags & 1)) {
            gMissionElapsedTime += dt;
            gObjectiveElapsedTime += dt;
            for (i = 0; i < 8; i++) {
                gObjectiveTimers[i] += dt;
            }
            if (gMissionMode == 0) {
                checkComplexObjectives(dt);
            }
            slotDispatcherIter(gNpcCategoryHeads[3], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[4], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[1], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[10], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[5], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[0], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[6], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[8], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[7], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[9], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[31], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[27], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[28], 3, &dtArg);
            slotDispatcherIter(gNpcCategoryHeads[30], 3, &dtArg);
            updateWaterWaves(dt);
            checkObjectiveHandles(dt);
        } else {
            updateWaterWaves(0.0f);
        }
        tickSpeechSubsystem(dt);
        tickVoiceSubtitleDisplay(dt);
        slotDispatcherIter(gNpcCategoryHeads[11], 3, &dtArg);
        handleCameraViewButtons();
        updateCamerasAndViewMatrices(dt);
        updateAudioListenerVelocity(dt);
        startLevelBackgroundMusic(dt);
        lookupActivePlayerCraftGridCell();
        gMissionLoopFrameCount++;
        frames = rs64_frame_rate_mission_step(dt, &whole);
        if (gMissionMode == 0 && rs64_complete_mission_due(frames)) {
            requestMissionComplete();
            rs64_milestone("mission_complete");
        }
        if (whole && frames % 60 == 0) {
            rs64_frame_note(frames, getPlayerPosition(0));
            rs64_milestone("mission_frame");
        }
        waitForPrevFrameDone();
        rs64FrameCutscene();
        rs64_scene(RS64_SCENE_BUILD);
        frameStartReset();
        clearSceneViewLists();
        for (i = 0; i < 1; i++) {
            cam = &gSceneViewSlots[i];
            if (cam->active != 0) {
                args.ptrs[0] = &cam->cam.scene;
                args.ptrs[1] = &cam->layers[0];
                args.ptrs[2] = &cam->layers[1];
                args.ptrs[3] = &cam->layers[2];
                args.ptrs[4] = &cam->layers[3];
                args.ptrs[5] = &cam->layers[4];
                cam->layers[4] = NULL;
                cam->bufCursor = cam->buf;
                extractFrameFromMat34(args.frame, cam->camera->mtx.m);
                cam->mesh.firstChild = NULL;
                cam->mesh.parent = NULL;
                cam->mesh.prev_meshdef0_pointer = NULL;
                cam->mesh.next_meshdef0_pointer = NULL;
                cam->mesh.two_floats[0] = 0.0f;
                cam->mesh.meshdef1_pointer = &cam->meshdef1;
                buildTranslationMat34(cam->mesh.mtx, args.frame[0][0], args.frame[0][1], args.frame[0][2]);
                cam->meshdef1.sourceMesh = 0;
                cam->meshdef1.prev_meshdef1_pointer = NULL;
                cam->meshdef1.next_meshdef1_pointer = NULL;
                cam->meshdef1.flags = 0x49000000; /* 524288.0f */
                cam->meshdef1.unk10 = 0;
                cam->meshdef1.vertex_counts[1] = 0;
                cam->meshdef1.vertex_counts[0] = 0;
                cam->meshdef1.facegroup_pointer = NULL;
                resetMeshFrameStamp(&cam->meshdef1);
                args.meshPair = &cam->meshdef1;
                rs64_far_props(&cam->cam, cam->camera->mtx.m[3]);
                rs64_far_lights(&args, gMissionFlags & 1 ? 0.0f : dt);
                slotDispatcherIter(gNpcCategoryHeads[3], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[4], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[1], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[5], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[0], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[6], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[8], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[7], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[9], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[10], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[26], 4, &args);
                slotDispatcherIter(gNpcCategoryHeads[11], 4, &args);
                if (gUseActiveViewSlot == 1 && gTerrainRenderNpcSlot != 0xFFFF) {
                    slotDispatcherIter(gTerrainRenderNpcSlot, 4, &args);
                }
                linkHudNodeAndComputeScreenPos((struct subtitle_owner *)&cam->cam);
                node = cam->cam.scene;
                cam->mesh.next_meshdef0_pointer = node;
                if (node != NULL) {
                    node->inner.prev_meshdef0_pointer = (struct meshdef0 *)&cam->mesh;
                }
                cam->mesh.prev_meshdef0_pointer = NULL;
                cam->cam.scene = (struct meshdef0 *)&cam->mesh;
            }
        }
        if (!(gMissionFlags & 1)) {
            tickAnimatedTextures(dt);
            tickTextureAnimSlots(dt);
        }
        updateTerrainTextureAnims(dt);
        if (gBlackFramesLeft > 0) {
            setClearColor(0, 0, 0);
            for (i = 0; i < 1; i++) {
                cam = &gSceneViewSlots[i];
                if (cam->active != 0) {
                    cam->layers[0] = NULL;
                    cam->layers[1] = NULL;
                    cam->layers[2] = NULL;
                    cam->layers[3] = NULL;
                    cam->layers[4] = NULL;
                    cam->bufCursor = cam->buf;
                    setClearRectList(NULL);
                    setClearEnabled(1);
                    cam->cam.scene = NULL;
                    cam->cam.earlyList = NULL;
                    cam->cam.lateList = NULL;
                    setupCameraMatrices((struct CameraSetup *)&cam->cam);
                }
            }
            gBlackFramesLeft--;
        } else {
            setClearColor(gLevelClearColor.r, gLevelClearColor.g, gLevelClearColor.b);
            rs64_swap_far_turns();
            rs64_scene(RS64_SCENE_DRAW);
            renderSceneViewSlots();
            rs64_swap_far_turns();
        }
        rs64_scene(RS64_SCENE_DONE);
        gFrameCounter++;
        drawFrameProfilerBars();
        submitGfxFrame();
        } while (!(gMissionFlags & 0x40));
    }
    rs64_frame_rate_set_in_flight(0);
    if (overridden) {
        gFbArbiter.minRetraces = gameRetraces;
    }
    rs64_mission_stats_note(gMissionElapsedTime, missionStats.completion_time, missionStats.shots_fired,
                            missionStats.shots_landed, missionStats.enemies_destroyed, missionStats.friendlies_saved,
                            missionStats.bonus_collected);
    bufferArbiterProducerScanWait();
}

#include "player.h"

extern u8 gMissionPaused;
extern u8 gDebugFreeCameraActive;
extern char gDebugPositionText[];
extern u8 gPauseRequested;
int sprintf(char *, const char *, ...);

void tickMissionModePlay(void) {
    s32 i;

    for (i = 0; i < 1; i++) {
        if (gPlayers[i].isPresent != 0 &&
            ((gPolledControllerPads[i].button & gControllerBindings[i].asStruct.pause) || rs64AppPause) &&
            gMissionPaused == 0 && gDebugFreeCameraActive == 0) {
            gMissionEventRequests |= 0x10;
            gPauseRequested = 1;
            gPlayers[i].inner.unk294 = 0;
            gPlayers[i].inner.unk298 = 0x1D;
            gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.fire_blasters;
        }
    }
    if (gGameSettings.unlockAndSettingsFlags[0] & 0x04000000) {
        sprintf(gDebugPositionText, "\nX %.3f Y %.3f Z %.3f\n", gPlayers[0].inner.craftMatrix.m[3][0],
                gPlayers[0].inner.craftMatrix.m[3][1], gPlayers[0].inner.craftMatrix.m[3][2]);
    }
}

#include "game_settings.h"
#include "levels.h"
#include "mission_state.h"

extern u8 gSpeechMusicDucked;
void stopAllRumbleEffects(void);
s32 clearControllerPakPresence(u8);
void resetSecondaryWeaponCount(void);

s32 pauseMission(void) {
    s32 i;

    if (countFreeDLChunkBytes() < 15000) {
        return 0;
    }
    if (gMissionMode != 0) {
        return 1;
    }
    gMissionMode = 5;
    gMissionPaused = 1;
    gPauseRequested = 1;
    gMissionFlags |= 1;
    gPauseRaisedMissionFlag100 = ((gMissionFlags >> 8) ^ 1) & 1;
    gMissionFlags |= 0x100;
    stopAllRumbleEffects();
    sndPauseVolume(0x32, 500, 0xFD);
    sndPauseVolume(0, 500, 0xFE);
    holdSpeechQueue();
    gSpeechMusicDucked = 0;
    for (i = 0; i < 1; i++) {
        if (gPlayers[i].isPresent != 0 &&
            (gPolledControllerPads[i].button & gControllerBindings[i].asStruct.pause) &&
            gMissionPaused == 0 && gDebugFreeCameraActive == 0) {
            gPlayers[i].inner.unk294 = 0;
            gPlayers[i].inner.unk298 = 0x1D;
            gPressOnlyButtonMask[i] |= gControllerBindings[i].asStruct.fire_blasters;
        }
    }
    return 1;
}

s32 resumeMission(void) {
    s32 i;

    if (gMissionMode == 5) {
        gMissionMode = 0;
        gMissionFlags &= ~1;
        if (gPauseRaisedMissionFlag100) {
            gMissionFlags &= ~0x100;
        }
        gMissionPaused = 0;
        gPauseRequested = 0;
        sndPauseVolume(0x7F, 500, 0xFD);
        sndPauseVolume(0x7F, 500, 0xFE);
        releaseSpeechQueue();
        for (i = 0; i < 1; i++) {
            if (gPlayers[i].isPresent != 0 && gMissionPaused == 0 && gDebugFreeCameraActive == 0) {
                gPressOnlyButtonMask[i] &= ~gControllerBindings[i].asStruct.fire_blasters;
            }
            clearControllerPakPresence(i);
        }
    }
    return 1;
}

s32 handlePlayerKilledOrMissionEnd(s32 eventId) {
    struct MissionState *ms;

    if (gMissionMode != 0) {
        return 0;
    }
    if (eventId == 3) {
        gMissionMode = 3;
    } else if (eventId == 2) {
        gMissionMode = 4;
    } else {
        if (gGameSettings.unlockAndSettingsFlags[1] & 0x20) {
            gMissionEventRequests |= 1;
            gMissionState.missionResult = 4;
            return 1;
        }
        resetSecondaryWeaponCount();
        if (gCurrentLevel == 16) {
            gMissionEventRequests |= 4;
            return 1;
        }
        if (gGameSettings.cheatCodeFlags[0] & 0x400000) {
            gMissionState.numLives[gDyingPlayerIndex]++;
        }
        ms = &gMissionState;
        if (--((s8 *)ms->numLives)[gDyingPlayerIndex] == 0) {
            ms->missionResult = 3;
            gMissionEventRequests |= 1;
        } else {
            stageSoundCueRequestByIdAndParam(0x1D, 0x37, 0, 1);
            gMissionMode = 1;
            rs64_milestone("player_down");
        }
    }
    gMissionModeStep = 0;
    gMissionModeTimer = 0.0f;
    return 1;
}

struct Vec3Copy {
    f32 v[3];
};
struct PrimaryViewSetupView {
    void *pad0[4];
    s32 width;
    s32 height; /* SceneViewCamera.height */
    s32 pad18[2];
    f32 fov;    /* SceneViewCamera.fov */
};

extern f32 gHudOpacity; // defined f32 in hud_and_pause_menu.c
u16 getScreenWidth(void);
u16 getScreenHeight(void);
void setSubtitleOverlayScreenPos(s16, s16);
void resetTerrainTextureCacheLists(void);
void resetTargetingHudStates(void);

s32 beginCutsceneCamera(void) {
    struct PrimaryViewSetupView *view;
    s32 barHeight;
    s32 screenWidth;

    if (gMissionMode != 7 && gMissionMode != 0) {
        return 0;
    }
    if (gCutsceneCameraItemName != gCableCamItemName) {
        *(struct Vec3Copy *)gCameraItemReferencePos = *(struct Vec3Copy *)((u8 *)getLevelDatItemByName(gCutsceneCameraItemName) + 0x10);
        gMissionFlags |= 8;
        lookupActivePlayerCraftGridCell();
    }
    startLevelDatCamera(0, gCutsceneCameraItemName);
    view = (struct PrimaryViewSetupView *)&gSceneViewSlots[0].cam;
    setTerrainViewDistanceScale(1.3176471f);
    view->fov = 49.330357f;
    view->height = (getScreenHeight() * 170) / 224;
    barHeight = (getScreenHeight() - view->height) / 2;
    screenWidth = getScreenWidth();
    setScreenColorOverlay(0, 0, (u16)barHeight, screenWidth, getScreenHeight() - (barHeight + 1), 0, 0, 0);
    setSubtitleOverlayScreenPos(0, -4);
    gHudOpacity = 0.0f;
    gMissionMode = 7;
    gMissionModeStep = 0;
    gMissionModeTimer = 0.0f;
    gMissionFlags |= 0x104;
    gBlackFramesLeft = 3;
    resetTerrainTextureCacheLists();
    releaseFlaggedMeshInstanceMeshes(NULL);
    despawnCraftAnimationSlotNpcs(0);
    rs64_milestone("mission_cutscene");
    return 1;
}

s32 endCutsceneCamera(void) {
    struct PrimaryViewSetupView *view;
    struct MissionState *ms;
    s32 mode;

    if (gPlayers[0].inner.stateFlags.word & 0x380000) {
        ms = &gMissionState;
        if (--((s8 *)ms->numLives)[gDyingPlayerIndex] == 0) {
            ms->missionResult = 3;
            gMissionEventRequests |= 1;
            return 1;
        }
    }
    if (gMissionEventRequests & 0xC) {
        mode = 3;
        if (gMissionEventRequests & 4) {
            mode = 4;
        }
        gMissionMode = mode;
        gMissionEventRequests &= ~4;
        gMissionEventRequests &= ~8;
        gMissionModeStep = 0;
        gMissionModeTimer = 0.0f;
        return 1;
    }
    gMissionFlags &= ~8;
    resetTargetingHudStates();
    despawnCraftAnimationSlotNpcs(0);
    loadPlayerStartPosition(&gPlayers[0].inner, gPlayers[0].inner.frame.v.pos);
    resetPlayerViewCamerasForCraft(0);
    view = (struct PrimaryViewSetupView *)&gSceneViewSlots[0].cam;
    setTerrainViewDistanceScale(1.0f);
    view->height = getScreenHeight();
    view->fov = 65.0f;
    disableScreenColorOverlay();
    setSubtitleOverlayScreenPos(gGameSettings.vehicleId == 4 ? 0 : 0x24, -10);
    gMissionMode = 0;
    gMissionModeStep = 0;
    gMissionModeTimer = 0.0f;
    gBlackFramesLeft = 3;
    gMissionFlags &= ~4;
    gMissionFlags &= ~0x100;
    resetTerrainTextureCacheLists();
    releaseFlaggedMeshInstanceMeshes(NULL);
    if (gPlayers[0].inner.stateFlags.word & 0x780000) {
        resetSecondaryWeaponCount();
        gMissionMode = 1;
        gMissionModeStep = 1;
        gMissionModeTimer = 0.0f;
        gMissionEventRequests &= ~2;
    }
    return 1;
}

static void rs64FrameCutscene(void) {
    struct SceneViewCamera *view = &gSceneViewSlots[0].cam;
    s32 full = rs64_widescreen_wide_scale() > 1.0f;
    s32 bar;

    if (view->fov != (full ? RS64_CUTSCENE_FOV : RS64_CUTSCENE_FULL_FOV)) {
        return;
    }
    if (full) {
        view->fov = RS64_CUTSCENE_FULL_FOV;
        view->height = getScreenHeight();
        setTerrainViewDistanceScale(1.0f);
        disableScreenColorOverlay();
        setSubtitleOverlayScreenPos(0, -31);
        return;
    }
    view->fov = RS64_CUTSCENE_FOV;
    view->height = rs64_cutscene_height(getScreenHeight());
    bar = (getScreenHeight() - view->height) / 2;
    setTerrainViewDistanceScale(1.3176471f);
    setScreenColorOverlay(0, 0, bar, getScreenWidth(), getScreenHeight() - (bar + 1), 0, 0, 0);
    setSubtitleOverlayScreenPos(0, -4);
}

s32 pauseMission(void);
s32 resumeMission(void);
s32 beginCutsceneCamera(void);
s32 handlePlayerKilledOrMissionEnd(s32 eventId);
s32 endCutsceneCamera(void);
s32 playerXwingUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerYwingUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerAwingUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerVwingUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerSnowSpeederUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerFalconUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerTieInterceptorUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 playerT16Update(struct NpcContext *self, u16 msg, void *arg);
s32 playerNabooStarfighterUpdate(struct NpcContext *self, u16 msg, void *arg);

typedef s32 (*MissionEventFn)(u8, f32);
struct MissionEventHandler missionEventHandlers[10] = {
    { 4, (MissionEventFn)pauseMission },
    { 5, (MissionEventFn)resumeMission },
    { 6, (MissionEventFn)beginCutsceneCamera },
    { 1, (MissionEventFn)handlePlayerKilledOrMissionEnd },
    { 2, (MissionEventFn)handlePlayerKilledOrMissionEnd },
    { 3, (MissionEventFn)handlePlayerKilledOrMissionEnd },
    { 7, (MissionEventFn)endCutsceneCamera },
    { 0, (MissionEventFn)beginMissionExitFade },
    { 8, (MissionEventFn)advanceRespawnSequence },
    { 0xFF, 0 },
};
char *playerCraftHobObjectNames[9] = { "xwing", "ywing", "awing", "vwing", "snowspeeder", "falcon", "tieinter", "t16", "koelsch" };
npc_update playerCraftUpdateFunctions[9] = {
    playerXwingUpdate, playerYwingUpdate, playerAwingUpdate, playerVwingUpdate, playerSnowSpeederUpdate,
    playerFalconUpdate, playerTieInterceptorUpdate, playerT16Update, playerNabooStarfighterUpdate,
};
u32 D_mission_overlay_8010B3E8[2] = { 0x00000000, 0x27BDFFE8 };
extern f32 gLevelCenter[3];
extern char *playerCraftCockpitHobNames[];
s32 cockpitModelNpcHandler(struct NpcContext *self, u16 msg, void *arg);
s32 playerAtStUpdate(struct NpcContext *self, u16 msg, void *arg);
char *strcpy(char *, const char *);

void choosePlayerCraftAssets(enum PlayerCraft *crafts) {
    char path[80];
    f32 pos[8];
    s32 i;

    gLevelCenter[1] = 0.0f;
    gLevelCenter[0] = gLevelTerrain.extentX[0] + (gLevelTerrain.extentX[1] - gLevelTerrain.extentX[0]) * 0.5f;
    gLevelCenter[2] = gLevelTerrain.extentZ[0] + (gLevelTerrain.extentZ[1] - gLevelTerrain.extentZ[0]) * 0.5f;
    if (gCurrentLevel == 0x14) {
        gPlayers[0].inner.vehicleId = CRAFT_XWING;
        sprintf(path, "imp_stuff/atst_hi");
        load_hmt_and_hob(path, 0, 0, 0);
        pos[0] = 0.0f;
        spawnNpcOfType(playerAtStUpdate, pos, 2, 100);
        sprintf(path, "pl_crafts/%s", playerCraftCockpitHobNames[0]);
        load_hmt_and_hob(path, 0, 0, 0);
        gPlayers[0].inner.cockpitNpcSlot = spawnNpcOfType(cockpitModelNpcHandler, pos, 4, 100);
        return;
    }
    for (i = 0; i < 1; i++) {
        struct player_struct *p = &gPlayers[i];
        if (p->isPresent != 0) {
            p->inner.vehicleId = crafts[i];
            if (!isHobObjectLoaded(playerCraftHobObjectNames[p->inner.vehicleId])) {
                sprintf(path, "%s/%s", p->inner.vehicleId != CRAFT_TIEINTER ? "pl_crafts" : "imp_stuff",
                        playerCraftHobObjectNames[p->inner.vehicleId]);
                if (p->inner.vehicleId == CRAFT_VWING && (gGameSettings.cheatCodeFlags[0] & 2)) {
                    strcpy(path, "pl_crafts/rmobil");
                }
                /* The Naboo starfighter passes its cheat hash word in the animColors slot (as the original does). */
                load_hmt_and_hob(path, p->inner.vehicleId == CRAFT_KOELSCH ? (f32 *)gGameSettings.nabooStarfighterCheatHash : NULL,
                                 p->inner.vehicleId == CRAFT_KOELSCH ? -0x7FFF : 1, 0x10000);
            }
            pos[0] = i;
            spawnNpcOfType(playerCraftUpdateFunctions[p->inner.vehicleId], pos, 4, 100);
            if (!isHobObjectLoaded(playerCraftCockpitHobNames[p->inner.vehicleId])) {
                sprintf(path, "pl_crafts/%s", playerCraftCockpitHobNames[p->inner.vehicleId]);
                load_hmt_and_hob(path, 0, 1, 0x10000);
            }
            p->inner.cockpitNpcSlot = spawnNpcOfType(cockpitModelNpcHandler, pos, 4, 100);
        }
    }
}

void endMissionCleanup(void) {
    rs64_bottom_mission_ended();
    missionStats.completion_time = gMissionElapsedTime;
    stopAllMusicWithFade(0.8f);
    resetSpeechSubsystem();
    finalizeCurrentSpeechBuffer();
    freeSubtitleOverlay();
    freeEffectAssetBuffers();
    missionCleanupNoopHook();
    freeTxtFile();
    destroyNpcContextArrays();
    freeParticlePool();
    teardownAudioListenerNode();
    silenceAndFreeSndData();
    freeAnimationPhasePool();
    rs64_far_props_end();
    freeAllHobFiles();
    freeNpcSlotArray();
    freeLevelDatBuffers();
    teardownLevelTerrain();
    stopMusicAndResetAudio();
    reset_and_free_model_animations();
    calculateFriendliesSaved();
    freeAllObjectContextPoolNodes();
}


void tickMissionModeFailed(void) {
    if (gMissionModeStep == 0 && isSpeechIdle()) {
        gMissionState.missionResult = 2;
        gMissionEventRequests |= 1;
        gMissionModeStep += 1;
    }
}

void tickMissionModeComplete(void) {
    if (gMissionModeStep == 0 && isSpeechIdle()) {
        gMissionState.missionResult = 1;
        gMissionEventRequests |= 1;
        gMissionModeStep += 1;
    }
}

void tickMissionModePaused(void) {
}


void tickMissionModeExitFade(f32 dt) {
    struct rgba color;

    rs_memset(&color, 0, 4);
    color.a = 0xFF;
    if (gMissionModeTimer > 0.5f) {
        if (gMissionModeTimer - dt <= 0.5f) {
            startHudScreenFade(&color, 2.0f);
        }
    }
    gMissionModeTimer -= dt;
    if (gMissionModeTimer < 0.0f) {
        gMissionFlags |= 0x40;
    }
}

void resetMusicZones(void);

void tickMissionModeRespawn(f32 dt) {
    gMissionModeTimer += dt;
    if (gMissionModeStep == 0 && gMissionModeTimer > 7.0f) {
        gMissionModeStep = 1;
    } else if (gMissionModeStep == 1) {
        slotDispatcherIter(getPlayerNpcSlot(gDyingPlayerIndex), 0xC, 0);
        gMissionModeTimer = 0.0f;
        gMissionModeStep = 2;
    } else if (gMissionModeStep == 2) {
        if (gMissionModeTimer >= 1.0f) {
            resetHudLivesAndRadar();
            runLevelRespawnHook();
            commitStagedSongAndPlay();
            resetMusicZones();
            resetSpeechSubsystem();
            clearSpeechActiveFlags();
            gMissionMode = 0;
            rs64_milestone("player_respawn");
        }
    }
}

s32 beginMissionExitFade(void) {
    s32 i;

    for (i = 0; i < 1; i++) {
        gPressOnlyButtonMask[i] &= ~gControllerBindings[i].asStruct.fire_blasters;
    }
    if (gMissionMode != 6) {
        gMissionMode = 6;
        sndVolume(0U, 0x3E8U, 0xFFU);
        gMissionModeTimer = 1.1f;
    }
    return 1;
}

s32 advanceRespawnSequence(void) {
    if (gMissionMode == 1) {
        stopAllMusicWithFade(0.75f);
        if (!rs64_fixed_step()) {
            gMissionModeStep += 1;
        }
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/mission_flow", fake_func_800FBE14);

// DO NOT DELETE ME I AM REQUIRED FOR MATCHING
const u32 rodata_pad_0FAE50[] = {
    0x3C018005,
    0xC420FED0,
};
