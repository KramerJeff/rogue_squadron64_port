#include "mission_overlay/scripted_actor_effects.c"
#include "layout_check.h"

RS64_SAME_PLACE(struct UnkEffectActor, ramp, struct UnkType1Actor, sub);
RS64_SAME_FIELD(struct UnkEffectActor, tiltRate, struct UnkType1Actor, tiltRate);
RS64_SAME_FIELD(struct UnkEffectActor, tilt, struct UnkType1Actor, tilt);
RS64_SAME_FIELD(struct UnkEffectActor, flags, struct UnkType1Actor, flags);
RS64_SAME_FIELD(struct UnkEffectActor, npcSlot, struct UnkType1Actor, npcSlot);

RS64_SAME_FIELD(struct ActorObject, actorFlags, struct UnkEffectActor, flags);
RS64_SAME_FIELD(struct ActorObject, targeting.retargetTimer, struct UnkEffectActor, unk124);
RS64_SAME_FIELD(struct ActorObject, targeting.forcedTargetName, struct UnkEffectActor, unk128);
RS64_SAME_FIELD(struct ActorObject, targeting.modeOverride, struct UnkEffectActor, unk12C);
RS64_SAME_FIELD(struct ActorObject, targeting.altModeOverride, struct UnkEffectActor, unk12D);
RS64_SAME_FIELD(struct ActorObject, npcSlot, struct UnkEffectActor, npcSlot);
RS64_SAME_FIELD(struct ActorObject, status.b.unk1, struct UnkEffectActor, unk1A5);
RS64_SAME_FIELD(struct ActorObject, status.b.unk2, struct UnkEffectActor, unk1A6);

RS64_SAME_FIELD(struct ActorObject, status.b.unk1, struct UnkScriptOwner, unk1A5);
