#include "mission_overlay/npc_ground_transport.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct ActorObject, payload, struct NpcObj, objState);

RS64_SAME_PLACE(struct SndEmitter, next, struct NpcObjState, node);
