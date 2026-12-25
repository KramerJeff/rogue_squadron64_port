#include "mission_overlay/npc_wingman.c"
#include "layout_check.h"

RS64_AT(struct WmDatRecord, pos, 0x10);
RS64_AT(struct WmDatRecord, angles, 0x1C);
RS64_AT(struct WmDatRecord, scale, 0x28);
RS64_AT(struct WmDatRecord, craft, 0x8C);
RS64_AT(struct WmDatRecord, pathName, 0x94);
RS64_AT(struct WmDatRecord, unkAC, 0xAC);
RS64_AT(struct WmDatRecord, unkB0, 0xB0);
