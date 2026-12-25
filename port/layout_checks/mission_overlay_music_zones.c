#include "mission_overlay/music_zones.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CmData, f0, struct TcData, f0);
RS64_SAME_FIELD(struct CmData, src, struct TcData, src);
RS64_SAME_FIELD(struct CmData, x, struct TcData, x);
RS64_SAME_FIELD(struct CmData, y, struct TcData, y);
RS64_SAME_FIELD(struct CmData, z, struct TcData, z);
RS64_SAME_FIELD(struct CmData, boxMinX, struct TcData, boxMinX);
RS64_SAME_FIELD(struct CmData, boxMinZ, struct TcData, boxMinZ);
RS64_SAME_FIELD(struct CmData, boxMaxX, struct TcData, boxMaxX);
RS64_SAME_FIELD(struct CmData, boxMaxZ, struct TcData, boxMaxZ);
RS64_SAME_FIELD(struct CmData, cooldownTimer, struct TcData, cooldownTimer);
RS64_SAME_FIELD(struct CmData, coolingDown, struct TcData, coolingDown);
RS64_SAME_FIELD(struct CmData, playerInside, struct TcData, playerInside);
RS64_SAME_FIELD(struct CmData, hasRefBox, struct TcData, hasRefBox);

RS64_SAME_FIELD(struct NpcContext, update_func, struct CmNpc, update);
RS64_SAME_FIELD(struct NpcContext, ctx, struct CmNpc, data);
RS64_SAME_FIELD(struct NpcContext, frame, struct CmNpc, self);
RS64_SAME_FIELD(struct NpcContext, mesh, struct CmNpc, mesh);
RS64_SAME_FIELD(struct NpcContext, object, struct CmNpc, object);
RS64_SAME_FIELD(struct NpcContext, flags, struct CmNpc, flags);
RS64_SAME_FIELD(struct NpcContext, slot, struct CmNpc, slot);
