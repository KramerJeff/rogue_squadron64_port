#include "main/world_devastator.c"

#include <stddef.h>

_Static_assert(offsetof(struct WdKillMsg, hit) == 8, "the devastator's kill message has a pointer at 8");
_Static_assert(sizeof(((struct WdKillMsg *)0)->hit) == sizeof(void *), "the devastator's kill message has a pointer at 8");
