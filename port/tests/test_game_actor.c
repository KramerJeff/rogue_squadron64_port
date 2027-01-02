#include "mission_overlay/scripted_actor_effects.c"

#include <stddef.h>
#include <stdio.h>

#include "mission_overlay/object_context_pool.h"
#include "main/object_collision.h"

#include "rs64_test.h"

RS64_ZERO_STUB(computeAttachPointTransform);
RS64_ZERO_STUB(createAndInitObject);
RS64_ZERO_STUB(findMeshInstanceNodeByName);
RS64_ZERO_STUB(getActorTargetSlot);
RS64_ZERO_STUB(gMissionDifficulty);
RS64_ZERO_STUB(gNpcCategoryHeads);
RS64_ZERO_STUB(gParticleSprites);
RS64_ZERO_STUB(initActorGun);
RS64_ZERO_STUB(initActorTargeting);
RS64_ZERO_STUB(isPendingChildNpcActive);
RS64_ZERO_STUB(isTerrainCellBlockedAtWorldXz);
RS64_ZERO_STUB(linkNpcIntoChain);
RS64_ZERO_STUB(mat3x3InverseInto);
RS64_ZERO_STUB(orthonormalizeFrame);
RS64_ZERO_STUB(quatFromAxisAngle);
RS64_ZERO_STUB(quatFromAxisAngleSafe);
RS64_ZERO_STUB(randomDirectionInCone);
RS64_ZERO_STUB(rotateMat34X);
RS64_ZERO_STUB(rotateMat34Y);
RS64_ZERO_STUB(rotateVec3ByQuat);
RS64_ZERO_STUB(rs64t_at_st_frame);
RS64_ZERO_STUB(rs64t_at_st_release);
RS64_ZERO_STUB(rs64t_at_st_submit);
RS64_ZERO_STUB(rs64_smoke_ramp);
RS64_ZERO_STUB(sampleTerrainHeightAtWorldXz);
RS64_ZERO_STUB(scaleVec3ByRandomRange);
RS64_ZERO_STUB(setEffectIntensity);
RS64_ZERO_STUB(slerpQuaternions);
RS64_ZERO_STUB(slotDispatcherIter);
RS64_ZERO_STUB(sndAddEmitter);
RS64_ZERO_STUB(spawnDebris1Npc);
RS64_ZERO_STUB(spawnExplosionSprite);
RS64_ZERO_STUB(spawnParticleEmitter);
RS64_ZERO_STUB(submitMeshInstanceIfVisible);
RS64_ZERO_STUB(transformVec3ByMat34);

#define SUB offsetof(struct UnkType1Actor, sub)

u8 gCinematicActive;

int rs64t_actor_wd_turret_draw(void);
int rs64t_wd_turret_aim_actor(void);
int rs64t_wd_children_without_parent(void);
int rs64t_actor_radar_dish_pose(void);

int rs64t_actor_pg_health_init(void);
int rs64t_actor_pg_debris_burst(void);

int rs64t_at_at_init_sets_state(void);
int rs64t_at_at_camera_matrix(void);
int rs64t_at_st_camera_matrix(void);
int rs64t_at_st_render_path(void);
int rs64t_at_st_camera_defs(void);

void rs64t_shuttle_set_msg(unsigned long *o);

void rs64t_wd_vortex_hit(unsigned long *o);

void rs64t_wd_debris_draw(int *o);
void rs64t_wd_tilt(int *o);
void rs64t_wd_fall(int *o);
void rs64t_wd_vacuum_timer(int *o);
void rs64t_wd_init(int *o);
void rs64t_wd_turret_list(int *o);
void rs64t_wd_turret_spawn_msg(int *o);
void rs64t_wd_turret_shots(int *o);

void rs64t_toward_actor(unsigned long *o);

TEST(level_helpers_read_the_actor_path_by_name) {
    unsigned long o[3];

    rs64t_toward_actor(o);
    check(o[0] == SUB + offsetof(struct UnkType1Anim, splineArg), "named-item path restart reads the spline argument");
    check(o[1] == SUB + offsetof(struct UnkType1Anim, pathSpeed), "named-item path restart reads the path speed");
    check(o[2] == offsetof(struct ActorObject, moveType), "named-item path restart reads the move type");
}

TEST(devastator_vortex_takes_the_hit_pointer) {
    unsigned long o[2];

    rs64t_wd_vortex_hit(o);
    check(o[0] == offsetof(struct UnkSlotEvent5, hit) && o[1] == sizeof(void *), "devastator vortex reads the whole hit pointer");
}

TEST(devastator_debris_poses_its_mesh_matrix) {
    int o[2];

    rs64t_wd_debris_draw(o);
    check(o[0], "drawing a piece of debris leaves its mesh pointers alone");
    check(o[1], "drawing a piece of debris fills its mesh matrix");
}

TEST(devastator_tilt_sees_the_dead_parts) {
    int o[2];

    rs64t_wd_tilt(o);
    check(o[0], "three dead parts start the collapse where the handler reads it");
    check(o[1], "the tilt leaves the dead-part count alone");
}

TEST(devastator_fall_lands_through_its_context) {
    int o[6];

    rs64t_wd_fall(o);
    check(o[0], "a fallen devastator goes to state 3");
    check(o[1], "a fallen devastator starts settling at full height");
    check(o[2], "a fallen devastator destroys its part NPCs");
    check(o[3], "a fallen devastator kills its turrets");
    check(o[4], "the fall leaves the mesh, template and object pointers alone");
    check(o[5], "the landing dust is placed from the devastator's own NPC slot");
}

TEST(devastator_vacuum_and_init_use_the_context) {
    int o[4];

    rs64t_wd_vacuum_timer(o);
    check(o[0], "the vacuum counts its own timer down");
    rs64t_wd_init(o);
    check(o[0], "init resets the state");
    check(o[1], "init resets the vacuum timer");
    check(o[2], "init resets the collapse and the dead parts and raises the shield");
    check(o[3], "init leaves the turret count and the pointers alone");
}

TEST(devastator_spawns_its_turrets_from_the_attach_points) {
    int o[4];

    rs64t_wd_turret_list(o);
    check(o[0], "every turret attach point spawns a turret and no other point does");
    check(o[1], "each attach point name picks its turret type");
    check(o[2], "the turret slots and the shield generator slot are kept");
    rs64t_wd_turret_spawn_msg(o);
    check(o[0], "a turret takes its type from the spawn message");
    check(o[1], "a turret takes its level item and its frame from the spawn message");
    check(o[2], "a turret takes its scale from the spawn message");
    check(o[3], "a turret takes its parent slot from the spawn message");
}

TEST(devastator_turret_shots_use_the_turret_context) {
    int o[5];

    rs64t_wd_turret_shots(o);
    check(o[0], "a twin shot resets the recoil and leaves the mount matrix alone");
    check(o[1], "a twin shot takes its shot size from the turret's type");
    check(o[2], "a guided shot counts its shots and its muzzle");
    check(o[3], "a guided shot leaves the radius and the turn rate alone");
    check(o[4], "a guided shot takes its shot size from the turret's type");
}

TEST(shuttle_reads_script_messages_as_sent) {
    unsigned long o[5];

    rs64t_shuttle_set_msg(o);
    check(o[0] == offsetof(struct UnkEffectEvent, u4), "shuttle message 9 first argument");
    check(o[1] == offsetof(struct UnkEffectEvent, u8_), "shuttle message 9 second argument");
    check(o[2] == offsetof(struct UnkEffectEvent, u0C), "shuttle message 9 ramp time");
    check(o[3] == offsetof(struct UnkEffectEvent, u10), "shuttle message 9 ramp flag");
    check(o[4] == offsetof(struct UnkEffectEvent, kind) && o[4] == offsetof(struct UnkScriptCursor, kind), "shuttle message 9 kind");
}

TEST(walkers_read_their_parts_by_name) {
    check(rs64t_at_at_init_sets_state(), "AT-AT object init writes the actor's state and head turn speed");
    check(rs64t_at_at_camera_matrix(), "AT-AT reads the camera's matrix");
    check(rs64t_at_st_camera_matrix(), "AT-ST reads the camera's matrix");
    check(rs64t_at_st_render_path(), "AT-ST player shadow takes the render message's path");
    check(rs64t_at_st_camera_defs(), "AT-ST camera table is six camera definitions");
}

TEST(actor_views_line_up_with_the_actor_object) {
    check(SUB >= offsetof(struct ActorObject, unk006) && SUB % 8 == 0, "actor sub views start past the pool header");
    check(offsetof(struct UnkEffectActor, ramp) == SUB && offsetof(struct UnkProcEffectActor, sub) == SUB, "every actor view starts its sub at one place");
    check(offsetof(struct UnkType1Actor, flags) == offsetof(struct ActorObject, actorFlags), "type-1 view flags are the actor flags");
    check(offsetof(struct UnkType1Actor, moveType) == offsetof(struct ActorObject, moveType), "type-1 view move type is the actor move type");
    check(offsetof(struct UnkType1Actor, npcSlot) == offsetof(struct ActorObject, npcSlot), "type-1 view npc slot is the actor npc slot");
    check(offsetof(struct UnkType1Actor, finished) == offsetof(struct ActorObject, status.b.finished), "type-1 view finished is the actor status");
    check(offsetof(struct UnkEffectActor, flags) == offsetof(struct ActorObject, actorFlags), "effect view flags are the actor flags");
    check(offsetof(struct UnkEffectActor, tiltRate) == offsetof(struct UnkType1Actor, tiltRate), "effect view tilt is the type-1 tilt");
    check(offsetof(struct UnkEffectActor, unk124) == offsetof(struct ActorObject, targeting.retargetTimer), "effect view retarget timer");
    check(offsetof(struct UnkEffectActor, unk128) == offsetof(struct ActorObject, targeting.forcedTargetName), "effect view forced target name");
    check(offsetof(struct UnkEffectActor, unk12C) == offsetof(struct ActorObject, targeting.modeOverride), "effect view mode override");
    check(offsetof(struct UnkEffectActor, npcSlot) == offsetof(struct ActorObject, npcSlot), "effect view npc slot");
    check(offsetof(struct UnkEffectActor, unk1A5) == offsetof(struct ActorObject, status.b.unk1), "effect view status byte");
    check(offsetof(struct UnkScriptOwner, unk1A5) == offsetof(struct ActorObject, status.b.unk1), "script owner status byte");
    check(offsetof(struct UnkProcEffectActor, flags) == offsetof(struct ActorObject, actorFlags), "probe view flags");
    check(offsetof(struct UnkProcEffectActor, npcSlot) == offsetof(struct ActorObject, npcSlot), "probe view npc slot");
    check(SUB + offsetof(struct UnkType1Anim, tiltRate) == offsetof(struct UnkType1Actor, tiltRate), "path view tilt is the actor tilt");
    check(SUB + offsetof(struct UnkType1Anim, waitTime) == offsetof(struct UnkType1Actor, waitTime), "path view wait time is the actor wait time");
    check(SUB + offsetof(struct UnkScriptActor, waitTime) == offsetof(struct UnkType1Actor, waitTime), "script view wait time is the actor wait time");
    check(SUB + offsetof(struct UnkScriptActor, node) == SUB + offsetof(struct UnkType1Anim, node), "script view node is the path node");
    check(SUB + sizeof(struct UnkType1Anim) <= offsetof(struct ActorObject, actorFlags), "path view stays below the actor flags");
    check(SUB + sizeof(struct UnkType2Sub) <= offsetof(struct UnkType1Actor, tiltRate), "wander view stays below the tilt");
    check(offsetof(struct UnkType1Anim, unk04) == 4 && offsetof(struct UnkType1Anim, unk08) == 8, "path view is a spline header");
}

TEST(segment_hits_keep_their_n64_size) {
    check(sizeof(struct SegmentSphereHit) == 0x28, "segment hit keeps its N64 size, the size of every caller's buffer");
}

TEST(devastator_turret_draws_through_its_context) {
    check(rs64t_actor_wd_turret_draw(), "devastator turret poses its root and joint matrices by name");
    check(rs64t_wd_turret_aim_actor(), "devastator turret aims through its own actor");
}

TEST(generators_and_dishes_use_their_own_context) {
    check(rs64t_actor_pg_health_init(), "power generator sets health and detail through its own context");
    check(rs64t_actor_pg_debris_burst(), "power generator bursts its debris through its own context");
    check(rs64t_actor_radar_dish_pose(), "radar dish poses its node matrices by name");
}

TEST(devastator_parts_wait_when_their_ship_is_gone) {
    check(rs64t_wd_children_without_parent() == 3, "turret, shield generator and vortex do nothing without the ship");
}
