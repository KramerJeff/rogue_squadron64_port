#ifndef MAIN_RANDOM_EFFECT_NPCS_H
#define MAIN_RANDOM_EFFECT_NPCS_H

#include "PR/ultratypes.h"

extern u8 *gExplosionTextures;
u8 (*rs64_smoke_ramp(int alt))[4];
#define gSmokeColorRamp (rs64_smoke_ramp(0))
#define gSmokeColorRampAlt (rs64_smoke_ramp(1))

void spawnRandomScaleColoredEffectFromCaller(void *pos, f32 scale, f32 finalScale, u8 *color);

/* Texture ids filled by loadExplosionTextures from "ionexp_IMGS" and "ionex2_IMGS". */
extern u16 gIonExplosionTextures[6];
extern u16 gIonExplosion2Textures[8];

/* Definitions in main/random_effect_npcs.c. */
struct NpcContext;
s32 ionExplosionNpcHandler(struct NpcContext *npc, u16 cmd, void *arg);
void loadExplosionTextures(void);
void spawnRandomScaleEffectDefault(void *pos);
void spawnExplosionSprite(void *pos, f32 scale);
void spawnRandomScaleColoredEffectAltVariant(f32 *pos, f32 scale);
void spawnSmokePuff(f32 *pos, f32 scale, void *color);

#endif
