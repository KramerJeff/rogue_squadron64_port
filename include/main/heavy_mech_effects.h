#ifndef MAIN_HEAVY_MECH_EFFECTS_H
#define MAIN_HEAVY_MECH_EFFECTS_H

#include "PR/ultratypes.h"
#include "common_types.h"

void initWaterSprayEffectAndSfx(void);

struct MeshParentNode;
void concatChildTransformAlongChain(struct MeshParentNode *, f32 *);

struct HeavyMechPartTmpl {
    u16 ownerSlot;
    char *name;
    f32 velocity[3];
    f32 accelY;
    f32 timer;
    f32 bounce;
    f32 pivot[3];
    f32 spinRate;
};

struct NpcContext;
struct UnkHeavyMechTemplate;
struct UnkHeavyMechSource;
u16 spawnHeavyMechSubEffect(struct UnkHeavyMechTemplate *, struct UnkHeavyMechSource *, char *name);

#endif
