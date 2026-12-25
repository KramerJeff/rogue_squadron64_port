#include "mission_overlay/object_context_pool.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct ActorObject, poolBlock, struct PoolSlot, block);
RS64_SAME_FIELD(struct ActorObject, poolSlotCount, struct PoolSlot, count);
RS64_SAME_FIELD(struct ActorObject, poolSlotIndex, struct PoolSlot, index);
