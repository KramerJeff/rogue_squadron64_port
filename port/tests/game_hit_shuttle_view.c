#include "mission_overlay/npc_shuttle.c"

#include <stddef.h>

_Static_assert(offsetof(struct ShuttleEvent, hitPosVel) == 8, "the shuttle's hit message to itself has a pointer at 8");
_Static_assert(sizeof(((struct ShuttleEvent *)0)->hitPosVel) == sizeof(void *), "the shuttle's hit message to itself has a pointer at 8");
