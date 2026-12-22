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

static f32 ground = -1.0e9f;
static f32 rays[16][3];
static int ray_count;

s32 raycastTerrain(f32 *pos, f32 *dir, void *ignored, f32 *out) {
    int i;

    (void)ignored;
    for (i = 0; i < 3; i++) {
        rays[ray_count % 16][i] = pos[i] + dir[i];
        out[i] = pos[i] + dir[i];
    }
    ray_count++;
    if (pos[1] + dir[1] >= ground) {
        return 0;
    }
    out[1] = ground;
    return 1;
}

void normalizeVec3IfNonZero(Vec3f v) {
    normalize_vector(v);
}

void addScaledVec3ToVec3(Vec3f out, Vec3f base, f32 scale, Vec3f dir) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = base[i] + dir[i] * scale;
    }
}

static void track_low(struct CameraObject *cam, s32 height, f32 fov) {
    struct SceneViewSlot *slot = &gSceneViewSlots[0];
    s32 i;

    __builtin_memset(slot, 0, sizeof(*slot));
    __builtin_memset(cam, 0, sizeof(*cam));
    __builtin_memset(rays, 0, sizeof(rays));
    ray_count = 0;
    slot->cam.width = 320;
    slot->cam.height = height;
    slot->cam.fov = fov;
    slot->cam.nearPlane = 0.1171875f;
    slot->camera = cam;
    for (i = 0; i < 3; i++) {
        cam->mtx.m[i][i] = 1.0f;
    }
    cam->minGroundClearance = -1000.0f;
    ground = -0.075f;
    keepCameraAboveTerrain(cam);
}

TEST(a_full_height_cutscene_camera_clears_the_ground_as_on_the_n64) {
    static struct CameraObject n64;
    static struct CameraObject full;
    f32 n64_rays[16][3];
    int n64_count;

    track_low(&n64, 170, RS64_CUTSCENE_FOV);
    __builtin_memcpy(n64_rays, rays, sizeof(rays));
    n64_count = ray_count;
    track_low(&full, 224, RS64_CUTSCENE_FULL_FOV);
    check(n64_count == 3 && ray_count == n64_count, "three corners are tried");
    check(__builtin_memcmp(n64_rays, rays, sizeof(rays)) == 0, "wide: the camera tries the N64's corners");
    check(__builtin_memcmp(&n64.pos, &full.pos, sizeof(n64.pos)) == 0, "wide: the camera ends up where the N64's does");
    ground = -1.0e9f;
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
