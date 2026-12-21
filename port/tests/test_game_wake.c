#include "main/explosion_effects.c"

#include <stdio.h>

#include "rs64_test.h"

RS64_ZERO_STUB(addEmitterForceField);
RS64_ZERO_STUB(applyRgbaTintToMeshVertices);
RS64_ZERO_STUB(gCurrentLevel);
RS64_ZERO_STUB(gNpcCategoryHeads);
RS64_ZERO_STUB(gParticlePalette);
RS64_ZERO_STUB(gSceneViewSlots);
RS64_ZERO_STUB(gWaterWaveAmplitudeWorld);
RS64_ZERO_STUB(linkNpcIntoChain);
RS64_ZERO_STUB(quatFromAxisAngle);
RS64_ZERO_STUB(quatMultiply);
RS64_ZERO_STUB(rotateVec3ByQuat);
RS64_ZERO_STUB(setMeshInstanceFlags);
RS64_ZERO_STUB(spawnOrientedEffectIfBudgetOkAlt);
RS64_ZERO_STUB(vec3Cross);
RS64_ZERO_STUB(vec3Length);

static void *attachedOffset;
static u16 attachedParent;
static f32 source[4][3];
static u8 state[0x200] __attribute__((aligned(16)));
static u8 white[4] = { 0xFF, 0xFF, 0xFF, 0xFF };

static struct UnkWaterSprayArgs sprayArgs;
static struct NpcContext sprayParent;
static u8 sprayCamera[0x400] __attribute__((aligned(16)));

u16 spawnNpcOfType(npc_update fn, void *tmpl, u32 count, u8 priority) {
    if (fn == npcWaterSprayUpdate) {
        sprayArgs = *(struct UnkWaterSprayArgs *)tmpl;
    }
    return 9;
}

struct NpcContext *getNpcContextByIndex(u16 index) {
    return &sprayParent;
}

static void checkWaterSprayTemplates(void) {
    f32 scale[3] = { 1.0f, 2.0f, 3.0f };
    f32 pos[3] = { 4.0f, 5.0f, 6.0f };

    gSceneViewSlots[0].camera = (void *)sprayCamera;
    gWaterSprayLoaded = 1;
    spawnWaterSprayNpc(3, scale);
    check(sprayArgs.parent == 3, "spray npc template gives the handler its parent");
    check(sprayArgs.kind == 0, "spray npc template gives the handler kind 0");
    check(sprayArgs.scale == scale, "spray npc template gives the handler its scale pointer");
    sprayArgs = (struct UnkWaterSprayArgs){ 0 };
    spawnWaterSprayDebrisAndBurst(pos, 1.0f, 3.0f, 2.0f, 4.0f, 0.5f);
    check(sprayArgs.parent == 0xFFFF, "spray burst template has no parent");
    check(sprayArgs.kind == 2, "spray burst template gives the handler kind 2");
    check(sprayArgs.pos == pos, "spray burst template gives the handler its position");
    check(sprayArgs.scale != NULL, "spray burst template gives the handler a scale");
    check(sprayArgs.spread == 2.0f, "spray burst template gives the handler its spread");
    check(sprayArgs.rate == 2.0f, "spray burst template gives the handler its rate");
    check(sprayArgs.arcHeight == 4.0f, "spray burst template gives the handler its arc height");
    gWaterSprayLoaded = 0;
    check(offsetof(struct UnkWaterSprayTemplate3, color) == offsetof(struct UnkWaterSprayArgs, color), "colored spray template color");
    check(offsetof(struct UnkWaterSprayTemplate3, arcHeight) == offsetof(struct UnkWaterSprayArgs, arcHeight), "colored spray template arc height");
    check(offsetof(struct UnkWaterSprayTemplate3, parent) == offsetof(struct UnkWaterSprayArgs, parent), "colored spray template parent");
    check(offsetof(struct UnkWaterSprayTemplate3, kind) == offsetof(struct UnkWaterSprayArgs, kind), "colored spray template kind");
}

static struct object_entry wakeEntry;
static struct MeshInstance wakeMesh;

struct MeshInstance *instantiateNamedMeshInstance(char *name) {
    wakeMesh.object_entry = &wakeEntry;
    return &wakeMesh;
}

static u32 emitterPalette;

u16 spawnParticleEmitter(void *tmpl) {
    emitterPalette = ((struct UnkBurstVariantTemplate *)tmpl)->palette;
    return 7;
}

void attachEmitterToNpc(u16 emitter, u16 npc, struct UnkTargetVec3Words *offset, f32 inheritScale) {
    attachedOffset = offset;
    attachedParent = npc;
}

TEST(wake_and_debris_keep_whole_pointers) {
    struct NpcContext self = { 0 };
    struct UnkTrailTemplate tmpl = { 0 };
    f32 trailOffset[3] = { 1.0f, 2.0f, 3.0f };

    self.ctx = (void *)state;
    tmpl.source = (struct UnkTrailSource *)source;
    tmpl.offset = trailOffset;
    tmpl.parent = 5;
    tmpl.color = white;
    tmpl.halfWidth = 1.0f;
    tmpl.rate = 1.0f;
    tmpl.size = 1.0f;
    npcWakeUpdate(&self, 1, &tmpl);
    check(attachedParent == 5, "wake attaches its debris burst to the parent npc");
    check(attachedOffset == (void *)trailOffset, "wake passes the trail offset pointer whole");
    {
        f32 pos[3] = { 0 };

        spawnDirectionalDebrisBurstAnchored(5, pos, NULL, 1.0f, 0.3f, (u8 *)gSmokeColorRamp);
        check((uintptr_t)emitterPalette == (uintptr_t)(u8 *)gSmokeColorRamp, "smoke ramp survives the emitter's 32-bit palette word");
        spawnDirectionalDebrisBurstAnchored(5, pos, NULL, 1.0f, 0.3f, (u8 *)gSmokeColorRampAlt);
        check((uintptr_t)emitterPalette == (uintptr_t)(u8 *)gSmokeColorRampAlt, "alternate smoke ramp survives the emitter's 32-bit palette word");
    }
    checkWaterSprayTemplates();
    if (failures == 0) {
        printf("test_game_wake: ok\n");
    }
}
