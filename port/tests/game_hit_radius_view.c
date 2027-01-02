#include "main/npc_cues_emitters.c"

#include <stddef.h>

_Static_assert(offsetof(struct NpcEffectMsg, hit) == 8, "damageNpcsInRadius's hit message has a pointer at 8");
_Static_assert(sizeof(((struct NpcEffectMsg *)0)->hit) == sizeof(void *), "damageNpcsInRadius's hit message has a pointer at 8");
_Static_assert(offsetof(struct EffectSource, pos) == offsetof(struct SprayState, pos), "a bomb blast is centred on the bomb");
_Static_assert(offsetof(struct EffectSource, radius) == offsetof(struct SprayState, radius), "a bomb blast has the bomb's radius");
_Static_assert(offsetof(struct EffectSource, strength) == offsetof(struct SprayState, strength), "a bomb blast has the bomb's strength");

unsigned long rs64t_query_cue(void) {
    return sizeof(struct CueTypeQuery);
}

struct mission_stats missionStats;
u8 gCinematicActive;
s32 gMissionDifficulty;

static struct NpcContext bomb;
static struct NpcContext targets[2];
static struct SprayState bombState;
static const f32 (*targetPos)[3];
static s32 *damage;

void *rs_malloc(u32 size, u16 tag) {
    return &bombState;
}

u16 linkNpcIntoChain(u16 after, struct NpcContext *npc) {
    return 0;
}

u16 spawnNpcOfType(npc_update handler, void *arg, u32 flags, u8 priority) {
    handler(&bomb, 1, arg);
    return 0;
}

struct SprayState *rs64t_drop_bomb(s32 kind) {
    static u16 weaponInfo[0x20];
    f32 frame[4][3] = { { 0 } };

    gCinematicActive = 1;
    gWeaponInfo = weaponInfo;
    dispatchCueByCategory(kind, 0xFFFF, frame[0], NULL, 0, 0.0f, 1.0f);
    return &bombState;
}

u8 rs64t_dropped_bomb_kind(s32 kind) {
    return rs64t_drop_bomb(kind)->kind;
}

u16 findActiveNpcInSlotChain(u16 slot, struct findActiveNpcInSlotChain_arg1 *iter) {
    iter->cur = 0;
    return 0;
}

u16 revalidateNpcSlotIterator(struct findActiveNpcInSlotChain_arg1 *iter) {
    return ++iter->cur < 2 ? iter->cur : 0xFFFF;
}

struct NpcContext *getNpcContextByIndex(u16 idx) {
    targets[idx].mesh = idx + 1;
    return &targets[idx];
}

void transformMeshPartIntoWorld(struct MeshInstance *obj, f32 *out) {
    const f32 *pos = targetPos[(uintptr_t)obj - 1];

    out[0] = pos[0];
    out[1] = pos[1];
    out[2] = pos[2];
}

static const f32 *hitTimes;

s32 findSegmentObjectSphereHit(struct MeshInstance *obj, struct Struct3f *start, f32 *dir, struct SegmentSphereHit *out) {
    uintptr_t target = (uintptr_t)obj - 1;

    if (hitTimes[target] < 0.0f) {
        return 0;
    }
    out->t = hitTimes[target];
    out->part = 100 + target;
    return 1;
}

u16 rs64t_nearest_hit(s32 cue, const f32 times[2], f32 *time, u32 *part) {
    struct SegmentSphereHit hit = { { 0 } };
    f32 frame[12] = { 0 };
    u16 found;

    hitTimes = times;
    found = cue ? findNpcInScaledBoxRegionInl(frame, 1.0f, 0xFFFF, 0, (f32 *)&hit)
                : findNpcHitAlongVelocity(frame, 1.0f, 0xFFFF, 0, (f32 *)&hit);
    *time = hit.t;
    *part = hit.part;
    return found;
}

s32 slotDispatcherIter(u16 slot, s32 msg, UNIDENTIFIED_TYPE *data) {
    damage[slot] = ((struct NpcEffectMsg *)data)->damage;
    return 1;
}

void rs64t_bomb_blast(const f32 at[3], f32 radius, u16 strength, const f32 where[2][3], s32 hurt[2]) {
    struct SprayState *s = rs64t_drop_bomb(8);

    s->pos.x = at[0];
    s->pos.y = at[1];
    s->pos.z = at[2];
    s->vel.y = -3.0f;
    s->radius = radius;
    s->strength = strength;
    targetPos = where;
    damage = hurt;
    damageNpcsInRadius((struct EffectSource *)s, 0xFFFF);
}
