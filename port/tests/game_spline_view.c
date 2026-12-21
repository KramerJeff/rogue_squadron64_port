#include "mission_overlay/scripted_actor_effects.c"

#include <stddef.h>

_Static_assert(offsetof(struct UnkType1Src, unk1C) == 0x1C, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, unk20) == 0x20, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, length) == 0x24, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, eventCount) == 0x28, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, events) == 0x2C, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, addCountIdx) == 0x40, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, unk50) == 0x50, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkType1Src, cmdTableOffset) == 0xD8, "spline node field at its DAT offset");
_Static_assert(offsetof(struct UnkScriptCursor, kind) == 0x18, "the type-4 name message kind is at 0x18 as the wingman reads it");

int rs64t_type1_waits(void) {
    struct UnkType1Anim s;
    int ok = 1;
    __builtin_memset(&s, 0, sizeof(s));
    s.waitBooleanValue = 1;
    ok = ok && !TYPE1_WAITING(&s);
    s.waitCountIdx = 2;
    ok = ok && TYPE1_WAITING(&s);
    s.waitCountIdx = 0;
    s.waitBooleanIdx = 1;
    ok = ok && TYPE1_WAITING(&s);
    return ok;
}
