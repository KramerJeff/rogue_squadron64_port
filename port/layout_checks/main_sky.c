#include "main/sky.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct NpcContext, ctx, struct SkyNpc, walker);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct SkyListNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct SkyListNode, prev);

RS64_SAME_FIELD(struct SkySectorState, mesh, struct SkyState, mesh);
RS64_SAME_FIELD(struct SkySectorState, segments, struct SkyState, segments);
