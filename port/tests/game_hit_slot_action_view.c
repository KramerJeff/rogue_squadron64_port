#include "mission_overlay/slot_action_dispatch.c"

#include <stddef.h>

_Static_assert(offsetof(struct UnkSlotAction5Event, hit) == 8, "dispatchSlotAction5IfActive's hit message has a pointer at 8");
_Static_assert(sizeof(((struct UnkSlotAction5Event *)0)->hit) == sizeof(void *), "dispatchSlotAction5IfActive's hit message has a pointer at 8");
