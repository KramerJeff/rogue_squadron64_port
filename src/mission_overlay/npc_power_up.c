// Power-up pickup NPC ("r_pow"), placed from a level DAT item (PowerUpTmpl). It eases down from its placed height, bobs, spins
// its "rot_a" node, and when player 0's craft comes within its radius sets the unlock bit for its kind in
// gGameSettings, counts a bonus and updates the item's objective, then shrinks away.
// Entry point: npcPowerUpUpdate (the NPC message handler).
#include "common.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "game_settings.h"
#include "mission_stats.h"
#include "hob.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/dat_npc_setup.h"
#include "main/craft_npc_spawning.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"

/* The level dat item a power-up is placed from. */
struct PowerUpTmpl {
    u8 pad00[6];
    u16 npcSlot;        /* 0x06: set to 0xFFFF on removal */
    u8 pad08[8];
    f32 pos[3];       /* 0x10 */
    f32 rot[3];       /* 0x1C */
    f32 scale[3];     /* 0x28 */
    u8 pad34[0x38];
    u32 kind;         /* 0x6C: which unlock bit it gives */
    f32 riseHeight;   /* 0x70 */
    f32 riseSpeed;    /* 0x74 */
    f32 bobHeight;    /* 0x78 */
    f32 bobSpeed;     /* 0x7C */
    s32 objective[4]; /* 0x80 */
};

struct PowerUp {
    struct MeshInstance *mesh; /* 0x00 */
    struct PowerUpTmpl *tmpl;              /* 0x04 */
    Mat4x3 frame;                          /* 0x08 */
    struct meshdef0_inner *rotMat;         /* 0x38 */
    struct meshdef0 *rotNode;              /* 0x3C */
    f32 radius;                            /* 0x40 */
    f32 scale;                             /* 0x44 */
    f32 riseHeight;                        /* 0x48 */
    f32 riseT;                             /* 0x4C */
    f32 riseSpeed;                         /* 0x50 */
    f32 rise;                              /* 0x54 */
    f32 bobPhase;                          /* 0x58 */
    f32 bobSpeed;                          /* 0x5C */
    f32 yaw;                               /* 0x60 */
    f32 spinPhase;                         /* 0x64 */
    f32 shrinkStep;                        /* 0x68 */
    s8 outOfRange;                         /* 0x6C */
    u8 taken;                              /* 0x6D */
};

f32 cosf(f32);
f32 sinf(f32);

s32 npcPowerUpUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct PowerUp *npc = (struct PowerUp *)self->ctx;
    f32 dt;

    switch (msg) {
    case 1:
        {
            struct PowerUpTmpl *tmpl = arg;
            f32 maxScale;

            self->frame = (void *)npc->frame;
            self->flags |= 0x110;
            setFrameFromEulerAngles(npc->frame, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
            npc->frame[0][0] = tmpl->pos[0];
            npc->frame[0][1] = tmpl->pos[1];
            npc->frame[0][2] = tmpl->pos[2];
            npc->frame[3][0] = npc->frame[3][1] = npc->frame[3][2] = 0.0f;
            npc->outOfRange = 0;
            npc->tmpl = tmpl;
            npc->mesh = instantiateHobObjectByName("r_pow");
            npc->scale = tmpl->scale[0];
            npc->riseHeight = tmpl->riseHeight * 0.25f;
            npc->riseT = 0.0f;
            npc->riseSpeed = tmpl->riseSpeed;
            npc->rise = 0.0f;
            npc->bobPhase = 0.0f;
            npc->bobSpeed = 0.0f;
            npc->yaw = 0.0f;
            npc->spinPhase = 0.0f;
            npc->taken = 0;
            buildMat34FromFrame(npc->mesh->meshdef0[0].mtx, npc->frame, npc->scale);
            self->mesh = (u32)npc->mesh;
            if (npc->tmpl->scale[1] > npc->tmpl->scale[0]) {
                if (npc->tmpl->scale[2] < npc->tmpl->scale[1]) {
                    npc->mesh->flags |= 0x400;
                    maxScale = npc->tmpl->scale[1];
                } else {
                    goto useZ;
                }
            } else if (npc->tmpl->scale[0] < npc->tmpl->scale[2]) {
            useZ:
                npc->mesh->flags |= 0x800;
                maxScale = npc->tmpl->scale[2];
            } else {
                maxScale = npc->tmpl->scale[0];
            }
            npc->radius = npc->mesh->object_entry->afloat_list[2] * maxScale;
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            npc->rotMat = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)npc->mesh, "rot_a", (npc->rotNode = 0, (s32 *)&npc->rotNode));
        }
        break;
    case 2:
        npc->tmpl->npcSlot = 0xFFFF;
        if (npc->taken == 0) {
            insertDatItemIntoGrid(npc->tmpl, npc->tmpl->pos);
        }
        releaseMeshInstance(npc->mesh);
        return 1;
    case 3:
        dt = *(f32 *)arg;
        if (npc->taken == 0) {
            f32 drop;
            f32 one;
            f32 delta[3];
            f32 *craft;

            drop = 0.0f;
            if (npc->riseHeight != drop) {
                npc->riseT += dt * npc->riseSpeed;
                one = 1.0f;
                if (npc->riseT > one) {
                    npc->riseT = one;
                    npc->bobSpeed = npc->tmpl->bobSpeed;
                }
                npc->rise = (one - cosf(npc->riseT * 3.1415927f * 0.5f)) * npc->riseHeight;
                drop = npc->rise + drop;
            }
            npc->bobPhase += dt * npc->bobSpeed;
            if (npc->bobPhase > 1.0f) {
                npc->bobPhase = npc->bobPhase - 2.0f;
            }
            drop += sinf(npc->bobPhase * 3.1415927f) * (npc->tmpl->bobHeight * 0.25f);
            npc->frame[0][1] = npc->tmpl->pos[1] - drop;
            craft = getPlayerPosition(0);
            delta[0] = craft[0] - npc->frame[0][0];
            delta[1] = craft[1] - npc->frame[0][1];
            delta[2] = craft[2] - npc->frame[0][2];
            if (delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2] <= npc->radius * npc->radius) {
                missionStats.bonus_collected++;
                sndAddEmitter(NULL, (void *)npc->frame, (void *)npc->frame[3], 18.0f, 0.5f, 0, 0x18, 0x50, 0x14);
                switch (npc->tmpl->kind) {
                case 0:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x200;
                    break;
                case 1:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x800;
                    break;
                case 2:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x2000;
                    break;
                case 3:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x4000;
                    break;
                case 4:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x10000;
                    break;
                case 5:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x400;
                    break;
                case 6:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x1000;
                    break;
                case 7:
                    gGameSettings.unlockAndSettingsFlags[0] |= 0x8000;
                    break;
                }
                npc->taken = 1;
                npc->shrinkStep = npc->scale * 0.5f;
                datItemSetObjectiveBooleanCount(npc->tmpl->objective[2], npc->tmpl->objective[3],
                                                npc->tmpl->objective[0], npc->tmpl->objective[1], 0, 0);
            }
        } else {
            npc->scale = npc->scale - npc->shrinkStep;
            if (npc->scale <= 0.0f) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
        }
        npc->yaw += dt * 90.0f;
        npc->yaw = floatModulo(npc->yaw, 360.0f);
        npc->spinPhase += dt;
        if (npc->spinPhase >= 1.0f) {
            npc->spinPhase = 0.0f;
        }
        if (isNpcWithinActiveReferenceRange(npc->frame[0]) != 0) {
            npc->outOfRange = 0;
        } else if (++npc->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        break;
    case 4:
        {
            struct meshdef0 *node = npc->rotNode;
            f32 (*m)[3] = npc->rotMat->mtx;

            setMat34Identity(m);
            if (node->flags & 1) {
                translateMat34(m, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
            }
            if (node->flags & 2) {
                applyScaleToMat3x4(m, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
            }
            if (node->flags & 4) {
                rotateMat34ByQuat(m, node->somequat0);
            }
            rotateMat34Y(m, npc->yaw);
            translateMat34(m, 0.0f, sinf(2.0f * npc->spinPhase * 3.1415927f) * 0.5f, 0.0f);
            if ((node->flags & 9) == 9) {
                translateMat34(m, node->somevector2[0] + node->somevector0[0],
                              node->somevector2[1] + node->somevector0[1],
                              node->somevector2[2] + node->somevector0[2]);
            } else if ((node->flags & 9) == 8) {
                translateMat34(m, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
            } else if (node->flags & 1) {
                translateMat34(m, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
            }
            buildMat34FromFrame(npc->mesh->meshdef0[0].mtx, npc->frame, npc->scale);
            submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)arg, npc->mesh, npc->frame[0], npc->radius);
        }
        break;
    default:
        return 1;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_power_up", fake_func_800EC10C);
