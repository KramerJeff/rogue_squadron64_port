#include "mission_overlay/objective_tracking.c"

#include <stddef.h>

_Static_assert(offsetof(struct DatItemDamage, hit) == 8, "dealDamagetoDatItem's hit message has a pointer at 8");
_Static_assert(sizeof(((struct DatItemDamage *)0)->hit) == sizeof(void *), "dealDamagetoDatItem's hit message has a pointer at 8");
