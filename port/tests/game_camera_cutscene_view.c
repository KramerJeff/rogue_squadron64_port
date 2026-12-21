#include "cinematic_overlay/cutscene_player.c"

#include <stddef.h>
#include <stdint.h>

#include "main/scene_slot_types.h"

#define CAM(f) offsetof(struct SceneViewCamera, f)

_Static_assert(offsetof(struct CinematicViewSetup, width) == CAM(width), "cutscene view width");
_Static_assert(offsetof(struct CinematicViewSetup, height) == CAM(height), "cutscene view height");
_Static_assert(offsetof(struct CinematicViewSetup, centerX) == CAM(centerX), "cutscene view centre x");
_Static_assert(offsetof(struct CinematicViewSetup, centerY) == CAM(centerY), "cutscene view centre y");
_Static_assert(offsetof(struct CinematicViewSetup, fov) == CAM(fov), "cutscene view fov");
_Static_assert(offsetof(struct CinematicViewSetup, nearZ) == CAM(nearPlane), "cutscene view near plane");
_Static_assert(offsetof(struct CinematicViewSetup, farZ) == CAM(farPlane), "cutscene view far plane");
_Static_assert(offsetof(struct CinematicViewSetup, mtx) == CAM(mtx), "cutscene view matrix");
_Static_assert(sizeof(struct CinematicLoopCtx) >= sizeof(struct SceneViewCamera), "cutscene loop context holds a whole camera");
_Static_assert(offsetof(struct CinematicViewport, width) == CAM(width), "cutscene fade viewport width");
_Static_assert(offsetof(struct CinematicViewport, height) == CAM(height), "cutscene fade viewport height");
_Static_assert(offsetof(struct CinematicRenderCtx, nearZ) == CAM(nearPlane), "cutscene render near plane");
_Static_assert(offsetof(struct CinematicRenderCtx, farZ) == CAM(farPlane), "cutscene render far plane");
_Static_assert(offsetof(struct CinematicDispatchCtx, clearRects) == 5 * sizeof(void *), "cutscene clear rects are the render message's sixth pointer");
_Static_assert(offsetof(struct YwingMesh, nodeNext) == offsetof(struct MeshInstance, meshdef0[0].next_meshdef0_pointer), "cutscene cockpit draw list next node");
_Static_assert(offsetof(struct YwingMesh, nodePrev) == offsetof(struct MeshInstance, meshdef0[0].prev_meshdef0_pointer), "cutscene cockpit draw list previous node");

int rs64t_cutscene_wing_fold(void) {
    static struct meshdef0_inner nodes[2];
    static struct meshdef0 defs[2];
    struct meshdef1 *canary = (struct meshdef1 *)&defs[0];

    if (offsetof(struct HmtNodeTransform, flags) != offsetof(struct meshdef0, flags)) {
        return 0;
    }
    nodes[0].meshdef1_pointer = canary;
    nodes[1].meshdef1_pointer = canary;
    rotateWingNodes((u8 *)&nodes[0], (u8 *)&nodes[1], (s32)(intptr_t)&defs[0], (s32)(intptr_t)&defs[1], 0.0f);
    return nodes[0].mtx[0][0] == 1.0f && nodes[1].mtx[2][2] == 1.0f && nodes[0].meshdef1_pointer == canary &&
           nodes[1].meshdef1_pointer == canary;
}

int rs64t_cutscene_cockpit_pose(void) {
    static struct MeshInstance inst;
    struct {
        struct MeshInstance *missile;
    } slot;
    Vec3f pos = {0.0f, 0.0f, 0.0f};
    Vec4f rot = {0.0f, 0.0f, 0.0f, 1.0f};
    u8 *saved = gCutsceneYwingCockpit;
    int ok;

    slot.missile = &inst;
    __builtin_memset(&inst, 0, sizeof(inst));
    gCutsceneYwingCockpit = (u8 *)&inst;
    placeYwingCockpit(pos, rot);
    gCutsceneYwingCockpit = saved;
    ok = (inst.meshdef0[0].mtx[0][0] > 0.09f || inst.meshdef0[0].mtx[0][0] < -0.09f) && inst.meshdef0[0].parent == NULL && inst.meshdef0[0].firstChild == NULL &&
         inst.meshdef0[0].meshdef1_pointer == NULL;
    ok = ok && (void *)MISSILE_HOB_MTX(&slot) == (void *)inst.meshdef0[0].mtx;
    ok = ok && (void *)MISSILE_HOB_NODE(&slot) == (void *)&inst.meshdef0[0];
    return ok;
}

static u32 envFace[10];
static s16 envVerts[1][4];
static s16 envNormals[1][4] = { { 0, 100, 0, 0 } };

static void build_env_face(void) {
    __builtin_memset(envFace, 0, sizeof(envFace));
    envFace[0] = 4;
    envFace[1] = (40u << 22) | (12u << 16) | 0x140 | 7;
    envVerts[0][0] = envVerts[0][1] = envVerts[0][2] = 0;
}

static int env_uv_ok(u32 w, f32 scale) {
    u32 u = w >> 16;
    u32 v = w & 0xFFFF;
    return u > (u32)(scale * 0.55f * 4096.0f) && u < (u32)(scale * 0.56f * 4096.0f) && v > (u32)(scale * 0.10f * 4096.0f) &&
           v < (u32)(scale * 0.11f * 4096.0f);
}

int rs64t_cutscene_env_map_uv_words(void) {
    static struct meshdef1 mesh;
    static struct facegroup group;
    Mat4x3 mtx = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
    f32 eye[3] = { -0.5f, 0.0f, -1.0f };
    build_env_face();
    group.face_offset = (struct face *)envFace;
    group.face_count = 1;
    mesh.facegroup_pointer = &group;
    mesh.vertex_pointers[0] = (struct vertex *)envVerts;
    mesh.vertex_pointers[1] = (struct vertex *)envNormals;
    computeEnvMapReflectionUvs((struct EnvMapMesh *)&mesh, mtx, eye, 1.0f);
    return env_uv_ok(envFace[7], 1.0f) && env_uv_ok(envFace[9], 1.0f);
}

int rs64t_cutscene_views_by_name(void) {
    static struct MeshInstance inst;
    static struct object_entry entry;
    struct cuts_0058_alt ev;
    static struct CinematicViewSetup view;
    int ok = 1;
    entry.afloat_list[2] = 2.5f;
    inst.object_entry = &entry;
    static struct CutsceneEntry entries[1];
    gCutsceneEntries = entries;
    gCutsceneEntries[0].hob = (void *)&inst;
    ok = ok && CUTSCENE_ENTRY_RADIUS(0) == 2.5f;
    ok = ok && (void *)CUTSCENE_VIEW_MTX(&view) == (void *)view.mtx;
    __builtin_memset(&ev, 0, sizeof(ev));
    *(u32 *)((u8 *)&ev + offsetof(struct cuts_0058_alt, frame) + 4) = 5;
    ok = ok && ev.param0Lo == 5;
    ok = ok && offsetof(struct CinematicBackdropElem, alpha) == offsetof(struct ui_element_mk2, rgba.a);
    return ok;
}
