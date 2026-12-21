#include "main/effect_objects.c"

#include <stdio.h>

#include "rs64_test.h"

RS64_ZERO_STUB(D_main_bss_80138926);
RS64_ZERO_STUB(buildRotationMatrixFromEulerAngles);
RS64_ZERO_STUB(craftCockpitLookLimits);
RS64_ZERO_STUB(extractPosAndAnglesFromTransform);
RS64_ZERO_STUB(gGameSettings);
RS64_ZERO_STUB(gMissionPaused);
RS64_ZERO_STUB(gPauseRequested);
RS64_ZERO_STUB(gPlayerAuxCameras);
RS64_ZERO_STUB(raycastTerrain);
RS64_ZERO_STUB(resetAudioListenerPosition);
RS64_ZERO_STUB(sampleTerrainHeightAtWorldXz);
RS64_ZERO_STUB(scaleVec3ByScalar);

static struct NpcContext occluder;
static f32 occluderFrame[12];
static Mat4x3 target;

u32 gMissionMode;
u16 gNpcCategoryHeads[0x20];
struct player_struct gPlayers[1];
struct CameraObject gPlayerViewCameras[1][6];
struct SceneViewSlot gSceneViewSlots[1];
s32 gUseActiveViewSlot;
struct SceneViewSlot *gActiveViewSlot;

void transformVec3ByMat34(Mat4x3 m, Vec3f in, Vec3f out) {
    out[0] = in[0];
    out[1] = in[1];
    out[2] = in[2];
}

u16 findActiveNpcInSlotChain(u16 chain, struct findActiveNpcInSlotChain_arg1 *it) {
    return 1;
}

u16 revalidateNpcSlotIterator(struct findActiveNpcInSlotChain_arg1 *it) {
    return 0xFFFF;
}

struct NpcContext *getNpcContextByIndex(u16 idx) {
    occluder.mesh = 1;
    return &occluder;
}

s32 findSegmentObjectSphereHit(struct MeshInstance *obj, struct Struct3f *start, f32 *dir, struct SegmentSphereHit *out) {
    __builtin_memset(out, 0x5A, sizeof(*out));
    return 1;
}

void *getNpcFrame(u16 idx) {
    return occluderFrame;
}

TEST(view_matrix_lands_in_the_camera_matrix) {
    static struct CameraObject cam;
    struct SceneViewSlot *slot = &gSceneViewSlots[0];
    s32 i;

    __builtin_memset(slot, 0, sizeof(*slot));
    slot->cam.width = 512;
    slot->cam.height = 448;
    slot->cam.centerX = 256;
    slot->cam.centerY = 224;
    slot->cam.fov = 65.0f;
    slot->cam.nearPlane = 0.1171875f;
    slot->cam.farPlane = 93.75f;
    slot->active = 1;
    slot->camera = &cam;
    cam.playerIndex = 0;
    cam.mtx.m[0][1] = 1.0f;
    cam.mtx.m[1][0] = -1.0f;
    cam.mtx.m[2][2] = 1.0f;
    for (i = 0; i < 2; i++) {
        gUseActiveViewSlot = i;
        gActiveViewSlot = slot;
        slot->cam.mtx.m[0][1] = 0.0f;
        setViewCameraAndInvertRotation((u8 *)&slot->cam.scene, (struct UnkSceneRegistrant *)&cam);
        check(slot->cam.centerX == 256 && slot->cam.centerY == 224, "view matrix leaves the viewport centre alone");
        check(slot->cam.fov == 65.0f && slot->cam.nearPlane == 0.1171875f && slot->cam.farPlane == 93.75f,
              "view matrix leaves the field of view and clip planes alone");
        check(slot->cam.mtx.m[0][1] == -1.0f && slot->cam.mtx.m[1][0] == 1.0f && slot->cam.mtx.m[2][2] == 1.0f,
              "view matrix is the camera rotation's inverse");
    }
}

TEST(line_of_sight_takes_a_whole_segment_hit) {
    static struct CameraObject cam;

    gMissionMode = 0;
    gPlayers[0].npcSlot = 0xFFFF;
    cam.targetMtx = target;
    cam.playerIndex = 0;
    cam.occludedTime = 0.0f;
    updateCameraLineOfSight(&cam, 0.1f);
    check(cam.occludedTime > 0.05f, "an npc in the way counts as occluding");
}

TEST(view_cameras_follow_the_craft_matrix) {
    s32 i;
    s32 anchored = 0;
    struct CameraObject *cam;

    gPlayers[0].inner.craftType = 0;
    gPlayers[0].inner.craftMatrix.m[0][0] = 1.0f;
    gPlayers[0].inner.craftMatrix.m[1][1] = 1.0f;
    gPlayers[0].inner.craftMatrix.m[2][2] = 1.0f;
    setupPlayerViewCameras(gAWingCameraDefs, 0, NULL, 1.0f, 0);
    for (i = 0; i < 6; i++) {
        cam = &gPlayerViewCameras[0][i];
        if (cam->motionMode >= 1 && cam->motionMode <= 3) {
            anchored++;
            check(cam->anchorMtx == (void *)&gPlayers[0].inner.craftMatrix, "view camera anchors on the craft matrix");
            check(cam->anglesSource == NULL || cam->anglesSource == (void *)&gPlayers[0].inner.craftAngles,
                  "view camera reads the craft angles");
        }
    }
    check(anchored > 0, "some view camera follows the craft");
}
