#ifndef MAIN_EXPLOSION_EFFECTS_H
#define MAIN_EXPLOSION_EFFECTS_H

#include "PR/ultratypes.h"
#include "common_types.h"

struct NpcContext;
struct UnkMotionNpc;
struct UnkDebrisBurstOwner;
struct UnkSpawnedNpcOwner;

void initWaterSprayParticles(void);
u16  spawnDestructionEffectBurst(f32 *, u16, f32, f32, f32, f32);
u16  spawnDistanceScaledDebrisBurst(f32 *, f32, f32);
u16  spawnDirectionalDebrisBurst(f32 *, u16, f32, f32, f32, f32);
u16  spawnCameraConeSparkBurst(f32 *pos, f32 size, f32 fallSpeed);
s32  explosionEffectNpcHandler(struct NpcContext *, u16, void *);
void triggerDistanceScaledExplosion(f32 *, f32, f32, f32);
s32  triggerObjectDestructionEffects(f32 *, f32 *, u16, s32); /* the last argument is unused */
void getNpcModelExtentAndCenter(u16, Vec3f, Vec3f);
void buildRandomCameraFacingOrientation(f32 *, f32 *, f32, s32, s32, u8);
void spawnScaledOrientedEffectTriple(f32 *, f32);
s32  heavyRandomBurstNpcHandler(struct NpcContext *, u16, void *);
void buildNpcAnchoredCameraEffectTransform(u16, void *, s32, f32);
void computeWalkerLimbStrideTargets(u16, Vec3f, Vec3f, Vec3f, f32);
void spawnNpcHitImpactEffects(void *);
u16  spawnDirectionalDebrisBurstAnchored(u16, f32 *, void *, f32, f32, void *);
void spawnRandomParticleWithParent(void *pos, u16, f32, u8);
f32  distanceFromCameraToPoint(Vec3f);
u16  spawnEffectNpcWithRampedScale(void *pos, u16, f32, f32, f32);
u16  spawnEffectNpcWithRampedScaleExt(void *pos, u16, f32, f32, f32, f32, f32, f32, f32, f32);
struct UnkTrailSource;
void spawnGatedDistanceEffectPair(u16, struct UnkTrailSource *, f32, f32, f32, f32, f32, void *, f32);
void spawnSpeedGatedTrailEffect(u16, struct UnkTrailSource *, f32, f32, f32, f32, f32, void *, f32);
void vec3ExtrapolateFirstOrder(f32 *, s32, f32 *, f32);
void buildNpcAnchoredCameraEffectTransformWrapper(u16, void *, f32);
u16  spawnWaterSprayNpc(u16, f32 *);
void spawnWaterSprayDebrisAndBurst(f32 *, f32, f32, f32, f32, f32);
void pickNpcCameraFacingEffectPoint(u16, s32, f32);
void spawnDebrisBurstFromTemplate(struct UnkDebrisBurstOwner *, u8);
void initSpawnedNpcHealthAndDetail(struct UnkSpawnedNpcOwner *);

#endif
