#include "main/explosion_effects.c"

#include <stddef.h>

#include "main/object_collision.h"

_Static_assert(offsetof(struct PgHitSrc, part) == offsetof(struct SegmentSphereHit, part), "explosion hit view part");
_Static_assert(offsetof(struct PgHeavyTmpl, velocity) == offsetof(struct HeavyMechPartTmpl, velocity), "power generator template velocity");
_Static_assert(offsetof(struct PgHeavyTmpl, gravity) == offsetof(struct HeavyMechPartTmpl, accelY), "power generator template accelY");
_Static_assert(offsetof(struct PgHeavyTmpl, lifetime) == offsetof(struct HeavyMechPartTmpl, timer), "power generator template timer");
_Static_assert(offsetof(struct PgHeavyTmpl, bounce) == offsetof(struct HeavyMechPartTmpl, bounce), "power generator template bounce");
_Static_assert(offsetof(struct PgHeavyTmpl, pivotX) == offsetof(struct HeavyMechPartTmpl, pivot), "power generator template pivot");
_Static_assert(offsetof(struct PgHeavyTmpl, spinRate) == offsetof(struct HeavyMechPartTmpl, spinRate), "power generator template spinRate");

static struct ActorObject *pgHealthObj;
static s32 *pgHealthTable;
static struct ActorObject *pgDetailObj;
static s32 pgDetail;

s32 setNpcHealth(struct ActorObject *obj, s32 *health, void *tmpl) {
    pgHealthObj = obj;
    pgHealthTable = health;
    return 100;
}

void setObjectDetailLevel(struct ActorObject *obj, s32 level) {
    pgDetailObj = obj;
    pgDetail = level;
}

int rs64t_actor_pg_health_init(void) {
    static struct PgCtx ctx;
    static s32 tmpl[0x98 / 4];
    static struct NpcContext npc;
    static u8 obj[0x200];
    int i;
    int ok;

    tmpl[0x6C / 4] = 4;
    tmpl[0x70 / 4] = 5;
    tmpl[0x8C / 4] = 2;
    gMissionDifficulty = 1;
    ctx.tmpl = (struct PgTemplate *)tmpl;
    ctx.obj = obj;
    ctx.state = 7;
    npc.ctx = (void *)&ctx;
    initSpawnedNpcHealthAndDetail((void *)&npc);
    gMissionDifficulty = 0;
    ok = ctx.state == 0 && pgHealthObj == (void *)obj && pgHealthTable == &tmpl[0x6C / 4] && pgDetailObj == (void *)obj &&
         pgDetail == 2;
    for (i = 0; i < 8; i++) {
        ok = ok && ctx.coilHealth[i] == 5;
    }
    return ok;
}

static u16 pgDestroyedSlot;
static f32 pgBurstPos[3];

void destroyNpcSlotByIndex(u16 slot) {
    pgDestroyedSlot = slot;
}

void spawnOrientedNpc(s32 kind UNUSED, void *at, void *dir UNUSED, void *color UNUSED, f32 a UNUSED, f32 b UNUSED, f32 c UNUSED, f32 d UNUSED) {
    f32 *pos = at;

    pgBurstPos[0] = pos[0];
    pgBurstPos[1] = pos[1];
    pgBurstPos[2] = pos[2];
}

int rs64t_actor_pg_debris_burst(void) {
    static struct PgCtx ctx;

    ctx.fx[0] = 11;
    ctx.fx[1] = 12;
    ctx.debris[0] = 0xFFFF;
    ctx.debris[1] = 12;
    ctx.debrisPos[1].x = 3.0f;
    ctx.debrisPos[1].y = 4.0f;
    ctx.debrisPos[1].z = 5.0f;
    spawnDebrisBurstFromTemplate(&ctx, 1);
    return pgDestroyedSlot == 12 && ctx.debris[1] == 0xFFFF && ctx.fx[1] == 0xFFFF && ctx.fx[0] == 11 && ctx.debrisDone == 1 &&
           pgBurstPos[0] == 3.0f && pgBurstPos[1] == 4.0f && pgBurstPos[2] == 5.0f;
}
