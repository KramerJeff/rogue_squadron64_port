#include "mission_overlay/scripted_actor_effects.c"

#include <stddef.h>

_Static_assert(offsetof(struct UnkSlotEvent5, hit) == 8, "the scripted actor hit messages have a pointer at 8");
_Static_assert(sizeof(((struct UnkSlotEvent5 *)0)->hit) == sizeof(void *), "the scripted actor hit messages have a pointer at 8");
