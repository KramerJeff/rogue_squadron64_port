#include "main/craft_npc_spawning.c"
#include "layout_check.h"

RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x24, struct CurvedPathRefB, pos);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct CraftNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct CraftNode, prev);
