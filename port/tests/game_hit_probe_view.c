#include "mission_overlay/npc_probe_droid.c"

#include <stddef.h>

_Static_assert(offsetof(SlotMsg, e) == 8, "the probe droid's hit message has a pointer at 8");
_Static_assert(sizeof(((SlotMsg *)0)->e) == sizeof(void *), "the probe droid's hit message has a pointer at 8");
