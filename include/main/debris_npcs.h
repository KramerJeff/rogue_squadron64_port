#ifndef MAIN_DEBRIS_NPCS_H
#define MAIN_DEBRIS_NPCS_H

#include "PR/ultratypes.h"
#include "common_types.h"

void scaleVec3ByRandomRange(Vec3f, f32, f32);
void sendSlotActionTwelve(u16);

struct NpcContext;
struct GlowNode;
struct UnkDatMesh;
struct UnkDatAttachOwner;
struct UnkDatCamera;
struct UnkVec3;
struct MeshInstance;
u16  spawnDebrisSmokeEmitter(u16, void *, f32, f32, f32);
s32  npcDebris1Update(struct NpcContext *, u16, void *);
s32  shockwaveNpcHandler(struct NpcContext *, u16, void *);
s32  addMeshGlowsAtAttachPoint(struct GlowNode *, void *, void *, s32, s32, s32);
s32  createMeshGlows(struct GlowNode *, struct MeshInstance *);
s32  createMeshGlowsFrom(struct GlowNode *, struct MeshInstance *, s32 startProgress);
void queueMeshGlowsForDraw(struct GlowNode *, struct UnkDatAttachOwner *, struct UnkDatCamera *);
void loadSfxAsset(void);
void randomDirectionInCone(Vec3f, Vec3f, f32, s32, s32, s32);
void composeRandomRotationMatrixVariant(Vec3f, Vec3f, f32, s32, s32, s32, s32);
void spawnDebris1Npc(void *pos, void *dir, f32, f32, f32);
void spawnOrientedEffectIfBudgetOk(struct UnkVec3 *, struct UnkVec3 *, void *color, f32, f32);
void spawnOrientedEffectIfBudgetOkAlt(void *, void *, void *color, f32, f32, f32);
void spawnOrientedNpc(s32, void *, void *, void *color, f32, f32, f32, f32);
void spawnShockwaveAtFrame(s32, void *frame, void *color, f32, f32, f32);
u16  spawnTrailNpc(u16, f32, s32, void *, void *, u8, u8);
u16  spawnAttachPointTrailNpc(u16, f32, s32, char *, u8, void *, u8);
void releaseMeshGlows(struct GlowNode *, void *); /* the second argument is unused */
void advanceMeshGlowBlink(struct GlowNode *, void *mesh, f32);

#endif
