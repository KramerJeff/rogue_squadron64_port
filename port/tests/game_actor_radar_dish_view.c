#include "mission_overlay/npc_radar_dish.c"

#include "factor5_list.h"

_Static_assert(sizeof(((struct RadarDish *)0)->audio) >= sizeof(struct SndEmitter), "radar dish audio node holds an emitter");
_Static_assert(offsetof(struct UnkMinimalNpcCtx, tmpl) == offsetof(struct RadarDish, tmpl), "radar dish init view tmpl");
_Static_assert(offsetof(struct UnkMinimalNpcCtx, obj) == offsetof(struct RadarDish, obj), "radar dish init view obj");
_Static_assert(offsetof(struct UnkMinimalNpcCtx, turnSpeed) == offsetof(struct RadarDish, turnSpeed), "radar dish init view turn speed");
_Static_assert(offsetof(struct UnkMinimalNpcCtx, state) == offsetof(struct RadarDish, state), "radar dish init view state");
_Static_assert(offsetof(struct UnkMinimalNpcOwner, ctx) == offsetof(struct NpcContext, ctx), "radar dish init owner ctx");

extern void *rs64t_last_identity;

int rs64t_actor_radar_dish_pose(void) {
    static struct RadarDish npc;
    static struct meshdef0_inner mat;
    static struct meshdef0 node;
    int ok;

    rs64t_last_identity = NULL;
    radarDishPoseTop(&npc, (u8 *)&mat, &node);
    ok = rs64t_last_identity == (void *)mat.mtx;
    rs64t_last_identity = NULL;
    radarDishPoseDish(&npc, (u8 *)&mat, &node);
    return ok && rs64t_last_identity == (void *)mat.mtx;
}
