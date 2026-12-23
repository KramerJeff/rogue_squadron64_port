#include "main/craft_npc_spawning.c"

#include <stddef.h>

#include "../src/debug/state_print.h"

_Static_assert(offsetof(struct DebrisParams, u6C) == 0x6C, "debris health at 0x6C");
_Static_assert(offsetof(struct DebrisParams, detailLevel) == 0x88, "debris detail level at 0x88");
_Static_assert(offsetof(struct DebrisParams, variant) == 0x90, "debris variant at 0x90");
_Static_assert(offsetof(struct DebrisParams, noSecondSlot) == 0xA4, "debris second slot flag at 0xA4");
_Static_assert(sizeof(((struct DebrisParams *)0)->name) == 4, "debris mesh name is a 32-bit arena address");
_Static_assert(offsetof(struct Rs64DebrisView, item) == offsetof(struct DebrisState, params), "the debug view reads the building's level item");
