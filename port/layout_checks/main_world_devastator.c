#include "main/world_devastator.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct ActorObject, moveType, struct WdActorMoveView, moveType);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct WdVortexMesh, def);
RS64_SAME_PLACE(struct MeshInstance, meshdef0, struct WdVortexMesh, node);

RS64_SAME_FIELD(struct NpcContext, update_func, struct WdNpcSelf, unk00);
RS64_SAME_FIELD(struct NpcContext, ctx, struct WdNpcSelf, ctx);
RS64_SAME_FIELD(struct NpcContext, frame, struct WdNpcSelf, frame);
RS64_SAME_FIELD(struct NpcContext, mesh, struct WdNpcSelf, mesh);
RS64_SAME_FIELD(struct NpcContext, object, struct WdNpcSelf, object);
RS64_SAME_FIELD(struct NpcContext, flags, struct WdNpcSelf, flags);
RS64_SAME_FIELD(struct NpcContext, slot, struct WdNpcSelf, index);

RS64_SAME_FIELD(struct NpcContext, ctx, struct WdShieldInitOwner, ctx);

RS64_SAME_FIELD(struct NpcContext, ctx, struct WdTurretInitOwner, ctx);

RS64_SAME_FIELD(struct WdTurretAimCtx, frame, struct WdTurretCtx, frame);
RS64_SAME_FIELD(struct WdTurretAimCtx, actor, struct WdTurretCtx, obj);
RS64_SAME_FIELD(struct WdTurretAimCtx, radius, struct WdTurretCtx, scale);
RS64_SAME_FIELD(struct WdTurretAimCtx, yaw, struct WdTurretCtx, yaw);
RS64_SAME_FIELD(struct WdTurretAimCtx, pitch, struct WdTurretCtx, pitch);
RS64_SAME_FIELD(struct WdTurretAimCtx, turnRate, struct WdTurretCtx, turnRate);
RS64_SAME_FIELD(struct WdTurretAimCtx, type, struct WdTurretCtx, type);

RS64_SAME_FIELD(struct MeshInstance, meshdef0[0].mtx, struct VacuumDebrisMesh, mtx);
