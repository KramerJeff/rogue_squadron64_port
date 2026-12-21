#include "mission_overlay/npc_wingman.c"

#include <stddef.h>

_Static_assert(offsetof(TvMsg, unk08) == 8, "the TIE variant's hit message to itself has a pointer at 8");
_Static_assert(sizeof(((TvMsg *)0)->unk08) == sizeof(void *), "the TIE variant's hit message to itself has a pointer at 8");
