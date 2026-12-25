#include "mission_overlay/npc_phased_destruction.c"
#include "npc_common.h"
#include "layout_check.h"

RS64_SAME_FIELD(struct NpcContext, update_func, struct PhasedNpc, update);
RS64_SAME_FIELD(struct NpcContext, ctx, struct PhasedNpc, obj);
RS64_SAME_FIELD(struct NpcContext, frame, struct PhasedNpc, f8);
RS64_SAME_FIELD(struct NpcContext, mesh, struct PhasedNpc, mesh);
RS64_SAME_FIELD(struct NpcContext, object, struct PhasedNpc, object);
RS64_SAME_FIELD(struct NpcContext, flags, struct PhasedNpc, flags);
RS64_SAME_FIELD(struct NpcContext, slot, struct PhasedNpc, slotIndex);

RS64_SAME_FIELD(struct NpcContext, update_func, struct UnkChildNpcOwner, update);
RS64_SAME_FIELD(struct NpcContext, ctx, struct UnkChildNpcOwner, ctx);

RS64_SAME_FIELD(struct CraftShadow, forwardOffset, struct PhasedCurveCtx, f4);
RS64_SAME_FIELD(struct CraftShadow, lightShift, struct PhasedCurveCtx, f10);
RS64_SAME_FIELD(struct CraftShadow, fadeHeight, struct PhasedCurveCtx, f14);
RS64_SAME_FIELD(struct CraftShadow, alphaScale, struct PhasedCurveCtx, f18);

RS64_AT(struct PhasedDatItem, triggerZones, 0x34);
RS64_AT(struct PhasedDatItem, meshName, 0x5C);
