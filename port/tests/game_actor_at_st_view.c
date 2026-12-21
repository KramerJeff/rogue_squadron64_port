#include <setjmp.h>
#include <stddef.h>

#define isMeshSphereVisible rs64t_at_st_visible
#define raycastTerrain rs64t_at_st_raycast
#define buildMat34FromFrame rs64t_at_st_frame
#define releaseMeshInstanceId rs64t_at_st_release
#define submitMeshInstanceIfVisible rs64t_at_st_submit
#define updateCraftShadow rs64t_at_st_shadow
#include "mission_overlay/npc_at_st.c"

#include "main/heavy_mech_effects.h"
#include "mission_overlay/object_context_pool.h"

struct SceneViewSlot gSceneViewSlots[4];
struct player_struct gPlayers[4];
u32 gMissionFlags;

static jmp_buf atStJump;
static f32 atStRayFrom[3];
static struct CraftNode **atStShadowPath;
static void *atStShadowCtx;

s32 rs64t_at_st_visible(void *render, s32 mesh, void *ctx, f32 radius) {
    (void)render;
    (void)mesh;
    (void)ctx;
    (void)radius;
    return 1;
}

s32 rs64t_at_st_raycast(f32 *pos, f32 *dir, void *ignored, f32 *out) {
    (void)dir;
    (void)ignored;
    (void)out;
    atStRayFrom[0] = pos[0];
    atStRayFrom[1] = pos[1];
    atStRayFrom[2] = pos[2];
    longjmp(atStJump, 1);
}

void rs64t_at_st_shadow(struct CraftNode **path, void *ctx, struct BankingBasis *basis, struct CraftShadow *shadow) {
    (void)basis;
    (void)shadow;
    atStShadowPath = path;
    atStShadowCtx = ctx;
    longjmp(atStJump, 1);
}

_Static_assert(offsetof(struct AtStObj198, npcSlot) == offsetof(struct ActorObject, npcSlot), "AT-ST view npc slot");
_Static_assert(offsetof(struct AtStModel, animTree) == offsetof(struct MeshInstance, meshdef0[0].firstChild), "at-st model anim tree");
_Static_assert(offsetof(struct AtStModel, mtx) == offsetof(struct MeshInstance, meshdef0[0].mtx), "at-st model matrix");
_Static_assert(offsetof(struct AtStModel, lodDistances) == offsetof(struct MeshInstance, lodDistances), "at-st model lod distances");
_Static_assert(offsetof(struct AtStModelHdr, size) == offsetof(struct object_entry, afloat), "at-st model size");
_Static_assert(offsetof(struct AtStModelHdr, radius) == offsetof(struct object_entry, afloat_list[2]), "at-st model radius");
_Static_assert(offsetof(struct AtStHmtNode, mtx) == offsetof(struct meshdef0_inner, mtx), "at-st node matrix");
_Static_assert(offsetof(struct AtStHeavyMechTmpl, velocity) == offsetof(struct HeavyMechPartTmpl, velocity), "AT-ST template velocity");
_Static_assert(offsetof(struct AtStHeavyMechTmpl, verticalAccel) == offsetof(struct HeavyMechPartTmpl, accelY), "AT-ST template accelY");
_Static_assert(offsetof(struct AtStHeavyMechTmpl, timer) == offsetof(struct HeavyMechPartTmpl, timer), "AT-ST template timer");
_Static_assert(offsetof(struct AtStHeavyMechTmpl, bounceFactor) == offsetof(struct HeavyMechPartTmpl, bounce), "AT-ST template bounce");
_Static_assert(offsetof(struct AtStHeavyMechTmpl, pivotOffsetX) == offsetof(struct HeavyMechPartTmpl, pivot), "AT-ST template pivot");
_Static_assert(offsetof(struct AtStHeavyMechTmpl, spinRate) == offsetof(struct HeavyMechPartTmpl, spinRate), "AT-ST template spinRate");
_Static_assert(offsetof(struct AtStPlayerMaterial, flags) == offsetof(struct meshdef0, flags), "AT-ST part flags");
_Static_assert(offsetof(struct AtStPlayerMaterial, pivotX) == offsetof(struct meshdef0, somevector0), "AT-ST part pivot");
_Static_assert(offsetof(struct AtStPlayerMaterial, scaleX) == offsetof(struct meshdef0, somevector1), "AT-ST part scale");
_Static_assert(offsetof(struct AtStPlayerMaterial, quat) == offsetof(struct meshdef0, somequat0), "AT-ST part rotation");
_Static_assert(offsetof(struct AtStPlayerMaterial, offsetX) == offsetof(struct meshdef0, somevector2), "AT-ST part offset");

int rs64t_at_st_camera_matrix(void) {
    static struct AtStActor actor;
    static struct CameraObject cam;
    struct AtStDrawMsg draw;
    struct NpcContext self;

    __builtin_memset(&actor, 0, sizeof(actor));
    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&draw, 0, sizeof(draw));
    __builtin_memset(&self, 0, sizeof(self));
    cam.pos.f[0] = 1.0f;
    cam.pos.f[1] = 2.0f;
    cam.pos.f[2] = 3.0f;
    cam.mtx.m[3][0] = 21.0f;
    cam.mtx.m[3][1] = 22.0f;
    cam.mtx.m[3][2] = 23.0f;
    gSceneViewSlots[0].camera = &cam;
    self.ctx = (void *)&actor;
    atStRayFrom[0] = atStRayFrom[1] = atStRayFrom[2] = 0.0f;
    if (setjmp(atStJump) == 0) {
        npcAtStUpdate(&self, 4, &draw);
        return 0;
    }
    return atStRayFrom[0] == 21.0f && atStRayFrom[1] == 22.0f && atStRayFrom[2] == 23.0f;
}

int rs64t_at_st_render_path(void) {
    static struct AtStPlayer pl;
    static struct MeshInstance mesh;
    static struct CameraObject cam;
    struct NpcRenderMsg msg;
    struct CraftNode *nodes[1];
    struct NpcContext self;
    int ctxTag;

    __builtin_memset(&pl, 0, sizeof(pl));
    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&msg, 0, sizeof(msg));
    __builtin_memset(&self, 0, sizeof(self));
    __builtin_memset(gPlayers, 0, sizeof(gPlayers));
    gMissionFlags = 0;
    pl.headDebrisSlot = 0xFFFF;
    gPlayers[0].inner.object = &mesh;
    gSceneViewSlots[0].camera = &cam;
    msg.ctx = (struct UnkRenderCtx *)&ctxTag;
    msg.unk4 = 0x5A5A5A5A;
    msg.path = nodes;
    self.ctx = (void *)&pl;
    atStShadowPath = NULL;
    atStShadowCtx = NULL;
    if (setjmp(atStJump) == 0) {
        playerAtStUpdate(&self, 4, &msg);
        return 0;
    }
    return atStShadowPath == nodes && atStShadowCtx == (void *)&ctxTag;
}

int rs64t_at_st_camera_defs(void) {
    struct UnkEffectPieceDef *d = (struct UnkEffectPieceDef *)gAtStCameraDefs;

    return sizeof(gAtStCameraDefs) == 6 * sizeof(struct UnkEffectPieceDef) &&
           d[0].viewMode == 3 && d[0].motionMode == 1 && d[0].flags == 0 && d[0].speed == 1.0f &&
           d[1].viewMode == 2 && d[1].motionMode == 3 && d[1].speed == 8.0f && d[1].vel[2] == -30.0f && d[1].acc[0] == -10.0f &&
           d[2].viewMode == 1 && d[2].motionMode == 3 && d[2].flags == 4 && d[2].speed == 4.5f && d[2].pos[1] == -2.0f &&
           d[2].vel[1] == -22.0f && d[2].acc[2] == 11.0f &&
           d[3].flags == 6 && d[3].speed == 3.5f && d[3].vel[2] == -28.0f && d[3].acc[1] == -12.0f && d[3].acc[2] == 15.0f &&
           d[4].flags == 2 && d[4].speed == 1.75f && d[4].vel[2] == -45.0f && d[4].acc[2] == 20.0f &&
           d[5].viewMode == 0 && d[5].motionMode == 2 && d[5].flags == 0x40 && d[5].speed == 4.0f &&
           d[5].pos[0] == 2.0f && d[5].pos[1] == 2.0f && d[5].pos[2] == 5.0f;
}
