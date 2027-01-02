#include "mission_overlay/npc_at_pt.c"

extern struct meshdef0 rs64t_far_parts[];
extern int rs64t_far_slot;

void rs64t_far_at_pt_draw(struct UnkRenderCtx *camera, struct MeshInstance *mesh, f32 x, f32 z) {
    static AtPt actor;
    struct AtPtDrawMsg draw;
    struct NpcContext self;

    __builtin_memset(&actor, 0, sizeof(actor));
    __builtin_memset(&draw, 0, sizeof(draw));
    __builtin_memset(&self, 0, sizeof(self));
    actor.frame.m[0][0] = x;
    actor.frame.m[0][2] = z;
    actor.radius = 1.0f;
    actor.scale = 1.0f;
    actor.mesh = (void *)mesh;
    actor.gunMat = &mesh->meshdef0[1];
    actor.gunPart = &rs64t_far_parts[1];
    actor.barrelMat = &mesh->meshdef0[2];
    actor.barrelPart = &rs64t_far_parts[2];
    actor.aimPitch = 12.0f;
    actor.aimYaw = 40.0f;
    actor.animSlot = rs64t_far_slot;
    draw.render = camera;
    self.ctx = (void *)&actor;
    npcAtPtUpdate(&self, 4, &draw);
}
