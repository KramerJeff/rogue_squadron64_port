#include <setjmp.h>
#include <stddef.h>

#define isMeshSphereVisible rs64t_at_at_visible
#define raycastTerrain rs64t_at_at_raycast
#include "mission_overlay/npc_at_at.c"

#include "main/heavy_mech_effects.h"
#include "mission_overlay/object_context_pool.h"

static jmp_buf atAtJump;
static f32 atAtRayFrom[3];

s32 rs64t_at_at_visible(void *render, s32 mesh, void *ctx, f32 radius) {
    (void)render;
    (void)mesh;
    (void)ctx;
    (void)radius;
    return 1;
}

s32 rs64t_at_at_raycast(f32 *pos, f32 *dir, void *ignored, f32 *out) {
    (void)dir;
    (void)ignored;
    (void)out;
    atAtRayFrom[0] = pos[0];
    atAtRayFrom[1] = pos[1];
    atAtRayFrom[2] = pos[2];
    longjmp(atAtJump, 1);
}

_Static_assert(offsetof(struct AtAtObject, npcSlot) == offsetof(struct ActorObject, npcSlot), "AT-AT view npc slot");
_Static_assert(offsetof(struct AtAtHitPart, name) + 0x100 * sizeof(((struct AtAtHitPart *)0)->name) == 0x424,
               "AT-AT hit view part is a word at the segment hit part");
_Static_assert(offsetof(struct AtAtModel, animTree) == offsetof(struct MeshInstance, meshdef0[0].firstChild), "at-at model anim tree");
_Static_assert(offsetof(struct AtAtModel, mtx) == offsetof(struct MeshInstance, meshdef0[0].mtx), "at-at model matrix");
_Static_assert(offsetof(struct AtAtModel, flags) == offsetof(struct MeshInstance, flags), "at-at model flags");
_Static_assert(offsetof(struct AtAtModel, lodDistances) == offsetof(struct MeshInstance, lodDistances), "at-at model lod distances");
_Static_assert(offsetof(struct AtAtModelHdr, scale) == offsetof(struct object_entry, afloat), "at-at model scale");
_Static_assert(offsetof(struct AtAtModelHdr, radius) == offsetof(struct object_entry, afloat_list[2]), "at-at model radius");
_Static_assert(offsetof(struct AtAtHmtNode, mtx) == offsetof(struct meshdef0_inner, mtx), "at-at joint view matrix");
_Static_assert(offsetof(struct AtAtHeavyMechTmpl, velocity) == offsetof(struct HeavyMechPartTmpl, velocity), "AT-AT template velocity");
_Static_assert(offsetof(struct AtAtHeavyMechTmpl, accelY) == offsetof(struct HeavyMechPartTmpl, accelY), "AT-AT template accelY");
_Static_assert(offsetof(struct AtAtHeavyMechTmpl, timer) == offsetof(struct HeavyMechPartTmpl, timer), "AT-AT template timer");
_Static_assert(offsetof(struct AtAtHeavyMechTmpl, bounce) == offsetof(struct HeavyMechPartTmpl, bounce), "AT-AT template bounce");
_Static_assert(offsetof(struct AtAtHeavyMechTmpl, pivotX) == offsetof(struct HeavyMechPartTmpl, pivot), "AT-AT template pivot");
_Static_assert(offsetof(struct AtAtHeavyMechTmpl, spinRate) == offsetof(struct HeavyMechPartTmpl, spinRate), "AT-AT template spinRate");
_Static_assert(offsetof(struct AtAtMaterial, flags) == offsetof(struct meshdef0, flags), "AT-AT part flags");
_Static_assert(offsetof(struct AtAtMaterial, pivotX) == offsetof(struct meshdef0, somevector0), "AT-AT part pivot");
_Static_assert(offsetof(struct AtAtMaterial, scaleX) == offsetof(struct meshdef0, somevector1), "AT-AT part scale");
_Static_assert(offsetof(struct AtAtMaterial, rotation) == offsetof(struct meshdef0, somequat0), "AT-AT part rotation");
_Static_assert(offsetof(struct AtAtMaterial, offsetX) == offsetof(struct meshdef0, somevector2), "AT-AT part offset");

int rs64t_at_at_init_sets_state(void) {
    static struct AtAtActor actor;
    static struct AtAtActorTemplate tmpl;
    struct NpcContext self;

    __builtin_memset(&actor, 0, sizeof(actor));
    __builtin_memset(&tmpl, 0, sizeof(tmpl));
    __builtin_memset(&self, 0, sizeof(self));
    tmpl.headTurnSpeed[0] = 2.0f;
    actor.tmpl = (void *)&tmpl;
    actor.state = 9;
    self.ctx = (void *)&actor;
    initActorFromSpawnTemplate((void *)&self);
    return actor.state == 0 && actor.headTurnSpeed == 6.0f;
}

int rs64t_at_at_camera_matrix(void) {
    static struct AtAtActor actor;
    static struct CameraObject cam;
    struct AtAtDrawMsg draw;
    struct NpcContext self;

    __builtin_memset(&actor, 0, sizeof(actor));
    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&draw, 0, sizeof(draw));
    __builtin_memset(&self, 0, sizeof(self));
    cam.pos.f[0] = 1.0f;
    cam.pos.f[1] = 2.0f;
    cam.pos.f[2] = 3.0f;
    cam.mtx.m[3][0] = 11.0f;
    cam.mtx.m[3][1] = 12.0f;
    cam.mtx.m[3][2] = 13.0f;
    gSceneViewSlots[0].camera = &cam;
    self.ctx = (void *)&actor;
    atAtRayFrom[0] = atAtRayFrom[1] = atAtRayFrom[2] = 0.0f;
    if (setjmp(atAtJump) == 0) {
        npcAtAtUpdate(&self, 4, &draw);
        return 0;
    }
    return atAtRayFrom[0] == 11.0f && atAtRayFrom[1] == 12.0f && atAtRayFrom[2] == 13.0f;
}
