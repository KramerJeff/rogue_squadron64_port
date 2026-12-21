#include "mission_overlay/scripted_actor_effects.c"

#include <stddef.h>
#include <stdio.h>

#include "mission_overlay/object_context_pool.h"
#include "main/object_collision.h"
#include "factor5_list.h"

#include "rs64_test.h"

RS64_ZERO_STUB(gMissionDifficulty);
RS64_ZERO_STUB(initActorGun);
RS64_ZERO_STUB(initActorTargeting);
RS64_ZERO_STUB(rotateMat34X);
RS64_ZERO_STUB(rotateMat34Y);
RS64_ZERO_STUB(rs64t_at_st_frame);
RS64_ZERO_STUB(rs64t_at_st_release);
RS64_ZERO_STUB(rs64t_at_st_submit);
RS64_ZERO_STUB(setEffectIntensity);
RS64_ZERO_STUB(submitMeshInstanceIfVisible);

unsigned long rs64t_actor_at_at_slot(void);
unsigned long rs64t_actor_at_st_slot(void);
unsigned long rs64t_actor_shuttle_slot(void);
unsigned long rs64t_actor_wd_slot(void);
unsigned long rs64t_actor_wd_move(void);

#define SUB offsetof(struct UnkType1Actor, sub)

unsigned long rs64t_actor_wd_hit_part(void);
unsigned long rs64t_actor_pg_hit_part(void);
unsigned long rs64t_actor_at_at_hit_part(void);

unsigned long rs64t_actor_debris_audio(void);
int rs64t_actor_at_at_model(void);
int rs64t_actor_at_st_model(void);
int rs64t_actor_at_at_node(void);
int rs64t_actor_wd_vortex_mesh(void);
int rs64t_actor_radar_dish_init_view(void);
int rs64t_actor_wd_turret_init_view(void);
int rs64t_actor_debris_template(void);
int rs64t_actor_debris_slot(void);
unsigned long rs64t_actor_radar_dish_audio(void);
unsigned long rs64t_actor_shuttle_audio(void);
unsigned long rs64t_actor_wd_audio(void);
int rs64t_actor_wd_turret_draw(void);
int rs64t_actor_radar_dish_pose(void);

void rs64t_actor_wd_npc_self(unsigned long *o);
int rs64t_actor_pg_health_init(void);

#include "main/heavy_mech_effects.h"

void rs64t_heavy_tmpl_at_at(unsigned long *o);
void rs64t_heavy_tmpl_at_st(unsigned long *o);
void rs64t_heavy_tmpl_wd(unsigned long *o);
void rs64t_heavy_tmpl_pg(unsigned long *o);

int rs64t_at_at_material_is_a_mesh_node(void);
int rs64t_at_at_init_sets_state(void);
int rs64t_at_at_camera_matrix(void);
int rs64t_at_st_material_is_a_mesh_node(void);
int rs64t_at_st_camera_matrix(void);
int rs64t_at_st_render_path(void);
int rs64t_at_st_camera_defs(void);

void rs64t_shuttle_set_msg(unsigned long *o);
int rs64t_shuttle_parts_are_mesh_nodes(void);

void rs64t_wd_vortex_hit(unsigned long *o);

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

TEST(shuttle_reads_script_messages_as_sent) {
    unsigned long o[5];

    rs64t_shuttle_set_msg(o);
    check(o[0] == offsetof(struct UnkEffectEvent, u4), "shuttle message 9 first argument");
    check(o[1] == offsetof(struct UnkEffectEvent, u8_), "shuttle message 9 second argument");
    check(o[2] == offsetof(struct UnkEffectEvent, u0C), "shuttle message 9 ramp time");
    check(o[3] == offsetof(struct UnkEffectEvent, u10), "shuttle message 9 ramp flag");
    check(o[4] == offsetof(struct UnkEffectEvent, kind) && o[4] == offsetof(struct UnkScriptCursor, kind), "shuttle message 9 kind");
    check(rs64t_shuttle_parts_are_mesh_nodes(), "shuttle wing nodes and bones are mesh nodes");
}

TEST(walkers_read_their_parts_by_name) {
    check(rs64t_at_at_material_is_a_mesh_node(), "AT-AT head and joint parts are mesh nodes");
    check(rs64t_at_at_init_sets_state(), "AT-AT object init writes the actor's state and head turn speed");
    check(rs64t_at_at_camera_matrix(), "AT-AT reads the camera's matrix");
    check(rs64t_at_st_material_is_a_mesh_node(), "AT-ST head and chin parts are mesh nodes");
    check(rs64t_at_st_camera_matrix(), "AT-ST reads the camera's matrix");
    check(rs64t_at_st_render_path(), "AT-ST player shadow takes the render message's path");
    check(rs64t_at_st_camera_defs(), "AT-ST camera table is six camera definitions");
}

TEST(heavy_mech_templates_match_the_part_template) {
    static void (*const views[4])(unsigned long *) = {
        rs64t_heavy_tmpl_at_at, rs64t_heavy_tmpl_at_st, rs64t_heavy_tmpl_wd, rs64t_heavy_tmpl_pg,
    };
    static const char *const names[4] = { "AT-AT", "AT-ST", "devastator", "power generator" };
    unsigned long want[6] = {
        offsetof(struct HeavyMechPartTmpl, velocity), offsetof(struct HeavyMechPartTmpl, accelY),
        offsetof(struct HeavyMechPartTmpl, timer), offsetof(struct HeavyMechPartTmpl, bounce),
        offsetof(struct HeavyMechPartTmpl, pivot), offsetof(struct HeavyMechPartTmpl, spinRate),
    };
    unsigned long got[6];
    int i, k;

    for (i = 0; i < 4; i++) {
        views[i](got);
        for (k = 0; k < 6; k++) {
            checkf(got[k] == want[k],
                   "%s heavy mech template field %d at 0x%lX, want 0x%lX", names[i], k, got[k], want[k]);
        }
    }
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
    check(rs64t_actor_at_at_slot() == offsetof(struct ActorObject, npcSlot), "AT-AT view npc slot");
    check(rs64t_actor_at_st_slot() == offsetof(struct ActorObject, npcSlot), "AT-ST view npc slot");
    check(rs64t_actor_shuttle_slot() == offsetof(struct ActorObject, npcSlot), "shuttle view npc slot");
    check(rs64t_actor_wd_slot() == offsetof(struct ActorObject, npcSlot), "devastator view npc slot");
    check(rs64t_actor_wd_move() == offsetof(struct ActorObject, moveType), "devastator view move type");
}

TEST(segment_hits_keep_their_n64_size) {
    check(sizeof(struct SegmentSphereHit) == 0x28, "segment hit keeps its N64 size, the size of every caller's buffer");
    check(rs64t_actor_wd_hit_part() == offsetof(struct SegmentSphereHit, part), "devastator hit view part");
    check(rs64t_actor_pg_hit_part() == offsetof(struct SegmentSphereHit, part), "explosion hit view part");
    check(rs64t_actor_at_at_hit_part() == 0x424, "AT-AT hit view part is a word at the segment hit part");
}

TEST(audio_nodes_hold_an_emitter) {
    check(rs64t_actor_debris_audio() >= sizeof(struct SndEmitter), "debris field audio node holds an emitter");
    check(rs64t_actor_debris_template(), "debris field template keeps the DAT item layout");
    check(rs64t_actor_debris_slot(), "debris field slot view reads the npc context flags");
    check(rs64t_actor_at_at_model(), "at-at model view lines up with the mesh instance and its object entry");
    check(rs64t_actor_at_st_model(), "at-st model and node views line up with the mesh instance, object entry and node");
    check(rs64t_actor_at_at_node(), "at-at joint view puts the matrix where the node has it");
    check(rs64t_actor_wd_vortex_mesh(), "devastator vortex mesh view lines up with the mesh instance and its object entry");
    check(rs64t_actor_radar_dish_init_view(), "radar dish init view lines up with the dish context");
    check(rs64t_actor_wd_turret_init_view(), "devastator turret init view lines up with the turret context");
    check(rs64t_actor_radar_dish_audio() >= sizeof(struct SndEmitter), "radar dish audio node holds an emitter");
    check(rs64t_actor_shuttle_audio() >= sizeof(struct SndEmitter), "shuttle audio node holds an emitter");
    check(rs64t_actor_wd_audio() >= sizeof(struct SndEmitter), "devastator audio nodes hold an emitter");
}

TEST(devastator_turret_draws_through_its_context) {
    check(rs64t_actor_wd_turret_draw(), "devastator turret poses its root and joint matrices by name");
}

TEST(devastator_npc_view_is_the_npc_context) {
    unsigned long o[5];

    rs64t_actor_wd_npc_self(o);
    check(o[0] == offsetof(struct NpcContext, ctx), "devastator npc view ctx");
    check(o[1] == offsetof(struct NpcContext, frame), "devastator npc view frame");
    check(o[2] == offsetof(struct NpcContext, mesh), "devastator npc view mesh");
    check(o[3] == offsetof(struct NpcContext, flags), "devastator npc view flags");
    check(o[4] == offsetof(struct NpcContext, slot), "devastator npc view index is the npc slot");
}

TEST(generators_and_dishes_use_their_own_context) {
    check(rs64t_actor_pg_health_init(), "power generator sets health and detail through its own context");
    check(rs64t_actor_radar_dish_pose(), "radar dish poses its node matrices by name");
}
