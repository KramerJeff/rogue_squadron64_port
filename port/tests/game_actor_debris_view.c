#include "mission_overlay/npc_debris_field.c"

#include "factor5_list.h"

_Static_assert(sizeof(((struct NpcDebrisContext *)0)->audio) >= sizeof(struct SndEmitter), "debris field audio node holds an emitter");
_Static_assert(offsetof(struct NpcDebrisTemplate, meshName) == 0x5C, "debris field template mesh name");
_Static_assert(offsetof(struct NpcDebrisTemplate, health) == 0x6C, "debris field template health");
_Static_assert(offsetof(struct NpcDebrisTemplate, nameOffset) == 0x8C, "debris field template name offset");
_Static_assert(offsetof(struct NpcDebrisTemplate, secondaryHitPoints) == 0xC8, "debris field template secondary hit points");
_Static_assert(offsetof(struct NpcDebrisSlot, ctx) == offsetof(struct NpcContext, ctx), "debris field slot view ctx");
_Static_assert(offsetof(struct NpcDebrisSlot, flags) == offsetof(struct NpcContext, flags), "debris field slot view flags");
