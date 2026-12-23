// Player cameras. struct CameraObject (scene_slots.h) is one camera; each scene view slot (gSceneViewSlots) points
// at the camera it follows. Tables: gPlayerViewCameras[player][6] (cockpit, close, standard ... drop camera, set up
// per craft from craftCameraDefTables) and gPlayerAuxCameras[player][4] (transition, crash, level.dat, NPC-track).
// Entry points: initSceneViewSlots (mission start), updateSceneViewCameras (per-frame update via
// updateCamerasAndViewMatrices), handleCameraViewButtons (view buttons),
// renderSceneViewSlots (renders each view slot), plus the special cameras' spawn functions.
#include "common.h"
#include "main/npc_cues_emitters.h"
#include "player.h"
#include "levels.h"
#include "controller_settings.h"
#include "game_settings.h"

#include "main/random_numbers.h"
#include "main/display_list_builder.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/effect_objects.h"
#include "main/terrain_sampling.h"
#include "mission_overlay/vector_angle_helpers.h"
#include "main/audio_listener_snd_load.h"
#include "main/level_config.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/craft_animation_slots.h"
#include "main/object_collision.h"
#include "main/scene_slots.h"
#include "main/animation_phase_pools.h"
#include "main/mesh_objects.h"

s32 gDefaultViewport[1][4] = { { 0xA0, 0x70, 0x50, 0x38 } };
struct UnkEffectPieceDef gAWingCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, -1.5f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1.75f, -1.5f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 6.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.0f, -5.0f }, { 0.0f, -0.5f, 8.25f } },
    { 0x0001, 0x0003, 0x0000, 0, 4.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -4.5f, -6.0f }, { 0.0f, -0.75f, 6.0f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.0f, -12.0f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { -2.0f, -2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gFalconCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 3.5f, -1.5f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -5.6875f, -10.5f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 4.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -6.125f, -17.85f }, { 0.0f, -0.875f, 8.75f } },
    { 0x0001, 0x0003, 0x0000, 0, 3.5f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -9.625f, -26.25f }, { 0.0f, -1.3125f, 17.5f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -3.9375f, -0.35f }, { 0.0f, -0.875f, 0.4375f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, -2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gTieInterceptorCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1.95f, -0.25f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 4.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -3.2f }, { 0.0f, -0.5f, 10.25f } },
    { 0x0001, 0x0003, 0x0000, 0, 3.5f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -3.5f, -1e+01f }, { 0.0f, -0.75f, 1e+01f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.2f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gSnowspeederCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, -1.5f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 7.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1.95f, -1.5f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 5.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.1f }, { 0.0f, -0.0f, 0.15f } },
    { 0x0001, 0x0003, 0x0000, 0, 4.5f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.5f, -0.7f }, { 0.0f, -0.75f, 0.15f } },
    { 0x0001, 0x0003, 0x000A, 0, 2.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.2f }, { 0.0f, -0.0f, 0.15f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { -2.0f, -2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gT16CameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -7.5f, -7.0f }, { 0.0f, -4.0f, 1e+01f } },
    { 0x0001, 0x0003, 0x0000, 0, 4.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -12.0f, -2.0f }, { 0.0f, -5.5f, 1e+01f } },
    { 0x0001, 0x0003, 0x0000, 0, 3.5f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -15.5f, -15.0f }, { 0.0f, -0.75f, 3.5f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.2f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gXWingCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1.95f, -3.5f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 7.0f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -5.2f }, { 0.0f, -0.5f, 10.25f } },
    { 0x0001, 0x0003, 0x0000, 0, 5.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -3.5f, -15.0f }, { 0.0f, -0.75f, 5.0f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.2f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gYWingCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.2f, -1.7f }, { 0.0f, 0.0f, 5.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 8.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -4.5f, -6.0f }, { 0.0f, -0.5f, 4.25f } },
    { 0x0001, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1e+01f, -8.0f }, { 0.0f, 1.75f, 6.0f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.2f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gVWingCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1.5f, -1.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 6.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -3.0f, -0.2f }, { 0.0f, -1.5f, 4.25f } },
    { 0x0001, 0x0003, 0x0000, 0, 6.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -3.75f, -1.7f }, { 0.0f, -2.75f, 1e+01f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.25f, -0.2f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { -2.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
struct UnkEffectPieceDef gKoelschCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, -1.5f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -3.5f, -0.5f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0000, 0, 6.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.0f, 1.5f }, { 0.0f, -0.5f, 8.25f } },
    { 0x0001, 0x0003, 0x0000, 0, 4.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -4.5f, -4.0f }, { 0.0f, -0.75f, 6.0f } },
    { 0x0001, 0x0003, 0x000A, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -2.0f, -12.0f }, { 0.0f, -0.5f, 0.25f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, -0.5f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
void *craftCameraDefTables[9] = { gXWingCameraDefs, gYWingCameraDefs, gAWingCameraDefs, gVWingCameraDefs, gSnowspeederCameraDefs, gFalconCameraDefs, gTieInterceptorCameraDefs, gT16CameraDefs, gKoelschCameraDefs };
u8 gCableCamActive = 0;
char *gCableCamItemName = "__cable_cam";
u16 gNpcTrackCameraTarget = 0xFFFF;
u16 D_main_8009EBC6 = 0;
u32 D_main_8009EBC8 = 0x45000155;
u32 D_main_8009EBCC = 0;

void resetPlayerCameras(s32);
void applyCameraLookAround(struct CameraObject *, f32);
void updateCameraLineOfSight(struct CameraObject *, f32);
extern u32 gMissionMode;
extern f32 gStickNormalized[4][2];
extern union ControllerSettings gControllerBindings[4];
extern u32 gMissionEventRequests;

extern s32 gUseActiveViewSlot;
extern struct CameraObject gPlayerAuxCameras[][4];

void updateCameraPosition(struct CameraObject *, f32);
void updateCameraOrientation(struct SceneViewSlot *, struct CameraObject *, f32);
void setupPlayerViewCameras(struct UnkEffectPieceDef *, s32, void *, f32, s32);
void getCockpitClipPlanes(f32 *, f32 *);
f32 sinf(f32);
f32 cosf(f32);
extern u8 D_main_bss_80138058[];


struct {
    u8 pad00[0x24];
    struct Vec3fCopy pos;
} gNpcTrackCameraEyeMtx;


// Body of startCameraTransition. startNpcTrackCamera contains an inline copy of it.
static inline void startSceneNodeTransitionInline(s32 idx, struct CameraObject *from, struct CameraObject *to,
                                                  void *lookTarget, f32 duration, f32 delay) {
    struct CameraObject *trans;

    if (from != to) {
        trans = &gPlayerAuxCameras[idx][0];
        trans->motionMode = 4;
        trans->transitionFrom = from;
        trans->transitionTo = to;
        trans->transitionTime = 0;
        trans->transitionDuration = duration;
        trans->flags |= 1;
        trans->transitionDelay = delay;
        trans->targetMtx = lookTarget;
        if (gUseActiveViewSlot == 1) {
            gActiveViewSlot->camera = trans;
            gSceneViewSlots[idx].camera = trans;
        } else {
            gSceneViewSlots[idx].camera = trans;
        }
        trans->mtx = from->mtx;
        trans->pos = from->pos;
        trans->angles = from->angles;
        from->flags |= 1;
        to->flags |= 1;
        to->mtx = from->mtx;
        to->pos.f[0] = to->mtx.m[3][0];
        to->pos.f[1] = to->mtx.m[3][1];
        to->pos.f[2] = to->mtx.m[3][2];
        to->speed = to->baseSpeed;
        to->maxSpeed = to->baseSpeed;
        gSceneViewSlots[idx].camera = trans;
        resetAudioListenerPosition();
    }
}

// buf is one scratch block (the match depends on this stack layout and on q being based on it):
// [0] terrain hit, [10] probe vector, [14] four 3-float corners, [26] ground sample, [36] delta.
void keepCameraAboveTerrain(struct CameraObject *obj) {
    f32 buf[40];
    struct SceneViewSlot *node;
    struct CameraObject *cur;
    f32 f;
    f32 *q;
    s32 i;
    s32 height;
    f32 fov;

    node = &gSceneViewSlots[obj->playerIndex];
    cur = node->camera;
    if (cur->viewMode == 3) {
        return;
    }
    if (obj->flags & 0x20) {
        if (obj->viewMode == 3) {
            return;
        }
    } else {
        if (obj == cur) {
            height = node->cam.height;
            fov = rs64_n64_view(node->cam.fov, &height);
            buf[10] = (f32)(-node->cam.width) * 0.5 * (240.0 / height);
            buf[11] = (f32)(-height) * 0.5 * (240.0 / height);
            f = (fov + 2.0f) * 0.5f * 3.1415927f / 180.0f;
            f = sinf(f) / cosf(f);
            buf[12] = 120.0f / f;
            f = node->cam.nearPlane + node->cam.nearPlane;
            normalize_vector(&buf[10]);
            buf[10] = buf[10] * f;
            buf[11] = buf[11] * f;
            buf[12] = buf[12] * f;
            transformVec3ByMat34(obj->mtx.m, &buf[10], &buf[14]);
            buf[10] = -buf[10];
            transformVec3ByMat34(obj->mtx.m, &buf[10], &buf[17]);
            buf[11] = -buf[11];
            transformVec3ByMat34(obj->mtx.m, &buf[10], &buf[20]);
            buf[10] = -buf[10];
            transformVec3ByMat34(obj->mtx.m, &buf[10], &buf[23]);
            for (i = 0; i < 3; i++) {
                q = &buf[i * 3] + 14;
                buf[10] = q[0] - obj->pos.f[0];
                buf[11] = q[1] - obj->pos.f[1];
                buf[12] = q[2] - obj->pos.f[2];
                if (raycastTerrain(obj->pos.f, &buf[10], D_main_bss_80138058, buf)) {
                    normalizeVec3IfNonZero(&buf[10]);
                    buf[10] = -buf[10];
                    buf[11] = -buf[11];
                    buf[12] = -buf[12];
                    addScaledVec3ToVec3(obj->pos.f, buf, f, &buf[10]);
                    obj->mtx.m[3][0] = obj->pos.f[0];
                    obj->mtx.m[3][1] = obj->pos.f[1];
                    obj->mtx.m[3][2] = obj->pos.f[2];
                }
            }
        }
        if (obj->viewMode == 3) {
            return;
        }
    }
    f = sampleTerrainHeightAtWorldXz(obj->mtx.m[3][0], obj->mtx.m[3][2], D_main_bss_80138058, &buf[26]) -
        obj->mtx.m[3][1];
    buf[36] = obj->pos.f[0] - buf[26];
    buf[37] = obj->pos.f[1] - buf[27];
    {
        // buf[28] must be loaded before obj->unk10.f[2] for the match.
        f32 groundZ = buf[28];

        buf[38] = obj->pos.f[2] - groundZ;
    }
    vec3Length(&buf[36]);
    if (f < obj->minGroundClearance) {
        obj->pos.f[1] = obj->mtx.m[3][1] = buf[27] - obj->minGroundClearance;
    }
}

void orbitCameraAroundTarget(struct CameraObject *obj, f32 dt) {
    struct PlayerMtx m;
    f32 w[4];
    f32 v[4];
    f32 pos[4];
    f32 q2[4];
    f32 q3[4];
    f32 q1[4];

    m = *(struct PlayerMtx *)obj->targetMtx;
    *(struct Vec3fCopy *)v = obj->anchorOffset.v;
    if (v[0] != 0.0f || v[1] != 0.0f || v[2] != 0.0f) {
        transformVec3ByMat34(m.m, v, w);
        m.m[3][0] = w[0];
        m.m[3][1] = w[1];
        m.m[3][2] = w[2];
    } else {
        w[0] = m.m[3][0];
        w[1] = m.m[3][1];
        w[2] = m.m[3][2];
    }
    quatFromCardinalAxis(q2, 1, obj->lookYaw);
    quatFromCardinalAxis(q3, 0, obj->lookPitch);
    quatMultiply(q2, q3, q1);
    quatToRotationMatrix(q1, m.m);
    obj->followDistance = obj->followDistance + obj->followDistanceRate * dt;
    if (obj->followDistance < 1.5f) {
        obj->followDistance = 1.5f;
        obj->followDistanceRate = 0.0f;
    }
    v[0] = 0.0f;
    v[1] = 0.0f;
    v[2] = obj->followDistance;
    rotateVec3ByMat3x3(m.m, v, v);
    pos[0] = ((struct PlayerMtx *)obj->targetMtx)->m[3][0];
    pos[1] = ((struct PlayerMtx *)obj->targetMtx)->m[3][1];
    pos[2] = ((struct PlayerMtx *)obj->targetMtx)->m[3][2];
    v[0] += pos[0];
    v[1] += pos[1];
    v[2] += pos[2];
    obj->mtx.m[3][0] = v[0];
    obj->mtx.m[3][1] = v[1];
    obj->mtx.m[3][2] = v[2];
    obj->pos = *(struct Vec3fCopy *)v;
    obj->lookYaw = obj->lookYaw + obj->orbitYawSpeed * dt;
    floatModulo(obj->lookYaw, 180.0f);
}

extern u8 gDebugFreeCameraActive;
extern u8 gMissionPaused;

void updateCameraPosition(struct CameraObject *obj, f32 dt) {
    struct Vec3fCopy v;
    f32 w[3];
    f32 u[3];
    struct PlayerMtx m;
    f32 d[3];
    f32 a[3];
    f32 b[3];
    struct Vec3fCopy saved;
    f32 speed = 0.0f;
    f32 f;
    f32 cur;
    f32 diff;
    f32 step;
    f32 t;
    f32 len;
    struct CameraObject *node;

    if (gMissionPaused != 0) {
        return;
    }
    if (gDebugFreeCameraActive != 0 && obj->motionMode != 4) {
        return;
    }
    saved = obj->pos;
    switch (obj->motionMode) {
    case 0:
        buildOrientationFromPosAndAngles(obj->mtx.m, obj->pos.f, obj->angles.f);
        break;
    case 2:
        v = obj->anchorOffset.v;
        buildOrientationFromPosAndAngles(obj->mtx.m, obj->pos.f, obj->angles.f);
        if (v.f[0] != 0.0f || v.f[1] != 0.0f || v.f[2] != 0.0f) {
            transformVec3ByMat34(obj->mtx.m, v.f, w);
            obj->mtx.m[3][0] = w[0];
            obj->mtx.m[3][1] = w[1];
            obj->mtx.m[3][2] = w[2];
        }
        break;
    case 1:
        if (obj->flags & 0x200) {
            extractPosAndAnglesFromTransform(obj->anchorMtx, obj->pos.f, obj->angles.f);
            obj->angles.f[1] = 0.0f;
            obj->angles.f[2] = 0.0f;
            buildOrientationFromPosAndAngles(obj->mtx.m, obj->pos.f, obj->angles.f);
        } else {
            obj->mtx = *(struct PlayerMtx *)obj->anchorMtx;
        }
        if (obj->anglesSource != NULL) {
            obj->angles = *obj->anglesSource;
            obj->pos.f[0] = ((struct PlayerMtx *)obj->anchorMtx)->m[3][0];
            obj->pos.f[1] = ((struct PlayerMtx *)obj->anchorMtx)->m[3][1];
            obj->pos.f[2] = ((struct PlayerMtx *)obj->anchorMtx)->m[3][2];
        } else {
            extractPosAndAnglesFromTransform(obj->mtx.m, obj->pos.f, obj->angles.f);
        }
        v = obj->anchorOffset.v;
        if (v.f[0] != 0.0f || v.f[1] != 0.0f || v.f[2] != 0.0f) {
            transformVec3ByMat34(obj->mtx.m, v.f, w);
            obj->mtx.m[3][0] = w[0];
            obj->mtx.m[3][1] = w[1];
            obj->mtx.m[3][2] = w[2];
        }
        break;
    case 3:
        m = *(struct PlayerMtx *)obj->anchorMtx;
        v = obj->anchorOffset.v;
        if (v.f[0] != 0.0f || v.f[1] != 0.0f || v.f[2] != 0.0f) {
            transformVec3ByMat34(m.m, v.f, w);
            m.m[3][0] = w[0];
            m.m[3][1] = w[1];
            m.m[3][2] = w[2];
        } else {
            w[0] = m.m[3][0];
            w[1] = m.m[3][1];
            w[2] = m.m[3][2];
        }
        if (obj->lastDt < dt && obj->lastDt != 0.0f) {
            v.f[0] = w[0] - obj->pos.f[0];
            v.f[1] = w[1] - obj->pos.f[1];
            v.f[2] = w[2] - obj->pos.f[2];
            normalizeVec3IfNonZero(v.f);
            obj->pos.f[0] = obj->pos.f[0] + obj->speed * (dt - obj->lastDt) * v.f[0];
            obj->pos.f[1] = obj->pos.f[1] + obj->speed * (dt - obj->lastDt) * v.f[1];
            obj->pos.f[2] = obj->pos.f[2] + obj->speed * (dt - obj->lastDt) * v.f[2];
            dt = obj->lastDt;
            obj->mtx.m[3][1] = obj->pos.f[1];
            obj->mtx.m[3][0] = obj->pos.f[0];
            obj->mtx.m[3][2] = obj->pos.f[2];
        }
        obj->lastDt = dt;
        d[0] = w[0] - obj->pos.f[0];
        d[1] = w[1] - obj->pos.f[1];
        d[2] = w[2] - obj->pos.f[2];
        len = vec3Length(d);
        if (len > 0.01f) {
            f = fabsfAsm(len - obj->followDistance);
            if (f > 1.0f) {
                f = 1.0f;
            }
            // step and f are each assigned more than once: that keeps sched1 and the register choices
            // (unk9C reused for step, |diff| in f's register) as in the target.
            step = obj->maxSpeed;
            speed = f * step;
            cur = obj->speed;
            diff = speed - cur;
            f = fabsfAsm(diff);
            step = step * dt;
            f = f * dt;
            if (f < step) {
                step = f;
            }
            if (step < 0.01f) {
                step = 0.0f;
            }
            if (diff > 0.0f) {
                obj->speed = cur + step;
            } else {
                obj->speed = cur - step;
            }
            if (speed < obj->speed) {
                obj->speed = speed;
            }
            normalizeVec3IfNonZero(d);
            obj->pos.f[0] = obj->pos.f[0] + obj->speed * dt * d[0];
            obj->pos.f[1] = obj->pos.f[1] + obj->speed * dt * d[1];
            obj->pos.f[2] = obj->pos.f[2] + obj->speed * dt * d[2];
            obj->mtx.m[3][1] = obj->pos.f[1];
            obj->mtx.m[3][0] = obj->pos.f[0];
            obj->mtx.m[3][2] = obj->pos.f[2];
        } else {
            obj->mtx.m[3][0] = m.m[3][0];
            obj->mtx.m[3][1] = m.m[3][1];
            obj->mtx.m[3][2] = m.m[3][2];
            obj->pos.f[1] = obj->mtx.m[3][1];
            obj->pos.f[0] = obj->mtx.m[3][0];
            obj->pos.f[2] = obj->mtx.m[3][2];
        }
        node = gSceneViewSlots[obj->playerIndex].camera;
        if (node->motionMode == 4 && node->transitionTo == obj) {
            obj->speed = speed;
        }
        break;
    case 4:
        if (obj->transitionDelay > 0.0f) {
            break;
        }
        t = obj->transitionTime / obj->transitionDuration;
        if (t > 1.0) {
            t = 1.0f;
        }
        a[0] = obj->transitionFrom->mtx.m[3][0];
        a[1] = obj->transitionFrom->mtx.m[3][1];
        a[2] = obj->transitionFrom->mtx.m[3][2];
        b[0] = obj->transitionTo->mtx.m[3][0];
        b[1] = obj->transitionTo->mtx.m[3][1];
        b[2] = obj->transitionTo->mtx.m[3][2];
        obj->pos.f[0] = b[0] - a[0];
        obj->pos.f[1] = b[1] - a[1];
        obj->pos.f[2] = b[2] - a[2];
        addScaledVec3ToVec3(obj->pos.f, a, t, obj->pos.f);
        obj->mtx.m[3][0] = obj->pos.f[0];
        obj->mtx.m[3][1] = obj->pos.f[1];
        obj->mtx.m[3][2] = obj->pos.f[2];
        if (obj == gSceneViewSlots[obj->playerIndex].camera) {
            resetAudioListenerPosition();
        }
        break;
    }
    if (obj->viewMode == 4) {
        orbitCameraAroundTarget(obj, dt);
    }
    if (obj->flags & 8) {
        v.f[0] = ((struct PlayerMtx *)obj->targetMtx)->m[0][2];
        v.f[1] = ((struct PlayerMtx *)obj->targetMtx)->m[1][2];
        v.f[2] = ((struct PlayerMtx *)obj->targetMtx)->m[2][2];
        v.f[1] = 0.0f;
        normalizeVec3IfNonZero(v.f);
        u[0] = obj->mtx.m[0][2];
        u[1] = obj->mtx.m[1][2];
        u[2] = obj->mtx.m[2][2];
        u[1] = 0.0f;
        normalizeVec3IfNonZero(u);
        if (vec3Dot(v.f, u) < 0.0f) {
            obj->pos = saved;
        } else {
            transformVec3ByMat34(obj->targetMtx, obj->targetOffset.v.f, w);
            d[0] = obj->pos.f[0] - w[0];
            d[1] = obj->pos.f[1] - w[1];
            d[2] = obj->pos.f[2] - w[2];
            // The target's block order needs the shared position update below (goto, not a nested if).
            if (!(vec3Length(d) >= 2.5f)) {
                goto skip;
            }
            normalizeVec3IfNonZero(d);
            addScaledVec3ToVec3(obj->pos.f, w, 2.5f, d);
        }
        obj->mtx.m[3][0] = obj->pos.f[0];
        obj->mtx.m[3][1] = obj->pos.f[1];
        obj->mtx.m[3][2] = obj->pos.f[2];
    }
skip:
    // fold merges the two tests into one word test (lw; and 0x04100000), as in the target.
    if (obj->viewMode == 0 && !(obj->flags & 0x400) && !(obj->flags & 0x10)) {
        transformVec3ByMat34(obj->targetMtx, obj->targetOffset.v.f, w);
        d[0] = obj->pos.f[0] - w[0];
        d[1] = obj->pos.f[1] - w[1];
        d[2] = obj->pos.f[2] - w[2];
        if (vec3Length(d) >= 8.75f) {
            obj->mtx = *(struct PlayerMtx *)obj->targetMtx;
            obj->pos.f[0] = obj->mtx.m[3][0];
            obj->pos.f[1] = obj->mtx.m[3][1];
            obj->pos.f[2] = obj->mtx.m[3][2];
            resetAudioListenerPosition();
        }
    }
    keepCameraAboveTerrain(obj);
}

// Returns the first NPC (other than the player's own craft) whose segment object the probe p->q hits.
static inline u16 findNpcSegmentHitInline(s32 player, u16 chain, f32 *p, f32 *q, f32 *hit) {
    f32 pad[6] UNUSED;
    struct findActiveNpcInSlotChain_arg1 it;
    u16 self;
    u16 idx;
    u32 ctx;

    if (gMissionMode == 5) {
        return 0xFFFF;
    }
    self = gPlayers[player].npcSlot;
    for (idx = findActiveNpcInSlotChain(chain, &it); idx != 0xFFFF; idx = revalidateNpcSlotIterator(&it)) {
        ctx = getNpcContextByIndex(idx)->mesh;
        if (ctx != 0 && idx != self && findSegmentObjectSphereHit((struct MeshInstance *)ctx, (struct Struct3f *)p, q, (struct SegmentSphereHit *)hit)) {
            return idx;
        }
    }
    return 0xFFFF;
}

void updateCameraLineOfSight(struct CameraObject *obj, f32 dt) {
    f32 p[4];
    f32 q[4];
    f32 r[4];
    f32 hit[sizeof(struct SegmentSphereHit) / sizeof(f32)];
    u16 found;
    f32 *pos;

    if (gMissionMode != 5 && obj->targetMtx != NULL) {
        *(struct Vec3fCopy *)q = obj->targetOffset.v;
        transformVec3ByMat34(obj->targetMtx, q, p);
        q[0] = obj->pos.f[0] - p[0];
        q[1] = obj->pos.f[1] - p[1];
        q[2] = obj->pos.f[2] - p[2];
        if (raycastTerrain(p, q, D_main_bss_80138058, hit)) {
            obj->occludedTime = obj->occludedTime + dt;
            if (obj->occludedTime > 0.5f) {
                obj->pos = *(struct Vec3fCopy *)hit;
                obj->mtx.m[3][0] = obj->pos.f[0];
                obj->mtx.m[3][1] = obj->pos.f[1];
                obj->mtx.m[3][2] = obj->pos.f[2];
                keepCameraAboveTerrain(obj);
                resetAudioListenerPosition();
                obj->occludedTime = 0.0f;
            }
        } else {
            found = findNpcSegmentHitInline(obj->playerIndex, gNpcCategoryHeads[0xE], p, q, hit);
            if (found != 0xFFFF) {
                obj->occludedTime = obj->occludedTime + dt;
                if (obj->occludedTime > 0.5f) {
                    pos = getNpcFrame(found);
                    r[0] = p[0] - pos[0];
                    r[1] = p[1] - pos[1];
                    r[2] = p[2] - pos[2];
                    obj->pos.f[1] = obj->pos.f[1] - dt;
                    obj->mtx.m[3][1] = obj->pos.f[1];
                    keepCameraAboveTerrain(obj);
                    resetAudioListenerPosition();
                }
            } else {
                obj->occludedTime = 0.0f;
            }
        }
    }
}

void updateFreeFlyCamera(struct CameraObject *obj, f32 dt) {
    Mat4x3 m;
    f32 saved[3];
    f32 yaw;
    f32 pitch;
    f32 roll;
    f32 fwd;
    f32 f;
    f32 (*mtx)[3];

    if (obj->viewMode == 0) {
        fwd = 0.0f;
        roll = 0.0f;
        pitch = 0.0f;
        yaw = 0.0f;
        if (gPolledControllerPads[0].button & gControllerBindings[0].asStruct.look_around) {
            if (fabsfAsm(gStickNormalized[0][0]) > 0.1f || fabsfAsm(gStickNormalized[0][1]) > 0.1f) {
                if (fabsfAsm(gStickNormalized[0][0]) > 0.1f) {
                    yaw = gStickNormalized[0][0] * -90.0f * dt;
                }
                if (fabsfAsm(gStickNormalized[0][1]) > 0.1f) {
                    pitch = gStickNormalized[0][1] * 90.0f * dt;
                }
                goto after;
            }
        }
        if (gPolledControllerPads[0].button & gControllerBindings[0].asStruct.roll) {
            if (fabsfAsm(gStickNormalized[0][0]) > 0.1f) {
                roll = gStickNormalized[0][0] * -90.0f * dt;
            }
        } else {
            if (fabsfAsm(gStickNormalized[0][1]) > 0.1f) {
                fwd = gStickNormalized[0][1] * 2.5;
            }
            if (fabsfAsm(gStickNormalized[0][0]) > 0.1f) {
                yaw = gStickNormalized[0][0] * -90.0f * dt;
            }
        }
    after:
        if (gPolledControllerPads[0].button & 0x2000) {
            fwd = fwd * 10.0f;
        }
        if (gPolledControllerPads[0].button & 2) {
            fwd = fwd / 10.0f;
        }
        buildTransformMatrixFromEulerAngles(m, yaw, pitch, roll);
        mtx = obj->mtx.m;
        saved[0] = obj->mtx.m[3][0];
        saved[1] = obj->mtx.m[3][1];
        saved[2] = obj->mtx.m[3][2];
        mat3x4Multiply(mtx, m, mtx);
        obj->mtx.m[3][0] = saved[0];
        obj->mtx.m[3][1] = saved[1];
        obj->mtx.m[3][2] = saved[2];
        extractPosAndAnglesFromTransform(mtx, obj->pos.f, obj->angles.f);
        if (fwd != 0.0f) {
            f = fwd * dt;
            saved[0] = obj->mtx.m[0][2];
            saved[1] = obj->mtx.m[1][2];
            saved[2] = obj->mtx.m[2][2];
            obj->pos.f[0] = obj->pos.f[0] + f * saved[0];
            obj->pos.f[1] = obj->pos.f[1] + f * saved[1];
            obj->pos.f[2] = obj->pos.f[2] + f * saved[2];
            obj->mtx.m[3][1] = obj->pos.f[1];
            obj->mtx.m[3][0] = obj->pos.f[0];
            obj->mtx.m[3][2] = obj->pos.f[2];
        }
        keepCameraAboveTerrain(obj);
    }
}

extern u8 gPauseRequested;
extern u8 D_main_bss_80138926;
void finishLevelDatCamera(s32, char *);

// Sets angles to the pitch and yaw of the translation from dst to src, and the roll to roll. The callers then
// rebuild the matrix themselves (the roll-0 caller passes the constant).
static inline void orientTowardMatrixInline(struct PlayerMtx *dst, struct PlayerMtx *src, f32 *angles, f32 roll) {
    f32 d[3];
    f32 len;
    f32 inv;

    d[0] = src->m[3][0] - dst->m[3][0];
    d[1] = src->m[3][1] - dst->m[3][1];
    d[2] = src->m[3][2] - dst->m[3][2];
    len = vec3Length(d);
    angles[2] = roll;
    if (len > 0.0001f) {
        inv = 1.0f / len;
        d[0] = inv * d[0];
        d[1] = inv * d[1];
        d[2] = inv * d[2];
        angles[1] = asinfApprox(d[1]) * 57.29578f;
        angles[0] = atan2Approx(-d[0], d[2]) * 57.29578f;
    }
}

void updateCameraOrientation(struct SceneViewSlot *node, struct CameraObject *obj, f32 dt) {
    struct PlayerMtx m;
    struct PlayerMtx r;
    struct Vec3fCopy a;
    struct Vec3fCopy b;
    struct Vec3fCopy axis;
    f32 pos[4];
    f32 ang[4];
    f32 angA[4];
    f32 angB[4];
    f32 q[4];
    f32 t;
    f32 f;
    struct CameraObject *o;

    if (gMissionPaused != 0) {
        return;
    }
    t = obj->transitionTime / obj->transitionDuration;
    if (t > 1.0) {
        t = 1.0f;
    }
    if (obj->flags & 0x20) {
        obj->timer = obj->timer - dt;
        if (obj->timer <= 0.0f) {
            if (gCableCamActive != 0 && obj->slotIndex == 3) {
                gCableCamActive = 0;
                finishLevelDatCamera(obj->playerIndex, NULL);
            } else {
                finishLevelDatCamera(obj->playerIndex, obj->itemName.name);
            }
            obj->timer = 1000.0f;
        }
    }
    if ((gPauseRequested != 0 || D_main_bss_80138926 != 0) && gDebugFreeCameraActive != 0 && (obj->flags & 0x80)) {
        updateFreeFlyCamera(obj, dt);
        return;
    }
    switch (obj->motionMode) {
    case 2:
    case 3:
        m = *(struct PlayerMtx *)obj->targetMtx;
        a = obj->targetOffset.v;
        transformVec3ByMat34(m.m, a.f, b.f);
        m.m[3][0] = b.f[0];
        m.m[3][1] = b.f[1];
        m.m[3][2] = b.f[2];
        if (obj->viewMode == 1) {
            a.f[0] = obj->mtx.m[0][2];
            a.f[1] = obj->mtx.m[1][2];
            a.f[2] = obj->mtx.m[2][2];
            normalizeVec3IfNonZero(a.f);
            b.f[0] = obj->mtx.m[3][0];
            b.f[1] = obj->mtx.m[3][1];
            b.f[2] = obj->mtx.m[3][2];
            axis.f[0] = m.m[3][0];
            axis.f[1] = m.m[3][1];
            axis.f[2] = m.m[3][2];
            b.f[0] = axis.f[0] - b.f[0];
            b.f[1] = axis.f[1] - b.f[1];
            b.f[2] = axis.f[2] - b.f[2];
            normalizeVec3IfNonZero(b.f);
            vec3Cross(axis.f, a.f, b.f);
            normalizeVec3IfNonZero(axis.f);
            f = 90.0f - asinfApprox(vec3Dot(a.f, b.f)) * 57.29578f;
            if (fabsfAsm(f) > 0.01f) {
                quatFromAxisAngleSafe(q, axis.f, f);
                quatToRotationMatrix(q, r.m);
                r.m[3][0] = 0.0f;
                r.m[3][1] = 0.0f;
                r.m[3][2] = 0.0f;
                a.f[0] = obj->mtx.m[3][0];
                a.f[1] = obj->mtx.m[3][1];
                a.f[2] = obj->mtx.m[3][2];
                mat3x4Multiply(r.m, obj->mtx.m, obj->mtx.m);
                obj->mtx.m[3][0] = a.f[0];
                obj->mtx.m[3][1] = a.f[1];
                obj->mtx.m[3][2] = a.f[2];
            }
            a.f[0] = obj->mtx.m[0][2];
            a.f[1] = obj->mtx.m[1][2];
            a.f[2] = obj->mtx.m[2][2];
            normalizeVec3IfNonZero(a.f);
            b.f[0] = m.m[0][2];
            b.f[1] = m.m[1][2];
            b.f[2] = m.m[2][2];
            normalizeVec3IfNonZero(b.f);
            vec3Cross(axis.f, b.f, a.f);
            normalizeVec3IfNonZero(axis.f);
            f = 90.0f - asinfApprox(vec3Dot(a.f, b.f)) * 57.29578f;
            quatFromAxisAngleSafe(q, axis.f, -f);
            b.f[0] = obj->mtx.m[0][1];
            b.f[1] = obj->mtx.m[1][1];
            b.f[2] = obj->mtx.m[2][1];
            normalizeVec3IfNonZero(b.f);
            rotateVec3ByQuat(q, b.f, a.f);
            normalizeVec3IfNonZero(a.f);
            b.f[0] = m.m[0][1];
            b.f[1] = m.m[1][1];
            b.f[2] = m.m[2][1];
            normalizeVec3IfNonZero(b.f);
            f = 90.0f - asinfApprox(vec3Dot(a.f, b.f)) * 57.29578f;
            vec3Cross(a.f, a.f, b.f);
            b.f[0] = m.m[0][2];
            b.f[1] = m.m[1][2];
            b.f[2] = m.m[2][2];
            normalizeVec3IfNonZero(b.f);
            if (vec3Dot(a.f, b.f) < 0.0f) {
                f = -f;
            }
            if (!(gGameSettings.unlockAndSettingsFlags[obj->playerIndex] & 0x1000000) ||
                (!(gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.roll) &&
                 obj->rollBlend == 0.0f)) {
                f = f * obj->rollFollowScale;
            }
            if ((gGameSettings.unlockAndSettingsFlags[obj->playerIndex] & 0x1000000) &&
                (gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.roll) &&
                obj->rollBlend != 0.0f && !(gPlayers[obj->playerIndex].inner.stateFlags.flags & 2)) {
                f = f * obj->rollBlend;
            }
            if (fabsfAsm(f) > 0.01f) {
                axis.f[0] = obj->mtx.m[0][2];
                axis.f[1] = obj->mtx.m[1][2];
                axis.f[2] = obj->mtx.m[2][2];
                normalizeVec3IfNonZero(axis.f);
                quatFromAxisAngleSafe(q, axis.f, f);
                quatToRotationMatrix(q, m.m);
                m.m[3][0] = 0.0f;
                m.m[3][1] = 0.0f;
                m.m[3][2] = 0.0f;
                a.f[0] = obj->mtx.m[3][0];
                a.f[1] = obj->mtx.m[3][1];
                a.f[2] = obj->mtx.m[3][2];
                mat3x4Multiply(m.m, obj->mtx.m, obj->mtx.m);
                obj->mtx.m[3][0] = a.f[0];
                obj->mtx.m[3][1] = a.f[1];
                obj->mtx.m[3][2] = a.f[2];
            }
        } else {
            orientTowardMatrixInline(&obj->mtx, &m, obj->angles.f, 0.0f);
            buildRotationMatrixFromEulerAngles(obj->mtx.m, obj->angles.f[0], obj->angles.f[1], 0.0f);
        }
        if (obj->anglesSource != NULL && obj->viewMode == 2) {
            obj->mtx.m[0][0] = m.m[0][0];
            obj->mtx.m[0][1] = m.m[0][1];
            obj->mtx.m[0][2] = m.m[0][2];
            obj->mtx.m[1][0] = m.m[1][0];
            obj->mtx.m[1][1] = m.m[1][1];
            obj->mtx.m[1][2] = m.m[1][2];
            obj->mtx.m[2][0] = m.m[2][0];
            obj->mtx.m[2][1] = m.m[2][1];
            obj->mtx.m[2][2] = m.m[2][2];
            extractPosAndAnglesFromTransform(obj->mtx.m, obj->pos.f, obj->angles.f);
        }
        break;
    case 1:
        if (obj->targetMtx == NULL) {
            break;
        }
        m = *(struct PlayerMtx *)obj->targetMtx;
        a = obj->targetOffset.v;
        if (a.f[0] != 0.0f || a.f[1] != 0.0f || a.f[2] != 0.0f) {
            transformVec3ByMat34(m.m, a.f, b.f);
            m.m[3][0] = b.f[0];
            m.m[3][1] = b.f[1];
            m.m[3][2] = b.f[2];
        }
        extractPosAndAnglesFromTransform(m.m, pos, ang);
        orientTowardMatrixInline(&obj->mtx, &m, obj->angles.f, ang[2]);
        buildRotationMatrixFromEulerAngles(obj->mtx.m, obj->angles.f[0], obj->angles.f[1], obj->angles.f[2]);
        break;
    case 4:
        if (obj->transitionDelay > 0.0f) {
            obj->mtx = obj->transitionFrom->mtx;
        } else if (t >= 1.0f) {
            obj->flags &= ~1;
            if (obj->npcSlot != 0xFFFF) {
                destroyNpcSlotChain(obj->npcSlot);
                obj->npcSlot = 0xFFFF;
            }
            node->camera = obj->transitionTo;
            obj->transitionFrom->flags &= ~1;
            o = obj->transitionFrom;
            if (o->npcSlot != 0xFFFF) {
                destroyNpcSlotChain(o->npcSlot);
                o->npcSlot = 0xFFFF;
            }
        } else if (obj->transitionFrom->motionMode == 2 && obj->transitionTo->motionMode == obj->transitionFrom->motionMode &&
                   obj->transitionFrom->targetMtx == obj->transitionTo->targetMtx) {
            m = *(struct PlayerMtx *)obj->transitionFrom->targetMtx;
            a = obj->transitionFrom->targetOffset.v;
            if (a.f[0] != 0.0f || a.f[1] != 0.0f || a.f[2] != 0.0f) {
                transformVec3ByMat34(m.m, a.f, b.f);
                m.m[3][0] = b.f[0];
                m.m[3][1] = b.f[1];
                m.m[3][2] = b.f[2];
            }
            orientTowardMatrixInline(&obj->mtx, &m, obj->angles.f, obj->angles.f[2]);
            buildRotationMatrixFromEulerAngles(obj->mtx.m, obj->angles.f[0], obj->angles.f[1], obj->angles.f[2]);
        } else {
            extractPosAndAnglesFromTransform(obj->transitionFrom->mtx.m, a.f, angA);
            extractPosAndAnglesFromTransform(obj->transitionTo->mtx.m, a.f, angB);
            stepAngleTowardTarget(angA, angB, t, obj->angles.f);
            buildRotationMatrixFromEulerAngles(obj->mtx.m, obj->angles.f[0], obj->angles.f[1], obj->angles.f[2]);
        }
        break;
    default:
        buildOrientationFromPosAndAngles(obj->mtx.m, obj->pos.f, obj->angles.f);
        break;
    }
    extractPosAndAnglesFromTransform(obj->mtx.m, obj->pos.f, obj->angles.f);
    if ((obj->flags & 2) || ((gGameSettings.unlockAndSettingsFlags[obj->playerIndex] & 0x20) && obj->viewMode != 3)) {
        obj->angles.f[2] = 0.0f;
        buildRotationMatrixFromEulerAngles(obj->mtx.m, obj->angles.f[0], obj->angles.f[1], obj->angles.f[2]);
    }
}

void switchToPlayerViewCamera(s32 idx, s32 view, u8 copy) {
    struct CameraObject *cur;
    struct CameraObject *nw;
    struct CameraObject *t;
    f32 dt;

    cur = gSceneViewSlots[idx].camera;
    nw = &gPlayerViewCameras[idx][view];
    if (cur != nw) {
        cur->flags &= ~1;
        if (cur->motionMode == 4) {
            t = cur->transitionFrom;
            if (t->npcSlot != 0xFFFF) {
                destroyNpcSlotChain(t->npcSlot);
                t->npcSlot = 0xFFFF;
            }
            cur->transitionFrom->flags &= ~1;
            t = cur->transitionTo;
            if (t->npcSlot != 0xFFFF) {
                destroyNpcSlotChain(t->npcSlot);
                t->npcSlot = 0xFFFF;
            }
            cur->transitionTo->flags &= ~1;
        }
        if (cur->npcSlot != 0xFFFF) {
            destroyNpcSlotChain(cur->npcSlot);
            cur->npcSlot = 0xFFFF;
        }
        gSceneViewSlots[idx].camera = nw;
        nw->flags |= 1;
        if (copy) {
            nw->mtx = cur->mtx;
            nw->pos.f[0] = nw->mtx.m[3][0];
            nw->pos.f[1] = nw->mtx.m[3][1];
            nw->pos.f[2] = nw->mtx.m[3][2];
        }
        nw->speed = nw->baseSpeed;
        nw->maxSpeed = nw->baseSpeed;
        dt = 0.033333335f;
        updateCameraPosition(nw, dt);
        updateCameraOrientation(&gSceneViewSlots[nw->playerIndex], nw, dt);
        resetAudioListenerPosition();
    }
}

void switchToPlayerAuxCamera(s32 idx, s32 view, u8 copy) {
    struct CameraObject *cur;
    struct CameraObject *nw;
    struct CameraObject *t;
    f32 dt;

    cur = gSceneViewSlots[idx].camera;
    nw = &gPlayerAuxCameras[idx][view];
    if (cur != nw) {
        cur->flags &= ~1;
        if (cur->motionMode == 4) {
            t = cur->transitionFrom;
            if (t->npcSlot != 0xFFFF) {
                destroyNpcSlotChain(t->npcSlot);
                t->npcSlot = 0xFFFF;
            }
            cur->transitionFrom->flags &= ~1;
            t = cur->transitionTo;
            if (t->npcSlot != 0xFFFF) {
                destroyNpcSlotChain(t->npcSlot);
                t->npcSlot = 0xFFFF;
            }
            cur->transitionTo->flags &= ~1;
        }
        if (cur->npcSlot != 0xFFFF) {
            destroyNpcSlotChain(cur->npcSlot);
            cur->npcSlot = 0xFFFF;
        }
        gSceneViewSlots[idx].camera = nw;
        nw->flags |= 1;
        if (!(nw->flags & 0x20) && copy) {
            nw->mtx = cur->mtx;
            nw->pos.f[0] = nw->mtx.m[3][0];
            nw->pos.f[1] = nw->mtx.m[3][1];
            nw->pos.f[2] = nw->mtx.m[3][2];
            nw->speed = nw->baseSpeed;
            nw->maxSpeed = nw->baseSpeed;
        }
        dt = 0.033333335f;
        updateCameraPosition(nw, dt);
        updateCameraOrientation(&gSceneViewSlots[nw->playerIndex], nw, dt);
        resetAudioListenerPosition();
    }
}

// Per-craft cockpit look limits, indexed by craft type (inner.craftType); see applyCameraLookAround.
extern struct {
    f32 yawLimit;
    f32 pitchMin;
    f32 pitchMax;
} craftCockpitLookLimits[];
u8 getHudSecondaryWeaponCount(void);
u8 isBombSightActive(void);
f32 getCockpitDisplayTimer(void);


void applyCameraLookAround(struct CameraObject *obj, f32 dt) {
    struct PlayerMtx m;
    f32 pos[3];
    s32 type;
    f32 z;

    if (obj->viewMode == 3) {
        obj->lookYawLimit = craftCockpitLookLimits[gPlayers[obj->playerIndex].inner.craftType].yawLimit;
        obj->lookPitchMin = craftCockpitLookLimits[gPlayers[obj->playerIndex].inner.craftType].pitchMin;
        obj->lookPitchMax = craftCockpitLookLimits[gPlayers[obj->playerIndex].inner.craftType].pitchMax;
    } else {
        obj->lookYawLimit = 80.0f;
        obj->lookPitchMin = -45.0f;
        obj->lookPitchMax = 45.0f;
    }
    if (obj->flags & 0x10) {
        return;
    }
    if (gDebugFreeCameraActive != 0) {
        return;
    }
    if (!(gPlayers[obj->playerIndex].inner.stateFlags.flags & 1)) {
        return;
    }
    // An s32 copy of the u16 type: the target compares it signed (slti); a direct u16 compare gives sltiu.
    if (gMissionMode == 0 && (type = obj->viewMode) < 4 && type != 0) {
        if (gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.look_around) {
            if (gStickNormalized[obj->playerIndex][0] != 0.0f || gStickNormalized[obj->playerIndex][1] != 0.0f) {
                if (gStickNormalized[obj->playerIndex][0] != 0.0f) {
                    obj->lookYaw += -gStickNormalized[obj->playerIndex][0] * 90.0f * dt;
                }
                if (gStickNormalized[obj->playerIndex][1] != 0.0f) {
                    obj->lookPitch += gStickNormalized[obj->playerIndex][1] * 90.0f * dt;
                }
            }
            if ((gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.look_around) &&
                (gStickNormalized[obj->playerIndex][0] != 0.0f || gStickNormalized[obj->playerIndex][1] != 0.0f)) {
                if (gSceneViewSlots[obj->playerIndex].camera->viewMode == 3) {
                    if (obj->lookPitch < obj->lookPitchMin) {
                        obj->lookPitch = obj->lookPitchMin;
                    }
                } else if (fabsfAsm(obj->lookPitch) > fabsfAsm(obj->lookPitchMin)) {
                    if (obj->lookPitch < 0.0f) {
                        obj->lookPitch = obj->lookPitchMin;
                    } else {
                        obj->lookPitch = -obj->lookPitchMin;
                    }
                }
                if (fabsfAsm(obj->lookYaw) > obj->lookYawLimit) {
                    if (obj->lookYaw > 0.0f) {
                        obj->lookYaw = obj->lookYawLimit;
                    } else {
                        obj->lookYaw = -obj->lookYawLimit;
                    }
                }
            }
        }
        if (obj->lookPitch > obj->lookPitchMax) {
            obj->lookPitch = obj->lookPitchMax;
        }
        if ((gGameSettings.unlockAndSettingsFlags[obj->playerIndex] & 0x100) ||
            gSceneViewSlots[obj->playerIndex].camera->viewMode != 3) {
            if (!(gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.look_around) ||
                gStickNormalized[obj->playerIndex][0] == 0.0f) {
                if (obj->lookYaw > 0.0f) {
                    obj->lookYaw = obj->lookYaw - dt * 90.0f;
                    if (obj->lookYaw < 0.0f) {
                        obj->lookYaw = 0.0f;
                    }
                } else {
                    obj->lookYaw = obj->lookYaw + dt * 90.0f;
                    if (obj->lookYaw > 0.0f) {
                        obj->lookYaw = 0.0f;
                    }
                }
            }
            if (!(gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.look_around) ||
                gStickNormalized[obj->playerIndex][1] == 0.0f) {
                if (obj->lookPitch > 0.0f) {
                    obj->lookPitch = obj->lookPitch - dt * 90.0f;
                    if (obj->lookPitch < 0.0f) {
                        obj->lookPitch = 0.0f;
                    }
                } else {
                    obj->lookPitch = obj->lookPitch + dt * 90.0f;
                    if (obj->lookPitch > 0.0f) {
                        obj->lookPitch = 0.0f;
                    }
                }
            }
        }
        if (gPlayers[obj->playerIndex].inner.craftType == 1 && getHudSecondaryWeaponCount() &&
            gSceneViewSlots[obj->playerIndex].camera->viewMode == 3 &&
            (getCockpitDisplayTimer() > 0.0f || isBombSightActive())) {
            obj->lookPitch = 45.0f;
        }
    }
    pos[0] = obj->mtx.m[3][0];
    pos[1] = obj->mtx.m[3][1];
    pos[2] = obj->mtx.m[3][2];
    obj->mtx.m[3][0] = 0.0f;
    obj->mtx.m[3][1] = 0.0f;
    obj->mtx.m[3][2] = 0.0f;
    if (gSceneViewSlots[obj->playerIndex].camera->viewMode == 3) {
        buildTransformMatrixFromEulerAngles(m.m, obj->lookYaw, obj->lookPitch, obj->mtx.m[3][2]);
        mat3x4Multiply(((struct PlayerMtx *)obj->anchorMtx)->m, m.m, obj->mtx.m);
    } else if (gMissionPaused == 0) {
        // The target reads the just-cleared m[3][2] back (once, into an FPR) for both angles.
        z = obj->mtx.m[3][2];
        buildTransformMatrixFromEulerAngles(m.m, obj->lookYaw, z, z);
        mat3x4Multiply(obj->mtx.m, m.m, obj->mtx.m);
    }
    obj->mtx.m[3][0] = pos[0];
    obj->mtx.m[3][1] = pos[1];
    obj->mtx.m[3][2] = pos[2];
}

void updateSceneViewCameras(f32 dt) {
    struct SceneViewSlot *node;
    struct CameraObject *obj;
    struct CameraObject *cur;
    s32 i;
    s32 j;
    f32 t;
    struct CameraObject *st;


    for (i = 0; i < 1; i++) {
        node = &gSceneViewSlots[i];
        if (gSceneViewSlots[i].active != 0) {
            if (gMissionMode == 5) {
                cur = node->camera;
                if (cur->npcSlot != 0xFFFF && getNextNpcIndexInChain(cur->npcSlot) == 0xFFFF) {
                    cur->motionMode = 0;
                    cur->viewMode = 0;
                    if (cur->npcSlot != 0xFFFF) {
                        destroyNpcSlotChain(cur->npcSlot);
                        cur->npcSlot = 0xFFFF;
                    }
                }
                updateCameraPosition(node->camera, dt);
                updateCameraOrientation(node, node->camera, dt);
            } else {
                for (j = 0; j < 6; j++) {
                    obj = &gPlayerViewCameras[i][j];
                    if (obj->flags & 1) {
                        if (obj->transitionDelay > 0.0f) {
                            t = obj->transitionDelay - dt;
                            obj->transitionDelay = t;
                            if (t < 0.0f) {
                                obj->transitionTime = -t;
                                obj->transitionDelay = 0.0f;
                            }
                        } else {
                            obj->transitionTime += dt;
                        }
                        if (obj->npcSlot != 0xFFFF && getNextNpcIndexInChain(obj->npcSlot) == 0xFFFF) {
                            obj->motionMode = 0;
                            obj->viewMode = 0;
                            if (obj->npcSlot != 0xFFFF) {
                                destroyNpcSlotChain(obj->npcSlot);
                                obj->npcSlot = 0xFFFF;
                            }
                        }
                        updateCameraPosition(obj, dt);
                        updateCameraOrientation(node, obj, dt);
                    }
                }
                for (j = 0; j < 4; j++) {
                    obj = &gPlayerAuxCameras[i][j];
                    if (obj->flags & 1) {
                        if (obj->transitionDelay > 0.0f) {
                            t = obj->transitionDelay - dt;
                            obj->transitionDelay = t;
                            if (t < 0.0f) {
                                obj->transitionTime = -t;
                                obj->transitionDelay = 0.0f;
                            }
                        } else {
                            obj->transitionTime += dt;
                        }
                        if (obj->npcSlot != 0xFFFF) {
                            s32 id = getNextNpcIndexInChain(obj->npcSlot) & 0xFFFF;

                            if (id == 0xFFFF) {
                                obj->motionMode = 0;
                                obj->viewMode = 0;
                                if (obj->npcSlot != 0xFFFF) {
                                    destroyNpcSlotChain(obj->npcSlot);
                                    obj->npcSlot = 0xFFFF;
                                }
                            }
                        }
                        updateCameraPosition(obj, dt);
                        updateCameraOrientation(node, obj, dt);
                    }
                }
            }
        }
        applyCameraLookAround(gSceneViewSlots[i].camera, dt);
        st = node->camera;
        if (st->flags & 0x40) {
            updateCameraLineOfSight(st, dt);
        }
    }
}

// Moves pos by f along (target - vel). The parameter order sets the order of the pointer setup in the target.
static inline void approachVec3Inline(f32 *target, f32 f, f32 *vel, f32 *pos) {
    f32 d[3];

    d[0] = target[0] - vel[0];
    d[1] = target[1] - vel[1];
    d[2] = target[2] - vel[2];
    addScaledVec3ToVec3(pos, vel, f, d);
}

void setCameraFollowDistances(s32 idx, f32 a, f32 b, void *mtx, f32 scale, f32 dt) {
    f32 t1[4];
    f32 t2[4];
    struct CameraObject *obj;
    s32 i;
    s32 j;

    if (gPauseRequested != 0 || D_main_bss_80138926 != 0) {
        return;
    }
    if (gMissionPaused != 0) {
        return;
    }
    for (i = 0; i < 6; i++) {
        obj = &gPlayerViewCameras[idx][i];
        if (!(obj->flags & 1)) {
            continue;
        }
        if (obj->motionMode != 3) {
            continue;
        }
        if (obj->targetMtx != mtx) {
            continue;
        }
        switch (obj->viewMode) {
        case 2:
            obj->followDistance = b / 5.0f;
            break;
        case 3:
            obj->followDistance = b;
            break;
        default:
            obj->followDistance = a;
            obj->maxSpeed = scale * obj->baseSpeed;
            break;
        }
        if (gGameSettings.unlockAndSettingsFlags[idx] & 0x1000000 &&
            (gPolledControllerPads[idx].button & gControllerBindings[idx].asStruct.roll) &&
            !(gPlayers[idx].inner.stateFlags.flags & 2) && !(gSceneViewSlots[idx].camera->flags & 0x10)) {
            obj->rollBlend = obj->rollBlend + dt;
            if (obj->rollBlend > 1.0f) {
                obj->rollBlend = 1.0f;
            }
        } else {
            obj->rollBlend = obj->rollBlend - dt;
            if (obj->rollBlend < 0.0f) {
                obj->rollBlend = 0.0f;
            }
        }
        j = obj->playerIndex;
        if (gPlayers[j].inner.craftType == 8 && obj->slotIndex < 2 &&
            (gPolledControllerPads[j].button & gControllerBindings[j].asStruct.roll)) {
            obj->followDistance = b * 0.5f;
            // needed to match: obj->unk0C read again here (j gives one shared address, the target recomputes it),
            // and two ifs (one || test swaps the f24/f26 registers of a and scale).
            if (gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.brakes2) {
                obj->followDistance = b;
            } else if (gPolledControllerPads[obj->playerIndex].button & gControllerBindings[obj->playerIndex].asStruct.brakes3) {
                obj->followDistance = b;
            }
        }
        t1[0] = 0.0f;
        t1[1] = 0.0f;
        t1[2] = obj->anchorOffsetBase.f[2];
        // needed to match: the do/while(0) is a sched1/sched2 block boundary that keeps the t1[0] reload below
        // these two stores, as in the target (a permuter find; no plain-statement order gives that schedule).
        do {
            t2[0] = 0.0f;
            t2[1] = 0.0f;
        } while (0);
        t2[2] = obj->targetOffsetBase.f[2];
        approachVec3Inline(t1, obj->rollBlend, obj->anchorOffsetBase.f, obj->anchorOffset.v.f);
        approachVec3Inline(t2, obj->rollBlend, obj->targetOffsetBase.f, obj->targetOffset.v.f);
    }
}

void initSceneViewSlots(void) {
    struct SceneViewSlot *node;
    s32 *src;
    s32 i;
    struct SceneViewCamera *cam;
    s32 mode;

    gUseActiveViewSlot = 1;

    for (i = 0; i < 1; i++) {
        resetPlayerCameras(i);
        node = &gSceneViewSlots[i];
        src = gDefaultViewport[i];
        cam = &node->cam;
        node->active = 0;
        node->camera = gPlayerViewCameras[i];
        cam->scene = 0;
        cam->lights = 0;
        cam->earlyList = 0;
        cam->lateList = 0;
        cam->width = src[0];
        cam->height = src[1];
        cam->centerX = src[2];
        cam->centerY = src[3];
        cam->fov = 65.0f;
        cam->nearPlane = 0.1171875f;
        cam->farPlane = 93.75f;
        setMat34Identity(node->cam.mtx.m);
    }
    gActiveViewSlot = gSceneViewSlots;
    mode = gUseActiveViewSlot;
    if (mode == 1) {
        cam = &gSceneViewSlots[0].cam;
        gSceneViewSlots[0].active = mode;
        cam->width = getScreenWidth();
        cam->height = getScreenHeight();
        cam->centerY = (u32)cam->height >> 1;
        cam->centerX = cam->width / 2;
    } else {
        for (i = 0; i < 1; i++) {
            gSceneViewSlots[i].active = 1;
        }
    }
}

extern u32 gMissionFlags;
extern f32 gButtonHoldTime[4][0x10];
// Slot 1 of gPlayerViewCameras under its own symbol.
s32 countTrailingZeros16(u16);
// &gPlayers[i].inner.craftMatrix as an integer address (matching trick for handleCameraViewButtons): loop.c then
// makes it a giv from a hoisted gPlayers+4+592, as in the target.
#define MTX(i) ((struct PlayerMtx *)((u8 *)&gPlayers[0].inner.craftMatrix + (i) * sizeof(struct player_struct)))

void handleCameraViewButtons(void) {
    struct CameraObject *cur;
    struct CameraObject *obj;
    u16 buttons;
    s32 i;
    struct inner_player_struct *pl;
    struct player_struct *p;
    struct PlayerMtx *mtx;

    for (i = 0; i < 1; i++) {
        pl = &gPlayers[i].inner;
        cur = gSceneViewSlots[i].camera;
        if (cur->flags & 0x10) {
            if (cur->slotIndex != 3) {
                continue;
            }
            if (cur->flags & 0x20) {
                continue;
            }
        }
        p = &gPlayers[i];
        // set after p: the gPlayers+4+592 add is then the last use of gPlayers+4, so loop.c does not force the
        // gPlayers+4-4 of p out of the loop (p is rebuilt from the spilled i*672 as in the target)
        mtx = MTX(i);
        if (p->isPresent == 0) {
            continue;
        }
        if (p->inner.stateFlags.flags & 2) {
            continue;
        }
        if (gMissionPaused != 0) {
            continue;
        }
        if (gDebugFreeCameraActive != 0) {
            continue;
        }
        if (!(p->inner.stateFlags.flags & 1)) {
            continue;
        }
        buttons = gPolledControllerPads[i].button;
        if (buttons & gControllerBindings[i].asStruct.drop_camera) {
            obj = &gPlayerViewCameras[i][5];
            obj->flags &= ~0x400;
            obj->pos.f[0] = p->inner.craftMatrix.m[3][0];
            obj->pos.f[1] = p->inner.craftMatrix.m[3][1];
            obj->pos.f[2] = p->inner.craftMatrix.m[3][2];
            obj->mtx = *mtx;
            if (cur != obj) {
                switchToPlayerViewCamera(i, obj->slotIndex, 0);
                gMissionFlags |= 0x100;
            }
            resetAudioListenerPosition();
            gButtonHoldTime[i][countTrailingZeros16(gControllerBindings[i].asStruct.drop_camera)] = 0.0f;
        } else if (buttons & gControllerBindings[i].asStruct.switch_view) {
            if (cur->viewMode == 0) {
                gMissionFlags &= ~0x100;
            }
            if (cur->flags & 0x10) {
                if (cur->slotIndex != 3) {
                    continue;
                }
                obj = &gPlayerViewCameras[i][pl->viewIndex];
                switchToPlayerViewCamera(i, obj->slotIndex, 1);
                continue;
            }
            if (gCurrentLevel == LEVEL_ATST) {
                if (cur->slotIndex >= 4) {
                    obj = &gPlayerViewCameras[i][2];
                    startSceneNodeTransitionInline(i, cur, obj, mtx, 0.75f, 0.0f);
                    pl->viewIndex = obj->slotIndex;
                    return;
                }
            } else if (cur->slotIndex >= 4) {
                obj = &gPlayerViewCameras[i][0];
                obj->pos.f[0] = p->inner.craftMatrix.m[3][0];
                obj->pos.f[1] = p->inner.craftMatrix.m[3][1];
                obj->pos.f[2] = p->inner.craftMatrix.m[3][2];
                obj->mtx = *mtx;
                switchToPlayerViewCamera(i, obj->slotIndex, 0);
                // shared store (jump2 merges the two copies anyway): one fewer pl reference puts pl below i in
                // global-alloc priority, so i/pl get s6/s7 as in the target
                goto setView;
            }
            obj = &gPlayerViewCameras[i][(cur->slotIndex + 1) % 5];
            // MTX(i) again, not mtx: CSE cannot reuse mtx after this join, so the address is a fresh i*672 giv
            // here, which makes loop.c reduce the i*672 giv before the i*3 one (their spill slots as in the target)
            startSceneNodeTransitionInline(i, cur, obj, MTX(i), 0.75f, 0.0f);
        setView:
            pl->viewIndex = obj->slotIndex;
        } else if (buttons & gControllerBindings[i].asStruct.cockpit_view) {
            obj = &gPlayerViewCameras[i][0];
            obj->pos.f[0] = p->inner.craftMatrix.m[3][0];
            obj->pos.f[1] = p->inner.craftMatrix.m[3][1];
            obj->pos.f[2] = p->inner.craftMatrix.m[3][2];
            obj->mtx = *mtx;
            switchToPlayerViewCamera(i, 0, 0);
            pl->viewIndex = 0;
            gMissionFlags &= ~0x100;
        } else if (buttons & gControllerBindings[i].asStruct.close_view) {
            obj = &gPlayerViewCameras[i][1];
            startSceneNodeTransitionInline(i, cur, obj, mtx, 0.75f, 0.0f);
            pl->viewIndex = 1;
            gMissionFlags &= ~0x100;
        } else if (buttons & gControllerBindings[i].asStruct.standard_view) {
            obj = &gPlayerViewCameras[i][2];
            // TODO(revisit): integer address arithmetic with a negated offset (same address as mtx). Needed to
            // match: CSE does not recognise it as mtx, so this is the last occurrence of the &craftMatrix giv and
            // loop.c reduces it right after the gPlayerAuxCameras one (s3 between s1 and s4 as in the target).
            // Spelled MTX(i) or mtx it is CSE'd into mtx (score 303); (i << 5) * 21 also matches.
            startSceneNodeTransitionInline(i, cur, obj,
                                           (struct PlayerMtx *)((u8 *)&gPlayers[0].inner.craftMatrix -
                                                                -i * sizeof(struct player_struct)),
                                           0.75f, 0.0f);
            pl->viewIndex = 2;
            gMissionFlags &= ~0x100;
        }
    }
}

void resetPlayerCameras(s32 player) {
    struct CameraObject *obj;
    s32 i;

    gSceneViewSlots[player].camera = &gPlayerViewCameras[player][2];
    for (i = 0; i < 6; i++) {
        obj = &gPlayerViewCameras[player][i];
        obj->slotIndex = i;
        obj->playerIndex = player;
        obj->motionMode = 0;
        obj->viewMode = 0;
        obj->flags = 0;
        setMat34Identity(obj->mtx.m);
        obj->transitionDuration = 1.0f;
        obj->anchorOffset.v.f[0] = 0.0f;
        obj->anchorOffset.v.f[1] = 0.0f;
        obj->anchorOffset.v.f[2] = 0.0f;
        obj->anchorOffsetBase.f[0] = 0.0f;
        obj->anchorOffsetBase.f[1] = 0.0f;
        obj->anchorOffsetBase.f[2] = 0.0f;
        obj->targetOffset.v.f[0] = 0.0f;
        obj->targetOffset.v.f[1] = 0.0f;
        obj->targetOffset.v.f[2] = 0.0f;
        obj->targetOffsetBase.f[0] = 0.0f;
        obj->targetOffsetBase.f[1] = 0.0f;
        obj->targetOffsetBase.f[2] = 0.0f;
        obj->pos.f[0] = 0.0f;
        obj->pos.f[1] = 0.0f;
        obj->pos.f[2] = 0.0f;
        obj->angles.f[0] = 0.0f;
        obj->angles.f[1] = 0.0f;
        obj->angles.f[2] = 0.0f;
        obj->anchorMtx = gIdentityMat4x3;
        obj->targetMtx = gIdentityMat4x3;
        obj->anglesSource = 0;
        obj->followDistance = 0.0f;
        obj->speed = 0.0f;
        obj->maxSpeed = 0.0f;
        obj->baseSpeed = 0.0f;
        obj->transitionFrom = gPlayerViewCameras[0];
        obj->transitionTo = gPlayerViewCameras[0];
        obj->transitionTime = 0.0f;
        obj->transitionDelay = 0.0f;
        obj->lookYaw = 0.0f;
        obj->orbitYawSpeed = 0.0f;
        obj->lookPitch = 0.0f;
        obj->followDistanceRate = 0.0f;
        obj->lookYawLimit = 80.0f;
        obj->lookPitchMin = -45.0f;
        obj->lookPitchMax = 45.0f;
        obj->lastDt = 0.033333335f;
        obj->rollBlend = 0.0f;
        obj->rollFollowScale = 0.075f;
        obj->unkB0 = 10.0f;
        obj->timer = 0.0f;
        obj->npcSlot = 0xFFFF;
        obj->itemName.f = 0.0f;
        obj->occludedTime = 0.0f;
        obj->minGroundClearance = 0.3515625f;
    }
    for (i = 0; i < 4; i++) {
        obj = &gPlayerAuxCameras[player][i];
        obj->slotIndex = i;
        obj->playerIndex = player;
        obj->motionMode = 0;
        obj->viewMode = 0;
        obj->flags = 0;
        setMat34Identity(obj->mtx.m);
        obj->transitionDuration = 1.0f;
        obj->anchorOffset.v.f[0] = 0.0f;
        obj->anchorOffset.v.f[1] = 0.0f;
        obj->anchorOffset.v.f[2] = 0.0f;
        obj->anchorOffsetBase.f[0] = 0.0f;
        obj->anchorOffsetBase.f[1] = 0.0f;
        obj->anchorOffsetBase.f[2] = 0.0f;
        obj->targetOffset.v.f[0] = 0.0f;
        obj->targetOffset.v.f[1] = 0.0f;
        obj->targetOffset.v.f[2] = 0.0f;
        obj->targetOffsetBase.f[0] = 0.0f;
        obj->targetOffsetBase.f[1] = 0.0f;
        obj->targetOffsetBase.f[2] = 0.0f;
        obj->pos.f[0] = 0.0f;
        obj->pos.f[1] = 0.0f;
        obj->pos.f[2] = 0.0f;
        obj->angles.f[0] = 0.0f;
        obj->angles.f[1] = 0.0f;
        obj->angles.f[2] = 0.0f;
        obj->anchorMtx = gIdentityMat4x3;
        obj->targetMtx = gIdentityMat4x3;
        obj->anglesSource = 0;
        obj->followDistance = 0.0f;
        obj->speed = 0.0f;
        obj->maxSpeed = 0.0f;
        obj->baseSpeed = 0.0f;
        obj->transitionFrom = gPlayerViewCameras[0];
        obj->transitionTo = gPlayerViewCameras[0];
        obj->transitionTime = 0.0f;
        obj->transitionDelay = 0.0f;
        obj->lookYaw = 0.0f;
        obj->orbitYawSpeed = 0.0f;
        obj->lookPitch = 0.0f;
        obj->followDistanceRate = 0.0f;
        obj->lookYawLimit = 80.0f;
        obj->lookPitchMin = -45.0f;
        obj->lookPitchMax = 45.0f;
        obj->lastDt = 0.033333335f;
        obj->rollBlend = 0.0f;
        obj->rollFollowScale = 0.075f;
        obj->unkB0 = 10.0f;
        obj->timer = 0.0f;
        obj->npcSlot = 0xFFFF;
        obj->flags = 0x10;
        obj->itemName.f = 0.0f;
        obj->occludedTime = 0.0f;
        obj->minGroundClearance = 0.3515625f;
    }
    resetAudioListenerPosition();
    gCableCamActive = 0;
    gNpcTrackCameraTarget = 0xFFFF;
    setMat34Identity((void *)&gNpcTrackCameraEyeMtx);
}

void transitionFromDropCamera(s32 player) {
    struct SceneViewSlot *node;
    struct CameraObject *cam;
    struct SceneViewSlot *nodes;

    cam = &gPlayerViewCameras[player][5];
    nodes = gSceneViewSlots;
    cam->flags |= 0x400;
    node = &nodes[player];
    node->camera = cam;
    updateCameraOrientation(node, cam, 0.0f);
    // needed to match: the same variable holds both objects (a second pointer variable ends up in s2)
    cam = &gPlayerViewCameras[player][gPlayers[player].inner.viewIndex];
    startSceneNodeTransitionInline(player, node->camera,
                                   cam,
                                   &gPlayers[player].inner.craftMatrix, 1.0f, 1.0f);
}


// gPlayerCraftMatrices[i] is gPlayers[i].inner.craftMatrix (0x254 bytes into gPlayers[i]). The draft below takes the
// matrix, the player and craftMatrix[12] all from gPlayers: CSE then derives the player from the matrix address and
// craftMatrix[12] from the player, as the target does. Its only difference is the name of the first %hi/%lo pair
// (gPlayers+0x254 here, gPlayerCraftMatrices in the target), which needs a reloc_addrs.txt entry.

void setupPlayerViewCameras(struct UnkEffectPieceDef *def, s32 idx, void *unused UNUSED, f32 scale, s32 unused2 UNUSED) {
    s32 row;
    f32 v[4];
    f32 w[4];
    struct CameraObject *obj;
    struct PlayerMtx *mtx;
    struct player_struct *pl;
    s32 i;

    resetPlayerCameras(idx);
    for (i = 0, row = idx * 3; i < 6; def++, i++) {
        // matching trick: the matrix and craftAngles addresses in bytes (gPlayers + idx * size + 0x254 / 0x284), so gcc
        // takes gPlayers+0x254 as the first base and derives the player and craftAngles from it, as the target does
        mtx = &gPlayers[idx].inner.craftMatrix;
        pl = &gPlayers[idx];
        obj = &((struct CameraObject (*)[2])gPlayerViewCameras)[row][i];
        obj->viewMode = def->viewMode;
        obj->motionMode = def->motionMode;
        obj->flags = def->flags;
        obj->maxSpeed = def->speed;
        obj->baseSpeed = def->speed;
        obj->speed = def->speed;
        scaleVec3ByScalar(obj->pos.f, scale, def->pos);
        obj->mtx.m[3][0] = obj->pos.f[0];
        obj->mtx.m[3][1] = obj->pos.f[1];
        obj->mtx.m[3][2] = obj->pos.f[2];
        scaleVec3ByScalar(obj->angles.f, scale, def->ang);
        scaleVec3ByScalar(obj->anchorOffset.v.f, scale, def->vel);
        scaleVec3ByScalar(obj->anchorOffsetBase.f, scale, def->vel);
        scaleVec3ByScalar(obj->targetOffset.v.f, scale, def->acc);
        scaleVec3ByScalar(obj->targetOffsetBase.f, scale, def->acc);
        switch (obj->motionMode) {
            case 1:
                obj->anchorMtx = mtx;
                if (obj->viewMode != 3) {
                    obj->targetMtx = mtx;
                } else {
                    obj->targetMtx = NULL;
                    obj->lookYawLimit = craftCockpitLookLimits[pl->inner.craftType].yawLimit;
                    obj->lookPitchMin = craftCockpitLookLimits[pl->inner.craftType].pitchMin;
                    obj->lookPitchMax = 5.0f;
                }
                obj->anglesSource = (struct Vec3fCopy *)&gPlayers[idx].inner.craftAngles;
                obj->mtx = *(struct PlayerMtx *)obj->anchorMtx;
                *(struct Vec3fCopy *)v = obj->anchorOffset.v;
                transformVec3ByMat34(obj->mtx.m, v, w);
                obj->mtx.m[3][0] = w[0];
                obj->mtx.m[3][1] = w[1];
                obj->mtx.m[3][2] = w[2];
                obj->pos = *(struct Vec3fCopy *)w;
                break;
            case 2:
            case 3:
                if (obj->viewMode == 2) {
                    obj->anglesSource = (struct Vec3fCopy *)&gPlayers[idx].inner.craftAngles;
                }
                obj->anchorMtx = mtx;
                obj->targetMtx = mtx;
                obj->speed = obj->maxSpeed;
                obj->mtx = *mtx;
                scaleVec3ByScalar(v, 0.25f, def->pos);
                transformVec3ByMat34(obj->mtx.m, v, w);
                obj->mtx.m[3][0] = w[0];
                obj->mtx.m[3][1] = w[1];
                obj->mtx.m[3][2] = w[2];
                obj->pos = *(struct Vec3fCopy *)w;
                break;
            default:
                obj->targetMtx = gIdentityMat4x3;
                break;
        }
        switch (pl->inner.craftType) {
            case 4:
                obj->rollFollowScale = 0.065f;
                break;
            case 3:
                obj->rollFollowScale = 0.05f;
                break;
            default:
                obj->rollFollowScale = 0.075f;
                break;
        }
        keepCameraAboveTerrain(obj);
    }
    transitionFromDropCamera(idx);
    resetAudioListenerPosition();
    gCableCamActive = 0;
    gNpcTrackCameraTarget = 0xFFFF;
    setMat34Identity((void *)&gNpcTrackCameraEyeMtx);
}

void startCrashOrbitCamera(struct inner_player_struct *player) {
    struct CameraObject *obj = &gPlayerAuxCameras[player->playerIndex][1];
    struct PlayerMtx *mtx = &gPlayerCraftMatrices[player->playerIndex].mtx;
    f32 v[3];
    f32 f;
    f32 g;
    f32 x;
    struct CameraObject *src;

    obj->motionMode = 0;
    obj->viewMode = 0;
    obj->flags = 0;
    setMat34Identity(obj->mtx.m);
    obj->anchorMtx = gIdentityMat4x3;
    obj->targetMtx = gIdentityMat4x3;
    obj->anchorOffset.v.f[0] = 0.0f;
    obj->anchorOffset.v.f[1] = 0.0f;
    obj->anchorOffset.v.f[2] = 0.0f;
    obj->anchorOffsetBase.f[0] = 0.0f;
    obj->anchorOffsetBase.f[1] = 0.0f;
    obj->anchorOffsetBase.f[2] = 0.0f;
    obj->targetOffset.v.f[0] = 0.0f;
    obj->targetOffset.v.f[1] = 0.0f;
    obj->targetOffset.v.f[2] = 0.0f;
    obj->targetOffsetBase.f[0] = 0.0f;
    obj->targetOffsetBase.f[1] = 0.0f;
    obj->targetOffsetBase.f[2] = 0.0f;
    obj->pos.f[0] = 0.0f;
    obj->pos.f[1] = 0.0f;
    obj->pos.f[2] = 0.0f;
    obj->angles.f[0] = 0.0f;
    obj->angles.f[1] = 0.0f;
    obj->angles.f[2] = 0.0f;
    obj->anglesSource = 0;
    obj->followDistance = 0.0f;
    obj->speed = 0.0f;
    obj->maxSpeed = 0.0f;
    obj->baseSpeed = 0.0f;
    obj->transitionFrom = gPlayerViewCameras[0];
    obj->transitionTo = gPlayerViewCameras[0];
    obj->transitionTime = 0.0f;
    obj->transitionDelay = 0.0f;
    obj->lookYaw = 0.0f;
    obj->orbitYawSpeed = 0.0f;
    obj->lookPitch = 0.0f;
    obj->transitionDuration = 1.0f;
    obj->followDistanceRate = 0.0f;
    obj->lookYawLimit = 80.0f;
    obj->npcSlot = 0xFFFF;
    obj->minGroundClearance = 0.3515625f;
    obj->lookPitchMin = -45.0f;
    obj->lookPitchMax = 45.0f;
    obj->lastDt = 0.033333335f;
    obj->rollBlend = 0.0f;
    obj->rollFollowScale = 0.075f;
    obj->unkB0 = 10.0f;
    obj->timer = 0.0f;
    obj->itemName.f = 0.0f;
    obj->occludedTime = 0.0f;
    obj->flags = 0x53;
    obj->followDistance = 1.0f;
    obj->minGroundClearance = 1.5f;
    // v is written but never read; the target does these stores.
    v[0] = mtx->m[0][2];
    v[1] = mtx->m[1][2];
    v[2] = mtx->m[2][2];
    obj->motionMode = 2;
    obj->viewMode = 0;
    obj->maxSpeed = 0.0f;
    obj->speed = 0.0f;
    x = ((f32)(rand() & 0x7F) - 64.0f) / 6.4f;
    f = fabsfAsm(x);
    f = f + 10.0f;
    obj->followDistanceRate = 0.0f;
    obj->rollFollowScale = 0.075f;
    obj->followDistance = f * 0.25f;
    x = ((f32)(rand() & 0x7F) - 64.0f) / 0.17777778f;
    g = fabsfAsm(x);
    obj->lookYaw = g;
    obj->orbitYawSpeed = 0.0f;
    x = ((f32)(rand() & 0x7F) - 64.0f) / 1.0666667f;
    g = fabsfAsm(x);
    obj->lookPitch = g;
    obj->anchorOffset.v.f[0] = 0.0f;
    obj->anchorOffset.v.f[1] = 0.0f;
    obj->anchorOffset.v.f[2] = 0.0f;
    obj->anchorOffsetBase = obj->anchorOffset.v;
    src = gSceneViewSlots[player->playerIndex].camera;
    obj->mtx = src->mtx;
    obj->pos.f[0] = obj->mtx.m[3][0];
    obj->pos.f[1] = obj->mtx.m[3][1];
    obj->pos.f[2] = obj->mtx.m[3][2];
    keepCameraAboveTerrain(obj);
    obj->anchorMtx = mtx;
    obj->targetMtx = mtx;
    obj->targetOffset.v.f[0] = 0.0f;
    obj->targetOffset.v.f[1] = 0.0f;
    obj->targetOffset.v.f[2] = 0.0f;
    obj->targetOffsetBase.f[0] = 0.0f;
    obj->targetOffsetBase.f[1] = 0.0f;
    obj->targetOffsetBase.f[2] = 0.0f;
    orbitCameraAroundTarget(obj, 0.033333335f);
    switchToPlayerAuxCamera(player->playerIndex, 1, 0);
}

void startCrashCameraRandomView(struct inner_player_struct *player) {
    f32 v[3];
    f32 pos[3];
    f32 tmp[3];
    f32 q[4];
    struct CameraObject *obj;
    struct PlayerMtx *mtx;
    struct CameraObject *cur;
    u16 type;
    f32 x;

    if (gSceneViewSlots[player->playerIndex].camera->viewMode == 3 && (rand() & 3)) {
        return;
    }
    obj = &gPlayerAuxCameras[player->playerIndex][1];
    mtx = &gPlayerCraftMatrices[player->playerIndex].mtx;
    obj->motionMode = 0;
    obj->viewMode = 0;
    obj->flags = 0;
    setMat34Identity(obj->mtx.m);
    obj->anchorMtx = gIdentityMat4x3;
    obj->targetMtx = gIdentityMat4x3;
    obj->anchorOffset.v.f[0] = 0.0f;
    obj->anchorOffset.v.f[1] = 0.0f;
    obj->anchorOffset.v.f[2] = 0.0f;
    obj->anchorOffsetBase.f[0] = 0.0f;
    obj->anchorOffsetBase.f[1] = 0.0f;
    obj->anchorOffsetBase.f[2] = 0.0f;
    obj->targetOffset.v.f[0] = 0.0f;
    obj->targetOffset.v.f[1] = 0.0f;
    obj->targetOffset.v.f[2] = 0.0f;
    obj->targetOffsetBase.f[0] = 0.0f;
    obj->targetOffsetBase.f[1] = 0.0f;
    obj->targetOffsetBase.f[2] = 0.0f;
    obj->pos.f[0] = 0.0f;
    obj->pos.f[1] = 0.0f;
    obj->pos.f[2] = 0.0f;
    obj->angles.f[0] = 0.0f;
    obj->angles.f[1] = 0.0f;
    obj->angles.f[2] = 0.0f;
    obj->anglesSource = 0;
    obj->followDistance = 0.0f;
    obj->speed = 0.0f;
    obj->maxSpeed = 0.0f;
    obj->baseSpeed = 0.0f;
    obj->transitionFrom = gPlayerViewCameras[0];
    obj->transitionTo = gPlayerViewCameras[0];
    obj->transitionTime = 0.0f;
    obj->transitionDelay = 0.0f;
    obj->lookYaw = 0.0f;
    obj->orbitYawSpeed = 0.0f;
    obj->lookPitch = 0.0f;
    obj->transitionDuration = 1.0f;
    obj->followDistanceRate = 0.0f;
    obj->lookYawLimit = 80.0f;
    obj->lookPitchMin = -45.0f;
    obj->lookPitchMax = 45.0f;
    obj->lastDt = 0.033333335f;
    obj->rollBlend = 0.0f;
    obj->rollFollowScale = 0.075f;
    obj->unkB0 = 10.0f;
    obj->timer = 0.0f;
    obj->npcSlot = 0xFFFF;
    obj->itemName.f = 0.0f;
    obj->occludedTime = 0.0f;
    obj->minGroundClearance = 0.3515625f;
    obj->flags |= 0x53;
    obj->followDistance = 1.0f;
    obj->minGroundClearance = 1.5f;
    type = rand() & 3;
    if (gSceneViewSlots[player->playerIndex].camera->viewMode == 2) {
        type = 3;
    }
    v[0] = mtx->m[0][2];
    v[1] = mtx->m[1][2];
    v[2] = mtx->m[2][2];
    switch (type) {
    case 0:
    default:
        obj->motionMode = 2;
        obj->viewMode = 0;
        obj->flags |= 0x48;
        obj->mtx = *mtx;
        obj->targetOffset.v.f[0] = 0.0f;
        obj->targetOffset.v.f[1] = 0.0f;
        obj->targetOffset.v.f[2] = 0.0f;
        v[1] = 0.0f;
        normalizeVec3IfNonZero(v);
        scaleVec3ByScalar(tmp, player->flightParams[7] + player->flightParams[7], v);
        pos[0] = mtx->m[3][0];
        pos[1] = mtx->m[3][1];
        pos[2] = mtx->m[3][2];
        pos[0] = tmp[0] + pos[0];
        pos[1] = tmp[1] + pos[1];
        pos[2] = tmp[2] + pos[2];
        quatFromCardinalAxis(q, 1, ((f32)(rand() & 0x7F) - 64.0f) / 0.7111111f);
        v[1] = 0.0f;
        normalizeVec3IfNonZero(v);
        scaleVec3ByScalar(v, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) + 1.0f, v);
        rotateVec3ByQuat(q, v, tmp);
        pos[0] = tmp[0] + pos[0];
        pos[1] = tmp[1] + pos[1];
        pos[2] = tmp[2] + pos[2];
        obj->mtx.m[3][0] = pos[0];
        obj->mtx.m[3][1] = pos[1];
        obj->mtx.m[3][2] = pos[2];
        keepCameraAboveTerrain(obj);
        break;
    case 1:
        obj->motionMode = 2;
        obj->viewMode = 4;
        obj->followDistance = (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 6.4f) + 10.0f) * 0.25f;
        obj->followDistanceRate = -0.125f;
        obj->lookYaw = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 0.17777778f);
        if (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) < 0.5f) {
            obj->orbitYawSpeed = 45.0f;
        } else {
            obj->orbitYawSpeed = -45.0f;
        }
        obj->anchorOffset.v.f[0] = 0.0f;
        obj->anchorOffset.v.f[1] = 0.0f;
        obj->anchorOffset.v.f[2] = 0.0f;
        obj->lookPitch = 45.0f;
        cur = gSceneViewSlots[player->playerIndex].camera;
        obj->mtx = cur->mtx;
        break;
    case 2:
        obj->motionMode = 2;
        obj->viewMode = 4;
        obj->maxSpeed = 5.0f;
        obj->speed = 5.0f;
        obj->followDistance = (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 6.4f) + 10.0f) * 0.25f;
        obj->followDistanceRate = 0.0f;
        obj->rollFollowScale = 0.075f;
        obj->flags |= 0x40;
        obj->lookYaw = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 0.17777778f);
        obj->orbitYawSpeed = 0.0f;
        if (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) < 0.5f) {
            obj->lookYaw = -obj->lookYaw;
        }
        obj->lookPitch = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 1.0666667f);
        obj->anchorOffset.v.f[0] = 0.0f;
        obj->anchorOffset.v.f[1] = 0.0f;
        obj->anchorOffset.v.f[2] = 0.0f;
        cur = gSceneViewSlots[player->playerIndex].camera;
        obj->mtx = cur->mtx;
        break;
    case 3:
        obj->motionMode = 3;
        obj->viewMode = 1;
        obj->followDistanceRate = 0.0f;
        obj->maxSpeed = 6.0f;
        obj->speed = 6.0f;
        obj->followDistance = 0.625f;
        x = ((f32)(rand() & 0x7F) - 64.0f) / 21.333334f * 0.25f;
        obj->anchorOffset.v.f[1] = -0.375f;
        obj->anchorOffset.v.f[2] = -0.75f;
        obj->rollFollowScale = 0.05f;
        obj->anchorOffset.v.f[0] = x;
        cur = gSceneViewSlots[player->playerIndex].camera;
        obj->mtx = cur->mtx;
        break;
    }
    // TODO(revisit): identical-arms trick, needed to match.
    // Three identical arms: after reload jump2 cross-jumps them and deletes both branches, but the load of the
    // node's type stays (the target has it, unused, before the unk10 copy).
    switch (gSceneViewSlots[player->playerIndex].camera->viewMode) {
    case 3:
        obj->pos.f[0] = obj->mtx.m[3][0];
        obj->pos.f[1] = obj->mtx.m[3][1];
        obj->pos.f[2] = obj->mtx.m[3][2];
        break;
    case 2:
        obj->pos.f[0] = obj->mtx.m[3][0];
        obj->pos.f[1] = obj->mtx.m[3][1];
        obj->pos.f[2] = obj->mtx.m[3][2];
        break;
    default:
        obj->pos.f[0] = obj->mtx.m[3][0];
        obj->pos.f[1] = obj->mtx.m[3][1];
        obj->pos.f[2] = obj->mtx.m[3][2];
    }
    obj->anchorOffsetBase = obj->anchorOffset.v;
    keepCameraAboveTerrain(obj);
    obj->anchorMtx = mtx;
    obj->targetMtx = mtx;
    obj->targetOffset.v.f[0] = 0.0f;
    obj->targetOffset.v.f[1] = 0.0f;
    obj->targetOffset.v.f[2] = 0.0f;
    obj->targetOffsetBase.f[0] = 0.0f;
    obj->targetOffsetBase.f[1] = 0.0f;
    obj->targetOffsetBase.f[2] = 0.0f;
    obj->anglesSource = 0;
    obj->lastDt = 0.0f;
    obj->minGroundClearance = 0.3515625f;
    obj->baseSpeed = obj->maxSpeed;
    switchToPlayerAuxCamera(player->playerIndex, 1, 0);
}

// The second argument is never read, but startNpcTrackCamera passes one in a1.
void updateNpcTrackCameraEye(s32 idx, f32 unused UNUSED) {
    f32 p[3];
    f32 q[3];
    f32 r[3];
    struct CameraObject *obj;

    if (gCableCamActive == 0) {
        obj = &gPlayerAuxCameras[idx][3];
        if (obj->flags & 1) {
            *(struct PlayerMtx *)obj->anchorMtx = gPlayerCraftMatrices[idx].mtx;
            p[0] = 0;
            p[1] = -1.0f;
            p[2] = 0.75f;
            transformVec3ByMat34(obj->anchorMtx, p, p);
            q[0] = ((struct PlayerMtx *)obj->targetMtx)->m[3][0];
            q[1] = ((struct PlayerMtx *)obj->targetMtx)->m[3][1];
            q[2] = ((struct PlayerMtx *)obj->targetMtx)->m[3][2];
            p[0] = p[0] - q[0];
            p[1] = p[1] - q[1];
            p[2] = p[2] - q[2];
            *(struct Vec3fCopy *)r = *(struct Vec3fCopy *)p;
            r[1] = 0;
            normalizeVec3IfNonZero(r);
            scaleVec3ByScalar(r, 2.0f, r);
            r[0] = p[0] + r[0];
            r[1] = p[1] + r[1];
            r[2] = p[2] + r[2];
            p[0] = q[0] + r[0];
            p[1] = q[1] + r[1];
            p[2] = q[2] + r[2];
            gNpcTrackCameraEyeMtx.pos.f[0] = p[0];
            gNpcTrackCameraEyeMtx.pos.f[2] = p[2];
            p[1] = p[1] - 0.25f;
            gNpcTrackCameraEyeMtx.pos.f[1] = p[1];
        }
    }
}

void startNpcTrackCamera(s32 player, u16 npcIndex) {
    struct CameraObject *obj;
    struct PlayerMtx *mtx;
    u8 *ctx;
    struct CameraObject *cur;

    obj = &gPlayerAuxCameras[player][3];
    mtx = &obj->mtx;
    obj->motionMode = 0;
    obj->viewMode = 0;
    obj->flags = 0;
    setMat34Identity(mtx->m);
    obj->anchorMtx = gIdentityMat4x3;
    obj->targetMtx = gIdentityMat4x3;
    obj->transitionFrom = gPlayerViewCameras[0];
    obj->transitionTo = gPlayerViewCameras[0];
    obj->anchorOffset.v.f[0] = 0.0f;
    obj->anchorOffset.v.f[1] = 0.0f;
    obj->anchorOffset.v.f[2] = 0.0f;
    obj->anchorOffsetBase.f[0] = 0.0f;
    obj->anchorOffsetBase.f[1] = 0.0f;
    obj->anchorOffsetBase.f[2] = 0.0f;
    obj->targetOffset.v.f[0] = 0.0f;
    obj->targetOffset.v.f[1] = 0.0f;
    obj->targetOffset.v.f[2] = 0.0f;
    obj->targetOffsetBase.f[0] = 0.0f;
    obj->targetOffsetBase.f[1] = 0.0f;
    obj->targetOffsetBase.f[2] = 0.0f;
    obj->pos.f[0] = 0.0f;
    obj->pos.f[1] = 0.0f;
    obj->pos.f[2] = 0.0f;
    obj->angles.f[0] = 0.0f;
    obj->angles.f[1] = 0.0f;
    obj->angles.f[2] = 0.0f;
    obj->anglesSource = 0;
    obj->followDistance = 0.0f;
    obj->speed = 0.0f;
    obj->maxSpeed = 0.0f;
    obj->baseSpeed = 0.0f;
    obj->transitionTime = 0.0f;
    obj->transitionDelay = 0.0f;
    obj->lookYaw = 0.0f;
    obj->orbitYawSpeed = 0.0f;
    obj->lookPitch = 0.0f;
    obj->transitionDuration = 1.0f;
    obj->followDistanceRate = 0.0f;
    obj->lookYawLimit = 80.0f;
    obj->lookPitchMin = -45.0f;
    obj->lookPitchMax = 45.0f;
    obj->lastDt = 0.033333335f;
    obj->rollBlend = 0.0f;
    obj->rollFollowScale = 0.075f;
    obj->unkB0 = 10.0f;
    obj->timer = 0.0f;
    obj->npcSlot = 0xFFFF;
    obj->itemName.f = 0.0f;
    obj->occludedTime = 0.0f;
    obj->minGroundClearance = 0.3515625f;
    ctx = (u8 *)getNpcContextByIndex(npcIndex)->mesh;
    if (ctx != NULL) {
        f32 z = 0.0f;

        obj->npcSlot = createNpcReference(0xFFFF, npcIndex);
        obj->flags = 0x13;
        obj->targetMtx = ((struct MeshInstance *)ctx)->meshdef0[0].mtx;
        obj->anchorMtx = &gNpcTrackCameraEyeMtx;
        gCableCamActive = 0;
        // +0.0f is stored through the union's integer view: with float stores gcc reuses the register that holds
        // z, which the target does not.
        obj->anchorOffset.bits[0] = 0;
        obj->anchorOffset.bits[1] = 0;
        obj->anchorOffset.bits[2] = 0;
        obj->anchorOffsetBase = obj->anchorOffset.v;
        obj->targetOffset.bits[0] = 0;
        obj->targetOffset.bits[2] = 0;
        gNpcTrackCameraTarget = npcIndex;
        obj->targetOffset.v.f[1] = -7.5f;
        obj->targetOffsetBase = obj->targetOffset.v;
        obj->anglesSource = 0;
        obj->rollBlend = z;
        obj->lastDt = z;
        obj->timer = z;
        updateNpcTrackCameraEye(player, z);
        obj->motionMode = 3;
        obj->viewMode = 1;
        obj->followDistanceRate = z;
        obj->speed = z;
        obj->minGroundClearance = 0.3515625f;
        obj->followDistance = 0.5f;
        obj->maxSpeed = 3.5f;
        obj->baseSpeed = 3.5f;
        *mtx = gSceneViewSlots[player].camera->mtx;
        extractPosAndAnglesFromTransform(obj->mtx.m, (f32 *)&obj->pos, (f32 *)&obj->angles);
        cur = gSceneViewSlots[player].camera;
        if (cur->motionMode == 4) {
            switchToPlayerAuxCamera(player, 3, 1);
            return;
        }
        // Re-reading unk04 here (rather than passing cur) gives the target's register copy.
        startSceneNodeTransitionInline(player, gSceneViewSlots[player].camera, obj, NULL,
                                       1.0f, 0.0f);
    }
}

void placeCameraNearTrackedNpc(s32 player, struct CameraObject *cam) {
    f32 v[3];
    f32 x;
    u8 *ctx;
    struct CameraObject *cur;

    cur = gSceneViewSlots[player].camera;
    if ((cur->flags & 0x10) && cur->slotIndex != 3) {
        gCableCamActive = 0;
        return;
    }
    *cam = *gSceneViewSlots[player].camera;
    gSceneViewSlots[player].camera->npcSlot = 0xFFFF;
    cam->slotIndex = 2;
    cam->motionMode = 2;
    cam->viewMode = 0;
    cam->timer = 7.0f;
    cam->speed = 0.0f;
    cam->maxSpeed = 0.0f;
    if (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) > 0.5f) {
        x = 37.5f;
        if (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) > 0.5f) {
            x = -37.5f;
        }
        v[0] = x;
        v[1] = -100.0f;
        v[2] = 150.0f;
        cam->targetOffset.v.f[0] = 0.0f;
        cam->targetOffset.v.f[1] = 0.0f;
        cam->targetOffset.v.f[2] = 0.0f;
    } else {
        x = 50.0f;
        if (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) > 0.5f) {
            x = -50.0f;
        }
        v[0] = x;
        v[1] = 0.0f;
        v[2] = 112.5f;
        cam->targetOffset.v.f[0] = 0.0f;
        cam->targetOffset.v.f[1] = -12.5f;
        cam->targetOffset.v.f[2] = 50.0f;
    }
    if ((u16)gNpcTrackCameraTarget != 0xFFFF) {
        ctx = (u8 *)getNpcContextByIndex(gNpcTrackCameraTarget)->mesh;
        if (ctx != NULL) {
            cam->flags = 0x33;
            cam->targetMtx = ((struct MeshInstance *)ctx)->meshdef0[0].mtx;
            transformVec3ByMat34(((struct MeshInstance *)ctx)->meshdef0[0].mtx, v, cam->pos.f);
            cam->targetOffsetBase = cam->targetOffset.v;
            cam->anchorMtx = NULL;
            cam->anglesSource = 0;
            cam->mtx.m[3][0] = cam->pos.f[0];
            cam->mtx.m[3][1] = cam->pos.f[1];
            cam->mtx.m[3][2] = cam->pos.f[2];
            keepCameraAboveTerrain(cam);
        }
    }
}

// Level.dat item: a type at +0, an NPC index at +6, a position at +0x10, rotation angles at +0x1C, a float at +0x60
// and the offsets of two name strings at +0x64 and +0x68.
struct UnkLevelDatItem {
    u16 type;
    u8 pad02[4];
    u16 npc;
    u8 pad08[8];
    struct Vec3fCopy pos;
    f32 rot[3];
    u8 pad28[0x38];
    f32 timer; /* camera countdown (obj->unkEC) */
    s32 targetOffset;
    s32 nameOffset;
};

void resetHudInstancesAndUnbindNpcs(void);

void startLevelDatCamera(s32 player, char *itemName) {
    f32 angles[3];
    struct UnkLevelDatItem *item;
    struct UnkLevelDatItem *item2;
    struct CameraObject *obj;
    struct PlayerMtx *mtx;
    char *name;
    u16 npc;
    u8 *ctx;

    resetHudInstancesAndUnbindNpcs();
    if (gMissionMode == 0 || gMissionMode == 7) {
        obj = &gPlayerAuxCameras[player][2];
        if (gSceneViewSlots[player].camera->flags & 0x20) {
            gCableCamActive = 0;
        }
        mtx = &obj->mtx;
        obj->motionMode = 0;
        obj->viewMode = 0;
        obj->flags = 0;
        setMat34Identity(mtx->m);
        obj->anchorMtx = gIdentityMat4x3;
        obj->targetMtx = gIdentityMat4x3;
        obj->transitionFrom = gPlayerViewCameras[0];
        obj->transitionTo = gPlayerViewCameras[0];
        obj->anchorOffset.v.f[0] = 0.0f;
        obj->anchorOffset.v.f[1] = 0.0f;
        obj->anchorOffset.v.f[2] = 0.0f;
        obj->anchorOffsetBase.f[0] = 0.0f;
        obj->anchorOffsetBase.f[1] = 0.0f;
        obj->anchorOffsetBase.f[2] = 0.0f;
        obj->targetOffset.v.f[0] = 0.0f;
        obj->targetOffset.v.f[1] = 0.0f;
        obj->targetOffset.v.f[2] = 0.0f;
        obj->targetOffsetBase.f[0] = 0.0f;
        obj->targetOffsetBase.f[1] = 0.0f;
        obj->targetOffsetBase.f[2] = 0.0f;
        obj->pos.f[0] = 0.0f;
        obj->pos.f[1] = 0.0f;
        obj->pos.f[2] = 0.0f;
        obj->angles.f[0] = 0.0f;
        obj->angles.f[1] = 0.0f;
        obj->angles.f[2] = 0.0f;
        obj->anglesSource = 0;
        obj->followDistance = 0.0f;
        obj->speed = 0.0f;
        obj->maxSpeed = 0.0f;
        obj->baseSpeed = 0.0f;
        obj->transitionTime = 0.0f;
        obj->transitionDelay = 0.0f;
        obj->lookYaw = 0.0f;
        obj->orbitYawSpeed = 0.0f;
        obj->lookPitch = 0.0f;
        obj->transitionDuration = 1.0f;
        obj->followDistanceRate = 0.0f;
        obj->lookYawLimit = 80.0f;
        obj->lookPitchMin = -45.0f;
        obj->lookPitchMax = 45.0f;
        obj->lastDt = 0.033333335f;
        obj->rollBlend = 0.0f;
        obj->rollFollowScale = 0.075f;
        obj->unkB0 = 10.0f;
        obj->timer = 0.0f;
        obj->npcSlot = 0xFFFF;
        obj->itemName.f = 0.0f;
        obj->occludedTime = 0.0f;
        obj->flags = 0x33;
        obj->minGroundClearance = 0.3515625f;
        if (gCableCamActive == 0) {
            item = getLevelDatItemByName(itemName);
            if (item == NULL) {
                gMissionEventRequests |= 0x80;
                return;
            }
            obj->pos = item->pos;
            buildTransformMatrixFromEulerAngles(mtx->m, 0.0f, 0.0f, 0.0f);
            rotateMat34X(mtx->m, item->rot[0]);
            rotateMat34Y(mtx->m, item->rot[1]);
            rotateMat34Z(mtx->m, item->rot[2]);
            obj->mtx.m[3][0] = obj->pos.f[0];
            obj->mtx.m[3][1] = obj->pos.f[1];
            obj->mtx.m[3][2] = obj->pos.f[2];
            extractPosAndAnglesFromTransform(mtx->m, angles, obj->angles.f);
            keepCameraAboveTerrain(obj);
            obj->timer = item->timer;
            name = (char *)(item->targetOffset + (s32)item);
            if (name[0] != '-') {
                item2 = getLevelDatItemByName(name);
                if (item2 != NULL) {
                    npc = item2->npc;
                    if (npc != 0xFFFF) {
                        ctx = (u8 *)getNpcContextByIndex(npc)->mesh;
                        if (ctx != NULL) {
                            obj->targetMtx = ((struct MeshInstance *)ctx)->meshdef0[0].mtx;
                            obj->anchorOffset.v.f[0] = 0.0f;
                            obj->anchorOffset.v.f[1] = 0.0f;
                            obj->anchorOffset.v.f[2] = 0.0f;
                            obj->targetOffset.v.f[0] = 0.0f;
                            obj->targetOffset.v.f[1] = 0.0f;
                            obj->targetOffset.v.f[2] = 0.0f;
                            obj->targetOffsetBase.f[0] = 0.0f;
                            obj->targetOffsetBase.f[1] = 0.0f;
                            obj->targetOffsetBase.f[2] = 0.0f;
                            obj->motionMode = 2;
                            obj->viewMode = 0;
                            obj->npcSlot = createNpcReference(0xFFFF, npc);
                        }
                    }
                }
            }
        } else {
            placeCameraNearTrackedNpc(player, obj);
        }
        switchToPlayerAuxCamera(player, 2, 0);
        obj->itemName.name = itemName;
    }
}


void finishLevelDatCamera(s32 player, char *itemName) {
    struct UnkLevelDatItem *item2;
    struct CameraObject *cur;
    struct inner_player_struct *p;
    struct UnkLevelDatItem *item;
    char *name;
    s32 flags;
    f32 z;

    p = (struct inner_player_struct *)((u8 *)&gPlayers[0].inner + player * sizeof(struct player_struct));
    cur = gSceneViewSlots[player].camera;
    if (cur->npcSlot != 0xFFFF) {
        destroyNpcSlotChain(cur->npcSlot);
        cur->npcSlot = 0xFFFF;
    }
    if (itemName != NULL && (item = getLevelDatItemByName(itemName)) != NULL) {
        name = (char *)(item->nameOffset + (s32)item);
        if (name[0] != '-' && name[0] != 0) {
            item2 = getLevelDatItemByName(name);
            switch (item2->type) {
            case 2:
                p->frame.v.pos[0] = item2->pos.f[0];
                p->frame.v.pos[1] = item2->pos.f[1];
                // TODO(revisit): identical-arms trick, needed to match. The NULL check below has identical arms,
                // which jump2 cross-jumps away (no code). The block split makes the case-2 %hi(gMissionEventRequests) span
                // blocks, so global-alloc (not local-alloc) assigns it a0 after item2 takes v1. The
                // do { } while (0) gives item2's uses one loop-depth weight, so item2 outranks the switch index
                // and gets v1 first. Without the do/while, or with plain statements, item2 and the index swap.
                flags = gMissionEventRequests;
                do {
                    if (item2 != NULL) {
                        z = item2->pos.f[2];
                        gMissionEventRequests = flags | 0x80;
                    } else {
                        z = item2->pos.f[2];
                        gMissionEventRequests = flags | 0x80;
                    }
                } while (0);
                p->frame.v.pos[2] = z;
                return;
            case 1:
                despawnCraftAnimationSlotNpcs(0);
                loadPlayerStartPosition(p, 0);
                break;
            case 0x26:
                gCutsceneCameraItemName = name;
                gMissionEventRequests |= 0x40;
                return;
            }
        }
    }
    gMissionEventRequests |= 0x80;
}

void resetPlayerViewCamerasForCraft(s32 idx) {
    struct CameraObject *obj;

    gSceneViewSlots[idx].camera->flags &= ~1;
    obj = gSceneViewSlots[idx].camera;
    if (obj->npcSlot != 0xFFFF) {
        destroyNpcSlotChain(obj->npcSlot);
        obj->npcSlot = 0xFFFF;
    }
    setupPlayerViewCameras(craftCameraDefTables[gPlayers[idx].inner.craftType], idx, (u8 *)&gPlayers[0].inner.frame + idx * sizeof(struct player_struct),
                                      0.046875f, gPlayers[idx].inner.viewIndex);
}

void renderSceneViewSlots(void) {
    struct PlayerMtx save;
    struct SceneViewSlot *node;
    s32 i;
    struct meshdef0 **camp;
    struct meshdef0 *cam;
    void *s10;
    void *s14;
    void *p;
    f32 a;
    f32 b;

    for (i = 0; i < 1; i++) {
        node = &gSceneViewSlots[i];
        if (node->active == 0) {
            continue;
        }
        p = NULL;
        if (gCurrentLevel == 10) {
            goto done;
        }
        if (node->layers[4] == 0) {
            if (gCurrentLevel != 7) {
                goto done;
            }
        } else {
            p = &node->layers[4];
        }
        setClearRectList(p);
        p = (void *)1;
    done:
        setClearEnabled((s32)p);
        camp = &node->cam.scene;
        cam = node->cam.scene;
        node->cam.scene = node->layers[0];
        s10 = node->cam.lateList;
        s14 = node->cam.earlyList;
        node->cam.lateList = node->cam.earlyList = 0;
        setupCameraMatrices((struct CameraSetup *)camp);
        initRenderStateArrays();
        setClearEnabled(0);
        node->cam.scene = node->layers[1];
        node->cam.lateList = node->cam.earlyList = 0;
        setupCameraMatrices((struct CameraSetup *)camp);
        initRenderStateArrays();
        setClearEnabled(0);
        node->cam.scene = cam;
        setupCameraMatrices((struct CameraSetup *)camp);
        node->cam.scene = node->layers[2];
        if (node->cam.scene != 0) {
            initRenderStateArrays();
            a = node->cam.nearPlane;
            b = node->cam.farPlane;
            getCockpitClipPlanes(&node->cam.nearPlane, &node->cam.farPlane);
            setClearEnabled(1);
            setClearColorEnabled(0);
            setClearDepth(1);
            setClearRectList(NULL);
            setupCameraMatrices((struct CameraSetup *)camp);
            setClearColorEnabled(1);
            setClearEnabled(0);
            node->cam.nearPlane = a;
            node->cam.farPlane = b;
        }
        initRenderStateArrays();
        node->cam.lateList = s10;
        node->cam.earlyList = s14;
        node->cam.scene = node->layers[3];
        save = node->cam.mtx;
        setMat34Identity((void *)&node->cam.mtx);
        rs64_scene_end_next();
        setupCameraMatrices((struct CameraSetup *)&node->cam.scene);
        node->cam.mtx = save;
    }
}

void setupPlayerViewCamerasByCraft(s32 player, s32 craftType, void *frame) {
    setupPlayerViewCameras(craftCameraDefTables[craftType], player, frame, 0.046875f, gPlayers[player].inner.viewIndex);
}

struct UnkSceneShakeState {
    s32 unk00;
    s32 unk04;
    u8 unk08;
    u8 pad09[3];
    s32 unk0C;
    s32 unk10;
    s32 unk14;
    s32 unk18;
    s32 unk1C;
    s32 unk20;
    f32 unk24;
    f32 unk28;
    f32 unk2C;
    s32 unk30;
    f32 unk34;
    u8 pad38[0x20];
};

extern u32 gMissionMode;
extern f32 gStickNormalized[4][2];
extern struct UnkSceneShakeState D_main_bss_80137D08[][2];

struct UnkSceneVec3Words {
    s32 v[3];
};

struct UnkSceneRegistrant {
    u8 pad00[0xC];
    s32 playerIndex;
    u8 pad10[0x18];
    u8 mtx[0x30];
};

struct UnkTransformNode {
    u8 pad00[0x10];
    struct UnkSceneVec3Words pos;
    struct UnkSceneVec3Words angles;
    u8 mtx[0x30];
};

static inline void registerSceneNodeInline(u8 *camBlock, struct UnkSceneRegistrant *camera) {
    if (gUseActiveViewSlot == 1) {
        gActiveViewSlot->camera = (struct CameraObject *)camera;
    } else {
        gSceneViewSlots[camera->playerIndex].camera = (struct CameraObject *)camera;
    }
    mat3x3InverseInto((void *)&((struct SceneViewCamera *)camBlock)->mtx, (void *)camera->mtx);
}

void setViewCameraAndInvertRotation(u8 *camBlock, struct UnkSceneRegistrant *camera) {
    if (gUseActiveViewSlot == 1) {
        gActiveViewSlot->camera = (struct CameraObject *)camera;
    } else {
        gSceneViewSlots[camera->playerIndex].camera = (struct CameraObject *)camera;
    }
    mat3x3InverseInto((void *)&((struct SceneViewCamera *)camBlock)->mtx, (void *)camera->mtx);
}

void initTransformNodeFromVectors(struct UnkTransformNode *node, struct UnkSceneVec3Words *pos, struct UnkSceneVec3Words *angles) {
    buildOrientationFromPosAndAngles((void *)node->mtx, (f32 *)pos, (f32 *)angles);
    node->pos = *pos;
    node->angles = *angles;
}

// The argument types for `from` and `to` are almost certainly wrong, but function isn't called anywhere so who cares
void computeAimAnglesFromObjectPositions(Mat4x3 from, Mat4x3 to, Vec3f angles, f32 roll) {
    Vec3f dir;
    f32 len;
    f32 inv;

    dir[0] = to[3][0] - from[3][0];
    dir[1] = to[3][1] - from[3][1];
    dir[2] = to[3][2] - from[3][2];
    len = vec3Length(dir);
    angles[2] = roll;
    if (len > 0.0001f) {
        inv = 1.0f / len;
        dir[0] = inv * dir[0];
        dir[1] = inv * dir[1];
        dir[2] = inv * dir[2];
        angles[1] = RADIAN_TO_DEGREE_F(asinfApprox(dir[1]));
        angles[0] = RADIAN_TO_DEGREE_F(atan2Approx(-dir[0], dir[2]));
    }
}

void startCameraTransition(s32 idx, struct CameraObject *from, struct CameraObject *to, void *lookTarget,
                                          f32 duration, f32 delay) {
    startSceneNodeTransitionInline(idx, from, to, lookTarget, duration, delay);
}

void requestCableCam(s32 player) {
    struct CameraObject *cur;

    if (gMissionMode == 0) {
        cur = gSceneViewSlots[player].camera;
        if (!(cur->flags & 0x10) || cur->slotIndex == 3) {
            gCableCamActive = 1;
            gCutsceneCameraItemName = gCableCamItemName;
            gMissionEventRequests |= 0x40;
        }
    }
}

void resetSceneNodeShakeStateArray(void) {
    s32 i;
    s32 j;
    struct UnkSceneShakeState *state;

    for (i = 0; i < 1; i++) {
        for (j = 0; j < 2; j++) {
            state = &D_main_bss_80137D08[i][j];
            state->unk00 = 0;
            state->unk04 = 0;
            state->unk08 = 0;
            state->unk0C = 0;
            state->unk10 = 0;
            state->unk14 = 0;
            state->unk18 = 0;
            state->unk1C = 0;
            state->unk20 = 0;
            state->unk24 = state->unk28 = state->unk2C = 1.0f;
            state->unk30 = 0;
            state->unk34 = 1.0f;
        }
    }
}

void clearSceneViewLists(void) {
    struct SceneViewSlot *node;
    s32 i;

    if (gUseActiveViewSlot == 1) {
        node = gActiveViewSlot;
        node->cam.scene = 0;
        node->cam.earlyList = 0;
        node->cam.lateList = 0;
        node->layers[3] = 0;
        node->layers[2] = 0;
        node->layers[1] = 0;
        node->layers[0] = 0;
    } else {
        for (i = 0; i < 1; i++) {
            node = &gSceneViewSlots[i];
            node->cam.scene = 0;
            node->cam.earlyList = 0;
            node->cam.lateList = 0;
            node->layers[3] = 0;
            node->layers[2] = 0;
            node->layers[1] = 0;
            node->layers[0] = 0;
        }
    }
}

void updateCamerasAndViewMatrices(f32 dt) {
    struct SceneViewSlot *node;
    s32 i;

    updateSceneViewCameras(dt);
    for (i = 0; i < 1; i++) {
        node = &gSceneViewSlots[i];
        if (node->active != 0) {
            registerSceneNodeInline((u8 *)&node->cam.scene, (struct UnkSceneRegistrant *)node->camera);
        }
    }
}

// The argument types for `from` and `to` are probably wrong, but this function is unused so who cares
void computeAimAnglesFromPoints(Vec3f from, Vec3f to, Vec3f angles, f32 roll) {
    Vec3f dir;
    f32 len;
    f32 inv;
    f32 pitch;

    dir[0] = to[0] - from[0];
    dir[1] = to[1] - from[1];
    dir[2] = to[2] - from[2];
    len = vec3Length(dir);
    if (len > 0.0001f) {
        inv = 1.0f / len;
        dir[0] = inv * dir[0];
        dir[1] = inv * dir[1];
        dir[2] = inv * dir[2];
        pitch = RADIAN_TO_DEGREE_F(asinfApprox(dir[1]));
        angles[2] = roll;
        angles[1] = pitch;
        angles[0] = RADIAN_TO_DEGREE_F(atan2Approx(-dir[0], dir[2]));
    }
}

const u32 rodata_pad_4D900[] = {
    0x000F1880,
    0x00431021,
    0x02A2102B,
};

INCLUDE_ASM("asm/nonmatchings/main/effect_objects", fake_func_800538AC);
