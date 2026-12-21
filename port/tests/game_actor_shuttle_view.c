#include "mission_overlay/npc_shuttle.c"

#include <stddef.h>

#include "factor5_list.h"
#include "mission_overlay/object_context_pool.h"

_Static_assert(offsetof(struct ShuttleObject, ownerSlot) == offsetof(struct ActorObject, npcSlot), "shuttle view npc slot");
_Static_assert(sizeof(((struct ShuttleCtx *)0)->audio) >= sizeof(struct SndEmitter), "shuttle audio node holds an emitter");
_Static_assert(offsetof(struct ShuttleHmNode, parent) == offsetof(struct meshdef0_inner, parent), "shuttle wing node parent");
_Static_assert(offsetof(struct ShuttleHmNode, m) == offsetof(struct meshdef0_inner, mtx), "shuttle wing node matrix");
_Static_assert(offsetof(struct ShuttleBone, flags) == offsetof(struct meshdef0, flags), "shuttle bone flags");
_Static_assert(offsetof(struct ShuttleBone, pivot) == offsetof(struct meshdef0, somevector0), "shuttle bone pivot");
_Static_assert(offsetof(struct ShuttleBone, scale) == offsetof(struct meshdef0, somevector1), "shuttle bone scale");
_Static_assert(offsetof(struct ShuttleBone, quat) == offsetof(struct meshdef0, somequat0), "shuttle bone rotation");
_Static_assert(offsetof(struct ShuttleBone, offset) == offsetof(struct meshdef0, somevector2), "shuttle bone offset");

void rs64t_shuttle_set_msg(unsigned long *o) {
    o[0] = offsetof(struct ShuttleSetMsg, arg1);
    o[1] = offsetof(struct ShuttleSetMsg, arg2);
    o[2] = offsetof(struct ShuttleSetMsg, rampTime);
    o[3] = offsetof(struct ShuttleSetMsg, rampRelative);
    o[4] = offsetof(struct ShuttleSetMsg, subKind);
}
