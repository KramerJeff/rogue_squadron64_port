#include "mission_overlay/npc_at_at.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct ActorObject, npcSlot, struct AtAtObject, npcSlot);

RS64_PLACE_INSIDE(struct AtAtActor, frame.row, 0x24, struct AtAtActorView, velocity);
RS64_SAME_FIELD(struct AtAtActor, mesh, struct AtAtActorView, mesh);
RS64_SAME_FIELD(struct AtAtActor, tmpl, struct AtAtActorView, tmpl);
RS64_SAME_FIELD(struct AtAtActor, obj, struct AtAtActorView, obj);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct AtAtModel, hdr);
RS64_SAME_FIELD(struct MeshInstance, lodDistances, struct AtAtModel, lodDistances);
RS64_SAME_FIELD(struct MeshInstance, flags, struct AtAtModel, flags);

RS64_SAME_FIELD(struct meshdef0_inner, mtx, struct AtAtHmtNode, mtx);
