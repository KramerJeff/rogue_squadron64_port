#include "main/npc_cues_emitters.c"
#include "layout_check.h"

RS64_SAME_PLACE(struct EffectSource, links, struct SprayState, seg0);
RS64_SAME_FIELD(struct EffectSource, pos, struct SprayState, pos);
RS64_SAME_FIELD(struct EffectSource, radius, struct SprayState, radius);
RS64_SAME_FIELD(struct EffectSource, strength, struct SprayState, strength);

RS64_SAME_PLACE(struct SndEmitter, next, struct CueAudioNode, node);

RS64_SAME_PLACE(struct SprayLink, next, struct SpraySeg, link);
