// Engine effects of the player craft. gCraftAnimationSlots holds, per player, the craft's list of attach points
// and the NPC ids of the trail effects spawned at them: thrust/special trails (mode set by the player*Update code
// through setCraftAnimationSlotParams) and high-speed trails. gPlayerEngineGlow keeps the engine glow quads of the
// model, which scaleEngineGlowQuads grows and shrinks with the craft's speed (gCraftEngineGlowParams).
// Entry points: allocateCraftAnimationStateForSlot, tickCraftAnimationSlot, resetCraftAnimationStateForSlot,
// freeCraftAnimationSlot and the slot mode setter and getters.
#include "common.h"

#include "mission_overlay/craft_animation_slots.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/debris_npcs.h"
#include "mission_overlay/player_xwing.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "levels.h"
#include "npc_common.h"
#include "player.h"

struct CraftAnimSlot {
    /* 0x00 */ u8 *craft;
    /* 0x04 */ CraftAnimList *attachList;
    /* 0x08 */ u16 *npcs[2];
    /* 0x10 */ u8 state;          /* 0 idle, 1 mode trails out, 2 stopped */
    /* 0x11 */ u8 speedEffectsOn; /* flag-2 trails out */
    /* 0x12 */ u8 requestedMode;  /* 1 thrust, 2 special; set by setCraftAnimationSlotParams */
    /* 0x13 */ u8 activeMode;
    /* 0x14 */ f32 modeTimer;     /* counts down, then clears requestedMode */
};

struct CraftAnimSlot gCraftAnimationSlots[1];

/* One model vertex as the glow quads use it. */
typedef struct {
    s16 x, y, z, w;
} CraftGlowVtx;

/* Face list of a glow node: face records start at `faces`. */
typedef struct {
    void *pad00[2];
    u8 *faces;
    u32 faceCount;
} CraftGlowMesh;

typedef struct {
    void *pad00[2];
    uintptr_t pad08;
    s32 flags;
    uintptr_t pad10;
    u32 pad14[2];
    f32 pad1C;
    CraftGlowMesh *mesh;
    CraftGlowVtx *verts;
} CraftGlowNode;

/* Engine glow quads of the player craft (gPlayerEngineGlow). */
typedef struct {
    /* 0x00 */ CraftGlowNode **nodes[2];
    /* 0x08 */ u8 pad08[8];
    /* 0x10 */ u8 nodeCount;
    /* 0x11 */ u8 quadCount;
    /* 0x12 */ u8 pad12[2];
    /* 0x14 */ CraftGlowVtx *quadVerts[4][4];
    /* 0x54 */ CraftGlowVtx restVerts[4][4];
    /* 0xD4 */ s16 centers[4][4];
    /* 0xF4 */ f32 prevSpeed; /* craft speed (craft+0xE8) last frame */
    /* 0xF8 */ f32 glowScale;
} CraftEngineGlow;
CraftEngineGlow gPlayerEngineGlow;


void resolveCraftAnimationNodeHandles(u8 *);
void scaleEngineGlowQuads(u8 *, f32);

void resolveCraftAnimationNodeHandles(u8 *craft) {
    u8 i;
    u32 j;
    CraftGlowNode *node;
    u8 *face;
    u16 *idx;

    switch (((struct inner_player_struct *)craft)->craftType) {
    case 0:
        gPlayerEngineGlow.nodes[0] = (CraftGlowNode **)findModelChildNodeByName(*(void **)craft, (u8 *)"glw_a");
        gPlayerEngineGlow.nodes[1] = (CraftGlowNode **)findModelChildNodeByName(*(void **)craft, (u8 *)"glw_b");
        gPlayerEngineGlow.nodeCount = 2;
        break;
    case 1:
    case 2:
    case 3:
    case 7:
        gPlayerEngineGlow.nodes[0] = (CraftGlowNode **)findModelChildNodeByName(*(void **)craft, (u8 *)"glw_a");
        gPlayerEngineGlow.nodeCount = 1;
        break;
    default:
        gPlayerEngineGlow.nodeCount = 0;
        break;
    }
    gPlayerEngineGlow.quadCount = 0;
    for (i = 0; i < gPlayerEngineGlow.nodeCount; i++) {
        node = *gPlayerEngineGlow.nodes[i];
        node->flags &= ~8;
        face = node->mesh->faces;
        for (j = 0; j < node->mesh->faceCount; j++) {
            idx = (u16 *)(face + ((((struct face *)face)->stuffed_data >> 16) & 0xFC));
            gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][0] = &node->verts[idx[0]];
            gPlayerEngineGlow.restVerts[gPlayerEngineGlow.quadCount][0] = node->verts[idx[0]];
            gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][1] = &node->verts[idx[1]];
            gPlayerEngineGlow.restVerts[gPlayerEngineGlow.quadCount][1] = node->verts[idx[1]];
            gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][2] = &node->verts[idx[2]];
            gPlayerEngineGlow.restVerts[gPlayerEngineGlow.quadCount][2] = node->verts[idx[2]];
            gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][3] = &node->verts[idx[3]];
            gPlayerEngineGlow.restVerts[gPlayerEngineGlow.quadCount][3] = node->verts[idx[3]];
            gPlayerEngineGlow.centers[gPlayerEngineGlow.quadCount][0] =
                (u32)(gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][0]->x +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][1]->x +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][2]->x +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][3]->x) >> 2;
            gPlayerEngineGlow.centers[gPlayerEngineGlow.quadCount][1] =
                (u32)(gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][0]->y +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][1]->y +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][2]->y +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][3]->y) >> 2;
            gPlayerEngineGlow.centers[gPlayerEngineGlow.quadCount][2] =
                (u32)(gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][0]->z +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][1]->z +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][2]->z +
                      gPlayerEngineGlow.quadVerts[gPlayerEngineGlow.quadCount][3]->z) >> 2;
            face += ((((struct face *)face)->stuffed_data >> 24) & 0x3F) * 4;
            gPlayerEngineGlow.quadCount++;
        }
    }
    gPlayerEngineGlow.prevSpeed = ((struct inner_player_struct *)craft)->flightParams[7];
    gPlayerEngineGlow.glowScale = 1.0f;
}

/* Per-craft glow tuning, indexed by the craft type at craft+0xB4. */
typedef struct {
    /* 0x00 */ f32 speedMin;
    /* 0x04 */ f32 speedMax;
    /* 0x08 */ f32 scaleBase;
    /* 0x0C */ f32 scaleRange;
    /* 0x10 */ f32 accelBoost;
    /* 0x14 */ f32 decelDrop;
    /* 0x18 */ f32 growRate;
    /* 0x1C */ f32 shrinkRate;
    /* 0x20 */ f32 maxAccel;
} CraftGlowParams;

struct Color4b gCraftSpeedTrailColor[1] = { { 0xFF, 0xFF, 0xFF, 0x69 } };
struct Color4b gCraftThrustEffectColors[4] = {
    { 0xFF, 0xFF, 0xFF, 0x55 }, { 0xFF, 0x32, 0x32, 0x55 }, { 0x00, 0xBE, 0xFF, 0x55 }, { 0xFF, 0xFF, 0x5A, 0x64 },
};
struct Color4b gCraftSpecialEffectColors[4] = {
    { 0xFF, 0xFF, 0xFF, 0x64 }, { 0xFF, 0x32, 0x32, 0x64 }, { 0x00, 0xBE, 0xFF, 0x64 }, { 0xFF, 0xFF, 0x5A, 0x78 },
};
CraftGlowParams gCraftEngineGlowParams[9] = {
    { 2.25f, 3.75f, 0.95f, 0.18f, 1.8f, 0.5f, 2.0f, 0.35f, 15.0f },
    { 1.6875f, 3.375f, 0.95f, 0.18f, 2.6f, 0.9f, 2.0f, 0.35f, 15.0f },
    { 2.25f, 5.625f, 0.95f, 0.18f, 1.8f, 0.5f, 2.0f, 0.35f, 15.0f },
    { 2.25f, 4.5f, 0.95f, 0.24f, 0.98f, 1.5f, 25.0f, 0.4f, 15.0f },
    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    { 2.25f, 5.625f, 0.95f, 0.18f, 1.8f, 0.5f, 2.0f, 0.35f, 15.0f },
    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    { 1.875f, 6.0f, 0.95f, 0.18f, 1.8f, 0.5f, 2.0f, 0.35f, 15.0f },
    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
};
Vec3f gCraftGlowUpAxis = { 0.0f, 1.0f, 0.0f };
u32 D_mission_overlay_8010B684[3] = { 0x8FC30050, 0x8FC50050, 0x24A40010 };

void scaleEngineGlowQuads(u8 *craft, f32 dt) {
    Vec4f quat;
    Vec3f offsets[4];
    Vec3f out;
    CraftGlowParams *params;
    f32 speed;
    f32 target;
    f32 prevSpeed;
    f32 rate;
    f32 scale;
    f32 baseScale;
    f32 angle;
    s16 *center;
    u32 i;
    u32 j;

    if (gPlayerEngineGlow.quadCount == 0) {
        return;
    }
    speed = ((struct inner_player_struct *)craft)->flightParams[7];
    params = &gCraftEngineGlowParams[((struct inner_player_struct *)craft)->craftType];
    baseScale = params->scaleBase + params->scaleRange * (speed - params->speedMin) / (params->speedMax - params->speedMin);
    prevSpeed = gPlayerEngineGlow.prevSpeed;
    if (prevSpeed < speed) {
        rate = (speed - prevSpeed) / dt;
        if (params->maxAccel < rate) {
            rate = params->maxAccel;
        }
        target = baseScale + rate * (params->accelBoost / params->maxAccel);
    } else if (speed < prevSpeed) {
        rate = (prevSpeed - speed) / dt;
        if (params->maxAccel < rate) {
            rate = params->maxAccel;
        }
        target = baseScale - rate * (params->decelDrop / params->maxAccel);
    } else {
        target = baseScale;
    }
    scale = gPlayerEngineGlow.glowScale;
    if (scale < target) {
        gPlayerEngineGlow.glowScale = scale + params->growRate * dt;
        if (target < gPlayerEngineGlow.glowScale) {
            gPlayerEngineGlow.glowScale = target;
        }
    } else {
        gPlayerEngineGlow.glowScale = scale - params->shrinkRate * dt;
        if (gPlayerEngineGlow.glowScale < target) {
            gPlayerEngineGlow.glowScale = target;
        }
    }
    target = (gPlayerEngineGlow.glowScale < 2.2f) ? gPlayerEngineGlow.glowScale : 2.2f;
    for (i = 0; i < gPlayerEngineGlow.quadCount; i++) {
        center = gPlayerEngineGlow.centers[i];
        for (j = 0; j < 4; j++) {
            offsets[j][0] = (gPlayerEngineGlow.restVerts[i][j].x - center[0]) * target;
            offsets[j][1] = (gPlayerEngineGlow.restVerts[i][j].y - center[1]) * target;
            offsets[j][2] = (gPlayerEngineGlow.restVerts[i][j].z - center[2]) * target;
        }
        angle = vec3Dot(gCraftGlowUpAxis, (f32 *)&((struct inner_player_struct *)craft)->frame.v.up) * 90.0f;
        vec3Cross(out, offsets[0], offsets[1]);
        quatFromAxisAngleSafe(quat, out, angle);
        for (j = 0; j < 4; j++) {
            rotateVec3ByQuat(quat, offsets[j], out);
            gPlayerEngineGlow.quadVerts[i][j]->x = center[0] + (u32)(s32)out[0];
            gPlayerEngineGlow.quadVerts[i][j]->y = center[1] + (u32)(s32)out[1];
            gPlayerEngineGlow.quadVerts[i][j]->z = center[2] + (u32)(s32)out[2];
        }
    }
    gPlayerEngineGlow.prevSpeed = ((struct inner_player_struct *)craft)->flightParams[7];
}

void despawnCraftAnimationSlotNpcs(u8 slot) {
    u8 i;
    u8 j;

    gCraftAnimationSlots[slot].state = 0;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < gCraftAnimationSlots[slot].attachList->count; j++) {
            if (gCraftAnimationSlots[slot].npcs[i][j] != 0xFFFF) {
                destroyNpcSlotByIndex(gCraftAnimationSlots[slot].npcs[i][j]);
                gCraftAnimationSlots[slot].npcs[i][j] = 0xFFFF;
            }
        }
    }
}

void despawnCraftAnimationSlotNpcsAndMarkStopping(u8 slot) {
    u8 i;
    u8 j;

    gCraftAnimationSlots[slot].state = 2;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < gCraftAnimationSlots[slot].attachList->count; j++) {
            if (gCraftAnimationSlots[slot].npcs[i][j] != 0xFFFF) {
                destroyNpcSlotByIndex(gCraftAnimationSlots[slot].npcs[i][j]);
                gCraftAnimationSlots[slot].npcs[i][j] = 0xFFFF;
            }
        }
    }
}

static __inline__ void resetCraftAnimationSlotInline(u8 index) {
    u8 *craft;

    despawnCraftAnimationSlotNpcs(index);
    craft = gCraftAnimationSlots[index].craft;
    gCraftAnimationSlots[index].state = 0;
    gCraftAnimationSlots[index].speedEffectsOn = 0;
    gCraftAnimationSlots[index].requestedMode = 0;
    gCraftAnimationSlots[index].activeMode = 0;
    gPlayerEngineGlow.prevSpeed = ((struct inner_player_struct *)craft)->flightParams[7];
    gPlayerEngineGlow.glowScale = 1.0f;
}

void allocateCraftAnimationStateForSlot(void *craft, u8 slot, void *attachList) {
    CraftAnimList *list = attachList;
    u8 i;
    u8 j;

    gCraftAnimationSlots[slot].attachList = list;
    gCraftAnimationSlots[slot].craft = craft;
    if (list->count != 0) {
        gCraftAnimationSlots[slot].npcs[0] = rs_malloc(list->count * 2, 0);
        gCraftAnimationSlots[slot].npcs[1] = rs_malloc(list->count * 2, 0);
        for (i = 0; i < 2; i++) {
            for (j = 0; j < gCraftAnimationSlots[slot].attachList->count; j++) {
                gCraftAnimationSlots[slot].npcs[i][j] = 0xFFFF;
            }
        }
        resetCraftAnimationSlotInline(slot);
    }
    resolveCraftAnimationNodeHandles(craft);
}

void tickCraftAnimationSlot(u8 slot, f32 dt) {
    u8 n UNUSED; /* matching artifact: counted but never read; removing it changes register allocation */
    struct CraftAnimSlot *s;
    u8 trailsAllowed;
    u8 i;
    u8 speedEffectsWanted;

    if (gCurrentLevel == 5 || gCurrentLevel == 0x11) {
        trailsAllowed = 0;
    } else {
        trailsAllowed = 1;
    }
    s = &gCraftAnimationSlots[slot];
    if (s->attachList->count != 0) {
        switch (s->state) {
        case 0:
            if (s->requestedMode != 0) {
                for (i = 0; i < s->attachList->count; i++) {
                    if ((s->attachList->entries[i].flags & 1) && (trailsAllowed || (s->attachList->entries[i].flags & 0xF0))) {
                        if (s->requestedMode == 1) {
                            s->npcs[0][i] = spawnAttachPointTrailNpc(((struct inner_player_struct *)s->craft)->npcSlot, s->attachList->entries[i].unk08 * 0.0035f, (u8)(u32)(s->attachList->entries[i].unk0C * 6.0f), s->attachList->entries[i].attachName, s->attachList->entries[i].attachIndex, &gCraftThrustEffectColors[s->attachList->entries[i].flags >> 4], 1);
                        } else {
                            s->npcs[0][i] = spawnAttachPointTrailNpc(((struct inner_player_struct *)s->craft)->npcSlot, s->attachList->entries[i].unk08 * 0.0035f, (u8)(u32)(s->attachList->entries[i].unk0C * 7.0f), s->attachList->entries[i].attachName, s->attachList->entries[i].attachIndex, &gCraftSpecialEffectColors[s->attachList->entries[i].flags >> 4], 1);
                        }
                    }
                }
                s->state = 1;
                s->activeMode = s->requestedMode;
            }
            break;
        case 1:
            if (s->modeTimer != 0.0f) {
                s->modeTimer -= dt;
                if (s->modeTimer <= 0.0f) {
                    s->requestedMode = 0;
                    goto despawn;
                }
            }
            if (s->requestedMode != s->activeMode) {
            despawn:
                for (i = 0; i < s->attachList->count; i++) {
                    if ((s->attachList->entries[i].flags & 1) && s->npcs[0][i] != 0xFFFF) {
                        sendSlotActionTwelve(s->npcs[0][i]);
                        s->npcs[0][i] = 0xFFFF;
                    }
                }
                s->activeMode = 0;
                s->state = 0;
            }
            break;
        case 2:
            break;
        }
        if (trailsAllowed) {
            switch (((struct inner_player_struct *)s->craft)->craftType) {
            case 0:
                speedEffectsWanted = !areXwingSFoilsOpen(0);
                break;
            case 2:
                speedEffectsWanted = 4.5f < ((struct inner_player_struct *)s->craft)->flightParams[7];
                break;
            case 3:
                speedEffectsWanted = 3.6000001f < ((struct inner_player_struct *)s->craft)->flightParams[7];
                break;
            case 7:
                speedEffectsWanted = 3.8999999f < ((struct inner_player_struct *)s->craft)->flightParams[7];
                break;
            case 8:
                speedEffectsWanted = 4.8f < ((struct inner_player_struct *)s->craft)->flightParams[7];
                break;
            default:
                speedEffectsWanted = 0;
                break;
            }
            if (speedEffectsWanted) {
                if (s->speedEffectsOn == 0) {
                    n = 0;
                    for (i = 0; i < s->attachList->count; i++) {
                        if (s->attachList->entries[i].flags & 2) {
                            s->npcs[1][i] = spawnAttachPointTrailNpc(((struct inner_player_struct *)s->craft)->npcSlot, s->attachList->entries[i].unk08 * 0.008f, (u8)(u32)(s->attachList->entries[i].unk0C * 3.0f), s->attachList->entries[i].attachName, s->attachList->entries[i].attachIndex, gCraftSpeedTrailColor, 1);
                            n++;
                        }
                    }
                    s->speedEffectsOn = 1;
                }
            } else if (s->speedEffectsOn != 0) {
                for (i = 0; i < s->attachList->count; i++) {
                    if ((s->attachList->entries[i].flags & 2) && s->npcs[1][i] != 0xFFFF) {
                        sendSlotActionTwelve(s->npcs[1][i]);
                        s->npcs[1][i] = 0xFFFF;
                    }
                }
                s->speedEffectsOn = 0;
            }
        }
    }
    scaleEngineGlowQuads(s->craft, dt);
}

void freeCraftAnimationSlot(u8 slotIndex) {
    struct CraftAnimSlot *slots = gCraftAnimationSlots;
    struct CraftAnimSlot *slot = &slots[slotIndex];

    if (slot->attachList->count != 0) {
        despawnCraftAnimationSlotNpcs(slotIndex);
        rs_free(slot->npcs[0]);
        rs_free(slot->npcs[1]);
    }
}

void resetCraftAnimationStateForSlot(u8 index) {
    u8 *craft;

    despawnCraftAnimationSlotNpcs(index);
    craft = gCraftAnimationSlots[index].craft;
    gCraftAnimationSlots[index].state = 0;
    gCraftAnimationSlots[index].speedEffectsOn = 0;
    gCraftAnimationSlots[index].requestedMode = 0;
    gCraftAnimationSlots[index].activeMode = 0;
    gPlayerEngineGlow.prevSpeed = ((struct inner_player_struct *)craft)->flightParams[7];
    gPlayerEngineGlow.glowScale = 1.0f;
}

// leftover linker padding after this file's 1.0f literal
const u32 D_mission_overlay_800A954C = 0xB8480003;

void setCraftAnimationSlotParams(u8 slot, u8 mode, f32 duration) {
    gCraftAnimationSlots[slot].requestedMode = mode;
    gCraftAnimationSlots[slot].modeTimer = duration;
}

u8 getCraftAnimationSlotFlag(u8 slot) {
    return gCraftAnimationSlots[slot].activeMode;
}

f32 getCraftAnimationSlotValue(u8 slot) {
    return gCraftAnimationSlots[slot].modeTimer;
}

