#include "main/npc_cues_emitters.c"

#include <stddef.h>

_Static_assert(offsetof(struct NpcEffectMsg, hit) == 8, "damageNpcsInRadius's hit message has a pointer at 8");
_Static_assert(sizeof(((struct NpcEffectMsg *)0)->hit) == sizeof(void *), "damageNpcsInRadius's hit message has a pointer at 8");

unsigned long rs64t_query_cue(void) {
    return sizeof(struct CueTypeQuery);
}
