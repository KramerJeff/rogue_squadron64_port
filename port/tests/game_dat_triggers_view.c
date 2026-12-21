#include "mission_overlay/dat_event_triggers.c"

#include <stddef.h>

static u16 triggerPlayerZones[0x40];

u16 *getPlayerRecordTargetBuffer(s32 player) {
    return triggerPlayerZones;
}

void rs64t_parse_triggers(u32 *list, s32 count) {
    parseDatEventTriggers(list, count);
}

_Static_assert(offsetof(DatObjectList, objs) == offsetof(struct dat_file_header, type7_ptrs), "trigger zones are the type-7 list");
_Static_assert(sizeof(((DatObjectList *)0)->objs) == 4, "trigger zone list is a word");
