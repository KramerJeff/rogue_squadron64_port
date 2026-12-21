// Explosion, debris, water spray and wake effects, most of them spawned as NPCs (category 10), plus the power
// generator NPC (npcPowerGeneratorUpdate) and the Sullust ambient bursts it ticks. Main structs: the particle
// emitter template (UnkBurstVariantTemplate, consumed by spawnParticleEmitter), the explosion and heavy-burst sprite
// states, UnkWaterSprayState and UnkWakeState. Entry points: initWaterSprayParticles, triggerObjectDestructionEffects,
// the spawn*Burst helpers, spawnWaterSprayNpc, spawnGatedDistanceEffectPair (player craft wake) and
// spawnEffectNpcWithRampedScale.
#include <stdint.h>
#include <stddef.h>
#include "rs64_native.h"
#include "common.h"
#include "game_settings.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "textures.h"
#include "main/random_effect_npcs.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "hmp.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_numbers.h"
#include "main/explosion_effects.h"
#include "main/craft_npc_spawning.h"
#include "main/npc_spawn_groups.h"
#include "main/mesh_objects.h"
#include "main/heavy_mech_effects.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/debris_npcs.h"
#include "main/texture_loader.h"
#include "main/animation_phase_pools.h"
#include "main/terrain_sampling.h"
#include "main/grid_cell_mesh.h"
#include "main/main_heap.h"
#include "main/display_list_builder.h"
#include "main/streamed_voices_3d_audio.h"
#include "dat.h"
#include "main/matrix_frame_math.h"
#include "main/scene_slots.h"
#include "levels.h"
#include "main/192E0.h"
#include "mission_overlay/object_context_pool.h"
#include "main/dat_file_loading.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "npc_common.h"

struct UnkColor4 {
    u8 r, g, b, a;
};

struct UnkWaterSprayTemplate2 {
    f32 *scale;
    f32 *pos;
    struct rgba *color;
    f32 spread;
    f32 rate;
    f32 unk14;
    f32 arcHeight;
    u16 parent;
    u8 unk1E;
    u8 kind;
    Vec3f scaleBuf;
};

struct UnkCameraView {
    u8 pad00[0x8];
    f32 fwdX;
    u8 pad0C[0x8];
    f32 fwdY;
    u8 pad18[0x8];
    f32 fwdZ;
    f32 eyeX;
    f32 eyeY;
    f32 eyeZ;
};

struct UnkCameraObject {
    u8 pad00[0x28];
    struct UnkCameraView view;
};

#define CAM_OBJ ((struct UnkCameraObject *)gSceneViewSlots[0].camera)
extern u8 D_main_bss_80138058[];


struct UnkSprayParticleSlot {
    u8 pad00[0xC];
    s32 forceX;
    f32 forceY;
    s32 forceZ;
    u8 pad18[8];
    u8 inactive;
    u8 pad21[0xF];
}; // size = 0x30

struct UnkSparkForceField {
    u8 pad00[0xC];
    s32 forceX;
    f32 forceY;
    s32 forceZ;
    u8 pad18[8];
    u8 inactive;
    u8 pad21[3];
};

f32 gGroundHitMarkerTime;
f32 gNextSullustBurstTime;
f32 gNextCraftWakeTime;
struct UnkSprayParticleSlot gDebrisBurstForceField;
struct UnkSprayParticleSlot gUnusedBurstForceField;
struct UnkSparkForceField gSparkBurstForceField;
u8 gWaterSprayLoaded;

struct UnkMeshRootInner {
    u8 pad00[8];
    void *sourceMesh;
};

struct UnkMeshRoot {
    u8 pad00[0x1C];
    struct UnkMeshRootInner *meshdef1Pointer;
};


char *strcpy(char *, const char *);
void *load_asset(char *);
void full_header_image_offset_convert(struct texture_entry *, u32);
void rs_free(void *);

/* The strings are named symbols, shared by initWaterSprayParticles and npcWaterSprayUpdate. */
const char strGnrcStuffWtrspray[] = "gnrc_stuff/wtrspray";
const char strWtrspray[] = "wtrspray";

/* "waterwhite_1", kept as asm data: the 13-byte copy below must read it as words (lw/lw/lw/lb). The string after
 * it stays asm data too: a C definition placed after an INCLUDE_RODATA lands in .text. */
INCLUDE_RODATA("asm/nonmatchings/main/explosion_effects", strWaterwhite1);

INCLUDE_RODATA("asm/nonmatchings/main/explosion_effects", strGnrcStuffWtrsprayAnm);

extern u32 strWaterwhite1[];
extern char strGnrcStuffWtrsprayAnm[];

void initWaterSprayParticles(void) {
    struct material_entry mat;
    struct UnkMeshRoot *mesh;
    u16 texId;
    struct full_image_header *img;
    u16 matId;

    gGroundHitMarkerTime = 0.0f;
    gDebrisBurstForceField.inactive = 0;
    gDebrisBurstForceField.forceX = 0;
    gDebrisBurstForceField.forceZ = 0;
    gUnusedBurstForceField.inactive = 0;
    gUnusedBurstForceField.forceX = 0;
    gUnusedBurstForceField.forceZ = 0;
    gSparkBurstForceField.inactive = 0;
    gSparkBurstForceField.forceX = 0;
    gSparkBurstForceField.forceZ = 0;
    gDebrisBurstForceField.forceY = 2.0f;
    gUnusedBurstForceField.forceY = 1.5f;
    gSparkBurstForceField.forceY = 0.5f;
    load_hmt_and_hob((char *)strGnrcStuffWtrspray, 0, 0, 0);
    mesh = (struct UnkMeshRoot *)instantiateHobObjectByName((char *)strWtrspray);
    texId = findTextureByName((char *)strWaterwhite1);
    releaseMaterialSlot(texId);
    img = rs64_image_single_replace(load_asset((char *)strGnrcStuffWtrsprayAnm));
    mat.material_type = 1;
    mat.zero = 0;
    mat.alwaysa = 1;
    mat.misc_float = 1.0f;
    mat.one = 1.0f;
    /* 13-byte copy of "waterwhite_1" through a word-typed source, as strcpy of the literal would emit */
    __builtin_memcpy(mat.material_name, strWaterwhite1, 13);
    matId = registerHmtTextureInTable(&mat, &img->ent, 0);
    rs_free(img);
    remapMeshFaceMaterial((struct meshdef1 *)((struct MeshInstance *)mesh)->meshdef0[0].meshdef1_pointer->sourceMesh, texId, matId);
    releaseMeshInstance((struct MeshInstance *)mesh);
    setPoolEntryPhaseAndMarkActive(loadAnimatedTextureFrames((char *)strWaterwhite1, (char *)strGnrcStuffWtrsprayAnm), 12.0f, 0);
    gWaterSprayLoaded = 1;
    gNextSullustBurstTime = 0.0f;
    gNextCraftWakeTime = 0.0f;
}

#include "fp_asm_helpers.h"

struct UnkSprayMat {
    Mat4x3 m;
};

struct UnkSprayVec {
    f32 x, y, z;
};

struct UnkWaterSprayState {
    Mat4x3 m;                               /* 0x00 */
    struct MeshInstance *mesh; /* 0x30 */
    Vec3f scale;                            /* 0x34 */
    struct rgba color;                      /* 0x40 */
    f32 radius;
    f32 progress;
    f32 arcHeight;
    f32 arcAngle;
    f32 arcAngleRemaining;
    f32 splashScale;
    f32 spread;
    f32 rate;
    u16 parent;
    u16 parentRef;
    u8 kind;
    u8 splashDone;
}; // size 0x6C

struct UnkWaterSprayArgs {
    f32 *scale;
    f32 *pos;
    struct rgba *color;
    f32 spread;
    f32 rate;
    f32 unk14;
    f32 arcHeight;
    u16 parent;
    u8 unk1E;
    u8 kind;
};

extern f32 gWaterWaveAmplitudeWorld;
f32 sinf(f32);

s32 npcWaterSprayUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct UnkWaterSprayState *s = self->ctx;
    struct UnkWaterSprayArgs *args;
    Vec3f v;
    f32 maxScale;
    f32 dt;
    f32 waveA;
    f32 waveB;
    u16 parent;

    switch (msg) {
        case 1:
            args = arg;
            if (gGameSettings.expansionPakPresent == 0) {
                parent = args->parent;
                if (parent == 0xFFFF) {
                    if (findLargestFreeHeapChunk() < 20000 || countFreeDLChunkBytes() < 30000) {
                        s->parentRef = parent;
                        s->mesh = NULL;
                        destroyNpcSlotByIndex(self->slot);
                        return 1;
                    }
                }
            }
            s->parent = args->parent;
            *(struct UnkSprayVec *)s->scale = *(struct UnkSprayVec *)args->scale;
            maxScale = s->scale[1] < s->scale[0] ? s->scale[0] : s->scale[1];
            if (maxScale < s->scale[2]) {
                maxScale = s->scale[2];
            }
            s->kind = args->kind;
            switch (s->kind) {
                case 0:
                    s->mesh = (struct MeshInstance *)instantiateHobObjectByName((char *)strWtrspray);
                    setMeshInstanceFlags(s->mesh, NULL, 0x09010000, 0);
                    *(struct UnkSprayMat *)s->m = *(struct UnkSprayMat *)getNpcFrame(s->parent);
                    s->m[0][1] = sampleTerrainHeightAtWorldXz(s->m[0][0], s->m[0][2], D_main_bss_80138058, 0);
                    s->m[3][0] = s->m[3][1] = s->m[3][2] = 0.0f;
                    s->parentRef = createNpcReference(0xFFFF, s->parent);
                    if (s->parentRef == 0xFFFF) {
                        destroyNpcSlotByIndex(self->slot);
                        return 1;
                    }
                    s->radius = s->mesh->object_entry->afloat_list[2] * maxScale;
                    s->arcAngle = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.015625f);
                    s->arcAngleRemaining = s->scale[1];
                    s->arcHeight = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.015625f);
                    s->splashDone = 1;
                    s->splashScale = 1.0f;
                    break;
                case 1:
                case 2:
                case 3:
                    s->mesh = instantiateNamedMeshInstance((char *)strWtrspray);
                    setMeshInstanceFlags(s->mesh, NULL, 0x09010000, 0);
                    *(struct UnkSprayVec *)s->m[0] = *(struct UnkSprayVec *)args->pos;
                    s->m[1][0] = 0.0f;
                    s->m[1][1] = 0.0f;
                    s->m[1][2] = 1.0f;
                    s->m[2][0] = 0.0f;
                    s->m[2][1] = 1.0f;
                    s->m[2][2] = 0.0f;
                    s->m[3][0] = s->m[3][1] = s->m[3][2] = s->m[2][2];
                    s->spread = args->spread;
                    s->rate = args->rate;
                    s->progress = 0.0f;
                    if (s->kind == 3) {
                        s->color = *args->color;
                    } else {
                        s->color.r = 0xFF;
                        s->color.g = 0xFF;
                        s->color.b = 0xFF;
                        s->color.a = 0xFF;
                    }
                    applyRgbaTintToMeshVertices(s->mesh, &s->color);
                    s->parentRef = 0xFFFF;
                    s->radius = s->mesh->object_entry->afloat_list[2] * maxScale;
                    if (s->kind == 2 || s->kind == 3) {
                        s->arcHeight = args->arcHeight;
                        s->arcAngle = asinfApprox(s->scale[1] / s->arcHeight);
                        s->arcAngleRemaining = 3.1415927f - s->arcAngle;
                        s->splashScale = s->scale[0] + s->spread;
                        s->splashDone = 0;
                    }
                    break;
            }
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            return 1;
        case 2:
            if (s->parentRef != 0xFFFF) {
                destroyNpcSlotChain(s->parentRef);
            }
            if (s->mesh != NULL) {
                switch (s->kind) {
                    case 0:
                        releaseMeshInstance(s->mesh);
                        break;
                    case 1:
                    case 2:
                    case 3:
                        releaseMeshInstance(s->mesh);
                        break;
                }
            }
            return 1;
        case 3:
            dt = *(f32 *)arg;
            switch (s->kind) {
                case 0:
                    if (getNextNpcIndexInChain(s->parentRef) == 0xFFFF) {
                        destroyNpcSlotByIndex(self->slot);
                        return 1;
                    }
                    *(struct UnkSprayMat *)s->m = *(struct UnkSprayMat *)getNpcFrame(s->parent);
                    s->m[1][0] = 0.0f;
                    s->m[1][1] = 0.0f;
                    s->m[2][0] = 0.0f;
                    s->m[2][2] = 0.0f;
                    s->m[1][2] = 1.0f;
                    s->m[2][1] = 1.0f;
                    s->m[0][1] = sampleTerrainHeightAtWorldXz(s->m[0][0], s->m[0][2], D_main_bss_80138058, 0);
                    s->splashDone = isTerrainCellBlockedAtWorldXz(s->m[0][0], s->m[0][2], D_main_bss_80138058) != 0;
                    if (s->splashDone == 0) {
                        s->splashScale -= dt + dt;
                        if (s->splashScale <= 0.0f) {
                            s->splashScale = 0.0f;
                        }
                    } else {
                        s->splashScale += dt;
                        if (s->splashScale > 1.0f) {
                            s->splashScale = 1.0f;
                        }
                    }
                    s->arcAngle += dt;
                    if (s->arcAngle >= 1.0f) {
                        s->arcAngle -= 1.0f;
                    }
                    s->arcHeight += dt * 1.6f;
                    if (s->arcHeight >= 1.0f) {
                        s->arcHeight -= 1.0f;
                    }
                    waveA = sinf(s->arcAngle * 3.1415927f * 2.0f);
                    waveB = sinf(s->arcHeight * 3.1415927f * 2.0f);
                    s->scale[1] = s->arcAngleRemaining + (waveA + 1.0f) * 0.5f * ((waveB + 1.0f) * 0.5f * 2.0f);
                    if (s->scale[1] <= 0.0f) {
                        s->scale[1] = 0.0001f;
                    }
                    break;
                case 1:
                case 2:
                case 3:
                    s->progress += s->rate * dt;
                    if (s->progress < 1.0f) {
                        s->scale[0] += s->spread * s->rate * dt;
                        s->scale[2] += s->spread * s->rate * dt;
                        s->color.a = 255.0f - s->progress * 255.0f;
                        applyRgbaTintToMeshVertices(s->mesh, &s->color);
                        if (s->kind == 2 || s->kind == 3) {
                            s->arcAngle += s->arcAngleRemaining * s->rate * dt;
                            s->scale[1] = sinf(s->arcAngle) * s->arcHeight;
                            if (s->scale[1] <= 0.0f) {
                                s->scale[1] = 0.01f;
                            }
                        }
                        if (s->kind == 2) {
                            if (s->splashDone == 0 && s->progress > 0.4f) {
                                s->splashDone = 1;
                                v[0] = s->m[0][0];
                                v[1] = s->m[0][1] - gWaterWaveAmplitudeWorld - 0.05f;
                                v[2] = s->m[0][2];
                                spawnOrientedEffectIfBudgetOkAlt(v, NULL, 0, 0.01f,
                                                                 s->splashScale * 0.6f, 1.0f / s->rate * 2.2f);
                            }
                        }
                    } else {
                        destroyNpcSlotByIndex(self->slot);
                        return 1;
                    }
                    break;
            }
            break;
        case 4:
            switch (s->kind) {
                case 0:
                    v[0] = s->scale[0];
                    v[1] = s->scale[1] * s->splashScale;
                    v[2] = s->scale[2];
                    if (s->splashScale > 0.0f) {
                        buildMat34FromFrameScaled3(s->mesh->meshdef0[0].mtx, s->m, v);
                        submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)arg, s->mesh, s->m[0], s->radius);
                    }
                    break;
                case 1:
                case 2:
                case 3:
                    buildMat34FromFrameScaled3(s->mesh->meshdef0[0].mtx, s->m, s->scale);
                    submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)arg, s->mesh, s->m[0], s->radius);
                    break;
            }
            break;
    }
    return 1;
}

struct UnkVec3Struct {
    f32 x, y, z;
};

struct UnkBurstVariantTemplate {
    f32 cullRadius;
    struct UnkVec3Struct pos;
    f32 velX;
    f32 velY;
    f32 velZ;
    f32 speedJitter;
    f32 spreadAxisAX;
    f32 spreadAxisAY;
    f32 spreadAxisAZ;
    f32 spreadAxisBX;
    f32 spreadAxisBY;
    f32 spreadAxisBZ;
    f32 posSpread;
    s16 spreadAngleA;
    s16 spreadAngleB;
    f32 spawnRate;
    f32 spawnRateJitter;
    f32 spawnRateDecay;
    f32 lifetime;
    f32 lifetimeJitter;
    f32 drag;
    f32 unk58;
    f32 unk5C;
    s32 childHandler;
    u32 sprites;
    u32 palette;
    u8 spriteCount;
    u8 paletteCount;
    s16 animRate;
    s16 startSize;
    s16 endSize;
    s16 particleCount;
    s32 meshFlags;
    s16 flags;
};



u16 spawnDestructionEffectBurst(f32 *pos, u16 parent, f32 radius, f32 size, f32 fallSpeed, f32 duration) {
    struct UnkBurstVariantTemplate tmpl;
    u16 idx;
    f32 startSize;
    f32 endSize;

    startSize = size * 0.5f;
    endSize = size * 3.0f * 0.5f;
    tmpl.cullRadius = 5.0f;
    tmpl.pos = *(struct UnkVec3Struct *)pos;
    tmpl.velY = -fallSpeed;
    tmpl.velX = 0.0f;
    tmpl.velZ = 0.0f;
    tmpl.speedJitter = 0.0f;
    tmpl.spreadAxisAX = 0.0f;
    tmpl.spreadAxisAY = 0.0f;
    tmpl.spreadAxisAZ = 1.0f;
    tmpl.spreadAxisBX = 1.0f;
    tmpl.spreadAxisBY = 0.0f;
    tmpl.spreadAxisBZ = 0.0f;
    tmpl.posSpread = radius * 0.1f * 0.25f;
    tmpl.spreadAngleA = 0;
    tmpl.spreadAngleB = 0;
    tmpl.spawnRate = radius * 4.0f;
    tmpl.spawnRateJitter = 0.0f;
    tmpl.spawnRateDecay = 0.0f;
    tmpl.lifetime = radius / fallSpeed;
    tmpl.lifetimeJitter = 0.0f;
    tmpl.drag = 0.8f;
    tmpl.unk58 = 1.0f;
    tmpl.unk5C = 0.0f;
    tmpl.sprites = (u32)(uintptr_t)(gParticleSprites + 0x18);
    tmpl.spriteCount = 2;
    tmpl.palette = (u32)(uintptr_t)(gParticlePalette);
    tmpl.paletteCount = 0x10;
    tmpl.startSize = (u32)(startSize * 256.0f + 1.0f);
    tmpl.endSize = (u32)(endSize * 256.0f + 1.0f);
    tmpl.particleCount = (u32)(tmpl.spawnRate * duration);
    tmpl.meshFlags = 0x09000000;
    tmpl.flags = 3;
    idx = spawnParticleEmitter(&tmpl);
    if (parent != 0xFFFF) {
        attachEmitterToNpc(idx, parent, 0, 0);
    }
    return idx;
}

u16 spawnDistanceScaledDebrisBurst(f32 *pos, f32 size, f32 fallSpeed) {
    struct UnkBurstVariantTemplate tmpl;
    u16 idx;
    f32 startSize;
    f32 k; // needed to match: 256.0f for endSize held in a local set early

    size *= distanceFromCameraToPoint(pos) / 4.5f;
    startSize = size * 0.5f;
    size *= 3.0f;
    size *= 0.5f;
    tmpl.cullRadius = 5.0f;
    tmpl.pos = *(struct UnkVec3Struct *)pos;
    tmpl.spreadAngleA = 30;
    tmpl.velX = 0.0f;
    tmpl.velY = -fallSpeed;
    tmpl.posSpread = 0.025f;
    tmpl.velZ = 0.0f;
    tmpl.speedJitter = 0.0f;
    tmpl.spreadAxisAX = 0.0f;
    tmpl.spreadAxisAY = 0.0f;
    tmpl.spreadAxisBY = 0.0f;
    tmpl.spreadAxisBZ = 0.0f;
    tmpl.spreadAngleB = 30;
    tmpl.spawnRateJitter = 0.0f;
    tmpl.spawnRateDecay = 0.0f;
    tmpl.lifetime = 0.5f;
    tmpl.lifetimeJitter = 0.0f;
    tmpl.spreadAxisAZ = 1.0f;
    tmpl.drag = 0.05f;
    tmpl.unk5C = 0.0f;
    tmpl.spreadAxisBX = 1.0f;
    tmpl.unk58 = 1.0f;
    tmpl.spawnRate = 60.0f;
    k = 256.0f;
    tmpl.sprites = (u32)(uintptr_t)(gParticleSprites + 0x1C);
    tmpl.spriteCount = 1;
    if (gCurrentLevel == 4) {
        tmpl.palette = (u32)(uintptr_t)(gParticlePalette + 0xC0);
    } else {
        tmpl.palette = (u32)(uintptr_t)(gParticlePalette + 0x80);
    }
    tmpl.paletteCount = 0x10;
    tmpl.startSize = (u32)(startSize * 256.0f + 1.0f);
    tmpl.endSize = (u32)(size * k + 1.0f);
    tmpl.particleCount = 20;
    tmpl.meshFlags = 0x09000000;
    tmpl.flags = 3;
    idx = spawnParticleEmitter(&tmpl);
    addEmitterForceField(idx, &gDebrisBurstForceField);
    return idx;
}


u16 spawnDirectionalDebrisBurst(f32 *pos, u16 parent, f32 radius, f32 size, f32 speed, f32 duration) {
    struct UnkBurstVariantTemplate tmpl;
    u16 idx;
    f32 startSize;
    f32 endSize;

    if (parent == 0xFFFF) {
        return 0xFFFF;
    }
    startSize = size * 0.5f;
    endSize = size * 3.0f * 0.5f;
    if (speed == 0.0f) {
        speed = 1.0f;
    }
    tmpl.cullRadius = 5.0f;
    tmpl.pos = *(struct UnkVec3Struct *)pos;
    tmpl.velY = -0.0001f;
    tmpl.velX = 0.0f;
    tmpl.velZ = 0.0f;
    tmpl.speedJitter = 0.0f;
    tmpl.spreadAxisAX = 0.0f;
    tmpl.spreadAxisAY = 0.0f;
    tmpl.spreadAxisAZ = 1.0f;
    tmpl.spreadAxisBX = 1.0f;
    tmpl.spreadAxisBY = 0.0f;
    tmpl.spreadAxisBZ = 0.0f;
    tmpl.posSpread = radius * 0.1f * 0.25f;
    tmpl.spreadAngleA = 0;
    tmpl.spreadAngleB = 0;
    tmpl.spawnRate = radius * 4.0f;
    tmpl.spawnRateJitter = 0.0f;
    tmpl.spawnRateDecay = 0.0f;
    tmpl.lifetime = radius / speed;
    tmpl.lifetimeJitter = 0.0f;
    tmpl.drag = 0.8f;
    tmpl.unk58 = 1.0f;
    tmpl.unk5C = 0.0f;
    tmpl.sprites = (u32)(uintptr_t)(gExplosionTextures);
    tmpl.spriteCount = 0x14;
    tmpl.animRate = 0x1400;
    tmpl.palette = 0;
    tmpl.paletteCount = 0;
    tmpl.startSize = (u32)(startSize * 256.0f + 1.0f);
    tmpl.endSize = (u32)(endSize * 256.0f + 1.0f);
    tmpl.particleCount = (u32)(tmpl.spawnRate * duration);
    tmpl.meshFlags = 0x09000000;
    tmpl.flags = 0x1B;
    idx = spawnParticleEmitter(&tmpl);
    if (parent != 0xFFFF) {
        attachEmitterToNpc(idx, parent, 0, 0);
    }
    return idx;
}


static inline u8 isPointInCameraCone(f32 *pos, f32 *outDist) {
    Vec3f delta;
    Vec3f fwd;
    struct UnkCameraView *view = &CAM_OBJ->view;

    delta[0] = pos[0] - view->eyeX;
    delta[1] = pos[1] - view->eyeY;
    delta[2] = pos[2] - view->eyeZ;
    fwd[0] = view->fwdX;
    fwd[1] = view->fwdY;
    fwd[2] = view->fwdZ;
    *outDist = vec3Length(delta);
    if (*outDist > 0.0f && vec3Dot(fwd, delta) / *outDist > 0.173648f) {
        return 1;
    }
    return 0;
}

u16 spawnCameraConeSparkBurst(f32 *pos, f32 size, f32 fallSpeed) {
    struct UnkBurstVariantTemplate tmpl;
    f32 dist;
    s32 count;
    u16 idx;
    f32 endSize;

    if (!isPointInCameraCone(pos, &dist)) {
        return 0xFFFF;
    }
    count = 20;
    if (dist > 6.0f) {
        count = 120.0f / dist;
        if (count <= 0) {
            count = 1;
        }
    }
    size *= dist / 4.5f;
    tmpl.cullRadius = 5.0f;
    tmpl.pos = *(struct UnkVec3Struct *)pos;
    tmpl.velY = -fallSpeed;
    tmpl.velX = 0;
    tmpl.velZ = 0;
    tmpl.speedJitter = 0;
    tmpl.spreadAxisAX = 0;
    tmpl.spreadAxisAY = 0;
    tmpl.spreadAxisAZ = 1.0f;
    tmpl.spreadAxisBX = 1.0f;
    tmpl.spreadAxisBY = 0;
    tmpl.spreadAxisBZ = 0;
    tmpl.posSpread = 0.025f;
    tmpl.spreadAngleA = 360;
    tmpl.spreadAngleB = 360;
    tmpl.spawnRate = 120.0f;
    tmpl.spawnRateJitter = 0;
    tmpl.spawnRateDecay = 0;
    tmpl.lifetime = 1.0f;
    tmpl.lifetimeJitter = 0;
    tmpl.drag = 0;
    tmpl.unk58 = 1.0f;
    tmpl.unk5C = 0;
    tmpl.sprites = (u32)(uintptr_t)(gParticleSprites + 0x1E);
    tmpl.spriteCount = 1;
    tmpl.palette = (u32)(uintptr_t)(gParticlePalette + 0x100);
    tmpl.paletteCount = 0x10;
    endSize = size * 0.0005f;
    tmpl.startSize = (u32)(size * 3.0f * 0.5f * 256.0f + 1.0f);
    tmpl.endSize = (u32)(endSize * 256.0f + 1.0f);
    tmpl.particleCount = count;
    tmpl.meshFlags = 0x09000000;
    tmpl.flags = 11;
    idx = spawnParticleEmitter(&tmpl);
    addEmitterForceField(idx, &gSparkBurstForceField);
    return idx;
}

struct UnkExplosionNode {
    struct UnkExplosionNode *next;
    struct UnkExplosionNode *prev;
};

struct UnkExplosionState {
    Mat4x3 m;
    struct UnkExplosionNode node;
    s16 relX;
    s16 relY;
    s16 relZ;
    u8 pad3E[2];
    u16 flags;
    u16 textureId;
    u8 pad44[8];
    f32 angle;
    f32 scaleX;
    f32 scaleY;
    s16 unk58;
    s16 unk5A;
    struct UnkColor4 color0;
    struct UnkColor4 color1;
    f32 unk64;
    f32 frame;
};

struct UnkExplosionArgs {
    f32 *pos;
    struct UnkColor4 *color0;
    struct UnkColor4 *color1;
    f32 scale;
};

struct UnkExplosionList {
    u8 pad00[offsetof(struct meshdef1, facegroup_pointer)];
    struct UnkExplosionNode *head;
};

struct UnkExplosionVis {
    void *view;
    void *pad04[5];
    f32 originX;
    f32 originY;
    f32 originZ;
    u8 pad24[0x24];
    struct UnkExplosionList *bucket;
};

struct UnkWaterSprayTemplate3 {
    f32 *scale;
    f32 *pos;
    void *color;
    f32 spread;
    f32 rate;
    f32 unk14;
    f32 arcHeight;
    u16 parent;
    u8 unk1E;
    u8 kind;
    Vec3f scaleBuf;
};

s32 npcWaterSprayUpdate(struct NpcContext *, u16, void *);

static inline void spawnColoredWaterSprayInline(f32 *anchor, s16 type, f32 width, f32 endWidth, f32 height, f32 arcHeight, f32 duration,
                                                void *color) {
    struct UnkWaterSprayTemplate3 tmpl;

    if (gWaterSprayLoaded != 0) {
        tmpl.parent = 0xFFFF;
        tmpl.scaleBuf[1] = height;
        tmpl.kind = type;
        tmpl.pos = anchor;
        tmpl.scaleBuf[0] = width;
        tmpl.scaleBuf[2] = width;
        tmpl.scale = tmpl.scaleBuf;
        tmpl.arcHeight = arcHeight;
        tmpl.rate = 1.0f / duration;
        tmpl.spread = endWidth - width;
        tmpl.color = color;
        spawnNpcOfType(npcWaterSprayUpdate, &tmpl, 1, 15);
    }
}

s32 explosionEffectNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    struct UnkExplosionState *s = self->ctx;
    struct UnkExplosionArgs *args;
    struct UnkExplosionVis *vis;
    struct UnkCameraView *view;
    f32 dt;
    f32 angle;

    switch (msg) {
        case 1:
            args = arg;
            s->flags = 0x201;
            s->color0 = *args->color0;
            s->unk5A = 0;
            s->unk58 = 0;
            s->scaleX = args->scale;
            s->scaleY = args->scale;
            s->angle = 0.0f;
            *(struct UnkVec3Struct *)s->m[0] = *(struct UnkVec3Struct *)args->pos;
            s->frame = 0.0f;
            s->color1 = *args->color1;
            randomDirectionInCone(s->m[2], s->m[1], 0.0f, 50, 0, 0);
            s->m[2][0] = 1.0f - s->m[1][0];
            s->m[2][1] = 1.0f - s->m[1][1];
            s->m[2][2] = 1.0f - s->m[1][2];
            orthonormalizeFrame(s->m);
            *(struct UnkVec3Struct *)s->m[3] = *(struct UnkVec3Struct *)s->m[1];
            scaleVec3ByRandomRange(s->m[3], 0.8f, 3.5f);
            s->unk64 = 0.0f;
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            return 1;
        case 2:
            break;
        case 3: {
            Vec3f cross;
            Vec3f v = { 0.0f, -1.0f, 0.0f };

            dt = *(f32 *)arg;
            s->m[0][0] += s->m[3][0] * dt;
            s->m[0][1] += s->m[3][1] * dt;
            s->m[0][2] += s->m[3][2] * dt;
            s->m[3][1] += dt * 5.0f;
            vec3NormalizeInto(s->m[1], s->m[3]);
            angle = acosfApprox(vec3Dot(v, s->m[1])) * 57.29578f;
            view = &CAM_OBJ->view;
            v[0] = s->m[0][0] - view->eyeX;
            v[1] = s->m[0][1] - view->eyeY;
            v[2] = s->m[0][2] - view->eyeZ;
            vec3Cross(cross, v, s->m[1]);
            if (cross[1] >= 0.0f) {
                s->angle = -angle + 45.0f;
            } else {
                s->angle = angle + 45.0f;
            }
            if (s->m[3][1] > 0.0f) {
                s->frame += dt * 10.0f;
                if (s->frame > 5.0f) {
                    s->frame = 5.0f;
                }
            }
            angle = sampleTerrainHeightAtWorldXz(s->m[0][0], s->m[0][2], D_main_bss_80138058, 0);
            if (s->m[0][1] > angle) {
                v[0] = s->m[0][0];
                v[1] = angle - 0.2f;
                v[2] = s->m[0][2];
                spawnColoredWaterSprayInline(v, 3, 0.05f, 0.2f, 0.2f, 0.4f, 0.5f, &s->color1);
                destroyNpcSlotByIndex(self->slot);
            }
            break;
        }
        case 4:
            vis = arg;
            if (isSphereInViewFrustum(vis->view, 0, s->m[0], 1.0f, NULL)) {
                s->textureId = *(u16 *)(gParticleSprites + 0xC + (s32)s->frame * 2);
                s->relX = (s->m[0][0] - vis->originX) * 256.0f;
                s->relY = (s->m[0][1] - vis->originY) * 256.0f;
                s->relZ = (s->m[0][2] - vis->originZ) * 256.0f;
                s->node.next = vis->bucket->head;
                if (s->node.next != NULL) {
                    s->node.next->prev = &s->node;
                }
                s->node.prev = NULL;
                vis->bucket->head = &s->node;
            }
            break;
    }
    return 1;
}

struct UnkExplosionTemplate {
    f32 *pos;
    struct UnkColor4 *color0;
    struct UnkColor4 *color1;
    f32 scale;
    u16 unk10;
};


void triggerDistanceScaledExplosion(f32 *origin, f32 scale, f32 arg2 UNUSED, f32 arg3 UNUSED) {
    struct UnkExplosionTemplate tmpl;
    struct UnkColor4 color0 = { 0x80, 0x30, 0x30, 0xFF };
    struct UnkColor4 color1 = { 0x7C, 0x22, 0x06, 0xFF };
    Vec3f pos;
    Vec3f delta;
    struct UnkCameraView *view = &CAM_OBJ->view;
    f32 dist;
    s32 count;
    s32 i;

    delta[0] = origin[0] - view->eyeX;
    delta[1] = origin[1] - view->eyeY;
    delta[2] = origin[2] - view->eyeZ;
    dist = vec3Length(delta) / 2.5f;
    scale *= dist;
    if (dist > 0.0f) {
        count = 7.0f / dist;
    } else {
        count = 1;
    }
    if (count > 7) {
        count = 7;
    }
    pos[0] = origin[0];
    pos[2] = origin[2];
    pos[1] = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, 0);
    tmpl.pos = pos;
    tmpl.unk10 = 0xFFFF;
    tmpl.color0 = &color0;
    tmpl.color1 = &color1;
    for (i = 0; i < count; i++) {
        tmpl.scale = scale + ((rand() & 0x7F) - 64.0f) / 1280.0f;
        if (tmpl.scale <= 0.0f) {
            tmpl.scale = 0.001f;
        }
        spawnNpcOfType(explosionEffectNpcHandler, &tmpl, 1, 10);
    }
    spawnOrientedNpc(0x8002, pos, 0, &color0, 0.05f, 0.18f, 0.4f, 0.5f);
    spawnCameraConeSparkBurst(pos, 0.1f, 0.4f);
}

extern f32 gMissionElapsedTime;
extern f32 gWaterWaveAmplitudeWorld;
s32 npcWaterSprayUpdate(struct NpcContext *, u16, void *);

static inline void spawnWaterSprayInline(f32 *anchor, s16 type, f32 width, f32 endWidth, f32 height, f32 arcHeight, f32 duration) {
    struct UnkWaterSprayTemplate2 tmpl;

    if (gWaterSprayLoaded != 0) {
        tmpl.parent = 0xFFFF;
        tmpl.kind = type;
        tmpl.pos = anchor;
        tmpl.scaleBuf[0] = width;
        tmpl.scaleBuf[2] = width;
        tmpl.scaleBuf[1] = height;
        tmpl.scale = tmpl.scaleBuf;
        tmpl.arcHeight = arcHeight;
        tmpl.rate = 1.0f / duration;
        tmpl.spread = endWidth - width;
        spawnNpcOfType(npcWaterSprayUpdate, &tmpl, 1, 15);
    }
}

s32 triggerObjectDestructionEffects(f32 *hitPos, f32 *velocity, u16 shooter, s32 arg3 UNUSED) {
    Vec3f pos;
    s32 v = isTerrainCellBlockedAtWorldXz(hitPos[0], hitPos[2], D_main_bss_80138058);

    if (v == 0) {
        spawnSmokePuff(hitPos, 0.5f, (u8 *)gSmokeColorRamp);
        if (shooter == getPlayerNpcSlot(0)) {
            if (gGroundHitMarkerTime + 0.1f < gMissionElapsedTime) {
                gGroundHitMarkerTime = gMissionElapsedTime;
                spawnFadingShadowNpc(((struct UnkVec3Struct *)hitPos)->x, ((struct UnkVec3Struct *)hitPos)->z, 0.08f,
                                   0.08f, 12);
            }
            v = (s16)((s16)rand() % 100);
            if (v < 2) {
                pos[0] = velocity[0];
                pos[1] = -1.0f;
                pos[2] = velocity[2];
                spawnDebris1Npc(hitPos, pos, 20.0f, 0.5f, 0.1f);
            } else if (v < 10) {
                spawnDestructionEffectBurst(hitPos, 0xFFFF, 1.2f, 0.25f, 0.8f, 0.5f);
            }
            if (gCurrentLevel == 13 && hitPos[1] >= 10.0f) {
                triggerDistanceScaledExplosion(hitPos, 0.1f, 0.4f, 1.0f);
            }
        }
        return 0;
    }
    if (v == 1) {
        pos[0] = hitPos[0];
        pos[2] = hitPos[2];
        pos[1] = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, 0) - gWaterWaveAmplitudeWorld;
        if (gCurrentLevel != 13) {
            spawnDistanceScaledDebrisBurst(pos, 0.1f, 0.4f);
            spawnSmokePuff(pos, 0.5f, (u8 *)gSmokeColorRampAlt);
            spawnWaterSprayInline(pos, 1, 0.05f, 0.4f, 0.3f, 0.3f, 0.3f);
        } else if (shooter == getPlayerNpcSlot(0)) {
            triggerDistanceScaledExplosion(hitPos, 0.1f, 0.4f, 1.0f);
        }
        return 1;
    }
    return 0;
}

struct UnkLimbModel {
    u8 pad00[0x5C];
    Vec3f boundsMin;
    Vec3f boundsMax;
};

struct UnkLimbObject {
    struct UnkLimbModel *objectEntry;
    u8 pad04[0x24];
    Mat4x3 mtx;
};



static inline f32 len3Inline(f32 x, f32 y, f32 z) {
    return sqrtfAsm(x * x + y * y + z * z);
}

void getNpcModelExtentAndCenter(u16 npc, Vec3f outStride, Vec3f outAnchor) {
    Mat4x3 inv;
    Mat4x3 mtx;
    Vec3f a;
    Vec3f b;
    struct UnkLimbObject *obj = (struct UnkLimbObject *)getNpcContextByIndex(npc)->mesh;
    f32 (*m)[3] = obj->mtx;
    struct UnkLimbModel *model = obj->objectEntry;
    f32 *p0 = model->boundsMin;
    f32 *p1;

    transformVec3ByMat34(m, p0, a);
    p1 = model->boundsMax;
    transformVec3ByMat34(m, p1, b);
    outStride[0] = (p1[0] - p0[0]) * len3Inline(m[0][0], m[1][0], m[2][0]);
    outStride[1] = (p1[1] - p0[1]) * len3Inline(m[0][1], m[1][1], m[2][1]);
    outStride[2] = (p1[2] - p0[2]) * len3Inline(m[0][2], m[1][2], m[2][2]);
    if (outAnchor != NULL) {
        outAnchor[0] = a[0] + (b[0] - a[0]) * 0.5f;
        outAnchor[1] = a[1] + (b[1] - a[1]) * 0.5f;
        outAnchor[2] = a[2] + (b[2] - a[2]) * 0.5f;
        buildMat34FromFrame(mtx, getNpcFrame(npc), 1.0f);
        mat3x3InverseInto(inv, mtx);
        transformVec3ByMat34(inv, outAnchor, outAnchor);
    }
}

struct UnkParticleNode {
    struct UnkParticleNode *next;
    struct UnkParticleNode *prev;
    intptr_t parent;
    intptr_t firstChild;
    struct meshdef1 *mesh;
    f32 twoFloats0;
    f32 twoFloats1;
    Mat4x3 mtx;
}; // size 0x4C

struct UnkParentParticleState {
    Vec3f pos;
    f32 frame;
    struct UnkParticleNode node; /* 0x10 */
    struct meshdef1 mesh;        /* 0x5C */
    void *nextFacegroup;
    void *prevFacegroup;
    s16 relX;
    s16 relY;
    s16 relZ;
    u8 padC6[2];
    u16 flags;
    u16 textureId;
    u8 padCC[0xC];
    f32 scaleX;
    f32 scaleY;
    u8 padE0[4];
    struct UnkColor4 color; /* 0xE4 */
    f32 age;
    f32 alpha;
    f32 baseSize;
    f32 size;
    f32 sizeRate;
    f32 spread;
    Vec3f localOffset;
    u16 parent;
    u16 parentRef;
}; // size 0x110

struct UnkParentParticleArgs {
    f32 spread;
    f32 size;
    u16 parent;
};

struct UnkParentParticleVis {
    struct UnkParticleNode **head;
};

s32 randomParticleWithParentNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    struct UnkParentParticleState *s = self->ctx;
    struct UnkParentParticleArgs *args;
    struct UnkParentParticleVis *vis;
    struct meshdef1 *mesh;
    Mat4x3 mtx;
    u16 id;

    switch (msg) {
        case 1:
            args = arg;
            s = rs_malloc(sizeof(*s), 0);
            // needed to match: the do/while(0) keeps the &s->mesh addiu first (sched1 would sink it to its use)
            do {
                mesh = &s->mesh;
            } while (0);
            {
                // needed to match: the flag constant is loaded before the self->ctx store
                u32 meshFlags = 0x49000000;

                self->ctx = s;
                s->mesh.flags = meshFlags;
            }
            s->mesh.facegroup_pointer = (struct facegroup *)&s->nextFacegroup;
            s->node.firstChild = 0;
            s->node.parent = 0;
            s->node.prev = NULL;
            s->node.next = NULL;
            s->node.twoFloats0 = 0;
            s->node.mesh = mesh;
            s->mesh.sourceMesh = 0;
            s->mesh.prev_meshdef1_pointer = NULL;
            s->mesh.next_meshdef1_pointer = NULL;
            s->mesh.unk10 = 0;
            s->mesh.vertex_counts[1] = 0;
            s->mesh.vertex_counts[0] = 0;
            s->prevFacegroup = NULL;
            s->nextFacegroup = NULL;
            s->relZ = 0;
            s->relY = 0;
            s->relX = 0;
            s->flags = 0x300;
            s->flags |= rand() & 0x1C00;
            s->color.b = 0xFF;
            s->color.g = 0xFF;
            s->color.r = 0xFF;
            s->color.a = 0xFF;
            s->alpha = 255.0f;
            s->baseSize = args->size;
            s->size = (fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.00390625f) + 0.625f) * s->baseSize;
            s->sizeRate = s->size * 2.0f - s->size;
            s->scaleX = s->scaleY = s->size + 0.0001f;
            s->textureId = gIonExplosion2Textures[0];
            resetMeshFrameStamp(mesh);
            s->pos[0] = -100.0f;
            s->pos[1] = -100.0f;
            s->pos[2] = -100.0f;
            s->age = fabsfAsm(((rand() & 0x7F) - 64.0f) / 160.0f);
            s->frame = s->age * 16.0f;
            s->alpha = 255.0f - s->age * 255.0f * 2.0f;
            s->parent = args->parent;
            id = createNpcReference(0xFFFF, args->parent);
            s->parentRef = id;
            if (id == 0xFFFF) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            s->spread = args->spread;
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            pickNpcCameraFacingEffectPoint(s->parent, (s32)s->localOffset, s->spread);
            return 1;
        case 2:
            if (s->parentRef != 0xFFFF) {
                destroyNpcSlotChain(s->parentRef);
            }
            return 1;
        case 3:
            if (getNextNpcIndexInChain(s->parentRef) == 0xFFFF) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            s->age += *(f32 *)arg;
            s->frame = s->age * 16.0f;
            s->alpha = 255.0f - s->age * 255.0f * 2.0f;
            s->size +=s->sizeRate * *(f32 *)arg * 2.0f;
            s->scaleX = s->scaleY = s->baseSize;
            if (s->age <= 0.5f) {
                s->color.a = s->alpha;
            } else {
                s->alpha = 255.0f;
                s->age = 0.0f;
                s->frame = 0.0f;
                pickNpcCameraFacingEffectPoint(s->parent, (s32)s->localOffset, s->spread);
                s->size = (fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.00390625f) + 0.625f) * s->baseSize;
                s->sizeRate = s->size * 2.0f - s->size;
                s->scaleX = s->scaleY = s->size;
            }
            buildMat34FromFrame(mtx, getNpcFrame(s->parent), 1.0f);
            transformVec3ByMat34(mtx, s->localOffset, s->pos);
            return 1;
        case 4:
            vis = arg;
            buildTranslationMat34(s->node.mtx, s->pos[0], s->pos[1], s->pos[2]);
            s->textureId = gIonExplosion2Textures[(s32)s->frame % 8];
            if (isSphereInViewFrustum(vis->head, 0, s->pos, 1.0f, NULL)) {
                s->node.next = *vis->head;
                if (s->node.next != NULL) {
                    (*vis->head)->prev = &s->node;
                }
                *vis->head = &s->node;
                s->node.prev = NULL;
            }
            return 1;
    }
    return 1;
}


void buildRandomCameraFacingOrientation(f32 *outScaled, f32 *outDir, f32 scale, s32 range, s32 baseAngle, u8 mode) {
    Mat4x3 frame;
    Vec4f q0;
    Vec4f q1;
    Vec4f q2;
    Vec3f side;
    f32 len;

    extractFrameFromMat34(frame, (f32 (*)[3])&CAM_OBJ->view);
    if (mode == 0) {
        if (range == 0) {
            quatFromAxisAngle(q0, frame[2], baseAngle);
        } else {
            quatFromAxisAngle(q1, frame[2], baseAngle + (s16)rand() % range);
            quatFromAxisAngle(q2, frame[1], (s16)rand());
            quatMultiply(q2, q1, q0);
        }
        rotateVec3ByQuat(q0, frame[1], outDir);
    } else if (range == 0) {
        Vec3f up = { 0.0f, 1.0f, 0.0f };
        Vec3f fwd;

        vec3Cross(side, frame[2], frame[1]);
        vec3Cross(fwd, up, frame[1]);
        len = vec3Length(fwd);
        if (len > 0.00001f) {
            fwd[0] /= len;
            fwd[1] /= len;
            fwd[2] /= len;
            vec3Cross(up, frame[1], fwd);
            normalize_vector(up);
            quatFromAxisAngle(q0, frame[1], -asinfApprox(vec3Dot(side, up)) * 57.29578f);
            rotateVec3ByQuat(q0, frame[2], fwd);
        }
        vec3Cross(side, fwd, frame[1]);
        if (vec3Length(side) > 0.00001f) {
            quatFromAxisAngleSafe(q0, side, baseAngle);
            rotateVec3ByQuat(q0, fwd, outDir);
        }
    } else {
        quatFromAxisAngle(q1, frame[1], baseAngle + (s16)rand() % range);
        quatFromAxisAngle(q2, frame[2], (s16)rand());
        quatMultiply(q2, q1, q0);
        rotateVec3ByQuat(q0, frame[2], outDir);
    }
    if (outScaled != NULL) {
        outScaled[0] = outDir[0] * scale;
        outScaled[1] = outDir[1] * scale;
        outScaled[2] = outDir[2] * scale;
    }
}

struct UnkDebrisTemplate {
    Vec3f pos;
    f32 radius;
    s16 flags;
    s32 frames;
    u8 frameStart;
    u8 frameEnd;
    f32 rate;
};

extern s32 gLightsPalette;

void spawnScaledOrientedEffectTriple(f32 *pos, f32 scale) {
    struct UnkColor4 color = { 0xE7, 0xFA, 0xFF, 0xFF };
    struct UnkDebrisTemplate tmpl;
    f32 y;

    spawnOrientedNpc(3, pos, 0, &color, scale * 0.1f, scale * 0.7f, scale * 0.7f, scale * 0.37f);
    spawnOrientedNpc(1, pos, 0, &color, scale * 0.15f, scale * 1.5f, scale * 0.5f, scale * 0.7f);
    y = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, 0) - 2.0f;
    if (y < pos[1]) {
        tmpl.pos[0] = pos[0];
        tmpl.pos[1] = y;
        tmpl.pos[2] = pos[2];
        tmpl.frames = gLightsPalette;
        tmpl.radius = 4.0f;
        tmpl.frameStart = 0x30;
        tmpl.frameEnd = 0x40;
        tmpl.flags = 0x300;
        tmpl.rate = 30.0f;
        spawnNpcOfType(terrainPointLightNpcHandler, &tmpl, 2, 15);
    }
}

struct UnkHeavyBurstState {
    struct UnkHeavyBurstState *next;
    struct UnkHeavyBurstState *prev;
    s16 relX;
    s16 relY;
    s16 relZ;
    u8 pad0E[2];
    u16 flags;
    u16 textureId;
    u8 pad14[8];
    s32 unk1C;
    f32 scaleX;
    f32 scaleY;
    s16 unk28;
    s16 unk2A;
    struct UnkColor4 color;
    Vec3f pos;
    f32 startScale;
    f32 rate;
    f32 growth;
    f32 growthX;
    f32 growthY;
    f32 pullToCamera;
    f32 scaleRange;
    f32 targetScaleX;
    f32 targetScaleY;
    f32 progress;
    f32 fadeStart;
};

struct UnkHeavyBurstArgs {
    f32 *pos;
    f32 startScale;
    f32 endScale;
    f32 rate;
    f32 growth;
    f32 growthX;
    f32 growthY;
    f32 pullToCamera;
    f32 fadeStart;
};

struct UnkHeavyBurstList {
    u8 pad00[offsetof(struct meshdef1, facegroup_pointer)];
    struct UnkHeavyBurstState *head;
};

struct UnkHeavyBurstVis {
    void *view;
    void *pad04[5];
    f32 originX;
    f32 originY;
    f32 originZ;
    u8 pad24[0x24];
    struct UnkHeavyBurstList *bucket;
};

f32 cosf(f32);

s32 heavyRandomBurstNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    struct UnkHeavyBurstState *s = self->ctx;
    struct UnkHeavyBurstArgs *args;
    struct UnkHeavyBurstVis *vis;
    struct UnkCameraView *view;
    Vec3f d;
    f32 dt;
    f32 scale UNUSED;

    switch (msg) {
        case 1:
            args = arg;
            s->flags = 0x301;
            s->color.r = 0xFF;
            s->color.g = 0xFF;
            s->color.b = 0xFF;
            s->color.a = 0xFF;
            s->relZ = 0;
            s->relY = 0;
            s->relX = 0;
            s->unk2A = 0;
            s->unk28 = 0;
            s->unk1C = 0;
            s->startScale = args->startScale;
            s->growth = args->growth;
            s->textureId = *(u16 *)(gParticleSprites + 0x20);
            s->scaleX = 0.001f;
            s->scaleY = 0.001f;
            *(struct UnkVec3Struct *)s->pos = *(struct UnkVec3Struct *)args->pos;
            s->progress = 0.0f;
            s->rate = args->rate;
            s->targetScaleX = 1.0f;
            s->targetScaleY = 1.0f;
            s->scaleRange = args->endScale - args->startScale;
            s->pullToCamera = args->pullToCamera;
            s->growthX = args->growthX;
            s->growthY = args->growthY;
            s->fadeStart = args->fadeStart;
            if (s->fadeStart == 0.0f) {
                s->fadeStart = 0.033333335f;
            }
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            return 1;
        case 2:
            break;
        case 3:
            dt = *(f32 *)arg;
            s->progress += s->rate * dt;
            if (s->progress < 1.0f) {
                s->targetScaleX = s->startScale + (1.0f - cosf(s->progress * 3.1415927f * 0.5f)) * s->scaleRange * (s->growth * 3.0f) *
                                          s->growthX;
                s->targetScaleY = s->startScale + (1.0f - cosf(s->progress * 3.1415927f * 0.5f)) * s->scaleRange * (s->growth * 0.25f) *
                                          s->growthY;
                s->scaleX = s->targetScaleX;
                if (s->scaleX < 0.001f) {
                    s->scaleX = 0.001f;
                }
                s->scaleY = s->targetScaleY;
                if (s->scaleY < 0.001f) {
                    s->scaleY = 0.001f;
                }
                if (s->progress > s->fadeStart) {
                    s->color.a = (1.0f - s->progress) * (1.0f / s->fadeStart) * 255.0f;
                }
                if (s->pullToCamera > 0.0f) {
                    view = &CAM_OBJ->view;
                    d[0] = view->eyeX - s->pos[0];
                    d[1] = view->eyeY - s->pos[1];
                    d[2] = view->eyeZ - s->pos[2];
                    s->pos[0] += d[0] * s->pullToCamera * dt;
                    s->pos[1] += d[1] * s->pullToCamera * dt;
                    s->pos[2] += d[2] * s->pullToCamera * dt;
                }
            } else {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            break;
        case 4:
            vis = arg;
            // needed to match: a no-op branch here stops cse-skip-blocks from folding vis back into arg.
            // It is not a NULL check and emits no code: the original dereferences arg unconditionally for
            // msg 4, and so does this C.
            if (vis == NULL) {
                vis = NULL;
            }
            if (isSphereInViewFrustum(vis->view, 0, s->pos, (s->targetScaleY < s->targetScaleX) ? s->targetScaleX : s->targetScaleY,
                                                 NULL)) {
                s->relX = (s->pos[0] - vis->originX) * 256.0f;
                s->relY = (s->pos[1] - vis->originY) * 256.0f;
                s->relZ = (s->pos[2] - vis->originZ) * 256.0f;
                s->next = vis->bucket->head;
                if (s->next != NULL) {
                    s->next->prev = s;
                }
                s->prev = NULL;
                ((struct UnkHeavyBurstVis *)arg)->bucket->head = s;
            }
            break;
    }
    return 1;
}

void buildNpcAnchoredCameraEffectTransform(u16 npc, void *outPos, s32 outLocal, f32 spread) {
    Vec3f d;
    Vec3f c;
    Vec3f anchor;
    Mat4x3 mtx;
    struct UnkCameraObject *cam = CAM_OBJ;
    f32 (*m)[3] = getNpcFrame(npc);
    f32 len; // needed to match: also holds the first dot product
    f32 dotB;
    f32 dotC;

    d[0] = m[0][0] - cam->view.eyeX;
    d[1] = m[0][1] - cam->view.eyeY;
    d[2] = m[0][2] - cam->view.eyeZ;
    len = vec3Length(d);
    if (len == 0.0f) {
        *(struct UnkVec3Struct *)outPos = *(struct UnkVec3Struct *)m[0];
        return;
    }
    d[0] /= len;
    d[1] /= len;
    d[2] /= len;
    len = vec3Dot(m[1], d);
    dotB = vec3Dot(m[2], d);
    vec3Cross(c, m[2], m[1]);
    dotC = vec3Dot(c, d);
    getNpcModelExtentAndCenter(npc, d, anchor);
    switch ((s16)((s16)rand() % 3)) {
        case 0:
            c[0] = ((rand() & 0x7F) - 64.0f) / (64.0f / (d[0] * 0.5f * spread));
            c[1] = ((rand() & 0x7F) - 64.0f) / (64.0f / (d[1] * 0.5f * spread));
            if (len >= 0.0f) {
                c[2] = d[2] * -0.5f * spread;
            } else {
                c[2] = d[2] * 0.5f * spread;
            }
            break;
        case 1:
            c[0] = ((rand() & 0x7F) - 64.0f) / (64.0f / (d[0] * 0.5f * spread));
            if (dotB >= 0.0f) {
                c[1] = d[1] * -0.5f * spread;
            } else {
                c[1] = d[1] * 0.5f * spread;
            }
            c[2] = ((rand() & 0x7F) - 64.0f) / (64.0f / (d[2] * 0.5f * spread));
            break;
        case 2:
            if (dotC >= 0.0f) {
                c[0] = d[0] * -0.5f * spread;
            } else {
                c[0] = d[0] * 0.5f * spread;
            }
            c[1] = ((rand() & 0x7F) - 64.0f) / (64.0f / (d[1] * 0.5f * spread));
            c[2] = ((rand() & 0x7F) - 64.0f) / (64.0f / (d[2] * 0.5f * spread));
            break;
    }
    c[0] = anchor[0] + c[0];
    c[1] = anchor[1] + c[1];
    c[2] = anchor[2] + c[2];
    if (outLocal != 0) {
        *(struct UnkVec3Struct *)outLocal = *(struct UnkVec3Struct *)c;
    }
    buildMat34FromFrame(mtx, m, 1.0f);
    transformVec3ByMat34(mtx, c, outPos);
}


void computeWalkerLimbStrideTargets(u16 npc, Vec3f outBase, Vec3f outEdgeA, Vec3f outEdgeB, f32 scale) {
    Vec3f stride;
    Vec3f anchor;
    Vec3f tmp;
    Mat4x3 mtx;

    buildMat34FromFrame(mtx, getNpcFrame(npc), 1.0f);
    getNpcModelExtentAndCenter(npc, stride, anchor);
    tmp[0] = anchor[0] - stride[0] * 0.5f * scale;
    tmp[1] = anchor[1] + stride[1] * 0.5f * scale;
    tmp[2] = anchor[2] - stride[2] * 0.5f * scale;
    transformVec3ByMat34(mtx, tmp, outBase);
    tmp[0] = anchor[0] + stride[0] * 0.5f * scale;
    tmp[1] = anchor[1] + stride[1] * 0.5f * scale;
    tmp[2] = anchor[2] - stride[2] * 0.5f * scale;
    transformVec3ByMat34(mtx, tmp, tmp);
    outEdgeA[0] = tmp[0] - outBase[0];
    outEdgeA[1] = tmp[1] - outBase[1];
    outEdgeA[2] = tmp[2] - outBase[2];
    tmp[0] = anchor[0] - stride[0] * 0.5f * scale;
    tmp[1] = anchor[1] + stride[1] * 0.5f * scale;
    tmp[2] = anchor[2] + stride[2] * 0.5f * scale;
    transformVec3ByMat34(mtx, tmp, tmp);
    outEdgeB[0] = tmp[0] - outBase[0];
    outEdgeB[1] = tmp[1] - outBase[1];
    outEdgeB[2] = tmp[2] - outBase[2];
}

struct UnkMotionNpc {
    u8 pad00[4];
    u16 kind;
    u8 pad06[2];
    f32 *motion;
};

extern u32 gMissionMode;

static inline void extrapolateInline(f32 *src, s32 unused UNUSED, struct UnkVec3Struct *dst, f32 t) {
    dst->x = src[0] - src[3] * t;
    dst->y = src[1] - src[4] * t;
    dst->z = src[2] - src[5] * t;
}

void spawnNpcHitImpactEffects(void *msg) {
    struct UnkMotionNpc *hit = msg;
    Vec3f pos;
    Vec3f unusedTmp UNUSED; // needed to match: unused local, gives the 0x40 frame
    f32 *src = hit->motion;
    f32 scale;

    if (src != NULL) {
        if (gMissionMode == 0) {
            extrapolateInline(src, 0, (struct UnkVec3Struct *)pos, 0.2f);
        } else {
            *(struct UnkVec3Struct *)pos = *(struct UnkVec3Struct *)src;
        }
        switch (hit->kind) {
            case 8:
            case 9:
                break;
            case 12:
                spawnRandomScaleColoredEffectFromCaller(pos, 0.4f, 0.8f, 0);
                break;
            case 10:
            case 11:
            case 13:
            case 14:
                spawnExplosionSprite(pos, 0.6f);
                break;
            default:
                scale = 0.2f;
                spawnCameraConeSparkBurst(pos, 0.05f, scale);
                spawnExplosionSprite(pos, scale);
                break;
        }
    }
}

INCLUDE_RODATA("asm/nonmatchings/main/explosion_effects", gSullustBurstColor);

INCLUDE_RODATA("asm/nonmatchings/main/explosion_effects", gSullustSplashColor);

struct UnkGeneratorDatEntry {
    struct dat_item_header header;
    Vec3f pos; /* 0x10 */
};

extern struct UnkColor4 gSullustBurstColor;
extern struct UnkColor4 gSullustSplashColor;

static inline f32 distanceFromCameraToPointInline(Vec3f point) {
    Vec3f delta;
    struct UnkCameraView *view = &CAM_OBJ->view;

    delta[0] = point[0] - view->eyeX;
    delta[1] = point[1] - view->eyeY;
    delta[2] = point[2] - view->eyeZ;
    return vec3Length(delta);
}

void updateSullustAmbientBursts(void) {
    Vec3f d;
    Vec3f cam;
    Vec3f fwd;
    Vec3f dir;
    u8 idx[16];
    struct UnkExplosionTemplate tmpl;
    struct UnkColor4 color0;
    struct UnkColor4 color1;
    Vec3f ep;
    Vec3f tpos;
    struct UnkCameraView *view;
    struct UnkGeneratorDatEntry *obj;
    f32 distSq;
    f32 dist;
    f32 len;
    f32 scale;
    f32 a;
    s32 i;
    s32 count;
    s32 found;
    u8 more;

    if (gCurrentLevel == 13 && gMissionElapsedTime > gNextSullustBurstTime) {
        view = &CAM_OBJ->view;
        cam[0] = view->eyeX;
        cam[1] = view->eyeY;
        cam[2] = view->eyeZ;
        fwd[0] = view->fwdX;
        fwd[1] = view->fwdY;
        fwd[2] = view->fwdZ;
        i = 0;
        found = 0;
        more = 1;
        while (more) {
            if ((u32)i >= gLevelDat.file->type2_count) {
                break;
            }
            obj = (struct UnkGeneratorDatEntry *)RS64_DAT_ITEM(gLevelDat.file->type2_ptrs, i);
            d[0] = obj->pos[0] - cam[0];
            d[1] = obj->pos[1] - cam[1];
            d[2] = obj->pos[2] - cam[2];
            distSq = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (distSq < 900.0f) {
                dist = sqrtfAsm(distSq);
                if (dist > 0.0f && vec3Dot(fwd, d) / dist >= 0.0f) {
                    idx[found] = i;
                    found++;
                }
            }
            i++;
        }
        if (found != 0) {
            color0 = gSullustBurstColor;
            color1 = gSullustSplashColor;
            obj = (struct UnkGeneratorDatEntry *)RS64_DAT_ITEM(gLevelDat.file->type2_ptrs, idx[(s16)rand() % found]);
            scale = 0.2f;
            len = distanceFromCameraToPointInline(obj->pos);
            if (len > 4.0f) {
                len = 4.0f;
            }
            len /= 2.5f;
            scale = len * scale;
            if (len > 0.0f) {
                count = 12.0f / len;
            } else {
                count = 1;
            }
            if (count > 7) {
                count = 12;
            }
            ep[0] = obj->pos[0];
            ep[2] = obj->pos[2];
            ep[1] = sampleTerrainHeightAtWorldXz(ep[0], ep[2], D_main_bss_80138058, 0);
            tmpl.unk10 = 0xFFFF;
            tmpl.color0 = &color0;
            tmpl.color1 = &color1;
            tmpl.pos = tpos;
            tpos[1] = ep[1];
            for (i = 0; i < count; i++) {
                // needed to match: the do/while(0) splits cse1's block, so 64.0f/106.67f are loaded twice
                // at loop time; the larger loop keeps loop.c from hoisting the 0.001f below
                do {
                    tpos[0] = ep[0] + ((rand() & 0x7F) - 64.0f) / 106.666664f;
                } while (0);
                tpos[2] = ep[2] + ((rand() & 0x7F) - 64.0f) / 106.666664f;
                tmpl.scale = scale + ((rand() & 0x7F) - 64.0f) / 640.0f;
                if (tmpl.scale <= 0.0f) {
                    tmpl.scale = 0.001f;
                }
                spawnNpcOfType(explosionEffectNpcHandler, &tmpl, 1, 10);
            }
            spawnOrientedNpc(0x8002, ep, NULL, &color0, 0.4f, 1.3f, 0.4f, 0.5f);
            ep[1] -= 0.3f;
            spawnCameraConeSparkBurst(ep, 0.2f, 0.4f);
            spawnSmokePuff(ep, 2.5f, (u8 *)gSmokeColorRampAlt);
            if (rand() & 3) {
                randomDirectionInCone(fwd, dir, 0.6f, 40, 0, 0);
                ep[0] += fwd[0];
                ep[1] += fwd[1];
                ep[2] += fwd[2];
                scaleVec3ByRandomRange(dir, 0.5f, 1.5f);
                a = -(((rand() & 0x7F) - 64.0f) * 0.015625f + 3.0f);
                spawnDebris1Npc(ep, dir, 10.0f, a, ((rand() & 0x7F) - 64.0f) / 320.0f + 0.8f);
            }
            fwd[0] = fwd[1] = fwd[2] = 0.0f;
            sndAddEmitter(0, (struct SndFVector *)ep, (struct SndFVector *)fwd, 18.0f, 0.5f, 0, 125, 90, 20);
            gNextSullustBurstTime = gMissionElapsedTime +
                                  (fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.015625f) + 0.5f) / ((f32)found / 3.0f);
        } else {
            gNextSullustBurstTime = gMissionElapsedTime;
        }
    }
}

u16 spawnDirectionalDebrisBurstAnchored(u16 parent, f32 *pos, void *offset, f32 size, f32 fallSpeed, void *palette) {
    struct UnkBurstVariantTemplate tmpl;
    u16 idx;
    f32 startSize;
    f32 endSize;

    tmpl.cullRadius = 5.0f;
    tmpl.pos = *(struct UnkVec3Struct *)pos;
    tmpl.velY = -fallSpeed;
    tmpl.velX = 0.0f;
    tmpl.velZ = 0.0f;
    tmpl.speedJitter = 0.0f;
    tmpl.spreadAxisAX = 0.0f;
    tmpl.spreadAxisAY = 0.0f;
    tmpl.spreadAxisAZ = 1.0f;
    tmpl.spreadAxisBX = 1.0f;
    tmpl.spreadAxisBY = 0.0f;
    tmpl.spreadAxisBZ = 0.0f;
    tmpl.posSpread = 0.025f;
    tmpl.spreadAngleA = 30;
    tmpl.spreadAngleB = 30;
    tmpl.spawnRate = 10.0f;
    tmpl.spawnRateJitter = 0.0f;
    tmpl.spawnRateDecay = 0.0f;
    tmpl.lifetime = 0.5f;
    tmpl.lifetimeJitter = 0.0f;
    tmpl.drag = 0.05f;
    tmpl.unk58 = 1.0f;
    tmpl.unk5C = 0.0f;
    tmpl.sprites = (u32)(uintptr_t)(gParticleSprites + 0x1C);
    tmpl.spriteCount = 1;
    startSize = size * 0.5f;
    endSize = size * 3.0f * 0.5f;
    if (palette == 0) {
        u8 *ramp;

        if (gCurrentLevel == 4) {
            ramp = gParticlePalette + 0xC0;
        } else {
            ramp = gParticlePalette + 0x80;
        }
        tmpl.palette = (u32)(uintptr_t)(ramp);
        tmpl.paletteCount = 0x10;
    } else {
        tmpl.palette = (u32)(uintptr_t)palette; /* palette is an effect table pointer passed as s32 */
        tmpl.paletteCount = 0x10;
    }
    tmpl.startSize = (u32)(startSize * 256.0f + 1.0f);
    tmpl.endSize = (u32)(endSize * 256.0f + 1.0f);
    tmpl.particleCount = 5;
    tmpl.meshFlags = 0x09000000;
    tmpl.flags = 3;
    idx = spawnParticleEmitter(&tmpl);
    addEmitterForceField(idx, &gDebrisBurstForceField);
    attachEmitterToNpc(idx, parent, (struct UnkTargetVec3Words *)offset, 0);
    return idx;
}

struct UnkTrailSource {
    u8 pad00[0x24];
    Vec3f velocity;
};

struct UnkTrailTemplate {
    struct UnkTrailSource *source;
    void *offset;
    void *color;
    void *palette;
    f32 halfWidth;
    f32 length;
    f32 roll;
    f32 yaw;
    f32 rate;
    f32 size;
    f32 fallSpeed;
    s16 parent;
};

struct UnkMat43Copy {
    Mat4x3 m;
};

struct Vec4Struct {
    f32 x, y, z, w;
};

struct UnkWakeState {
    Mat4x3 m0;
    Mat4x3 m1;
    Vec3f unk60;
    Vec3f unk6C;
    struct MeshInstance *mesh0;
    struct MeshInstance *mesh1;
    Vec3f scale;
    f32 growX;
    f32 growY;
    f32 growZ;
    struct rgba color;
    f32 radius;
    f32 rate;
    f32 progress;
};

s32 npcWakeUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct UnkWakeState *s = self->ctx;
    struct UnkTrailTemplate *args;
    Vec3f side;
    Vec3f pos;
    Vec4f q0;
    Vec4f q1;
    Vec4f q2;
    u8 *color UNUSED;
    f32 r;
    f32 dt;

    switch (msg) {
        case 1:
            args = arg;
            s->mesh0 = instantiateNamedMeshInstance("wake");
            setMeshInstanceFlags(s->mesh0, NULL, 0x09010000, 0);
            s->mesh1 = instantiateNamedMeshInstance("wake");
            setMeshInstanceFlags(s->mesh1, NULL, 0x09010000, 0);
            *(struct UnkMat43Copy *)s->m0 = *(struct UnkMat43Copy *)args->source;
            vec3Cross(side, s->m0[2], s->m0[1]);
            r = ((rand() & 0x7F) - 64.0f) / (64.0f / args->halfWidth);
            pos[0] = s->m0[0][0] + side[0] * r;
            pos[1] = s->m0[0][1] + side[1] * r;
            pos[2] = s->m0[0][2] + side[2] * r;
            spawnDirectionalDebrisBurstAnchored(args->parent, pos, args->offset, args->size, args->fallSpeed,
                                                args->palette);
            *(struct UnkVec3Struct *)s->unk60 = *(struct UnkVec3Struct *)s->m0[1];
            *(struct UnkVec3Struct *)s->unk6C = *(struct UnkVec3Struct *)s->m0[2];
            s->m0[0][0] -= side[0] * args->halfWidth;
            s->m0[0][1] -= side[1] * args->halfWidth;
            s->m0[0][2] -= side[2] * args->halfWidth;
            quatFromAxisAngle(q0, side, 5.0f);
            quatFromAxisAngle(q1, s->m0[1], args->yaw);
            quatMultiply(q0, q1, q2);
            *(struct Vec4Struct *)q1 = *(struct Vec4Struct *)q2;
            quatFromAxisAngle(q2, s->m0[2], args->roll);
            quatMultiply(q1, q2, q0);
            rotateVec3ByQuat(q0, s->m0[1], s->m0[1]);
            rotateVec3ByQuat(q0, s->m0[2], s->m0[2]);
            *(struct UnkMat43Copy *)s->m1 = *(struct UnkMat43Copy *)args->source;
            s->m1[0][0] += side[0] * args->halfWidth;
            s->m1[0][1] += side[1] * args->halfWidth;
            s->m1[0][2] += side[2] * args->halfWidth;
            quatFromAxisAngle(q0, side, 5.0f);
            quatFromAxisAngle(q1, s->m1[1], -args->yaw);
            quatMultiply(q0, q1, q2);
            *(struct Vec4Struct *)q1 = *(struct Vec4Struct *)q2;
            quatFromAxisAngle(q2, s->m1[2], -args->roll);
            quatMultiply(q1, q2, q0);
            rotateVec3ByQuat(q0, s->m1[1], s->m1[1]);
            rotateVec3ByQuat(q0, s->m1[2], s->m1[2]);
            s->color.r = ((u8 *)args->color)[0];
            s->color.g = ((u8 *)args->color)[1];
            s->color.b = ((u8 *)args->color)[2];
            s->color.a = 0xFF;
            applyRgbaTintToMeshVertices(s->mesh0, &s->color);
            applyRgbaTintToMeshVertices(s->mesh1, &s->color);
            s->radius = s->mesh0->object_entry->afloat_list[2];
            s->scale[0] = 0.2f;
            s->scale[1] = 0.2f;
            s->scale[2] = args->length * 0.2f;
            s->growX = 0.2f;
            s->growY = 0.2f;
            s->growZ = args->length * 0.4f;
            s->progress = 0.0f;
            s->rate = args->rate;
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            return 1;
        case 2:
            releaseMeshInstance(s->mesh0);
            releaseMeshInstance(s->mesh1);
            return 1;
        case 3:
            dt = *(f32 *)arg;
            s->progress += dt * s->rate;
            if (s->progress < 1.0f) {
                s->color.a = 255.0f - s->progress * 255.0f;
                applyRgbaTintToMeshVertices(s->mesh0, &s->color);
                applyRgbaTintToMeshVertices(s->mesh1, &s->color);
                s->scale[0] += s->growX * dt * s->rate;
                s->scale[1] += s->growY * dt * s->rate;
                s->scale[2] += s->growZ * dt * s->rate;
                s->m0[0][1] += dt * 0.2f;
                s->m1[0][1] += dt * 0.2f;
            } else {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            break;
        case 4:
            buildMat34FromFrameScaled3(s->mesh0->meshdef0[0].mtx, s->m0, s->scale);
            submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)arg, s->mesh0, s->m0[0], s->radius);
            buildMat34FromFrameScaled3(s->mesh1->meshdef0[0].mtx, s->m1, s->scale);
            submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)arg, s->mesh1, s->m1[0], s->radius);
            break;
    }
    return 1;
}

INCLUDE_RODATA("asm/nonmatchings/main/explosion_effects", gSullustWakeBurstColor);

u8 gWhiteWakeColor[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
u32 D_main_800A0D74[3] = { 0x3C01800F, 0x00220821, 0x8C2344C0 };
s32 npcWakeUpdate(struct NpcContext *, u16, void *);
extern struct UnkColor4 gSullustSplashColor;
extern struct UnkColor4 gSullustWakeBurstColor;

void spawnGatedDistanceEffectPair(u16 parent, struct UnkTrailSource *source, f32 width, f32 roll, f32 yaw, f32 length,
                                  f32 duration, void *offset, f32 size) {
    struct UnkTrailTemplate tmpl;
    struct UnkExplosionTemplate etmpl;
    struct UnkColor4 color0;
    struct UnkColor4 color1;
    Vec3f pos;
    Vec3f delta;
    struct UnkCameraView *view;
    f32 dist;
    f32 scale;
    s32 count;
    s32 i;

    if (gWaterSprayLoaded != 0 && !(gMissionElapsedTime < gNextCraftWakeTime)) {
        gNextCraftWakeTime = gMissionElapsedTime + 0.13333334f;
        if (length > 0.0f && vec3Length(source->velocity) > 0.0f) {
            if (isTerrainCellBlockedAtWorldXz(((f32 *)source)[0], ((f32 *)source)[2], D_main_bss_80138058) == 0) {
                tmpl.color = tmpl.palette = (u8 *)gSmokeColorRamp;
            } else {
                tmpl.color = gWhiteWakeColor;
                tmpl.palette = 0;
            }
            tmpl.source = source;
            tmpl.length = length;
            tmpl.roll = roll;
            tmpl.parent = parent;
            tmpl.yaw = yaw;
            tmpl.offset = offset;
            tmpl.halfWidth = width * 0.5f;
            tmpl.rate = 1.0f / duration;
            tmpl.size = size;
            tmpl.fallSpeed = 0.3f;
            spawnNpcOfType(npcWakeUpdate, &tmpl, 2, 15);
        }
        if (gCurrentLevel == 13) {
            color0 = gSullustWakeBurstColor;
            view = &CAM_OBJ->view;
            color1 = gSullustSplashColor;
            delta[0] = ((f32 *)source)[0] - view->eyeX;
            delta[1] = ((f32 *)source)[1] - view->eyeY;
            delta[2] = ((f32 *)source)[2] - view->eyeZ;
            dist = vec3Length(delta) / 2.5f;
            scale = dist * 0.05f;
            if (dist > 0.0f) {
                count = 7.0f / dist;
            } else {
                count = 1;
            }
            if (count > 7) {
                count = 7;
            }
            pos[0] = ((f32 *)source)[0];
            pos[2] = ((f32 *)source)[2];
            pos[1] = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, 0);
            etmpl.pos = pos;
            etmpl.unk10 = 0xFFFF;
            etmpl.color0 = &color0;
            etmpl.color1 = &color1;
            for (i = 0; i < count; i++) {
                etmpl.scale = scale + ((rand() & 0x7F) - 64.0f) / 1280.0f;
                if (etmpl.scale <= 0.0f) {
                    etmpl.scale = 0.001f;
                }
                spawnNpcOfType(explosionEffectNpcHandler, &etmpl, 1, 10);
            }
            spawnCameraConeSparkBurst(pos, 0.1f, 0.5f);
        }
    }
}

struct UnkParentParticleTemplate {
    f32 spread;
    f32 size;
    s16 parent;
    u8 pad0A[6];
};

s32 randomParticleWithParentNpcHandler(struct NpcContext *, u16, void *);

void spawnRandomParticleWithParent(void *pos, u16 parent, f32 size, u8 withParticle) {
    struct UnkParentParticleTemplate tmpl;

    if (pos != NULL) {
        spawnRandomScaleColoredEffectFromCaller(pos, size, size + size, 0);
    }
    if (withParticle != 0) {
        tmpl.spread = 0.6f;
        tmpl.parent = parent;
        tmpl.size = size;
        spawnNpcOfType(randomParticleWithParentNpcHandler, &tmpl, 4, 10);
    }
}

f32 distanceFromCameraToPoint(Vec3f point) {
    Vec3f delta;
    struct UnkCameraView *view = &CAM_OBJ->view;

    delta[0] = point[0] - view->eyeX;
    delta[1] = point[1] - view->eyeY;
    delta[2] = point[2] - view->eyeZ;
    return vec3Length(delta);
}

struct UnkBurstTemplate {
    void *pos;
    f32 startScale;
    f32 endScale;
    f32 rate;
    f32 growth;
    f32 growthX;
    f32 growthY;
    f32 pullToCamera;
    f32 fadeStart;
    s16 unk24;
};


static inline u16 spawnEffectNpcWithRampedScaleInline(void *pos, s16 arg1, f32 startScale, f32 endScale, f32 growth, f32 growthX,
                                                      f32 growthY, f32 pullToCamera, f32 fadeStart, f32 duration) {
    struct UnkBurstTemplate tmpl;

    tmpl.pos = pos;
    tmpl.rate = 1.0f;
    if (duration > 0.0f) {
        tmpl.rate = 1.0f / duration;
    }
    tmpl.startScale = startScale;
    tmpl.endScale = endScale;
    tmpl.growth = growth;
    tmpl.growthX = growthX;
    tmpl.growthY = growthY;
    tmpl.pullToCamera = pullToCamera;
    tmpl.fadeStart = fadeStart;
    tmpl.unk24 = arg1;
    return spawnNpcOfType(heavyRandomBurstNpcHandler, &tmpl, 1, 100);
}

u16 spawnEffectNpcWithRampedScale(void *pos, u16 arg1, f32 startScale, f32 endScale, f32 duration) {
    return spawnEffectNpcWithRampedScaleInline(pos, arg1, startScale, endScale, 1.3333334f, 1.0f, 1.0f, 3.0f, 0.5f, duration);
}

u16 spawnEffectNpcWithRampedScaleExt(void *pos, u16 arg1, f32 startScale, f32 endScale, f32 growth, f32 growthX, f32 growthY,
                                     f32 pullToCamera, f32 fadeStart, f32 duration) {
    return spawnEffectNpcWithRampedScaleInline(pos, arg1, startScale, endScale, growth, growthX, growthY, pullToCamera, fadeStart, duration);
}

void vec3ExtrapolateFirstOrder(f32 *motion, s32 unused UNUSED, f32 *out, f32 t) {
    out[0] = motion[0] - motion[3] * t;
    out[1] = motion[1] - motion[4] * t;
    out[2] = motion[2] - motion[5] * t;
}


void buildNpcAnchoredCameraEffectTransformWrapper(u16 npc, void *outPos, f32 spread) {
    buildNpcAnchoredCameraEffectTransform(npc, outPos, 0, spread);
}

struct UnkWaterSprayTemplate {
    f32 *scale;
    f32 *pos;
    struct rgba *color;
    f32 spread;
    f32 rate;
    f32 unk14;
    f32 arcHeight;
    u16 parent;
    u8 unk1E;
    u8 kind;
};

_Static_assert(offsetof(struct UnkWaterSprayTemplate, parent) == offsetof(struct UnkWaterSprayArgs, parent), "spray template parent");
_Static_assert(offsetof(struct UnkWaterSprayTemplate, kind) == offsetof(struct UnkWaterSprayArgs, kind), "spray template kind");
_Static_assert(offsetof(struct UnkWaterSprayTemplate2, parent) == offsetof(struct UnkWaterSprayArgs, parent), "spray template parent");
_Static_assert(offsetof(struct UnkWaterSprayTemplate2, kind) == offsetof(struct UnkWaterSprayArgs, kind), "spray template kind");
_Static_assert(offsetof(struct UnkWaterSprayTemplate2, arcHeight) == offsetof(struct UnkWaterSprayArgs, arcHeight), "spray template arc");

s32 npcWaterSprayUpdate(struct NpcContext *, u16, void *);

u16 spawnWaterSprayNpc(u16 parent, f32 *scale) {
    struct UnkWaterSprayTemplate tmpl;
    s32 ret;

    if (gWaterSprayLoaded == 0) {
        ret = 0xFFFF;
    } else {
        tmpl.parent = parent;
        tmpl.scale = scale;
        tmpl.kind = 0;
        ret = spawnNpcOfType(npcWaterSprayUpdate, &tmpl, 1, getNpcContextByIndex(parent)->priority + 1);
    }
    return ret;
}


extern f32 gWaterWaveAmplitudeWorld;

void spawnWaterSprayDebrisAndBurst(f32 *pos, f32 width, f32 endWidth, f32 height, f32 arcHeight, f32 duration) {
    struct UnkWaterSprayTemplate2 tmpl;

    if (gWaterSprayLoaded != 0) {
        tmpl.parent = 0xFFFF;
        tmpl.scaleBuf[1] = height;
        tmpl.kind = 2;
        tmpl.pos = pos;
        tmpl.scaleBuf[0] = width;
        tmpl.scaleBuf[2] = width;
        tmpl.scale = tmpl.scaleBuf;
        tmpl.arcHeight = arcHeight;
        tmpl.rate = 1.0f / duration;
        tmpl.spread = endWidth - width;
        spawnNpcOfType(npcWaterSprayUpdate, &tmpl, 1, 15);
        spawnDistanceScaledDebrisBurst(pos, endWidth * 0.75f, arcHeight * 0.4f);
        tmpl.scaleBuf[0] = pos[0];
        tmpl.scaleBuf[1] = (pos[1] - gWaterWaveAmplitudeWorld) - 0.05f;
        tmpl.scaleBuf[2] = pos[2];
        spawnOrientedEffectIfBudgetOkAlt(tmpl.scaleBuf, 0, 0, width * 0.3f, endWidth * 0.6f, duration * 2.2f);
    }
}


void spawnSpeedGatedTrailEffect(u16 parent, struct UnkTrailSource *source, f32 width, f32 roll, f32 yaw, f32 length,
                                f32 duration, void *offset, f32 size) {
    if (gWaterSprayLoaded != 0 && length > 0.0f && vec3Length(source->velocity) > 0.0f) {
        struct UnkTrailTemplate tmpl;

        tmpl.source = source;
        tmpl.length = length;
        tmpl.roll = roll;
        tmpl.parent = parent;
        tmpl.palette = 0;
        tmpl.yaw = yaw;
        tmpl.offset = offset;
        tmpl.color = gWhiteWakeColor;
        tmpl.halfWidth = width * 0.5f;
        tmpl.rate = 1.0f / duration;
        tmpl.size = size;
        tmpl.fallSpeed = 0.3f;
        spawnNpcOfType(npcWakeUpdate, &tmpl, 2, 15);
    }
}

void pickNpcCameraFacingEffectPoint(u16 npc, s32 outLocal, f32 spread) {
    u8 transform[0x10];

    buildNpcAnchoredCameraEffectTransform(npc, transform, outLocal, spread);
}

/* npcPowerGeneratorUpdate: the power generator (level.dat item type 74). Its spinning base / main transmitter / top, eight
 * coils ("cb_trns1".."cb_trns8", each with its own health and child NPC "cb1".."cb8") and an energy beam
 * ("engybeam"). Destroying all eight coils sets state 1: the parts spin down, two heavy-mech effects spawn debris
 * bursts (spawnDebrisBurstFromTemplate) and the NPC is removed once both are done. */

/* The level.dat item. */
struct PgTemplate {
    struct dat_item_header header;
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u8 pad34[0x5C - 0x34];
    u32 meshName;                       /* 0x5C */
    u8 pad60[0x70 - 0x60];
    struct ObjectiveCallArgs objective;  /* 0x70: on destruction */
    s32 destroyOutOfRange;              /* 0x88 */
    s32 detail;                         /* 0x8C */
    s32 extraSlot;                      /* 0x90 */
    f32 spinSpeed;                      /* 0x94 */
};

struct PgVec3 {
    f32 x, y, z;
};

/* The context, 0x214 bytes (rs_malloc in message 1). */
struct PgCtx {
    Mat4x3 frame;                            /* 0x000: position, forward, up, velocity */
    struct MeshInstance *mesh;   /* 0x030 */
    Mat4x3 beamMtx;                          /* 0x034: the "03" anchor of the beam */
    struct MeshInstance *beam;   /* 0x064: "engybeam" */
    struct PgTemplate *tmpl;                 /* 0x068 */
    void *obj;                               /* 0x06C */
    struct meshdef0_inner *node[3];          /* 0x070: "base", "maintrns", "top_top" */
    struct meshdef0_inner *coilNode[8];      /* 0x07C */
    struct meshdef0 *joint[3];               /* 0x09C */
    struct meshdef0 *coilJoint[8];           /* 0x0A8 */
    f32 beamScale[3];                        /* 0x0C8 */
    s32 coilHealth[8];                       /* 0x0D4 */
    u16 coilSlot[8];                         /* 0x0F4 */
    u16 fx[2];                               /* 0x104: heavy-mech effects of state 1 */
    u16 debris[2];                           /* 0x108: the ones whose debris burst is pending */
    struct PgVec3 debrisPos[2];              /* 0x10C */
    u8 debrisDone;                           /* 0x124: counted by spawnDebrisBurstFromTemplate */
    u8 state;                                /* 0x125: 0 running, 1 destroyed */
    s16 coilsDown;                           /* 0x126 */
    f32 radius;                              /* 0x128 */
    f32 scale;                               /* 0x12C */
    f32 angleMain;                           /* 0x130 */
    f32 angleBase;                           /* 0x134 */
    f32 angleCoil;                           /* 0x138 */
    f32 t;                                   /* 0x13C: spin-down time */
    f32 ease;                                /* 0x140 */
    u16 slot144;                             /* 0x144 */
    u16 slot146;                             /* 0x146 */
    u16 slot148;                             /* 0x148 */
    u16 slot14A;                             /* 0x14A */
    s32 outOfRange;                          /* 0x14C */
    u8 audio[0x88];                          /* 0x150 */
    u8 audioActive;                          /* 0x1D8 */
    struct GlowNode dat;                      /* 0x1DC */
};

/* Same layout as WdHeavyTmpl in main/world_devastator.c. */
struct PgHeavyTmpl {
    u16 parent;
    u8 pad02[2];
    char *name;
    f32 velocity[3];
    f32 gravity;
    f32 lifetime;
    f32 bounce;
    f32 pivotX;
    f32 pivotY;
    f32 pivotZ;
    f32 spinRate;
};

struct PgTickMsg {
    f32 dt;
};

struct PgDrawMsg {
    struct UnkRenderCtx *renderCtx;
};

struct PgHitSrc {
    f32 pos[3];
    u8 pad0C[0x24 - 0xC];
    u32 part;
};

struct PgHitMsg {
    u16 slot;
    u16 unk02;
    u16 unk04;
    u16 damage;
    struct PgHitSrc *src;
};

/* Message 15: a heavy-mech effect reports where its debris should burst. */
struct PgDebrisMsg {
    u16 slot;
    u8 pad02[2];
    struct PgVec3 pos;
};

void setRandomPartLaunch(f32 *);
int sprintf(char *, const char *, ...);
f32 quadraticEaseInOut(f32);
extern u8 gCutsceneIsExtro;
extern u8 gCinematicActive;

/* Rebuilds a joint's matrix from its node: pivot, scale and rotation, then (after the caller's own rotation) the
 * translation. */
static inline void pgJointBegin(struct meshdef0 *m, f32 (*mtx)[3]) {
    setMat34Identity(mtx);
    if (m->flags & 1) {
        translateMat34(mtx, -m->somevector0[0], -m->somevector0[1], -m->somevector0[2]);
    }
    if (m->flags & 2) {
        applyScaleToMat3x4(mtx, m->somevector1[0], m->somevector1[1], m->somevector1[2]);
    }
    if (m->flags & 4) {
        rotateMat34ByQuat(mtx, m->somequat0);
    }
}

static inline void pgJointEnd(struct meshdef0 *m, f32 (*mtx)[3]) {
    if ((m->flags & 9) == 9) {
        translateMat34(mtx, m->somevector2[0] + m->somevector0[0], m->somevector2[1] + m->somevector0[1],
                      m->somevector2[2] + m->somevector0[2]);
    } else if ((m->flags & 9) == 8) {
        translateMat34(mtx, m->somevector2[0], m->somevector2[1], m->somevector2[2]);
    } else if (m->flags & 1) {
        translateMat34(mtx, m->somevector0[0], m->somevector0[1], m->somevector0[2]);
    }
}

static inline u8 pgIsAlive(struct PgCtx *ctx) {
    if (gCinematicActive == 0) {
        return getNpcCurrentHealth(ctx->obj) > 0;
    }
    return 1;
}

/* Stack layout: block locals whose address is passed to a call keep their slot for the rest of the function (the
 * "cb_trns1" name at sp+0x28); those of a block that ends normally are freed and reused by later messages, which
 * is why message 1's template and texts sit in the inner block. */
s32 npcPowerGeneratorUpdate(struct NpcContext *self, u16 msg, void *arg2) {
    struct PgCtx *ctx = (struct PgCtx *)self->ctx;

    switch (msg) {
    case 1:
        {
            struct PgTemplate *tmpl = arg2;
            char name[16];
            f32 inv;
            s32 i;

            ctx = rs_malloc(sizeof(*ctx), 0);
            self->ctx = (void *)ctx;
            self->flags |= 0x100;
            ctx->tmpl = tmpl;
            ctx->mesh = (struct MeshInstance *)instantiateHobObjectByName(RS64_P32(tmpl->meshName));
            ctx->beam = (struct MeshInstance *)instantiateHobObjectByName("engybeam");
            setMeshInstanceFlags(ctx->beam, 0, 0x10000, 0);
            ctx->frame[0][0] = tmpl->pos[0];
            ctx->frame[0][1] = tmpl->pos[1];
            ctx->frame[0][2] = tmpl->pos[2];
            setFrameFromEulerAngles(ctx->frame, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
            ctx->frame[3][0] = ctx->frame[3][1] = ctx->frame[3][2] = 0.0f;
            inv = 1.0f / ctx->mesh->object_entry->afloat;
            ctx->scale = inv * tmpl->scale[0];
            buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1],
                                    inv * tmpl->scale[2]);
            rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
            rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
            rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
            translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame[0][0], ctx->frame[0][1], ctx->frame[0][2]);
            self->frame = (void *)ctx;
            self->mesh = (u32)ctx->mesh;
            ctx->node[0] = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "base", (ctx->joint[0] = 0, (s32 *)&ctx->joint[0]));
            ctx->node[1] = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "maintrns", (ctx->joint[1] = 0, (s32 *)&ctx->joint[1]));
            ctx->node[2] = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "top_top", (ctx->joint[2] = 0, (s32 *)&ctx->joint[2]));
            strcpy(name, "cb_trns1");
            for (i = 0; i < 8; i++) {
                ctx->coilNode[i] =
                    (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, name, (ctx->coilJoint[i] = 0, (s32 *)&ctx->coilJoint[i]));
                name[7]++;
            }
            strcpy(name, "cb1");
            for (i = 0; i < 8; i++) {
                ctx->coilSlot[i] = spawnInheritedNpcVariantC(self->slot, name, NULL);
                name[2]++;
            }
            computeAttachPointTransform(ctx->mesh, "03", 0, ctx->beamMtx[0], NULL, 0);
            ctx->beamMtx[2][0] = -ctx->beamMtx[2][0];
            ctx->beamMtx[2][1] = -ctx->beamMtx[2][1];
            ctx->beamMtx[2][2] = -ctx->beamMtx[2][2];
            ctx->beamScale[0] = ctx->scale * 1.8f;
            ctx->beamScale[1] = 1.5f;
            ctx->beamScale[2] = ctx->scale * 1.8f;
            ctx->slot148 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 7 : 9], self);
            if (tmpl->extraSlot != 0) {
                ctx->slot14A = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 0xD : 0xC], self);
            } else {
                ctx->slot14A = 0xFFFF;
            }
            ctx->slot144 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            ctx->slot146 = linkNpcIntoChain(
                gNpcCategoryHeads[tmpl->detail == 1 ? 0x13 : tmpl->detail == 0 ? 0x14 : 0x15], self);
            ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
            ctx->angleMain = 0.0f;
            ctx->angleBase = 0.0f;
            ctx->angleCoil = 0.0f;
            ctx->t = 0.0f;
            ctx->ease = 0.0f;
            ctx->debrisDone = 0;
            ctx->coilsDown = 0;
            ctx->outOfRange = 0;
            ctx->debris[0] = ctx->debris[1] = ctx->fx[0] = ctx->fx[1] = 0xFFFF;
            ctx->audioActive = 1;
            sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame[3], 14.0f, 0.6f, 7, 0x14, 1,
                                    0x7F, 0x3C);
            if (gCinematicActive == 0) {
                createAndInitObject((struct ActorObject **)&ctx->obj, 0, self,
                                    (void *)initSpawnedNpcHealthAndDetail, NULL);
            } else {
                ctx->state = 0;
                if (gCutsceneIsExtro != 0) {
                    struct PgHeavyTmpl ht;
                    char tag[4]; /* the coil's NPC name "cb<n>", filled in but never used */
                    char text[16];

                    for (i = 0; i < 7; i++) {
                        ctx->coilHealth[i] = -1;
                        tag[0] = 'c';
                        tag[1] = 'b';
                        tag[2] = i + '1';
                        tag[3] = 0;
                        setRandomPartLaunch((f32 *)&ht);
                        ht.lifetime = 0.0f;
                        sprintf(text, "cb_trns%d", (int)(i + 1));
                        spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, text);
                        destroyNpcSlotByIndex(ctx->coilSlot[i]);
                        ctx->coilSlot[i] = 0xFFFF;
                    }
                    ctx->coilHealth[7] = 1;
                    ctx->coilsDown = 7;
                }
            }
            createMeshGlows(&ctx->dat, (void *)ctx->mesh);
            return 1;
        }
    case 2:
        if (ctx->audioActive == 1) {
            ctx->audioActive = 0;
            sndRemoveEmitter((void *)ctx->audio);
        }
        if (gCinematicActive == 0) {
            initActorRenderDescriptorIfUninit(ctx->obj, ctx->state == 1, (void *)ctx->tmpl, 0, &ctx->tmpl->objective);
            clearPendingAndDestroyChildNpc(&ctx->obj);
        }
        releaseMeshGlows(&ctx->dat, ctx->mesh);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        {
            f32 dt = ((struct PgTickMsg *)arg2)->dt;
            f32 d;

            updateSullustAmbientBursts();
            switch (ctx->state) {
            case 0:
                d = ctx->tmpl->spinSpeed * dt * 30.0f;
                ctx->angleBase = floatModulo(ctx->angleBase + d, 360.0f);
                ctx->angleMain = floatModulo(ctx->angleMain - d, 360.0f);
                ctx->angleCoil = floatModulo(ctx->angleCoil + (d + d), 360.0f);
                break;
            case 1:
                {
                    f32 e;

                    ctx->t += dt / 1.5f;
                    if (ctx->t > 1.0f) {
                        ctx->t = 1.0f;
                    }
                    e = quadraticEaseInOut(ctx->t);
                    ctx->ease = e;
                    d = ctx->tmpl->spinSpeed * dt * 30.0f * (1.0f - e);
                    ctx->angleBase = floatModulo(ctx->angleBase + d, 360.0f);
                    ctx->angleMain = floatModulo(ctx->angleMain - d, 360.0f);
                    if (ctx->debris[0] != 0xFFFF) {
                        ctx->debrisPos[0].y -= 6.0f;
                        spawnDebrisBurstFromTemplate((struct UnkDebrisBurstOwner *)ctx, 0);
                    }
                    if (ctx->debris[1] != 0xFFFF) {
                        spawnDebrisBurstFromTemplate((struct UnkDebrisBurstOwner *)ctx, 1);
                    }
                    if (ctx->debrisDone == 2) {
                        destroyNpcSlotByIndex(self->slot);
                        return 1;
                    }
                }
                break;
            }
            if (ctx->tmpl->destroyOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->frame[0]) != 0) {
                ctx->outOfRange = 0;
            } else if (++ctx->outOfRange >= 0x15) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            if (ctx->dat.glowType != 0xFF) {
                advanceMeshGlowBlink(&ctx->dat, ctx->mesh, ((struct PgTickMsg *)arg2)->dt);
            }
            if (gCinematicActive == 0) {
                destroyObjectOwnedNpcSlot(ctx->obj);
            }
            return 1;
        }
    case 4:
        {
            struct PgDrawMsg *draw = arg2;
            f32 scale[3];
            struct meshdef0 *m;
            f32 (*mtx)[3];
            s32 i;

            m = ctx->joint[0];
            mtx = ctx->node[0]->mtx;
            pgJointBegin(m, mtx);
            rotateMat34Y(mtx, ctx->angleBase);
            pgJointEnd(m, mtx);
            m = ctx->joint[1];
            mtx = ctx->node[1]->mtx;
            pgJointBegin(m, mtx);
            rotateMat34Y(mtx, ctx->angleMain);
            pgJointEnd(m, mtx);
            m = ctx->joint[2];
            mtx = ctx->node[2]->mtx;
            pgJointBegin(m, mtx);
            translateMat34(mtx, 0.0f, ctx->ease + ctx->ease, 0.0f);
            pgJointEnd(m, mtx);
            for (i = 0; i < 8; i++) {
                if (ctx->coilHealth[i] > 0) {
                    m = ctx->coilJoint[i];
                    mtx = ctx->coilNode[i]->mtx;
                    pgJointBegin(m, mtx);
                    rotateMat34Y(mtx, ctx->angleCoil);
                    pgJointEnd(m, mtx);
                }
            }
            buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame, ctx->scale);
            if (submitMeshInstanceIfVisible(draw->renderCtx, ctx->mesh, ctx->frame[0], ctx->radius) != 0 &&
                ctx->dat.glowType != 0xFF) {
                queueMeshGlowsForDraw(&ctx->dat, (void *)ctx->mesh, (void *)draw);
            }
            computeAttachPointTransform(ctx->mesh, "03", 0, ctx->beamMtx[0], NULL, 0);
            ctx->beamMtx[2][0] = -ctx->beamMtx[2][0];
            ctx->beamMtx[2][1] = -ctx->beamMtx[2][1];
            ctx->beamMtx[2][2] = -ctx->beamMtx[2][2];
            scale[0] = ctx->beamScale[0] * (1.0f - ctx->ease);
            scale[1] = ctx->beamScale[1] * (1.0f - ctx->ease);
            scale[2] = ctx->beamScale[2] * (1.0f - ctx->ease);
            if (scale[1] > 0.0f) {
                buildMat34FromFrameScaled3(ctx->beam->meshdef0[0].mtx, ctx->beamMtx, scale);
                submitMeshInstanceIfVisible(draw->renderCtx, ctx->beam, ctx->beamMtx[0], ctx->radius);
            }
            for (i = 0; i < 2; i++) {
                if (ctx->fx[i] != 0xFFFF) {
                    slotDispatcherIter(ctx->fx[i], 0xE, arg2);
                }
            }
            if (ctx->audioActive != 0) {
                sndUpdateEmitter((void *)ctx->audio, (void *)ctx, (void *)ctx->frame[3], 0x7F);
            }
        }
        return 1;
    case 5:
        {
            struct PgHitMsg *hit = arg2;
            struct PgHeavyTmpl ht;
            Mat4x3 m;
            char tag[4];
            s32 idx; /* declared before alive: both are spilled, and idx's stack slot comes first */
            s32 alive = pgIsAlive(ctx);

            if (alive == 1) {
                char *name;
                u8 c0;
                u8 c1;

                spawnNpcHitImpactEffects(hit);
                if (hit->src != NULL && (name = (char *)(uintptr_t)hit->src->part) != NULL && (c0 = name[0]) == 'c' &&
                    (c1 = name[1]) == 'b' && name[2] == '_') {
                    u8 c7 = name[7];
                    idx = c7 - '1';

                    if (ctx->coilHealth[idx] > 0) {
                        sndAddEmitter(0, (void *)ctx, (void *)ctx->frame[3], 24.0f, 0.4f, 0, 0x2A, 0x78, 0x3C);
                        if ((ctx->coilHealth[idx] -= hit->damage) <= 0) {
                            tag[0] = c0;
                            tag[1] = c1;
                            tag[2] = c7;
                            tag[3] = 0;
                            computeAttachPointTransform(ctx->mesh, (char *)tag, 0, m[0], NULL, 0);
                            spawnOrientedNpc(2, (void *)m, NULL, 0, ctx->scale * 1.3f, ctx->scale * 1.9f, 0.8f,
                                             0.6f);
                            spawnOrientedNpc(2, (void *)m, NULL, 0, ctx->scale * 1.1f, ctx->scale + ctx->scale,
                                             0.8f, 0.5f);
                            spawnOrientedNpc(3, (void *)m, NULL, 0, ctx->scale * 0.9f, ctx->scale * 2.2f, 0.8f,
                                             0.45f);
                            spawnExplosionSprite(m, ctx->scale * 4.0f);
                            sndAddEmitter(0, (void *)ctx, (void *)ctx->frame[3], 24.0f, 0.6f, 0, 0x23, 0x7D, 0x50);
                            if (ctx->coilSlot[idx] != 0xFFFF) {
                                destroyNpcSlotByIndex(ctx->coilSlot[idx]);
                            }
                            ctx->coilSlot[idx] = 0xFFFF;
                            setRandomPartLaunch((f32 *)&ht);
                            ht.lifetime = 0.0f;
                            spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, name);
                            if (++ctx->coilsDown == 8) {
                                ctx->state = alive;
                                setRandomPartLaunch((f32 *)&ht);
                                ht.pivotX = 0.0f;
                                ht.pivotY = 0.0f;
                                ht.pivotZ = 0.0f;
                                ht.velocity[2] = 0.5f;
                                ht.velocity[0] = -0.5f;
                                ht.velocity[1] = -2.8f;
                                ht.gravity = 2.4f;
                                ht.spinRate = 5.0f;
                                ht.lifetime = 2.5f;
                                ctx->fx[0] = spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, "maintrns");
                                ht.velocity[2] = 0.9f;
                                ht.gravity = 1.3f;
                                ht.velocity[0] = 0.2f;
                                ht.velocity[1] = 0.2f;
                                ht.spinRate = 45.0f;
                                ht.lifetime = 3.4f;
                                ctx->fx[1] = spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, "base");
                                if (gCinematicActive == 0) {
                                    unregisterAndFreeNpcSlot(ctx->slot146, self);
                                    unregisterAndFreeNpcSlot(ctx->slot148, self);
                                    if (ctx->slot14A != 0xFFFF) {
                                        unregisterAndFreeNpcSlot(ctx->slot14A, self);
                                    }
                                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                                    {
                                        struct PgTemplate *t = ctx->tmpl;

                                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3],
                                                                        t->objective.v[0], t->objective.v[1],
                                                                        t->objective.v[4], ctx->tmpl->objective.v[5]);
                                    }
                                    tallyMidDetailObject(self);
                                    setObjectFlagBit4((void *)self);
                                }
                                if (ctx->audioActive == 1) {
                                    ctx->audioActive = 0;
                                    sndRemoveEmitter((void *)ctx->audio);
                                }
                            }
                        }
                    }
                } else {
                    sndAddEmitter(0, (void *)ctx, (void *)ctx->frame[3], 18.0f, 0.4f, 0, 0x2A, 0x78, 0x3C);
                }
            }
            if (hit->slot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->slot);
            }
            return 1;
        }
    case 15:
        {
            struct PgDebrisMsg *done = arg2;
            s32 i;

            for (i = 0; i < 2; i++) {
                if (ctx->fx[i] == done->slot) {
                    ctx->debris[i] = ctx->fx[i];
                    ctx->debrisPos[i] = done->pos;
                    done->slot = 0xFFFF;
                    return 1;
                }
            }
            return 1;
        }
    case 7:
        if (gCinematicActive == 0) {
            dispatchSlotAction5IfActive(self, arg2);
        }
        break;
    }
    return 1;
}

struct UnkDebrisBurstOwner {
    u8 pad000[0x104];
    u16 fx[2];
    u16 debris[2];
    Vec3f debrisPos[2];
    u8 debrisDone;
};

float fabsf(float);


void spawnDebrisBurstFromTemplate(struct UnkDebrisBurstOwner *owner, u8 which) {
    f32 *base;
    Vec3f pos;
    Vec3f dir;
    union { struct Struct3f s; Vec3f v; } up = { { 0.0f, 1.0f, 0.0f } };
    struct UnkColor4 color = { 0xFF, 0xFF, 0xFF, 0x80 };
    f32 a;
    f32 b;
    f32 c;
    u8 i;

    for (i = 0; i < 12; i++) {
        randomDirectionInCone(pos, dir, 1.5f, 120, 0, 0);
        base = (f32 *)(which * 12 + (s32)owner + 0x10C);
        pos[0] = base[0] + pos[0];
        pos[1] = base[1] + pos[1];
        pos[2] = base[2] + pos[2];
        scaleVec3ByRandomRange(dir, 2.0f, 4.0f);
        a = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;
        b = (fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.0078125f) + 1.0f) * 3.0f + 6.0f;
        c = (fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f) + 0.6f) * 1.5f;
        spawnDebris1Npc(pos, dir, a, b, c);
        if (i & 1) {
            randomDirectionInCone(pos, dir, 5.0f, 120, 0, 0);
            scaleVec3ByRandomRange(pos, 0.25f, 1.5f);
            pos[0] = base[0] + pos[0];
            pos[1] = base[1] + pos[1];
            pos[2] = base[2] + pos[2];
            spawnExplosionSprite(pos, ((rand() & 0x7F) - 64.0f) * 0.0625f + 10.0f);
        }
    }
    spawnOrientedNpc(0, owner->debrisPos[which], up.v, &color, 0.5f, 15.0f, 1.5f, 0.5f);
    spawnOrientedNpc(0, owner->debrisPos[which], up.v, &color, 0.5f, 14.0f, 1.5f, 1.0f);
    spawnOrientedNpc(0, owner->debrisPos[which], up.v, &color, 0.5f, 13.0f, 1.5f, 1.5f);
    spawnOrientedNpc(2, owner->debrisPos[which], up.v, &color, 0.5f, 12.0f, 0.75f, 0.25f);
    destroyNpcSlotByIndex(owner->debris[which]);
    owner->debris[which] = 0xFFFF;
    owner->fx[which] = 0xFFFF;
    owner->debrisDone++;
}

struct UnkSpawnedNpcStats {
    u8 pad00[0x6C];
    s32 healthByDifficulty[8];
    s32 detailLevel;
};

struct UnkSpawnedNpcCtx {
    u8 pad000[0x68];
    struct UnkSpawnedNpcStats *tmpl;
    void *obj;
    u8 pad070[0x64];
    s32 coilHealth[8];
    u8 padF4[0x31];
    u8 state;
};

struct UnkSpawnedNpcOwner {
    u8 pad0[4];
    struct UnkSpawnedNpcCtx *ctx;
};

extern s32 gMissionDifficulty;

void initSpawnedNpcHealthAndDetail(struct UnkSpawnedNpcOwner *owner) {
    struct PgCtx *ctx = (struct PgCtx *)owner->ctx;
    struct UnkSpawnedNpcStats *tmpl = (struct UnkSpawnedNpcStats *)ctx->tmpl;
    s32 i;

    ctx->state = 0;
    for (i = 0; i < 8; i++) {
        ctx->coilHealth[i] = *(gMissionDifficulty + tmpl->healthByDifficulty);
    }
    setNpcHealth(ctx->obj, tmpl->healthByDifficulty, tmpl);
    setObjectDetailLevel(ctx->obj, tmpl->detailLevel);
}

INCLUDE_ASM("asm/nonmatchings/main/explosion_effects", fake_func_80079278);
