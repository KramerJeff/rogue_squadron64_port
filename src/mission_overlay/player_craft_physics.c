// Player craft physics shared by every player_* craft file: per-frame flight (updatePlayerCraftPhysics: stick input,
// auto-level, flight limits, ground effects, collisions), the death spiral, crash and wreck modes (craft flags 8, 0x10,
// 0x20), damage, hits and health regeneration, controller rumble patterns (gRumblePatterns) and the craft's speech
// clips (once-per-level and random damage lines). Entry points: initPlayerCraftMovementMode, updatePlayerCraftPhysics,
// handlePlayerCraftHit, loadPlayerStartPosition, start/stopPlayerRumblePattern, playSpeechClipOncePerLevel.
#include <stddef.h>
#include "common.h"
#include "main/192E0.h"
#include "main/matrix_frame_math.h"
#include "main/scene_slots.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "mission_overlay/mission_flow.h"

#include "controller_settings.h"
#include "game_settings.h"
#include "mission_state.h"
#include "hmp.h"
#include "levels.h"
#include "player.h"
#include "hob.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"

#include "main/controller_si_polling.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/cockpit_model.h"
#include "main/craft_npc_spawning.h"
#include "main/random_numbers.h"
#include "main/explosion_effects.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/debris_npcs.h"
#include "main/speech_playback.h"
#include "main/effect_objects.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/craft_animation_slots.h"
#include "main/string_utils.h"
#include "mission_overlay/song_slots_cues.h"
#include "main/terrain_sampling.h"
#include "main/terrain_grid_raster.h"

u32 gOnceSpeechClipIds[16];
u8 gOnceSpeechClipPlayed[16];
f32 gFlightLimitMinX;
f32 gFlightLimitMaxX;
f32 gFlightLimitMinZ;
f32 gFlightLimitMaxZ;
f32 gFlightLimitMinY;
f32 gFlightLimitMaxY;
u32 D_mission_overlay_8010B7A8[2];
u16 rumblePatternOnTimes[13][20];
u32 D_mission_overlay_8010B9B8[2];
u16 rumblePatternOffTimes[13][20];
u32 D_mission_overlay_8010BBC8[2];
struct PlayerRumblePattern {
    u16 len;       /* total time */
    u16 stepCount;
    u16 *onTimes;  /* motor-on time of each step */
    u16 *offTimes; /* motor-off time of each step */
};
u8 gRumblePatterns[13][sizeof(struct PlayerRumblePattern)];
f32 gGroundPitchBlend;
f32 gGroundRollBlend;

u32 damageSpeechClips[] = {
    0x0000010F,
    0x00000110,
    0x00000111,
    0x00000113,
    0x00000114,
    0x00000115,
};

u32 damageSpeechClipsCalamari[] = {
    0x000001E4,
    0x000001F7,
    0x000001E8,
    0x00000221,
    0x000001EE,
    0x00000222,
};

f32 gSpeechCooldownTimer = 0.0f;

u32 gLastSpeechClipId = 0xFFFFFFFF;

u8  gLowHealthWarningPending = 0x01;

u8  gAutoLevelPitchActive = 0x00;

u16 rumblePatternLengths[] = {
    0x00FA,
    0x00C8,
    0x012C,
    0x0190,
    0x0064,
    0x00FA,
    0x00FA,
    0x00FA,
    0x03E8,
    0x00FA,
    0x00FA,
    0x0FA0,
    0x07D0,
    0x0000,
};

u16 rumblePatternStepCounts[] = {
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0014,
    0x0000,
};

u16 rumblePatternFirstOnTimes[] = {
    0x001E,
    0x000A,
    0x0014,
    0x001E,
    0x000A,
    0x0014,
    0x001E,
    0x0014,
    0x003C,
    0x0014,
    0x001E,
    0x012C,
    0x0028,
    0x0000,
};

u16 rumblePatternFirstOffTimes[] = {
    0x0014,
    0x0028,
    0x001E,
    0x0014,
    0x0028,
    0x001E,
    0x0014,
    0x0028,
    0x000A,
    0x0014,
    0x0014,
    0x012C,
    0x0014,
    // DO NOT DELETE US WE ARE REQUIRED FOR MATCHING
    0x96A8,
    0x4602,
    0x0002,
};




static inline void startPlayerRumblePatternInline(struct inner_player_struct *craft, s32 patternId) {
    if (gGameSettings.unlockAndSettingsFlags[1] & 0x60) {
        return;
    }
    if (gMissionMode != 0) {
        return;
    }
    if (patternId < craft->rumblePatternId && isRumbleSlotActive((u8)craft->playerIndex)) {
        return;
    }
    if (craft->rumbleHandle != -1) {
        stopRumbleEffect(craft->rumbleHandle);
    }
    craft->rumbleHandle = startRumbleEffect((u8)craft->playerIndex, (UNIDENTIFIED_TYPE *)gRumblePatterns[patternId]);
    if (craft->rumbleHandle != -1) {
        craft->rumblePatternId = patternId;
    }
}

void initPlayerRumblePatterns(struct inner_player_struct *craft) {
    struct PlayerRumblePattern *pattern;
    s32 i;
    s32 j;
    f32 onTime;
    f32 offTime;

    stopAllRumbleEffects();
    clearControllerPakPresence((u8)craft->playerIndex);
    craft->rumblePatternId = 0;
    craft->rumbleHandle = -1;
    for (i = 0; i < 13; i++) {
        pattern = &((struct PlayerRumblePattern *)gRumblePatterns)[i];
        // indexed by the player index, not by i: every pattern gets the same length and step count
        pattern->len = rumblePatternLengths[craft->playerIndex];
        pattern->stepCount = rumblePatternStepCounts[craft->playerIndex];
        pattern->onTimes = rumblePatternOnTimes[i];
        pattern->offTimes = rumblePatternOffTimes[i];
        onTime = rumblePatternFirstOnTimes[i];
        offTime = rumblePatternFirstOffTimes[i];
        for (j = 0; j < rumblePatternStepCounts[craft->playerIndex]; j++) {
            rumblePatternOnTimes[i][j] = onTime;
            rumblePatternOffTimes[i][j] = offTime;
            onTime *= 1.1f;
            offTime *= 0.9f;
        }
    }
}

struct UnkVec3f {
    f32 x, y, z;
};

struct UnkPlayerMtx {
    f32 m[0xA8];
};

extern Vec3f gLevelCenter;
void normalizeVec3IfNonZero(Vec3f);

#include "fp_asm_helpers.h"

void steerCraftBackInsideFlightBounds(struct inner_player_struct *craft, f32 dt) {
    Vec3f a;
    struct UnkVec3f b;
    f32 *pos;
    struct UnkPlayerMtx *mtx;
    f32 dist;
    f32 tilt;
    f32 dot;
    f32 turnAngle;

    pos = craft->frame.v.pos;
    dist = 0.0f;
    if (pos[0] < gFlightLimitMinX) {
        dist = gFlightLimitMinX - pos[0];
    }
    if (gFlightLimitMaxX < pos[0]) {
        dist = pos[0] - gFlightLimitMaxX;
    }
    if (pos[2] < gFlightLimitMinZ) {
        dist = gFlightLimitMinZ - pos[2];
    }
    if (gFlightLimitMaxZ < pos[2]) {
        dist = pos[2] - gFlightLimitMaxZ;
    }
    mtx = &((struct UnkPlayerMtx *)gPlayerCraftMatrices)[craft->playerIndex];
    a[0] = mtx->m[0];
    a[1] = mtx->m[3];
    a[2] = mtx->m[6];
    b.x = 0.0f;
    b.y = -1.0f;
    b.z = 0.0f;
    tilt = fabsfAsm(asinfApprox(vec3Dot(a, (f32 *)&b)) * 57.29578f);
    if (dist > 0.0f) {
        craft->stateFlags.flags |= 2;
        a[0] = gLevelCenter[0] - pos[0];
        a[1] = gLevelCenter[1] - pos[1];
        a[2] = gLevelCenter[2] - pos[2];
        a[1] = 0.0f;
        normalizeVec3IfNonZero(a);
        b = *(struct UnkVec3f *)craft->frame.v.fwd;
        b.y = 0.0f;
        normalizeVec3IfNonZero((f32 *)&b);
        dot = vec3Dot((f32 *)&b, a);
        dist = a[0] * b.z - a[2] * b.x;
        if (dot < 0.9961946f && tilt < 10.0f) {
            turnAngle = 90.0f - asinfApprox(dot) * 57.29578f;
            if (dist < 0.0f) {
                craft->flightParams[3] = turnAngle * dt;
            } else {
                craft->flightParams[3] = -(turnAngle * dt);
            }
        }
    } else {
        craft->stateFlags.flags &= ~2;
    }
}

void initOnceSpeechClips(void) {
    s32 i;

    for (i = 0; i < 14; i++) {
        gOnceSpeechClipPlayed[i] = 0;
    }
    gOnceSpeechClipIds[0]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x104 : 0x28C;
    gOnceSpeechClipIds[1]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x272 : 0x28C;
    gOnceSpeechClipIds[2]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x134 : 0x28C;
    gOnceSpeechClipIds[3]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x122 : 0x206;
    gOnceSpeechClipIds[4]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x123 : 0x207;
    gOnceSpeechClipIds[5]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x124 : 0x208;
    gOnceSpeechClipIds[6]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x12B : 0x20F;
    gOnceSpeechClipIds[7]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x12E : 0x212;
    gOnceSpeechClipIds[8]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x12F : 0x213;
    gOnceSpeechClipIds[9]  = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x12D : 0x211;
    gOnceSpeechClipIds[10] = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x130 : 0x214;
    gOnceSpeechClipIds[11] = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x131 : 0x28C;
    gOnceSpeechClipIds[12] = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x132 : 0x28C;
    gOnceSpeechClipIds[13] = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x133 : 0x28C;
}

void playRandomDamageSpeech(struct inner_player_struct *craft) {
    s32 clip;
    f32 t;

    clip = gLastSpeechClipId;
    if (gSpeechCooldownTimer > 0.0f) {
        return;
    }
    if ((f32)(rand() & 0x3F) * 0.015625f >= 0.5f) {
        return;
    }
    if ((u32)clip == gLastSpeechClipId) {
        do {
            if (gGameSettings.currentLevel != LEVEL_CALAMARI) {
                clip = damageSpeechClips[(s32)((f32)(rand() & 0x3F) / 10.666667f)];
            } else {
                clip = damageSpeechClipsCalamari[(s32)((f32)(rand() & 0x3F) / 10.666667f)];
            }
        } while ((u32)clip == gLastSpeechClipId);
    }
    switch (craft->craftType) {
        case 0:
        case 1:
        case 8:
            if (gLowHealthWarningPending != 1) {
                break;
            }
            if ((f32)(rand() & 0x3F) * 0.015625f < 0.2f && gLastSpeechClipId != 0x112 &&
                craft->currentHealth / craft->maxHealth > 0.25f) {
                clip = 0x112;
                gLastSpeechClipId = clip;
                goto play;
            }
            if ((f32)(rand() & 0x3F) * 0.015625f < 0.1f) {
                do {
                    t = (f32)(rand() & 0x3F) * 0.03125f;
                    clip = gGameSettings.currentLevel != LEVEL_CALAMARI ? t + 265.0f : t + 652.0f;
                } while ((u32)clip == gLastSpeechClipId);
                if ((u32)clip != gLastSpeechClipId && clip != 0x28C) {
                    playSpeechClip(clip, 0x73, 0.0f, 0);
                    gLastSpeechClipId = clip;
                    gSpeechCooldownTimer = 5.0f;
                }
                gLastSpeechClipId = clip;
                clip = (f32)(rand() & 0x3F) * 0.03125f + (gGameSettings.currentLevel != LEVEL_CALAMARI ? 620.0f : 652.0f);
                goto play;
            }
            if ((f32)(rand() & 0x3F) * 0.015625f < 0.1f) {
                clip = gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x102 : 0x28C;
                break;
            }
            goto play;
    }
    gLastSpeechClipId = clip;
play:
    playSpeechClip(clip, 0x73, 0.0f, 1);
    gSpeechCooldownTimer = 5.0f;
}

void applyCraftPushVelocity(struct inner_player_struct *craft, f32 dt) {
    f32 speed;

    craft->frame.v.pos[0] += craft->pushVelocity[0] * dt;
    craft->frame.v.pos[1] += craft->pushVelocity[1] * dt;
    craft->frame.v.pos[2] += craft->pushVelocity[2] * dt;
    if (craft->pushVelocity[0] != 0.0f || craft->pushVelocity[1] != 0.0f || craft->pushVelocity[2] != 0.0f) {
        speed = vec3Length(craft->pushVelocity);
        if (speed < 10.0f) {
            startPlayerRumblePatternInline(craft, 3);
        } else if (speed < 20.0f) {
            startPlayerRumblePatternInline(craft, 2);
        } else {
            startPlayerRumblePatternInline(craft, 1);
        }
    }
    craft->pushVelocity[0] = craft->pushVelocity[1] = craft->pushVelocity[2] = 0.0f;
}


struct PlayerCraftFlagsView {
    u8 pad000[offsetof(struct player_struct, inner.stateFlags.flags)];
    u16 craftFlags; /* gPlayers[i].inner.stateFlags.flags */
    u8 pad186[sizeof(struct player_struct) - offsetof(struct player_struct, inner.stateFlags.flags) - sizeof(u16)];
};
extern u8 D_main_bss_80138058[];

void startCraftGroundWashSound(struct inner_player_struct *craft) {
    s32 surface;

    if (craft->groundSoundActive == 0 && gMissionMode == 0 &&
        (((struct PlayerCraftFlagsView *)gPlayers)[craft->playerIndex].craftFlags & 1)) {
        craft->groundSoundActive = 1;
        surface = isTerrainCellBlockedAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058);
        switch (surface) {
            case 0:
            default:
                sndAddEmitter((struct SndEmitter *)&craft->groundSoundNode, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 18.0f, 0.6f, 15, 0x7E, 0x7D, 0x50);
                break;
            case 1:
                sndAddEmitter((struct SndEmitter *)&craft->groundSoundNode, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 18.0f, 0.6f, 15, 0x7F, 0x7D, 0x50);
                break;
        }
    }
}

/* sampleTerrainSurfaceAtWorldXz output: 10 floats, the surface normal at +0xC */
struct TerrainSample {
    f32 unk00[3];
    struct Struct3f normal; /* 0x0C */
    f32 unk18[4];
};

/* inner_player_struct 0x1A4: two smoothed ground normals (u32 groundNormals[6] in player.h) */
struct PlayerNormalView {
    u8 pad000[offsetof(struct inner_player_struct, groundNormals)];
    struct Struct3f n[2];
};

/* view of the camera effect object gSceneViewSlots[0].camera points to: only the mode word at 0x4 is read */
struct CameraViewModeView {
    u16 unk0;
    u16 unk2;
    u16 viewMode;
};

/* the callers saw a u16 first parameter (lhu); defined with s16 in main/explosion_effects.c */
f32 sinf(f32);
f32 cosf(f32);

void updateCraftGroundEffectsAndAltitudeLimits(struct inner_player_struct *craft, f32 dt, f32 *pitch, f32 *yaw, f32 *roll, u8 *autoLevelPitch,
                        u8 *autoLevelRoll) {
    struct TerrainSample ground[2];
    f32 ang[4];
    struct Struct3f tmp;
    f32 p[3];
    f32 axis[3];
    f32 q[4];
    u8 buf[12];
    f32 effectScaleA;
    f32 effectScaleB;
    f32 groundEffectHeight;
    f32 heightAboveGround;
    f32 depth UB_INIT(0);
    f32 ceilingAltitude;
    f32 floorAltitude;
    f32 lim;
    f32 altitude;
    f32 rampStart;
    f32 f;
    f32 t;
    u32 i;

    rs_memset(buf, 0, 0xC);
    if (craft->groundSoundActive != 0 && gMissionMode == 0 &&
        (((struct PlayerCraftFlagsView *)gPlayers)[craft->playerIndex].craftFlags & 1)) {
        sndUpdateEmitter((struct SndEmitter *)&craft->groundSoundNode, (struct SndFVector *)craft->frame.v.pos,
                                  (struct SndFVector *)craft->frame.v.fwd, 0x7D);
    }
    heightAboveGround = sampleTerrainHeightAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058, 0) - craft->frame.v.pos[1];
    effectScaleA = 0.4f;
    effectScaleB = 0.7f;
    groundEffectHeight = 0.2f;
    switch (craft->craftType) {
        case 0:
        case 1:
            break;
        case 2:
            effectScaleA = 0.2f;
            break;
        case 3:
            groundEffectHeight = 0.3f;
            break;
        case 4:
            groundEffectHeight = 0.25f;
            effectScaleA = -0.2f;
            effectScaleB = 0.2f;
            if (heightAboveGround < groundEffectHeight) {
                if (((struct CameraViewModeView *)gSceneViewSlots[0].camera)->viewMode != 3) {
                    spawnGatedDistanceEffectPair(craft->npcSlot, (struct UnkTrailSource *)craft->frame.v.pos, effectScaleA, 4.0f, -85.0f, 0.05f, 0.2f, buf, effectScaleB);
                }
                startCraftGroundWashSound(craft);
            } else if (craft->groundSoundActive != 0) {
                craft->groundSoundActive = 0;
                sndRemoveEmitter(&craft->groundSoundNode);
            }
            groundEffectHeight = -10.0f;
            break;
        case 5:
            groundEffectHeight = 0.4f;
            effectScaleA = 1.0f;
            effectScaleB = 1.8f;
            break;
        case 6:
            effectScaleA = 0.2f;
            effectScaleB = 0.5f;
            break;
        case 7:
            effectScaleA = 0.5f;
            groundEffectHeight = 0.4f;
            effectScaleB = 1.0f;
            break;
        case 8:
            effectScaleA = effectScaleB = 0.2f;
            break;
    }
    if (heightAboveGround < groundEffectHeight) {
        if (((struct CameraViewModeView *)gSceneViewSlots[0].camera)->viewMode != 3) {
            spawnGatedDistanceEffectPair(craft->npcSlot, (struct UnkTrailSource *)craft->frame.v.pos, effectScaleA, 10.0f, 60.0f, 0.2f, 0.5f, buf, effectScaleB);
        }
        startCraftGroundWashSound(craft);
    } else if (craft->groundSoundActive != 0) {
        craft->groundSoundActive = 0;
        sndRemoveEmitter(&craft->groundSoundNode);
    }
    switch (craft->craftType) {
        case 3:
        case 4:
            f = craft->flightParams[7] * dt;
            p[0] = craft->frame.v.pos[0] + craft->frame.v.fwd[0] * f;
            p[1] = craft->frame.v.pos[1] + craft->frame.v.fwd[1] * f;
            p[2] = craft->frame.v.pos[2] + craft->frame.v.fwd[2] * f;
            depth = -sampleTerrainSurfaceAtWorldXz(p[0], p[2], D_main_bss_80138058, (f32 *)&ground[0]);
            ceilingAltitude = craft->flightParams[15] + depth;
            floorAltitude = -gFlightLimitMaxY;
            lim = -gFlightLimitMinY;
            if (ceilingAltitude > lim) {
                ceilingAltitude = lim;
            }
            craft->flightParams[13] = -craft->frame.v.pos[1];
            f = craft->flightParams[7] * dt * 10.0f;
            p[0] = craft->frame.v.pos[0] + craft->frame.v.fwd[0] * f;
            p[1] = craft->frame.v.pos[1] + craft->frame.v.fwd[1] * f;
            p[2] = craft->frame.v.pos[2] + craft->frame.v.fwd[2] * f;
            sampleTerrainSurfaceAtWorldXz(p[0], p[2], D_main_bss_80138058, (f32 *)&ground[1]);
            break;
        default:
            craft->flightParams[13] = -craft->frame.v.pos[1];
            floorAltitude = -gFlightLimitMaxY;
            ceilingAltitude = -gFlightLimitMinY;
            break;
    }
    rampStart = ceilingAltitude - 2.5f;
    altitude = craft->flightParams[13];
    if (rampStart <= altitude) {
        if (altitude < ceilingAltitude) {
            f = 1.0f - (altitude - rampStart) / 2.5f;
        } else {
            f = 0.0f;
        }
        if (craft->frame.v.fwd[1] < 0.0f && 0.0f < craft->flightParams[7]) {
            tmp = *(struct Struct3f *)craft->frame.v.fwd;
            craft->frame.v.fwd[1] *= f;
            normalize_vector(craft->frame.v.fwd);
            vec3Cross(axis, (f32 *)&tmp, craft->frame.v.fwd);
            quatFromAxisAngleSafe(q, axis, acosfApprox(vec3Dot((f32 *)&tmp, craft->frame.v.fwd)) * 57.295776f);
            rotateVec3ByQuat(q, (f32 *)&tmp, craft->frame.v.fwd);
            tmp = *(struct Struct3f *)craft->frame.v.up;
            rotateVec3ByQuat(q, (f32 *)&tmp, craft->frame.v.up);
            *pitch *= f;
            if (craft->flightParams[4] < 0.0f) {
                craft->flightParams[4] *= f;
            }
        }
        if (f == 0.0f) {
            craft->frame.v.pos[1] += (craft->flightParams[13] - ceilingAltitude) * 0.5f;
        }
    } else if (craft->craftType == 3 || craft->craftType == 4) {
        f32 top;
        f32 bottom;

        depth = -depth - craft->frame.v.pos[1];
        if (craft->craftType == 4) {
            top = 0.5f;
            bottom = 0.25f;
        } else {
            top = 0.7f;
            bottom = 0.35f;
        }
        if (depth <= top) {
            if (bottom < depth) {
                f = (top - depth) / (top - bottom);
            } else {
                f = 1.0f;
            }
            if (craft->groundNormalsValid != 0) {
                for (i = 0; i < 2; i++) {
                    if (((struct PlayerNormalView *)craft)->n[i].x < ground[i].normal.x) {
                        ((struct PlayerNormalView *)craft)->n[i].x += dt * 0.5f;
                        if (ground[i].normal.x < ((struct PlayerNormalView *)craft)->n[i].x) {
                            ((struct PlayerNormalView *)craft)->n[i].x = ground[i].normal.x;
                        }
                    } else if (ground[i].normal.x < ((struct PlayerNormalView *)craft)->n[i].x) {
                        ((struct PlayerNormalView *)craft)->n[i].x -= dt * 0.5f;
                        if (((struct PlayerNormalView *)craft)->n[i].x < ground[i].normal.x) {
                            ((struct PlayerNormalView *)craft)->n[i].x = ground[i].normal.x;
                        }
                    }
                    if (((struct PlayerNormalView *)craft)->n[i].y < ground[i].normal.y) {
                        ((struct PlayerNormalView *)craft)->n[i].y += dt * 0.5f;
                        if (ground[i].normal.y < ((struct PlayerNormalView *)craft)->n[i].y) {
                            ((struct PlayerNormalView *)craft)->n[i].y = ground[i].normal.y;
                        }
                    } else if (ground[i].normal.y < ((struct PlayerNormalView *)craft)->n[i].y) {
                        ((struct PlayerNormalView *)craft)->n[i].y -= dt * 0.5f;
                        if (((struct PlayerNormalView *)craft)->n[i].y < ground[i].normal.y) {
                            ((struct PlayerNormalView *)craft)->n[i].y = ground[i].normal.y;
                        }
                    }
                    if (((struct PlayerNormalView *)craft)->n[i].z < ground[i].normal.z) {
                        ((struct PlayerNormalView *)craft)->n[i].z += dt * 0.5f;
                        if (ground[i].normal.z < ((struct PlayerNormalView *)craft)->n[i].z) {
                            ((struct PlayerNormalView *)craft)->n[i].z = ground[i].normal.z;
                        }
                    } else if (ground[i].normal.z < ((struct PlayerNormalView *)craft)->n[i].z) {
                        ((struct PlayerNormalView *)craft)->n[i].z -= dt * 0.5f;
                        if (((struct PlayerNormalView *)craft)->n[i].z < ground[i].normal.z) {
                            ((struct PlayerNormalView *)craft)->n[i].z = ground[i].normal.z;
                        }
                    }
                    normalize_vector((f32 *)&((struct PlayerNormalView *)craft)->n[i]);
                }
            } else {
                ((struct Struct3f *)craft->groundNormals)[0] = ground[0].normal;
                ((struct Struct3f *)craft->groundNormals)[1] = ground[1].normal;
                craft->groundNormalsValid = 1;
            }
            tmp.x = sinf(*yaw * -0.017453292f);
            tmp.y = 0.0f;
            tmp.z = cosf(*yaw * -0.017453292f);
            ang[0] = -asinfApprox(vec3Dot((f32 *)craft->groundNormals, (f32 *)&tmp)) * 57.295776f;
            ang[1] = -asinfApprox(vec3Dot((f32 *)&craft->groundNormals[3], (f32 *)&tmp)) * 57.295776f;
            t = tmp.z;
            tmp.z = -tmp.x;
            tmp.x = t;
            ang[2] = -asinfApprox(vec3Dot((f32 *)craft->groundNormals, (f32 *)&tmp)) * 57.295776f;
            ang[3] = -asinfApprox(vec3Dot((f32 *)&craft->groundNormals[3], (f32 *)&tmp)) * 57.295776f;
            ang[0] = ang[0] * 0.6f + ang[1] * 0.4f;
            ang[2] = -(ang[2] * 0.6f + ang[3] * 0.4f);
            if (0.0f < craft->flightParams[4]) {
                craft->flightParams[4] = 0.0f;
            }
            if (gStickNormalized[0][1] < -0.2f) {
                gGroundPitchBlend = 0.0f;
            } else {
                if (gGroundPitchBlend != f) {
                    if (gGroundPitchBlend < f) {
                        gGroundPitchBlend += dt * 1.25f;
                        if (f < gGroundPitchBlend) {
                            gGroundPitchBlend = f;
                        }
                    } else {
                        gGroundPitchBlend -= dt * 1.25f;
                        if (gGroundPitchBlend < f) {
                            gGroundPitchBlend = f;
                        }
                    }
                }
                *autoLevelPitch = 0;
                *pitch = (1.0f - gGroundPitchBlend) * *pitch + ang[0] * gGroundPitchBlend;
            }
            if (fabsfAsm(gStickNormalized[0][0]) > 0.2f) {
                gGroundRollBlend = 0.0f;
            } else {
                if (gGroundRollBlend != f) {
                    if (gGroundRollBlend < f) {
                        gGroundRollBlend += dt;
                        if (f < gGroundRollBlend) {
                            gGroundRollBlend = f;
                        }
                    } else {
                        gGroundRollBlend -= dt;
                        if (gGroundRollBlend < f) {
                            gGroundRollBlend = f;
                        }
                    }
                }
                *autoLevelRoll = 0;
                *roll = (1.0f - gGroundRollBlend) * *roll + ang[2] * gGroundRollBlend;
            }
            if (f == 1.0f) {
                craft->frame.v.pos[1] -= (bottom - depth) * 0.5f;
            }
        }
    } else if (altitude < floorAltitude - 2.5f) {
        if (altitude < floorAltitude) {
            f = 1.0f - (floorAltitude - altitude) / 2.5f;
        } else {
            f = 0.0f;
        }
        if (0.0f < craft->frame.v.fwd[1] && 0.0f < craft->flightParams[7]) {
            tmp = *(struct Struct3f *)craft->frame.v.fwd;
            craft->frame.v.fwd[1] *= f;
            normalize_vector(craft->frame.v.fwd);
            vec3Cross(axis, (f32 *)&tmp, craft->frame.v.fwd);
            quatFromAxisAngleSafe(q, axis, acosfApprox(vec3Dot((f32 *)&tmp, craft->frame.v.fwd)) * 57.295776f);
            rotateVec3ByQuat(q, (f32 *)&tmp, craft->frame.v.fwd);
            tmp = *(struct Struct3f *)craft->frame.v.up;
            rotateVec3ByQuat(q, (f32 *)&tmp, craft->frame.v.up);
            *pitch *= f;
            if (0.0f < craft->flightParams[4]) {
                craft->flightParams[4] *= f;
            }
        }
        if (f == 0.0f) {
            craft->frame.v.pos[1] -= (craft->flightParams[13] - floorAltitude) * 0.5f;
        }
    }
    gPlayers[craft->playerIndex].inner.craftMatrix.m[3][0] = craft->frame.v.pos[0];
    gPlayers[craft->playerIndex].inner.craftMatrix.m[3][1] = craft->frame.v.pos[1];
    gPlayers[craft->playerIndex].inner.craftMatrix.m[3][2] = craft->frame.v.pos[2];
}

struct SceneObjectEntry {
    u16 type;          /* 0x00 */
    u8  pad02[0xE];
    Vec3f pos;         /* 0x10 */
    u8  pad1C[0x44];
    s32 booleanIndex;  /* 0x60 */
    s32 countIndex;    /* 0x64 */
    s32 countMin;      /* 0x68 */
};

struct SceneObjectList {
    u32 count;
    u32 items;
};

extern s32 gObjectiveCounts[0x80];
extern u8  gObjectiveBooleans[0x80];

struct SceneObjectEntry *findNearestSceneObjectToPoint(f32 *point) {
    struct SceneObjectEntry *obj;
    struct SceneObjectEntry *best;
    u32 i;
    f32 bestDist;
    f32 dist;
    Vec3f delta;

    bestDist = 1e7f;
    best = NULL;
    for (i = 0; i < ((struct SceneObjectList *)gLevelDat.file)->count; i++) {
        obj = (struct SceneObjectEntry *)RS64_DAT_ITEM(((struct SceneObjectList *)gLevelDat.file)->items, i);
        if (obj->type != 2) {
            continue;
        }
        if (obj->booleanIndex != 0 && gObjectiveBooleans[obj->booleanIndex - 1] == 0) {
            continue;
        }
        if (obj->countIndex != 0 && gObjectiveCounts[obj->countIndex - 1] < obj->countMin) {
            continue;
        }
        delta[0] = point[0] - obj->pos[0];
        delta[1] = point[1] - obj->pos[1];
        delta[2] = point[2] - obj->pos[2];
        dist = vec3Length(delta);
        if (dist < bestDist) {
            bestDist = dist;
            best = obj;
        }
    }
    return best;
}

struct LevelStartItem {
    u8 pad00[0x10];
    struct UnkVec3f pos;  /* 0x10 */
    struct UnkVec3f rot;  /* 0x1C */
    u8 pad28[0x5C];
    f32 rangeMin;         /* 0x84 */
    f32 rangeMax;         /* 0x88 */
    f32 margin;           /* 0x8C */
};

void buildTransformMatrixFromEulerAngles(Mat4x3, f32, f32, f32);
void extractPosAndAnglesFromTransform(Mat4x3, Vec3f, Vec3f);

void loadPlayerStartPosition(struct inner_player_struct *craft, f32 *respawnPoint) {
    struct UnkVec3f rot;
    struct SceneObjectEntry *obj;
    struct LevelStartItem *item;

    if (respawnPoint == NULL || (obj = findNearestSceneObjectToPoint(respawnPoint)) == NULL) {
        item = getLevelDatItemByName("player_StartPosition");
        if (item != NULL) {
            craft->frame.v.pos[0] = item->pos.x;
            craft->frame.v.pos[1] = item->pos.y;
            craft->frame.v.pos[2] = item->pos.z;
            rot = item->rot;
            gFlightLimitMinX = gLevelTerrain.extentX[0] + item->margin;
            gFlightLimitMaxX = gLevelTerrain.extentX[1] - item->margin;
            gFlightLimitMinZ = gLevelTerrain.extentZ[0] + item->margin;
            gFlightLimitMaxZ = gLevelTerrain.extentZ[1] - item->margin;
            if (item->rangeMin < item->rangeMax) {
                gFlightLimitMinY = item->rangeMin;
                gFlightLimitMaxY = item->rangeMax;
            } else {
                gFlightLimitMinY = -15.0f;
                gFlightLimitMaxY = 15.0f;
            }
        } else {
            craft->frame.v.pos[0] = gLevelTerrain.extentX[0] + (gLevelTerrain.extentX[1] - gLevelTerrain.extentX[0]) * 0.5f;
            craft->frame.v.pos[2] = gLevelTerrain.extentZ[0] + (gLevelTerrain.extentZ[1] - gLevelTerrain.extentZ[0]) * 0.5f;
            craft->frame.v.pos[1] = sampleTerrainHeightAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058, 0) - 10.0f;
            gFlightLimitMinY = -15.0f;
            gFlightLimitMaxY = 15.0f;
            rot.x = 0.0f;
            rot.y = 0.0f;
            rot.z = 1.0f;
            gFlightLimitMinX = gLevelTerrain.extentX[0] + 15.0f;
            gFlightLimitMaxX = gLevelTerrain.extentX[1] - 15.0f;
            gFlightLimitMinZ = gLevelTerrain.extentZ[0] + 15.0f;
            gFlightLimitMaxZ = gLevelTerrain.extentZ[1] - 15.0f;
        }
    } else {
        craft->frame.v.pos[0] = obj->pos[0];
        craft->frame.v.pos[1] = obj->pos[1];
        craft->frame.v.pos[2] = obj->pos[2];
        rot = *(struct UnkVec3f *)&obj->pad1C;
    }
    buildTransformMatrixFromEulerAngles((void *)&gPlayerCraftMatrices[craft->playerIndex], 0.0f, 0.0f, 0.0f);
    rotateMat34X((void *)&gPlayerCraftMatrices[craft->playerIndex], rot.x);
    rotateMat34Y((void *)&gPlayerCraftMatrices[craft->playerIndex], rot.y);
    rotateMat34Z((void *)&gPlayerCraftMatrices[craft->playerIndex], rot.z);
    gPlayerCraftMatrices[craft->playerIndex].mtx.m[3][0] = craft->frame.v.pos[0];
    gPlayerCraftMatrices[craft->playerIndex].mtx.m[3][1] = craft->frame.v.pos[1];
    gPlayerCraftMatrices[craft->playerIndex].mtx.m[3][2] = craft->frame.v.pos[2];
    extractFrameFromMat34(craft->frame.m, (void *)&gPlayerCraftMatrices[craft->playerIndex]);
    extractPosAndAnglesFromTransform((void *)&gPlayerCraftMatrices[craft->playerIndex], (f32 *)&rot, craft->flightParams);
    clearObjectFlagBit4(getNpcContextByIndex(craft->npcSlot));
}



struct UnkPlayerVec2A0 {
    struct UnkVec3f angles;
    u8 pad0C[0x294];
};

extern u8 gDyingPlayerIndex;
void scaleVec3ByScalar(Vec3f, f32, Vec3f);

static inline void updateCraftScaledMatrix(struct inner_player_struct *craft) {
    struct UnkPlayerMtx *m;
    Mat4x3 scaleMtx;

    m = &((struct UnkPlayerMtx *)gPlayerCraftMatrices)[craft->playerIndex];
    m->m[9] = craft->frame.v.pos[0];
    m->m[10] = craft->frame.v.pos[1];
    m->m[11] = craft->frame.v.pos[2];
    if (craft->craftType == 5) {
        buildScaleMat34(scaleMtx, 0.021875f, 0.021875f, 0.021875f);
    } else {
        buildScaleMat34(scaleMtx, 0.0125f, 0.0125f, 0.0125f);
    }
    mat3x4Multiply((void *)m, (void *)scaleMtx, (void *)craft->object->meshdef0[0].mtx);
    *(struct UnkVec3f *)&gPlayers[craft->playerIndex].inner.craftAngles = *(struct UnkVec3f *)craft->flightParams;
}

static inline void destroySceneNpcsAndUnlinkInline(struct inner_player_struct *craft) {
    u16 npc;

    if (craft->npcChain != 0xFFFF) {
        while ((npc = getNextNpcIndexInChain(craft->npcChain)) != 0xFFFF) {
            destroyNpcSlotByIndex(npc);
        }
        destroyNpcSlotChain(craft->npcChain);
        craft->npcChain = 0xFFFFU;
    }
    if (craft->groundSoundActive != 0) {
        craft->groundSoundActive = 0U;
        sndRemoveEmitter(&craft->groundSoundNode);
    }
}

void resetHudInstancesAndUnbindNpcs(void);
void releaseSnowSpeederTowCable(void);

void crashPlayerCraft(struct inner_player_struct *craft, u8 hitGround) {
    Vec3f toCamera;
    Vec3f dir;
    f32 rot[4];
    u8 color[4] = { 0x9C, 0x52, 0x10, 0xFF };
    f32 ground[10];
    struct CameraObject *camera;
    void *crashCamera;
    u16 flags;
    u16 oldFlags;
    s32 i;
    s32 count;
    f32 cameraDist;
    f32 a;
    f32 b;

    flags = ((struct PlayerCraftFlagsView *)gPlayers)[craft->playerIndex].craftFlags;
    if (flags & 0x10) {
        return;
    }
    if (flags & 0x20) {
        return;
    }
    resetHudInstancesAndUnbindNpcs();
    releaseSnowSpeederTowCable();
    destroySceneNpcsAndUnlinkInline(craft);
    craft->npcChain = allocateNpcSlot(NULL);
    sampleTerrainHeightAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058, (f32 *)ground);
    if (ground[1] <= craft->frame.v.pos[1]) {
        craft->frame.v.pos[1] = ground[1] - 0.125f;
    }
    oldFlags = craft->stateFlags.flags;
    gMissionFlags |= 0x100;
    craft->stateFlags.flags = (oldFlags & 0xFFF6) | 0x190;
    craft->frame.v.vel[1] = 0.0f;
    craft->stateTimer = 0.5f;
    setObjectFlagBit4(getNpcContextByIndex(craft->npcSlot));
    craft->flightParams[29] = 0.0f;
    camera = gSceneViewSlots[craft->playerIndex].camera;
    toCamera[0] = craft->frame.v.pos[0] - camera->pos.f[0];
    toCamera[1] = craft->frame.v.pos[1] - camera->pos.f[1];
    toCamera[2] = craft->frame.v.pos[2] - camera->pos.f[2];
    cameraDist = vec3Length(toCamera);
    if (gSceneViewSlots[craft->playerIndex].camera->viewMode == 3) {
        goto burst;
    }
    if (!(camera->flags & 0x10) && camera->viewMode == 2 && cameraDist < 0.75f) {
        goto burst;
    }
    crashCamera = &gPlayerAuxCameras[craft->playerIndex][1];
    if (camera == crashCamera) {
        goto skip;
    }
    if (!(camera->flags & 0x10)) {
        goto burst;
    }
    if (camera->motionMode != 4) {
        goto burst;
    }
    if (camera->transitionTo == crashCamera) {
        goto skip;
    }
burst:
    startCrashOrbitCamera(craft);
skip:
    craft->currentHealth = 0.0f;

    startPlayerRumblePatternInline(craft, 12);
    sampleTerrainHeightAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058, (f32 *)ground);
    if (ground[1] <= craft->frame.v.pos[1]) {
        craft->frame.v.pos[1] = ground[1] - 0.125f;
    }
    if (craft->groundSoundActive != 0) {
        craft->groundSoundActive = 0;
        sndRemoveEmitter(&craft->groundSoundNode);
    }
    if (hitGround == 1 && isTerrainCellBlockedAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058) == 1) {
        spawnWaterSprayDebrisAndBurst(craft->frame.v.pos, 0.2f, 2.0f, 2.0f, 4.0f, 1.0f);
    } else {
        spawnEffectNpcWithRampedScale(craft->frame.v.pos, craft->npcSlot, 1.875f, 5.625f, 0.2f);
        spawnOrientedNpc(0x8002, craft->frame.v.pos, 0, NULL, 0.1875f, 1.875f, 1.0f, 0.6f);
        spawnOrientedNpc(0x8001, craft->frame.v.pos, 0, color, 0.1875f, 1.875f, 1.0f, 0.4f);
        count = (s16)((s16)rand() % 3) + 2;
        for (i = 0; i < count; i++) {
            spawnExplosionSprite(craft->frame.v.pos, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 21.333334f + 1.0f));
        }
    }
    count = (s16)((s16)rand() % 5) + 10;
    for (i = 0; i < count; i++) {
        randomDirectionInCone(rot, dir, 2.0f, 60, 0, 0);
        scaleVec3ByRandomRange(dir, 3.0f, 4.0f);
        a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;
        b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.0078125f) + 0.5f;
        spawnDebris1Npc(craft->frame.v.pos, dir, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
    }
}


void resetHudInstancesAndUnbindNpcs(void);
void releaseSnowSpeederTowCable(void);
void startCrashCameraRandomView(struct inner_player_struct *);

void startPlayerCraftDeathSpiral(struct inner_player_struct *craft) {
    u16 flags;
    s32 clipOffset;
    u16 npc;
    u16 oldFlags;

    flags = ((struct PlayerCraftFlagsView *)gPlayers)[craft->playerIndex].craftFlags;
    if (flags & 8) {
        return;
    }
    if (flags & 0x10) {
        return;
    }
    if (flags & 0x20) {
        return;
    }
    resetHudInstancesAndUnbindNpcs();
    releaseSnowSpeederTowCable();
    oldFlags = craft->stateFlags.flags;
    gMissionFlags |= 0x100;
    craft->stateFlags.flags = (oldFlags & 0xFFFE) | 8;
    if ((f32)(rand() & 0x3F) * 0.015625f < 0.5f) {
        craft->flightParams[29] = -60.0f;
    } else {
        craft->flightParams[29] = 60.0f;
    }
    craft->currentHealth = 0;
    clipOffset = rand() & 3;
    if (clipOffset >= 3) {
        clipOffset = 2;
    }
    playSpeechClip(gGameSettings.currentLevel != LEVEL_CALAMARI ? clipOffset + 0x116 : clipOffset + 0x1FE, 0x73, 0.0f, 0x30);
    craft->deathSpiralTimer = 6.0f;
    startCrashCameraRandomView(craft);
    npc = spawnDebrisSmokeEmitter(craft->npcSlot, craft->frame.v.pos, 1.0f, 20.0f, 3.0f);
    if (npc != 0xFFFF) {
        linkNpcIntoChain(craft->npcChain, getNpcContextByIndex(npc));
    }
    setObjectFlagBit4(getNpcContextByIndex(craft->npcSlot));
    startPlayerRumblePatternInline(craft, 11);
    if (craft->groundSoundActive != 0) {
        craft->groundSoundActive = 0;
        sndRemoveEmitter(&craft->groundSoundNode);
    }
}


void applyCraftPushVelocity(struct inner_player_struct *, f32);
void crashPlayerCraft(struct inner_player_struct *, u8);
u8 deflectCraftFromCollisions(struct inner_player_struct *, f32, f32 *, f32 *, f32 *, u8 *);
void addScaledVec3ToVec3(Vec3f, Vec3f, f32, Vec3f);

void updateCraftDeathSpiral(struct inner_player_struct *craft, f32 dt) {
    struct UnkPlayerMtx *mtx;
    Vec4f q;
    Vec3f angles;
    u8 hit;
    u8 collision;

    mtx = &((struct UnkPlayerMtx *)gPlayerCraftMatrices)[craft->playerIndex];
    if (craft->frame.v.fwd[1] < 0.0f) {
        craft->frame.v.fwd[1] += dt * 0.5f;
    } else {
        craft->frame.v.fwd[1] += dt * 0.25f;
    }
    if (craft->frame.v.fwd[1] > 0.5f) {
        craft->frame.v.fwd[1] = 0.5f;
    }
    normalizeVec3IfNonZero(craft->frame.v.fwd);
    quatFromAxisAngleSafe(q, craft->frame.v.fwd, craft->flightParams[29] * dt);
    rotateVec3ByQuat(q, craft->frame.v.up, craft->frame.v.up);
    normalizeVec3IfNonZero(craft->frame.v.up);
    orthonormalizeFrame(craft->frame.m);
    buildMat34FromFrame((void *)mtx, craft->frame.m, 1.0f);
    craft->frame.v.vel[0] = craft->flightParams[7] * craft->frame.v.fwd[0];
    craft->frame.v.vel[1] = craft->flightParams[7] * craft->frame.v.fwd[1];
    craft->frame.v.vel[2] = craft->flightParams[7] * craft->frame.v.fwd[2];
    craft->flightParams[7] *= 1.01f;
    addScaledVec3ToVec3(craft->frame.v.pos, craft->frame.v.pos, dt, craft->frame.v.vel);
    mtx->m[9] = craft->frame.v.pos[0];
    mtx->m[10] = craft->frame.v.pos[1];
    mtx->m[11] = craft->frame.v.pos[2];
    extractPosAndAnglesFromTransform((void *)mtx, angles, craft->flightParams);
    extractFrameFromMat34(craft->frame.m, (void *)mtx);
    if (craft->deathSpiralTimer > 0.0f) {
        craft->deathSpiralTimer -= dt;
        if (craft->deathSpiralTimer < 0.0f) {
            craft->deathSpiralTimer = 0.0f;
            crashPlayerCraft(craft, 0);
        }
    }
    applyCraftPushVelocity(craft, dt);
    collision = deflectCraftFromCollisions(craft, dt, &craft->flightParams[0], &craft->flightParams[1], &craft->flightParams[2], &hit);
    switch (collision) {
        case 1:
            if (hit == 0) {
                sndAddEmitter(NULL, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 20.0f, 0.2f, 0, 0x3E, 0x7A, 0x28);
            } else {
                sndAddEmitter(NULL, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 24.0f, 0.2f, 0, 0xC, 0x73, 0x28);
                if (isTerrainCellBlockedAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058) != 1) {
                    craft->frame.v.fwd[1] = 0.0f;
                    normalize_vector(craft->frame.v.fwd);
                    craft->frame.v.up[0] = 0.0f;
                    craft->frame.v.up[2] = 0.0f;
                    craft->frame.v.up[1] = 1.0f;
                    orthonormalizeFrame(craft->frame.m);
                    buildMat34FromFrame((void *)&gPlayerCraftMatrices[craft->playerIndex], craft->frame.m, 1.0f);
                    spawnStaticShadowNpc(craft->frame.v.pos, 0.375f, 0.46875f, 12);
                }
            }
            crashPlayerCraft(craft, hit);
            break;
        case 2:
            if (hit == 0) {
                sndAddEmitter(NULL, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 20.0f, 0.2f, 0, 0x3E, 0x7A, 0x28);
            } else {
                sndAddEmitter(NULL, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 24.0f, 0.2f, 0, 0xC, 0x73, 0x28);
                if (isTerrainCellBlockedAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058) != 1) {
                    craft->frame.v.fwd[1] = 0.0f;
                    normalize_vector(craft->frame.v.fwd);
                    craft->frame.v.up[0] = 0.0f;
                    craft->frame.v.up[2] = 0.0f;
                    craft->frame.v.up[1] = 1.0f;
                    orthonormalizeFrame(craft->frame.m);
                    buildMat34FromFrame((void *)&gPlayerCraftMatrices[craft->playerIndex], craft->frame.m, 1.0f);
                    spawnStaticShadowNpc(craft->frame.v.pos, 0.375f, 0.46875f, 12);
                }
            }
            crashPlayerCraft(craft, hit);
            orthonormalizeFrame(craft->frame.m);
            break;
        default:
            if (craft->flightParams[29] > 0.0f) {
                craft->flightParams[29] += 2.0f;
                if (craft->flightParams[29] > 180.0f) {
                    craft->flightParams[29] = 180.0f;
                }
            } else {
                craft->flightParams[29] -= 2.0f;
                if (craft->flightParams[29] < -180.0f) {
                    craft->flightParams[29] = -180.0f;
                }
            }
            break;
    }
    orthonormalizeFrame(craft->frame.m);
    buildMat34FromFrame((void *)mtx, craft->frame.m, 1.0f);
    updateCraftScaledMatrix(craft);
}

void updateCrashedCraft(struct inner_player_struct *craft, f32 dt) {
    struct UnkPlayerMtx *mtx;
    struct CameraObject *camera;
    u16 flags;
    Vec4f q;
    f32 ground[10];

    craft->stateTimer -= dt;
    mtx = &((struct UnkPlayerMtx *)gPlayerCraftMatrices)[craft->playerIndex];
    if (craft->stateTimer <= 0.0f) {
        flags = craft->stateFlags.flags | 0x100;
        craft->stateFlags.flags = flags;
        if (gPlayers[craft->playerIndex].inner.stateFlags.flags & 0x20) {
            return;
        }
        craft->stateFlags.flags = (flags & 0xFFE6) | 0x20;
        craft->currentHealth = 0.0f;
        craft->stateTimer = 20.0f;
        orthonormalizeFrame(craft->frame.m);
        sampleTerrainHeightAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058, (f32 *)ground);
        if (ground[1] <= craft->frame.v.pos[1]) {
            craft->frame.v.pos[1] = ground[1] - 0.125f;
        }
        if (gMissionMode == 0) {
            gDyingPlayerIndex = (u8)craft->playerIndex;
            gMissionEventRequests |= 2;
        }
        return;
    }
    if (craft->frame.v.vel[0] > 0.0f || craft->frame.v.vel[2] > 0.0f) {
        craft->frame.v.pos[0] += craft->frame.v.vel[0] * dt;
        craft->frame.v.pos[2] += craft->frame.v.vel[2] * dt;
        scaleVec3ByScalar(craft->frame.v.vel, 0.75f, craft->frame.v.vel);
        if (vec3Length(craft->frame.v.vel) < 0.025f) {
            craft->frame.v.vel[0] = 0.0f;
            craft->frame.v.vel[1] = 0.0f;
            craft->frame.v.vel[2] = 0.0f;
            craft->flightParams[7] = 0.0f;
        }
    }
    sampleTerrainHeightAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058, (f32 *)ground);
    if (ground[1] <= craft->frame.v.pos[1]) {
        craft->frame.v.pos[1] = ground[1] - 0.125f;
    }
    normalizeVec3IfNonZero(craft->frame.v.fwd);
    quatFromAxisAngleSafe(q, craft->frame.v.fwd, 0.0f);
    rotateVec3ByQuat(q, craft->frame.v.up, craft->frame.v.up);
    normalizeVec3IfNonZero(craft->frame.v.up);
    orthonormalizeFrame(craft->frame.m);
    buildMat34FromFrame((void *)mtx, craft->frame.m, 1.0f);
    updateCraftScaledMatrix(craft);
    camera = gSceneViewSlots[craft->playerIndex].camera;
    if (camera->viewMode == 4) {
        if (camera->orbitYawSpeed < 0.0f) {
            camera->orbitYawSpeed += 0.5f;
            if (camera->orbitYawSpeed > 0.0f) {
                gSceneViewSlots[craft->playerIndex].camera->orbitYawSpeed = 0.0f;
            }
        } else {
            camera->orbitYawSpeed -= 0.5f;
            if (camera->orbitYawSpeed < 0.0f) {
                gSceneViewSlots[craft->playerIndex].camera->orbitYawSpeed = 0.0f;
            }
        }
    }
}



static inline u8 playSpeechClipOncePerLevelInline(u32 clip, u16 playFlags) {
    s32 i;

    if (clip == 0x28C) {
        return 0;
    }
    for (i = 0; i < 0xE; i++) {
        if (gOnceSpeechClipIds[i] == clip) {
            if (gOnceSpeechClipPlayed[i] != 0) {
                return 0;
            }
            gOnceSpeechClipPlayed[i] = 1;
            i = 0xE;
            break;
        }
    }
    if ((gGameSettings.currentLevel != LEVEL_CALAMARI && clip == 0x104) || (gGameSettings.currentLevel == LEVEL_CALAMARI && clip == 0x28C)) {
        playSpeechClip(clip, 0x78, 0.0f, playFlags);
    } else {
        playSpeechClip(clip, 0x73, 0.0f, playFlags);
    }
    gLastSpeechClipId = clip;
    gSpeechCooldownTimer = 5.0f;
    return 1;
}

static inline u8 isShieldActiveInline(struct inner_player_struct *craft) {
    if (craft->advancedShieldTimer > 0.0f) {
        if (craft->advancedShieldTimer == 1.0f) {
            craft->advancedShieldTimer -= 0.01f;
        }
        return 1;
    }
    return 0;
}

s32 damagePlayerCraft(struct inner_player_struct *craft, f32 damage) {
    f32 newHp;

    newHp = craft->currentHealth - (isShieldActiveInline(craft) ? 0.0f : damage);
    craft->currentHealth = newHp;
    if (newHp <= 0.0f) {
        startPlayerCraftDeathSpiral(craft);
        despawnCraftAnimationSlotNpcsAndMarkStopping(0);
        return 1;
    }
    switch (craft->craftType) {
        case 0:
        case 8:
            if (gLowHealthWarningPending == 0) {
                break;
            }
            if (!(craft->currentHealth / craft->maxHealth < 0.25f)) {
                break;
            }
            playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x272 : 0x28C, 0);
            playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x104 : 0x28C, 1);
            goto clear;
        case 1:
            if (playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x122 : 0x206, 1)) {
                return 0;
            }
            if (playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x123 : 0x207, 1)) {
                return 0;
            }
            if (gLowHealthWarningPending == 0) {
                break;
            }
            if (!(craft->currentHealth / craft->maxHealth < 0.25f)) {
                break;
            }
            playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x272 : 0x28C, 0);
            playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x104 : 0x28C, 1);
        clear:
            gLowHealthWarningPending = 0;
            return 0;
        case 2:
            if (playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x124 : 0x208, 1)) {
                goto end;
            }
            break;
        case 5:
            if (playSpeechClipOncePerLevelInline(gGameSettings.currentLevel != LEVEL_CALAMARI ? 0x132 : 0x28C, 1)) {
                goto end;
            }
            break;
    }
    playRandomDamageSpeech(craft);
end:
    return 0;
}

extern s32 gMissionDifficulty;
extern u8 gDebugFreeCameraActive;
extern OSContPad gPolledControllerPads[];
struct MovingPoint;
s32 checkDatTriggerZoneCrossings(struct MovingPoint *, f32, u16 *);
void updateCraftGroundEffectsAndAltitudeLimits(struct inner_player_struct *, f32, f32 *, f32 *, f32 *, u8 *, u8 *);

/* regeneratePlayerCraftHealth, inlined */
static inline void regeneratePlayerCraftHealthInline(struct inner_player_struct *craft, f32 dt) {
    if (!(craft->currentHealth <= 0.0f) && gMissionDifficulty != 3 && craft->currentHealth != craft->maxHealth &&
        gLowHealthWarningPending != 0) {
        switch (craft->craftType) {
            case 0:
            case 1:
            case 5:
            case 8:
                craft->currentHealth += craft->maxHealth / 180.0f * dt;
                if (craft->currentHealth > craft->maxHealth) {
                    craft->currentHealth = craft->maxHealth;
                }
                break;
        }
    }
}

/* rebuilds right and up around fwd */
static inline void orthogonalizeCraftAxesInline(f32 *right, f32 *up, f32 *fwd) {
    vec3Cross(right, up, fwd);
    normalize_vector(right);
    vec3Cross(up, fwd, right);
    normalize_vector(up);
}

/* sndAddEmitter at the craft's position and velocity. As inline parameters the float constants reach the call
 * directly (lui a3), so the two 24.0f arguments in case 2 are not CSE'd into one call-saved FPR. */
static inline void playCraftSound3DInline(struct inner_player_struct *craft, f32 maxDis, f32 comp, s32 flags, u16 id, u8 maxVol,
                                          u8 minVol) {
    sndAddEmitter(NULL, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, maxDis, comp, flags, id,
                     maxVol, minVol);
}

void updatePlayerCraftPhysics(struct inner_player_struct *craft, f32 dt) {
    Vec3f a;
    Vec3f b;
    Vec3f c;
    f32 mat[4][4];
    Vec3f fwd;
    Vec3f up;
    Vec3f right;
    Vec3f side;
    struct PlayerFrameRows *frame = &craft->frame.v;
    struct UnkPlayerMtx *mtx;
    f32 pitch;
    f32 yaw;
    f32 roll;
    u8 autoLevelRoll;
    u8 hit;
    u8 inverted;
    u8 collision;
    u16 flags;
    s32 n;
    f32 x;
    f32 stickX;
    f32 stickY;
    f32 damp;
    f32 yawRate;
    f32 pitchRate;
    f32 rollRate;
    f32 bank;
    f32 ang;
    f32 t;
    f32 hp;
    f32 dot;
    f32 cur;
    f32 target = 0.0f;
    f32 step;

    inverted = 0;
    autoLevelRoll = 0;
    damp = 0.0f;
    if (gMissionMode == 7) {
        return;
    }
    if (craft->advancedShieldTimer > 0.0f && craft->advancedShieldTimer < 1.0f) {
        craft->advancedShieldTimer -= dt;
        if (craft->advancedShieldTimer < 0.0f) {
            craft->advancedShieldTimer = 0.0f;
        }
    }
    if (fabsfAsm(gStickNormalized[craft->playerIndex][0]) > craft->flightParams[23]) {
        if (gStickNormalized[craft->playerIndex][0] > 0.0f) {
            stickX = gStickNormalized[craft->playerIndex][0] - craft->flightParams[23];
        } else {
            stickX = gStickNormalized[craft->playerIndex][0] + craft->flightParams[23];
        }
    } else {
        stickX = 0.0f;
    }
    if (fabsfAsm(gStickNormalized[craft->playerIndex][1]) > craft->flightParams[24]) {
        if (gStickNormalized[craft->playerIndex][1] > 0.0f) {
            stickY = gStickNormalized[craft->playerIndex][1] - craft->flightParams[23];
        } else {
            stickY = gStickNormalized[craft->playerIndex][1] + craft->flightParams[24];
        }
    } else {
        stickY = 0.0f;
    }
    if (gSceneViewSlots[craft->playerIndex].camera->viewMode == 2 || gSceneViewSlots[craft->playerIndex].camera->viewMode == 3) {
        stickX *= 0.85f;
        stickY *= 0.85f;
    }
    if (!(gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x40)) {
        switch (craft->craftType) {
            case 3:
            case 4:
                break;
            default:
                stickX *= fabsfAsm(stickX);
                stickY *= fabsfAsm(stickY);
                break;
        }
    }
    mtx = &((struct UnkPlayerMtx *)gPlayerCraftMatrices)[craft->playerIndex];
    if (gSpeechCooldownTimer > 0.0f) {
        gSpeechCooldownTimer -= dt;
    }
    if (gDebugFreeCameraActive != 0 && (gSceneViewSlots[craft->playerIndex].camera->flags & 0x80)) {
        return;
    }
    flags = gPlayers[craft->playerIndex].inner.stateFlags.flags;
    if (flags & 8) {
        updateCraftDeathSpiral(craft, dt);
        return;
    }
    if (flags & 0x10) {
        updateCrashedCraft(craft, dt);
        return;
    }
    if (flags & 0x20) {
        return;
    }
    if (flags & 0x40) {
        craft->stateTimer -= dt;
        if (craft->stateTimer <= 0.0f) {
            craft->stateFlags.flags = 1;
        }
    }
    regeneratePlayerCraftHealthInline(craft, dt);

    pitchRate = yawRate = rollRate = 0.0f;
    yaw = craft->flightParams[0];
    pitch = craft->flightParams[1];
    roll = craft->flightParams[2];
    a[0] = mtx->m[0];
    a[1] = mtx->m[3];
    a[2] = mtx->m[6];
    b[0] = 0.0f;
    b[1] = -1.0f;
    b[2] = 0.0f;
    if (vec3Dot(a, b) > 0.0f) {
        inverted = 1;
    }
    t = stickX * craft->flightParams[11];
    if ((gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000) &&
        (gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.roll)) {
        rollRate = t * craft->flightParams[17] * craft->flightParams[12];
        if (craft->craftType == 0 || craft->craftType == 5) {
            rollRate *= 1.2f;
        }
    } else {
        rollRate -= -t * craft->flightParams[17] * craft->flightParams[12];
    }
    if (!(gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000) ||
        !(gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.roll)) {
        t = stickX * craft->flightParams[11];
        yawRate -= t * craft->flightParams[19] * craft->flightParams[11];
        switch (craft->craftType) {
            case 0:
            case 1:
            case 2:
            case 5:
            case 6:
            case 7:
            case 8:
                up[0] = 0.0f;
                up[1] = 1.0f;
                up[2] = 0.0f;
                fwd[0] = mtx->m[2];
                fwd[1] = mtx->m[5];
                fwd[2] = mtx->m[8];
                {
                    /* the target keeps these three addresses in s0-s2 across the calls */
                    f32 *pr = right;
                    f32 *pu = up;
                    f32 *pf = fwd;

                    orthogonalizeCraftAxesInline(pr, pu, pf);
                    side[0] = mtx->m[0];
                    side[1] = mtx->m[3];
                    side[2] = mtx->m[6];
                    bank = -asinfApprox(vec3Dot(side, pu)) * 180.0f / 3.1415927f;
                }
                if (fabsfAsm(bank) >= craft->flightParams[21]) {
                    yawRate *= 0.5f;
                }
                damp = fabsfAsm(yawRate) * dt;
                damp *= fabsfAsm(stickX) * 2.5f * (fabsfAsm(bank) / craft->flightParams[21]);
                break;
        }
        if (yawRate < 0.0f) {
            if (inverted) {
                yawRate *= 0.5f;
                rollRate *= 1.5f;
            }
        } else if (!inverted) {
            yawRate *= 0.5f;
            rollRate *= 1.5f;
        }
    }
    if ((inverted && stickX > 0.0f) || (!inverted && stickX < 0.0f)) {
        damp = 0.0f;
    }
    x = craft->flightParams[18] * craft->flightParams[11] * -(stickY * craft->flightParams[11]);
    if (gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 4) {
        x = -x;
    }
    pitchRate += x;
    craft->flightParams[2] += craft->flightParams[28];
    if (craft->flightParams[28] > 0.0f) {
        craft->flightParams[28] -= craft->flightParams[29];
        if (craft->flightParams[28] < 0.0f) {
            craft->flightParams[28] = 0.0f;
        }
    } else {
        craft->flightParams[28] += craft->flightParams[29];
        if (craft->flightParams[28] > 0.0f) {
            craft->flightParams[28] = 0.0f;
        }
    }
    craft->flightParams[1] += craft->flightParams[32];
    if (craft->flightParams[32] > 0.0f) {
        craft->flightParams[32] -= craft->flightParams[33];
        if (craft->flightParams[32] < 0.0f) {
            craft->flightParams[32] = 0.0f;
        }
    } else {
        craft->flightParams[32] += craft->flightParams[33];
        if (craft->flightParams[32] > 0.0f) {
            craft->flightParams[32] = 0.0f;
        }
    }
    if (!(gPlayers[craft->playerIndex].inner.stateFlags.flags & 2)) {
        craft->flightParams[3] = yawRate;
        craft->flightParams[4] = pitchRate;
        craft->flightParams[5] = rollRate;
    }
    craft->flightParams[3] *= dt;
    craft->flightParams[4] *= dt;
    craft->flightParams[5] *= dt;
    a[0] = mtx->m[2];
    a[1] = mtx->m[5];
    a[2] = mtx->m[8];
    a[1] = 0.0f;
    normalizeVec3IfNonZero(a);
    b[0] = mtx->m[2];
    b[1] = mtx->m[5];
    b[2] = mtx->m[8];
    ang = 90.0f - asinfApprox(vec3Dot(a, b)) * 57.29578f;
    if ((gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 1) && stickY == 0.0f && stickX == 0.0f &&
        !(gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.roll)) {
        if (fabsfAsm(ang) > 60.0f && (mtx->m[5] < 0.0f || gGameSettings.currentLevel == LEVEL_TALORAAN)) {
            gAutoLevelPitchActive = 1;
        }
        if (fabsfAsm(ang) < 0.5f) {
            gAutoLevelPitchActive = 0;
        }
    } else {
        gAutoLevelPitchActive = 0;
    }
    if ((gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 2) && stickY == 0.0f && stickX == 0.0f) {
        if ((gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000) &&
            (gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.roll)) {
            autoLevelRoll = 0;
        } else {
            autoLevelRoll = 1;
        }
    }
    if (!(gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000)) {
        if (stickY == 0.0f && stickX == 0.0f) {
            autoLevelRoll = 1;
        } else {
            autoLevelRoll = 0;
        }
    }
    if (fabsfAsm(ang) >= 75.0f) {
        autoLevelRoll = 0;
    }
    if (fabsfAsm(ang) >= 60.0f) {
        craft->flightParams[3] = 0.0f;
    }
    if (fabsfAsm(ang) >= 45.0f) {
        damp *= 1.0f - (fabsfAsm(ang) - 45.0f) / 45.0f;
    }
    craft->flightParams[4] -= damp;
    steerCraftBackInsideFlightBounds(craft, dt);
    updateCraftGroundEffectsAndAltitudeLimits(craft, dt, &pitch, &yaw, &roll, &gAutoLevelPitchActive, &autoLevelRoll);
    if (gPlayers[craft->playerIndex].inner.stateFlags.flags & 2) {
        gAutoLevelPitchActive = 1;
        autoLevelRoll = 1;
    } else if (gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.look_around) {
        craft->flightParams[3] = 0.0f;
        craft->flightParams[4] = 0.0f;
        craft->flightParams[5] = 0.0f;
    }
    craft->flightParams[4] += craft->flightParams[32];
    craft->flightParams[5] += craft->flightParams[28];
    up[0] = 0.0f;
    up[1] = 1.0f;
    up[2] = 0.0f;
    fwd[0] = mtx->m[2];
    fwd[1] = mtx->m[5];
    fwd[2] = mtx->m[8];
    {
        /* the target keeps these three addresses in s0-s2 across the calls */
        f32 *pr = right;
        f32 *pu = up;
        f32 *pf = fwd;

        orthogonalizeCraftAxesInline(pr, pu, pf);
        side[0] = mtx->m[0];
        side[1] = mtx->m[3];
        side[2] = mtx->m[6];
        bank = -asinfApprox(vec3Dot(side, pu)) * 180.0f / 3.1415927f;
    }
    applyCraftPushVelocity(craft, dt);
    *(struct UnkVec3f *)a = *(struct UnkVec3f *)craft->frame.v.fwd;
    collision = deflectCraftFromCollisions(craft, dt, &pitch, &yaw, &roll, &hit);
    switch (collision) {
        case 1:
            gAutoLevelPitchActive = 0;
            if (gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x800000) {
                break;
            }
            if (gPlayers[craft->playerIndex].inner.stateFlags.flags & 0x78) {
                break;
            }
            hp = craft->currentHealth - (isShieldActiveInline(craft) ? 0.0f : 20.0f);
            craft->currentHealth = hp;
            if (hp <= 0.0f) {
                if (hit == 0) {
                    crashPlayerCraft(craft, hit);
                    n = rand() & 3;
                    if (n >= 3) {
                        n = 2;
                    }
                    playSpeechClip(gGameSettings.currentLevel != LEVEL_CALAMARI ? n + 0x116 : n + 0x1FE, 0x73, 0.0f, 0x30);
                } else {
                    startPlayerCraftDeathSpiral(craft);
                }
                despawnCraftAnimationSlotNpcsAndMarkStopping(0);
            } else if (hit == 0) {
                playCraftSound3DInline(craft, 20.0f, 0.2f, 0, 0x3E, 0x7A, 0x28);
                startPlayerRumblePatternInline(craft, 7);
            } else {
                dot = vec3Dot(a, craft->frame.v.fwd);
                if (dot > 0.9961946f) {
                    startPlayerRumblePatternInline(craft, 4);
                } else if (dot > 0.9659258f) {
                    startPlayerRumblePatternInline(craft, 5);
                } else {
                    startPlayerRumblePatternInline(craft, 6);
                }
                playCraftSound3DInline(craft, 24.0f, 0.2f, 0, 0xC, 0x73, 0x28);
            }
            break;
        case 2:
            gAutoLevelPitchActive = 0;
            playCraftSound3DInline(craft, 24.0f, 0.5f, 0, 0x22, 0x7E, 0x32);
            if (gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x800000) {
                break;
            }
            if (gPlayers[craft->playerIndex].inner.stateFlags.flags & 0x78) {
                break;
            }
            if (hit == 0) {
                playCraftSound3DInline(craft, 20.0f, 0.2f, 0, 0x3E, 0x7A, 0x28);
            } else {
                playCraftSound3DInline(craft, 24.0f, 0.2f, 0, 0xC, 0x73, 0x28);
                if (isTerrainCellBlockedAtWorldXz(craft->frame.v.pos[0], craft->frame.v.pos[2], D_main_bss_80138058) != 1) {
                    craft->frame.v.fwd[1] = 0.0f;
                    normalize_vector(craft->frame.v.fwd);
                    craft->frame.v.up[0] = 0.0f;
                    craft->frame.v.up[1] = 1.0f;
                    craft->frame.v.up[2] = 0.0f;
                    orthonormalizeFrame(craft->frame.m);
                    buildMat34FromFrame((void *)&((struct UnkPlayerMtx *)&gPlayers[0].inner.craftMatrix)[craft->playerIndex], craft->frame.m, 1.0f);
                    spawnStaticShadowNpc(craft->frame.v.pos, 0.375f, 0.46875f, 12);
                }
            }
            crashPlayerCraft(craft, hit);
            n = rand() & 3;
            if (n >= 3) {
                n = 2;
            }
            playSpeechClip(gGameSettings.currentLevel != LEVEL_CALAMARI ? n + 0x116 : n + 0x1FE, 0x73, 0.0f, 0x30);
            despawnCraftAnimationSlotNpcsAndMarkStopping(0);
            orthonormalizeFrame(craft->frame.m);
            break;
    }
    if (craft->frame.v.up[1] < 0.0f) {
        bank = (inverted ? 180.0f : -180.0f) - bank;
    }
    t = -bank * craft->flightParams[26];
    t *= dt;
    if (autoLevelRoll != 0 && fabsfAsm(bank) > 0.1f) {
        craft->flightParams[5] = t;
    }
    if (gPlayers[craft->playerIndex].inner.stateFlags.flags & 2) {
        craft->flightParams[5] = t;
    }
    if (gAutoLevelPitchActive != 0) {
        a[0] = mtx->m[2];
        a[1] = mtx->m[5];
        a[2] = mtx->m[8];
        a[1] = 0.0f;
        normalizeVec3IfNonZero(a);
        b[0] = mtx->m[2];
        b[1] = mtx->m[5];
        b[2] = mtx->m[8];
        ang = 90.0f - asinfApprox(vec3Dot(a, b)) * 57.29578f;
        craft->flightParams[4] = (craft->frame.v.fwd[1] < 0.0f ? ang * craft->flightParams[25] : -ang * craft->flightParams[25]) * dt;
    }
    cur = craft->flightParams[5];
    target = bank + cur;
    if (!(gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.roll) &&
        (gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000)) {
        if (!(gPlayers[craft->playerIndex].inner.stateFlags.flags & 2) &&
            !(gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.look_around)) {
            if (fabsfAsm(mtx->m[5]) < 0.4f) {
                t = 0.0f;
                if (gStickNormalized[craft->playerIndex][1] < 0.5f) {
                    t = 1.0f;
                }
                if (fabsfAsm(t) != 0.0f) {
                    target = -stickX * craft->flightParams[21] * craft->flightParams[12];
                    if (stickX != 0.0f) {
                        step = fabsfAsm(target - bank) * dt;
                        if (step < fabsfAsm(cur)) {
                            craft->flightParams[5] = step;
                        }
                        craft->flightParams[5] = fabsfAsm(craft->flightParams[5]);
                        if (target < bank) {
                            craft->flightParams[5] = -craft->flightParams[5];
                        }
                    }
                }
            }
        }
    }
    if (!(gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000) ||
        (!(gPlayers[craft->playerIndex].inner.stateFlags.flags & 2) &&
         !(gPolledControllerPads[craft->playerIndex].button & gControllerBindings[craft->playerIndex].asStruct.roll) &&
         autoLevelRoll == 0)) {
        if (fabsfAsm(target) >= craft->flightParams[21]) {
            if ((inverted && stickX < 0.0f) || (!inverted && stickX > 0.0f)) {
                if (!(gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x01000000) || fabsfAsm(mtx->m[5]) < 0.3f) {
                    if (inverted) {
                        craft->flightParams[5] = (craft->flightParams[21] - fabsfAsm(bank)) * dt;
                    } else {
                        craft->flightParams[5] = -(craft->flightParams[21] - fabsfAsm(bank)) * dt;
                    }
                }
            }
        }
    }
    if (fabsfAsm(craft->flightParams[3]) < 0.1f) {
        craft->flightParams[3] = 0.0f;
    }
    if (fabsfAsm(craft->flightParams[4]) < 0.1f) {
        craft->flightParams[4] = 0.0f;
    }
    if (fabsfAsm(craft->flightParams[5]) < 0.1f) {
        craft->flightParams[5] = 0.0f;
    }
    craft->flightParams[0] = yaw + craft->flightParams[3];
    floatModulo(craft->flightParams[0], 180.0f);
    craft->flightParams[1] = pitch + craft->flightParams[4];
    floatModulo(craft->flightParams[1], 180.0f);
    craft->flightParams[2] = roll + craft->flightParams[5];
    floatModulo(craft->flightParams[2], 180.0f);
    a[0] = mtx->m[2];
    a[1] = mtx->m[5];
    a[2] = mtx->m[8];
    b[0] = 0.0f;
    b[1] = -1.0f;
    b[2] = 0.0f;
    ang = asinfApprox(vec3Dot(a, b)) * 57.29578f;
    if (craft->flightParams[22] < ang && craft->flightParams[4] < 0.0f) {
        craft->flightParams[4] = 0.0f;
        craft->flightParams[1] = pitch;
    }
    if (ang < -craft->flightParams[22] && craft->flightParams[4] > 0.0f) {
        craft->flightParams[4] = 0.0f;
        craft->flightParams[1] = pitch;
    }
    switch (craft->craftType) {
        case 3:
        case 4:
            buildTransformMatrixFromEulerAngles((void *)mtx, craft->flightParams[0], craft->flightParams[1], 0.0f);
            break;
        case 0:
        case 1:
        case 2:
        case 5:
        case 6:
        case 7:
        case 8:
        default:
            buildTransformMatrixFromEulerAngles((void *)mat, craft->flightParams[3], craft->flightParams[4], craft->flightParams[5]);
            mat3x4Multiply((void *)mtx, (void *)mat, (void *)mtx);
            break;
    }
    switch (craft->craftType) {
        case 3:
        case 4:
            buildTransformMatrixFromEulerAngles((void *)mat, 0.0f, 0.0f, craft->flightParams[2]);
            mat3x4Multiply((void *)mtx, (void *)mat, (void *)mtx);
            break;
    }
    c[0] = mtx->m[2];
    c[1] = mtx->m[5];
    c[2] = mtx->m[8];
    normalizeVec3IfNonZero(c);
    frame->vel[0] = craft->flightParams[7] * c[0];
    frame->vel[1] = craft->flightParams[7] * c[1];
    frame->vel[2] = craft->flightParams[7] * c[2];
    *(struct UnkVec3f *)frame->fwd = *(struct UnkVec3f *)c;
    checkDatTriggerZoneCrossings((struct MovingPoint *)frame, dt, craft->triggerZoneList);
    addScaledVec3ToVec3(frame->pos, frame->pos, dt, frame->vel);
    frame->up[0] = mtx->m[1];
    frame->up[1] = mtx->m[4];
    frame->up[2] = mtx->m[7];
    updateCraftScaledMatrix(craft);
    {
        /* needed to match: the target frame has 0x60 unused bytes between the inlined scale matrix (sp+0xD8)
         * and pitch/yaw/roll (sp+0x168); an array declared here is placed after the inline's slot */
        f32 unused[0x18] UNUSED;
    }
}

void applyCraftCapabilityFlags(struct inner_player_struct *craft) {
    gPressOnlyButtonMask[craft->playerIndex] |= gControllerBindings[craft->playerIndex].asStruct.pause;
    gPressOnlyButtonMask[craft->playerIndex] |= gControllerBindings[craft->playerIndex].asStruct.drop_camera;
    gPressOnlyButtonMask[craft->playerIndex] |= gControllerBindings[craft->playerIndex].asStruct.switch_view;
    gPressOnlyButtonMask[craft->playerIndex] |= gControllerBindings[craft->playerIndex].asStruct.fire_mode;
}


void initPlayerCraftMovementMode(struct inner_player_struct *craft) {
    f32 shield;

    gSpeechCooldownTimer = 0.0f;
    gLastSpeechClipId = -1;
    craft->frame.v.vel[0] = 0.0f;
    craft->frame.v.vel[1] = 0.0f;
    craft->frame.v.vel[2] = 0.0f;
    gLowHealthWarningPending = 1;
    if (!(((struct PlayerCraftFlagsView *)gPlayers)[craft->playerIndex].craftFlags & 0x40)) {
        craft->viewIndex = 2;
        craft->stateTimer = 0.0f;
        craft->fire_mode = 0;
        craft->npcChain = 0xFFFF;
    } else {
        craft->stateTimer = 2.0f;
    }
    destroySceneNpcsAndUnlinkInline(craft);
    craft->npcChain = allocateNpcSlot(NULL);
    if (gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x200) {
        craft->blasterDamageMultiplier = 2.0f;
    } else {
        craft->blasterDamageMultiplier = 1.0f;
    }
    shield = 0.0f;
    if (gMissionState.activeUnlockFlags & 0x10000) {
        shield = 1.0f;
    }
    craft->advancedShieldTimer = shield;
    craft->unk188 = 0;
    craft->deathSpiralTimer = 0.0f;
    craft->unk17C = 0;
    setupPlayerViewCamerasByCraft(craft->playerIndex, craft->craftType, craft->frame.v.pos);
    gGroundPitchBlend = 0;
    gGroundRollBlend = 0;
    craft->pushVelocity[2] = 0.0f;
    craft->pushVelocity[1] = 0.0f;
    craft->pushVelocity[0] = 0.0f;
    gMissionFlags &= ~0x100;
    applyCraftCapabilityFlags(craft);
    initOnceSpeechClips();
    switch (craft->craftType) {
        case 3:
        case 4:
            gGameSettings.unlockAndSettingsFlags[craft->playerIndex] &= ~0x01000000;
            break;
        default:
            gGameSettings.unlockAndSettingsFlags[craft->playerIndex] |= 0x01000000;
            break;
    }
    initPlayerRumblePatterns(craft);
    gAutoLevelPitchActive = 0;
    craft->groundNormalsValid = 0;
}

struct UnkSpatialSoundArg {
    u8 pad0[4];
    u16 type;      /* 0x4 */
    u16 strength;  /* 0x6 */
    f32 *src;      /* 0x8 */
};

struct UnkSlotEvent {
    u8 pad00[0x18];
    u8 eventType;
    u8 pad19[7];
};

extern u8 gDebugFreeCameraActive;
extern u8 D_main_bss_80138926;
s32 damagePlayerCraft(struct inner_player_struct *, f32);

void handlePlayerCraftHit(struct inner_player_struct *craft, void *msg) {
    struct UnkSpatialSoundArg *hit = msg;
    f32 *hitSource;
    f32 scale UB_INIT(0);
    Vec3f away;
    struct UnkSlotEvent event;
    Vec3f sparkPos;

    hitSource = hit->src;
    if (gDebugFreeCameraActive != 0) {
        return;
    }
    if (D_main_bss_80138926 != 0) {
        return;
    }
    if (gGameSettings.unlockAndSettingsFlags[craft->playerIndex] & 0x800000) {
        return;
    }
    if (((struct PlayerCraftFlagsView *)gPlayers)[craft->playerIndex].craftFlags & 0x78) {
        return;
    }
    if (hitSource != NULL) {
        sndAddEmitter(NULL, (struct SndFVector *)craft->frame.v.pos, (struct SndFVector *)craft->frame.v.vel, 24.0f, 0.6f, 0, 0x1B, 0x7F, 0x5A);
        switch (craft->craftType) {
            case 0:
            case 2:
            case 8:
                scale = 0.2f;
                break;
            case 3:
            case 4:
            case 6:
                scale = 0.3f;
                break;
            case 1:
            case 7:
                scale = 0.55f;
                break;
            case 5:
                scale = 0.8f;
                break;
        }
        // craftType is the craft id (enum PlayerCraft, 0-8), so every value is covered. The target has no default:
        // an id above 8 skips the switch and uses whatever is in $f20 (adding one moves the jump-table branch).
        switch (hit->type) {
            case 10:
            case 11:
            case 13:
                vec3ExtrapolateFirstOrder(hitSource, 0, sparkPos, -0.1f);
                spawnExplosionSprite(sparkPos, scale * 0.6f);
                break;
            case 12:
                vec3ExtrapolateFirstOrder(hitSource, 0, sparkPos, -0.1f);
                spawnRandomParticleWithParent(sparkPos, 0xFFFF, scale * 0.5f, 0);
                break;
            default:
                vec3ExtrapolateFirstOrder(hitSource, 0, sparkPos, -0.1f);
                spawnCameraConeSparkBurst(sparkPos, scale * 0.04f, 0.02f);
                break;
        }
    }
    startPlayerRumblePatternInline(craft, 0);
    damagePlayerCraft(craft, hit->strength);
    scale = hit->strength / 20.0f;
    if (scale > 1.0f) {
        scale = 1.0f;
    }
    if (scale < 0.0f) {
        scale = 0.0f;
    }
    if (hitSource != NULL) {
        away[0] = craft->frame.v.pos[0] - hitSource[0];
        away[1] = craft->frame.v.pos[1] - hitSource[1];
        away[2] = craft->frame.v.pos[2] - hitSource[2];
        if ((away[1] > 0.0f && craft->frame.v.up[1] > 0.0f) || (away[1] < 0.0f && craft->frame.v.up[1] < 0.0f)) {
            craft->flightParams[32] += craft->flightParams[31] * scale;
        } else {
            craft->flightParams[32] -= craft->flightParams[31] * scale;
        }
        normalizeVec3IfNonZero(away);
        if (vec3Dot(away, craft->frame.v.fwd) > 0.0f) {
            craft->flightParams[28] += craft->flightParams[27] * scale;
        } else {
            craft->flightParams[28] -= craft->flightParams[27] * scale;
        }
        nudgeCockpitSway(craft, away, scale);
    }
    func_mission_overlay_800EFD64(0, 0);
    event.eventType = 11;
    slotDispatcherIter(gNpcCategoryHeads[0xF], 9, &event);
}


void startPlayerRumblePattern(struct inner_player_struct *craft, s32 patternId) {
    if (gGameSettings.unlockAndSettingsFlags[1] & 0x60) {
        return;
    }
    if (gMissionMode != 0) {
        return;
    }
    if (patternId < craft->rumblePatternId && isRumbleSlotActive((u8)craft->playerIndex)) {
        return;
    }
    if (craft->rumbleHandle != -1) {
        stopRumbleEffect(craft->rumbleHandle);
    }
    craft->rumbleHandle = startRumbleEffect((u8)craft->playerIndex, (UNIDENTIFIED_TYPE *)gRumblePatterns[patternId]);
    if (craft->rumbleHandle != -1) {
        craft->rumblePatternId = patternId;
    }
}

void stopPlayerRumblePattern(struct inner_player_struct *craft) {
    if (craft->rumbleHandle != -1) {
        stopRumbleEffect(craft->rumbleHandle);
        craft->rumbleHandle = -1;
    }
}


void playSpeechClipOncePerChange(u32 clip, u16 playFlags) {
    if (clip != gLastSpeechClipId && clip != 0x28C) {
        playSpeechClip(clip, 0x73, 0.0f, playFlags);
        gLastSpeechClipId = clip;
        gSpeechCooldownTimer = 5.0f;
    }
}

s32 playSpeechClipOncePerLevel(u32 clip, u16 playFlags) {
    s32 i;

    if (clip == 0x28C) {
        return 0;
    }
    for (i = 0; i < 0xE; i++) {
        if (gOnceSpeechClipIds[i] == clip) {
            if (gOnceSpeechClipPlayed[i] != 0) {
                return 0;
            }
            gOnceSpeechClipPlayed[i] = 1;
            i = 0xE;
            break;
        }
    }
    if ((gGameSettings.currentLevel != LEVEL_CALAMARI && clip == 0x104) || (gGameSettings.currentLevel == LEVEL_CALAMARI && clip == 0x28C)) {
        playSpeechClip(clip, 0x78, 0.0f, playFlags);
    } else {
        playSpeechClip(clip, 0x73, 0.0f, playFlags);
    }
    gLastSpeechClipId = clip;
    gSpeechCooldownTimer = 5.0f;
    return 1;
}

void resetSpeechOncePerLevelFlag(s32 clip) {
    s32 i;

    if (clip != 0x28C) {
        for (i = 0; i < 0xE; i++) {
            if (gOnceSpeechClipIds[i] == (u32)clip) {
                gOnceSpeechClipPlayed[i] = 0;
                i = 0xE;
                break;
            }
        }
    }
}

struct UnkVec3Words {
    s32 v[3];
};

struct UnkPlayerSlotPos {
    u8 pad000[offsetof(struct player_struct, inner.pushVelocity)];
    struct UnkVec3Words pushVelocity; /* inner.pushVelocity */
    u8 pad1A8[sizeof(struct player_struct) - offsetof(struct player_struct, inner.pushVelocity) - sizeof(struct UnkVec3Words)];
};

void setPlayerCraftPushVelocity(u8 playerIndex, struct UnkVec3Words *velocity) {
    struct UnkPlayerSlotPos *players = (struct UnkPlayerSlotPos *)gPlayers;

    players[playerIndex].pushVelocity = *velocity;
}

void destroySceneNpcsAndUnlink(struct inner_player_struct *craft) {
    u16 npc;

    if (craft->npcChain != 0xFFFF) {
        while ((npc = getNextNpcIndexInChain(craft->npcChain)) != 0xFFFF) {
            destroyNpcSlotByIndex(npc);
        }
        destroyNpcSlotChain(craft->npcChain);
        craft->npcChain = 0xFFFFU;
    }
    if (craft->groundSoundActive != 0) {
        craft->groundSoundActive = 0U;
        sndRemoveEmitter(&craft->groundSoundNode);
    }
}

// This function appears to be unused, so the type of `craft` is immaterial
// If I had to guess based on other functions in this file, its probably `struct inner_player_struct`
void decaySpeechCooldownTimer(void *craft UNUSED, f32 dt) {
    if (gSpeechCooldownTimer > 0.0f) {
        gSpeechCooldownTimer -= dt;
    }
}

f32 getFlightLimitMinY(void) {
    return gFlightLimitMinY;
}

struct PlayerHealthView {
    u8 pad00[offsetof(struct inner_player_struct, craftType)];
    u16 craftType;
    u8 padB6[offsetof(struct inner_player_struct, currentHealth) - offsetof(struct inner_player_struct, craftType) - sizeof(u16)];
    f32 currentHealth;
    f32 maxHealth;
};

extern s32 gMissionDifficulty;
extern u8 gLowHealthWarningPending;

void regeneratePlayerCraftHealth(struct PlayerHealthView *craft, f32 dt) {
    if (!(craft->currentHealth <= 0.0f) && gMissionDifficulty != 3 && craft->currentHealth != craft->maxHealth && gLowHealthWarningPending != 0) {
        switch (craft->craftType) {
            case 0:
            case 1:
            case 5:
            case 8:
                craft->currentHealth += craft->maxHealth / 180.0f * dt;
                if (craft->currentHealth > craft->maxHealth) {
                    craft->currentHealth = craft->maxHealth;
                }
                break;
        }
    }
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_craft_physics", fake_func_800B42BC);

const u32 D_mission_overlay_800A5814[] = { 0x27BD0008, 0x03E00008, 0x00000000 };
