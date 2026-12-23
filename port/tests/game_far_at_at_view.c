#include "mission_overlay/npc_at_at.c"

void rs64t_far_at_at_draw(struct UnkRenderCtx *camera, struct MeshInstance *mesh, f32 x, f32 z) {
    static struct AtAtActor actor;
    struct AtAtDrawMsg draw;
    struct NpcContext self;

    __builtin_memset(&actor, 0, sizeof(actor));
    __builtin_memset(&draw, 0, sizeof(draw));
    __builtin_memset(&self, 0, sizeof(self));
    actor.frame.m[0][0] = x;
    actor.frame.m[0][2] = z;
    actor.radius = 1.0f;
    actor.scale = 1.0f;
    actor.mesh = (void *)mesh;
    draw.render = camera;
    self.ctx = (void *)&actor;
    npcAtAtUpdate(&self, 4, &draw);
}
