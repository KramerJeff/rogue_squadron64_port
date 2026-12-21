// The cockpit model NPC. mission_flow.c spawns one
// cockpitModelNpcHandler per player with the craft's "pl_crafts/c_*" model; it follows the player's camera, sways
// with the stick and with hits (nudgeCockpitSway), blinks the cockpit lights of craftCockpitLightLists, and is
// linked into the draw list only in cockpit view, with its own near/far planes (getCockpitClipPlanes).
// Other entry points: getCockpitDisplayTimer, findCockpitModelNode / copyCockpitModelMatrix (the HUD and
// radar find their cockpit parts through gActiveCockpitNpc) and accumulateVectorInObjectFrame.
#include <stddef.h>
#include "common.h"

#include "PR/ultratypes.h"

#include "player.h"
#include "main/scene_slots.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "mission_overlay/cockpit_model.h"
#include "mission_overlay/hud_and_pause_menu.h"
#include "main/main_heap.h"
#include "main/craft_npc_spawning.h"
#include "main/mesh_objects.h"
#include "mission_overlay/vector_angle_helpers.h"
#include "mission_overlay/hud_targeting.h"
#include "controller_settings.h"
#include "game_settings.h"
#include "PR/os_cont.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"

void *findCockpitModelNode(char *name);

struct CockpitLightItem {
    char *name;
    u8 type;
};

f32 craftCockpitViewOffsets[9][3] = {
    { 0.0f, 6.24f, 7.9f },
    { 0.0f, 1.2f, 3.9f },
    { 0.0f, 1.3f, 3.8f },
    { 0.0f, 1.5f, 3.0f },
    { 0.0f, 1.98f, 2.47f },
    { 13.25f, 0.5f, -1.36f },
    { 0.0f, 0.0f, 1.0f },
    { 0.0f, 3.5f, 0.7f },
    { 0.0f, 6.51f, 8.8f },
};
char *playerCraftCockpitHobNames[9] = {
    "c_xwg",
    "c_ywg",
    "c_awg",
    "c_vwg",
    "c_spdr",
    "c_fal",
    "c_tie",
    "c_t16",
    "c_kolsch",
};
f32 craftCockpitModelScales[9] = { 0.05f, 0.1f, 0.1388889f, 0.13157895f, 0.05882353f, 0.07692308f, 0.055555556f, 0.071428575f, 0.05882353f };
f32 craftCockpitLookLimits[9][3] = {
    { 45.0f, -4e+01f, 3.0f },
    { 47.0f, -27.0f, 1e+01f },
    { 6e+01f, -45.0f, 1e+01f },
    { 6e+01f, -8.0f, 1e+01f },
    { 5e+01f, -25.0f, 1e+01f },
    { 59.0f, -45.0f, 8.0f },
    { 25.0f, -28.0f, 1e+01f },
    { 3e+01f, -2e+01f, 1e+01f },
    { 6e+01f, -45.0f, 15.0f },
};
f32 craftCockpitNearPlanes[9] = { 0.1171875f, 0.1171875f, 0.1171875f, 0.1171875f, 0.1171875f, 0.1171875f, 0.1171875f, 0.1171875f, 0.1171875f };
f32 craftCockpitFarPlanes[9] = { 39.0625f, 27.34375f, 27.34375f, 27.34375f, 31.25f, 31.25f, 35.15625f, 27.34375f, 35.15625f };
f32 gCockpitNearPlane = 0.1171875f;
f32 gCockpitFarPlane = 93.75f;
f32 gCockpitDisplayTimer = 0.0f;
f32 cockpitLightPhaseDurations[3][4] = {
    { 1.0f, 0.1f, 0.5f, 0.2f },
    { 0.5f, 0.1f, 1.5f, 0.6f },
    { 1.5f, 0.1f, 0.2f, 0.2f },
};
struct CockpitLightItem xWingCockpitLights[7] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg2g", 2 }, { "ckpg2w", 1 }, { 0, 0 } };
struct CockpitLightItem yWingCockpitLights[7] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg3r", 2 }, { "ckpg2w", 1 }, { 0, 0 } };
struct CockpitLightItem aWingCockpitLights[7] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg2g", 2 }, { "ckpg2w", 1 }, { 0, 0 } };
struct CockpitLightItem vWingCockpitLights[7] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg2g", 1 }, { "ckpg3g", 0 }, { 0, 0 } };
struct CockpitLightItem snowspeederCockpitLights[6] = { { "ckpg1r", 2 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg2g", 2 }, { "ckpg2w", 1 }, { 0, 0 } };
struct CockpitLightItem falconCockpitLights[6] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg2r", 1 }, { "ckpg2g", 2 }, { "ckpg3g", 1 }, { 0, 0 } };
struct CockpitLightItem tieInterceptorCockpitLights[6] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg2w", 1 }, { 0, 0 } };
struct CockpitLightItem t16CockpitLights[7] = { { "ckpg1r", 2 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 1 }, { "ckpg2g", 2 }, { "ckpg2w", 1 }, { 0, 0 } };
struct CockpitLightItem koelschCockpitLights[7] = { { "ckpg1r", 1 }, { "ckpg1g", 0 }, { "ckpg1w", 1 }, { "ckpg2r", 2 }, { "ckpg2g", 2 }, { "ckpg2w", 0 }, { 0, 0 } };
struct rgba gCockpitLightWhite = { 0xFF, 0xFF, 0xFF, 0xFF };
struct rgba gCockpitLightYellow = { 0xFF, 0xFF, 0x00, 0xFF };
struct rgba gCockpitLightRed = { 0xFF, 0x00, 0x00, 0xFF };
struct CockpitLightItem *craftCockpitLightLists[9] = {
    xWingCockpitLights,
    yWingCockpitLights,
    aWingCockpitLights,
    vWingCockpitLights,
    snowspeederCockpitLights,
    falconCockpitLights,
    tieInterceptorCockpitLights,
    t16CockpitLights,
    koelschCockpitLights,
};
u32 D_mission_overlay_8010A444[3] = { 0x8FC30030, 0xC44C0004, 0xC46E000C };

struct CockpitLightElement {
    u8 pad00[0x48];
};

struct CockpitLightState {
    void *obj;
    s32 player;
    f32 sway[3];
    f32 timer;
    struct CockpitLightElement elements[6]; /* 0x18 */
    f32 timers[6];                           /* 0x1C8 */
    u8 count;                                /* 0x1E0 */
    u8 phase[6];                             /* 0x1E1 */
};


void initCockpitLightTimers(struct CockpitLightState *state, u8 vehicleId) {
    u8 i;
    void *node;

    if (craftCockpitLightLists[vehicleId] != NULL) {
        state->count = 0;
        for (i = 0; craftCockpitLightLists[vehicleId][i].name != NULL; i++) {
            node = findCockpitModelNode(craftCockpitLightLists[vehicleId][i].name);
            if (node != NULL) {
                initCockpitPartFace((u8 *)&state->elements[state->count], node, 1);
                state->timers[state->count] = cockpitLightPhaseDurations[craftCockpitLightLists[vehicleId][state->count].type][0];
                state->phase[state->count] = 0;
                state->count++;
            }
        }
    }
}


void tickCockpitLights(struct CockpitLightState *state, u8 vehicleId, f32 dt) {
    u8 i;
    f32 phaseFraction;
    u8 alpha UB_INIT(0);
    struct rgba *color UB_INIT(0);

    if (craftCockpitLightLists[vehicleId] != NULL && state->count != 0) {
        i = 0;
        do {
            state->timers[i] -= dt;
            if (state->timers[i] <= 0.0f) {
                state->phase[i] = (state->phase[i] + 1) & 3;
                state->timers[i] = cockpitLightPhaseDurations[craftCockpitLightLists[vehicleId][i].type][state->phase[i]];
            }
            phaseFraction = state->timers[i] / cockpitLightPhaseDurations[craftCockpitLightLists[vehicleId][i].type][state->phase[i]];
            switch (state->phase[i]) {
            case 0:
                alpha = 0;
                break;
            case 1:
                alpha = (1.0f - phaseFraction) * 255.0f;
                break;
            case 2:
                alpha = 255;
                break;
            case 3:
                alpha = phaseFraction * 255;
                break;
            }
            // No default, as in the original: color is left unset if name[5] is not 'r', 'g' or 'w'. The cockpit
            // light names in the data ("ckpg1r", "ckpg2w"...) all have one of these. alpha is
            // always set, since phase is masked to 0-3.
            switch (craftCockpitLightLists[vehicleId][i].name[5]) {
            case 'r':
                color = &gCockpitLightRed;
                break;
            case 'g':
                color = &gCockpitLightYellow;
                break;
            case 'w':
                color = &gCockpitLightWhite;
                break;
            }
            color->a = alpha;
            if (state->phase[i] == 0) {
                setCockpitPartTexture((void *)&state->elements[i], 0xFFFF, color);
            } else {
                setCockpitPartTexture((void *)&state->elements[i], *(u16 *)(gParticleSprites + 0x24), color);
            }
            i++;
        } while (i < state->count);
    }
}

struct UnkMat4x3Copy {
    f32 m[4][3];
};

struct CockpitModel {
    u8 pad00[offsetof(struct MeshInstance, meshdef0[0].mtx)];
    struct UnkMat4x3Copy mtx; /* model matrix */
};

struct CockpitModel **gActiveCockpitNpc;

struct CockpitDrawNode {
    struct CockpitDrawNode *next;
    struct CockpitDrawNode *prev;
};

struct CockpitMesh {
    u8 pad00[offsetof(struct MeshInstance, meshdef0)];
    struct CockpitDrawNode node; /* 0x0C */
};

struct CockpitNpc {
    struct CockpitModel *obj; /* 0x00 */
    s32 player;                   /* 0x04 */
    f32 swayX;                    /* 0x08: sway offsets, stick and hit driven, decaying to 0 */
    f32 swayY;                    /* 0x0C */
    f32 swayZ;                    /* 0x10 */
    f32 timer;                    /* 0x14 */
    u8 pad18[sizeof(struct CockpitLightState) - offsetof(struct CockpitLightState, elements)];
};

struct CockpitMsg {
    f32 dt;                  /* 0x00 */
    void *pad08[2];
    struct CockpitDrawNode **head; /* 0x0C */
};

struct CockpitPlayerView {
    u8 pad00[0x58];
    f32 eyeOffsetX; /* 0x58: cockpit view offset, from craftCockpitViewOffsets */
    f32 eyeOffsetY;
    f32 eyeOffsetZ;
    f32 unk64;
    f32 unk68;
    f32 unk6C;
    u8 pad70[0x5D0 - 0x70];
};

extern OSContPad gPolledControllerPads[];
extern u16 gNpcCategoryHeads[];
extern union ControllerSettings gControllerBindings[4];
extern f32 gStickNormalized[4][2];


#include "fp_asm_helpers.h"

s32 cockpitModelNpcHandler(struct NpcContext *self, u16 action, void *data) {
    struct CockpitNpc *npc = (struct CockpitNpc *)self->ctx;
    struct CockpitMsg *msg = data;
    struct CockpitMsg *msg4;
    struct CockpitDrawNode *node;
    Vec3f offset;
    Vec3f tmp;
    Vec3f shifted;
    Mat4x3 mtx;
    Mat4x3 scaleMtx;
    f32 modelScale;
    s32 vehicleId;
    s32 playerIndex;

    switch (action) {
    case 1:
        npc = rs_malloc(sizeof(*npc), 0);
        self->ctx = (void *)npc;
        npc->player = (s32)*(f32 *)data;
        npc->obj = (struct CockpitModel *)instantiateHobObjectByName(playerCraftCockpitHobNames[getPlayerVehicleId(npc->player)]);
        setMat34Identity(npc->obj->mtx.m);
        linkNpcIntoChain(gNpcCategoryHeads[10], self);
        setMeshInstanceFlags((void *)npc->obj, 0, 0x10008, 0);
        npc->timer = 0.0f;
        gActiveCockpitNpc = (struct CockpitModel **)npc;
        npc->swayX = 0.0f;
        npc->swayY = 0.0f;
        npc->swayZ = 0.0f;
        gCockpitDisplayTimer = npc->timer;
        setMat34Identity(npc->obj->mtx.m);
        initCockpitLightTimers((struct CockpitLightState *)npc, getPlayerVehicleId(npc->player));
        break;
    case 2:
        releaseMeshInstance((void *)npc->obj);
        break;
    case 3:
        gCockpitDisplayTimer = npc->timer;
        modelScale = craftCockpitModelScales[getPlayerVehicleId(npc->player)];
        scaleVec3ByScalar(offset, modelScale, craftCockpitViewOffsets[getPlayerVehicleId(npc->player)]);
        *(struct UnkMat4x3Copy *)mtx = *(struct UnkMat4x3Copy *)gPlayerCraftMatrices[npc->player].mtx.m;
        vehicleId = getPlayerVehicleId(npc->player);
        if (vehicleId != 1) {
            if (vehicleId == 5) {
                tmp[0] = offset[0];
                tmp[1] = 0.0f;
                tmp[2] = 0.0f;
                transformVec3ByMat34(mtx, tmp, shifted);
                mtx[3][0] = shifted[0];
                mtx[3][1] = shifted[1];
                mtx[3][2] = shifted[2];
            }
        }
        playerIndex = npc->player;
        if (gPlayers[playerIndex].inner.stateFlags.flags & 1) {
            if (!(gPolledControllerPads[playerIndex].button & gControllerBindings[playerIndex].asStruct.roll) &&
                !(gPolledControllerPads[playerIndex].button & gControllerBindings[playerIndex].asStruct.look_around) &&
                fabsfAsm(gStickNormalized[playerIndex][0]) > 0.1f) {
                if (fabsfAsm(npc->swayX) < 0.024999999f) {
                    npc->swayX += gStickNormalized[playerIndex][0] * -0.005f;
                    if (fabsfAsm(npc->swayX) > 0.024999999f) {
                        npc->swayX = (npc->swayX > 0.0f) ? 0.024999999f : -0.024999999f;
                    }
                }
                npc->swayY += gStickNormalized[npc->player][1] * 0.005f;
                if (fabsfAsm(npc->swayY) > 0.015f) {
                    npc->swayY = (npc->swayY > 0.0f) ? 0.015f : -0.015f;
                }
            }
            npc->swayZ = gStickNormalized[npc->player][1] * 0.005f;
            if (npc->swayX > 0.0f) {
                npc->swayX -= 0.00125f;
                if (npc->swayX < 0.0f) {
                    npc->swayX = 0.0f;
                }
            } else {
                npc->swayX += 0.00125f;
                if (npc->swayX > 0.0f) {
                    npc->swayX = 0.0f;
                }
            }
            if (npc->swayY > 0.0f) {
                npc->swayY -= 0.00125f;
                if (npc->swayY < 0.0f) {
                    npc->swayY = 0.0f;
                }
            } else {
                npc->swayY += 0.00125f;
                if (npc->swayY > 0.0f) {
                    npc->swayY = 0.0f;
                }
            }
            npc->timer -= msg->dt;
            if (npc->timer < 0.0f) {
                npc->timer = 0.0f;
            }
        } else {
            npc->timer = 0.0f;
        }
        // both arms are the same on purpose: this keeps the store ahead of the player index load, as in the original
        if (npc) {
            gCockpitDisplayTimer = npc->timer;
        } else {
            gCockpitDisplayTimer = npc->timer;
        }
        {
            struct CockpitPlayerView *pv = (struct CockpitPlayerView *)&gPlayerViewCameras[npc->player];

            pv->eyeOffsetX = offset[0];
            pv->eyeOffsetY = pv->unk68 - offset[1];
            pv->eyeOffsetZ = pv->unk6C - offset[2];
        }
        offset[0] = npc->swayX;
        offset[1] = npc->swayY;
        offset[2] = npc->swayZ;
        transformVec3ByMat34(mtx, offset, tmp);
        buildScaleMat34(scaleMtx, modelScale, modelScale, modelScale);
        mat3x4Multiply(mtx, scaleMtx, mtx);
        mtx[3][0] = tmp[0];
        mtx[3][1] = tmp[1];
        mtx[3][2] = tmp[2];
        npc->obj->mtx = *(struct UnkMat4x3Copy *)mtx;
        tickCockpitLights((struct CockpitLightState *)npc, getPlayerVehicleId(npc->player), msg->dt);
        break;
    case 4:
        msg4 = data;
        if (gSceneViewSlots[npc->player].camera->viewMode == 3 &&
            (((struct GameSettings *)((u8 *)&gGameSettings + npc->player * 4))->unlockAndSettingsFlags[0] & 0x10) &&
            !(gPlayers[npc->player].inner.stateFlags.flags & 0x100) && npc->timer == 0.0f &&
            (!isBombSightActive() || !getHudSecondaryWeaponCount() || !(gPlayers[npc->player].inner.stateFlags.flags & 1))) {
            gCockpitFarPlane = craftCockpitFarPlanes[getPlayerVehicleId(npc->player)];
            gCockpitNearPlane = craftCockpitNearPlanes[getPlayerVehicleId(npc->player)];
            // reading next back through a pointer taken before the store keeps the original's load order
            node = &((struct CockpitMesh *)npc->obj)->node;
            ((struct CockpitMesh *)npc->obj)->node.next = *msg4->head;
            if (node->next != NULL) {
                ((struct CockpitMesh *)npc->obj)->node.next->prev = &((struct CockpitMesh *)npc->obj)->node;
            }
            *msg4->head = &((struct CockpitMesh *)npc->obj)->node;
        }
        break;
    }
    return 1;
}

void nudgeCockpitSway(struct inner_player_struct *player, f32 *dir, f32 scale UNUSED) {
    struct CockpitNpc *cockpit = (struct CockpitNpc *)getNpcContextByIndex(gPlayers[player->playerIndex].inner.cockpitNpcSlot)->ctx;

    if (vec3Dot(dir, player->frame.v.fwd) > 0.0f) {
        cockpit->swayX -= 0.005f;
    } else {
        cockpit->swayX += 0.005f;
    }
    if ((dir[1] > 0.0f && player->frame.v.up[1] > 0.0f) || (dir[1] < 0.0f && player->frame.v.up[1] < 0.0f)) {
        cockpit->swayY += 0.005f;
    } else {
        cockpit->swayY -= 0.005f;
    }
}


void getCockpitClipPlanes(f32 *nearPlane, f32 *farPlane) {
    *nearPlane = gCockpitNearPlane;
    *farPlane = gCockpitFarPlane;
}

void accumulateVectorInObjectFrame(f32 *out, f32 *local, void *object) {
    struct inner_player_struct *craft = object;
    f32 *fwd = craft->frame.v.fwd;
    f32 *up = craft->frame.v.up;
    Vec3f side;

    vec3Cross(side, up, fwd);
    out[0] = out[0] + (side[0] * local[0] + up[0] * local[1] + fwd[0] * local[2]);
    out[1] = out[1] + (side[1] * local[0] + up[1] * local[1] + fwd[1] * local[2]);
    out[2] = out[2] + (side[2] * local[0] + up[2] * local[1] + fwd[2] * local[2]);
}


void setCockpitNpcTimer(void *ctx, f32 timer) {
    ((struct CockpitNpc *)ctx)->timer = timer;
}

f32 getCockpitDisplayTimer(void) {
    return gCockpitDisplayTimer;
}


void *findCockpitModelNode(char *name) {
    return findModelChildNodeByName((struct MeshInstance *)*gActiveCockpitNpc, (u8 *)name);
}

void copyCockpitModelMatrix(struct UnkMat4x3Copy *out) {
    *out = (*gActiveCockpitNpc)->mtx;
}

const u32 D_mission_overlay_800A695C = 0x8FC30014;
