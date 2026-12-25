#include "mission_overlay/npc_shuttle.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct ActorObject, npcSlot, struct ShuttleObject, ownerSlot);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct ShuttleHmNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct ShuttleHmNode, prev);
RS64_SAME_FIELD(struct meshdef0_inner, parent, struct ShuttleHmNode, parent);
RS64_SAME_FIELD(struct meshdef0_inner, firstChild, struct ShuttleHmNode, child);
RS64_SAME_FIELD(struct meshdef0_inner, mtx, struct ShuttleHmNode, m);
