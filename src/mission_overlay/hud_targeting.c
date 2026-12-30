// Targeting HUD and secondary weapons of the player craft. gTargetingHuds[2] (struct hud_struct, viewed here as
// struct HudInstance) holds per slot the weapon, ammo, trigger state, seeker lock and bomb sight, and the crosshair
// ui_elements. Entry points: configurePlayerSecondaryWeaponHud / refreshPlayerSecondaryWeaponHud (setup),
// updateSecondaryWeaponFireState (per-frame trigger and lock state machine, returns 1 to fire),
// fireSecondaryWeapon (spawns the projectile cue), updatePlayerHudFrame (places the crosshair, lock
// and bomb markers), and the reset/teardown helpers called by the player craft and mission code.
#include "common.h"
#include "main/terrain_sampling.h"
#include "main/192E0.h"

#include "crafts.h"
#include "game_settings.h"
#include "hud.h"
#include "mission_state.h"
#include "player.h"
#include "secondary_weapons.h"

#include "PR/ultratypes.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "main/math_vec_trig.h"
#include "main/texture_loader.h"
#include "main/npc_slots.h"
#include "main/asset_subchunk_loading.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/npc_cues_emitters.h"
#include "main/object_collision.h"
#include "main/craft_npc_spawning.h"
#include "main/musyx_synth.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/mission_flow.h"
#include "mission_overlay/hud_targeting.h"

static struct hud_struct gTargetingHuds[2];

struct HudByte2 {
    u8 x, y;
};

struct HudFloat2 {
    f32 x, y;
};

struct HudByte2 lockMarkerPixelAnchors[6] = { { 10, 10 }, { 5, 7 }, { 11, 7 }, { 8, 5 }, { 8, 5 }, { 0, 0 } };
struct HudFloat2 lockMarkerOffsets[5] = { { 0.0f, 0.0f }, { -5.5f, 0.0f }, { 5.5f, 0.0f }, { 0.0f, -5.5f }, { 0.0f, 5.5f } };
char *targetingHudTextureNames[10] = { "ov/ov_target", "ov/ov_track", "ov/ov_bomb", "ov/ov_lockc", "ov/ov_lockl", "ov/ov_lockr", "ov/ov_lockt", "ov/ov_lockb", "ov/ov_mtarget", "ov/ov_mtrack" };
f32 missileSpeeds[2] = { 9.0f, 11.0f };
f32 missileStrengthScales[2] = { 1.0f, 1.7f };
f32 torpedoSpeeds[2] = { 9.0f, 11.0f };
f32 torpedoStrengthScales[2] = { 1.0f, 1.7f };
f32 seekerMissileMaxSpeeds[2] = { 9.0f, 11.0f };
f32 seekerMissileTurnRates[2] = { 10.0f, 11.0f };
f32 seekerMissileStrengthScales[2] = { 1.0f, 1.7f };
f32 seekerTorpedoMaxSpeeds[2] = { 7.5f, 9.5f };
f32 seekerTorpedoTurnRates[2] = { 9.0f, 10.0f };
f32 seekerTorpedoStrengthScales[2] = { 1.5f, 2.2f };
f32 clusterMissileSpeeds[2] = { 9.0f, 11.0f };
f32 clusterMissileStrengthScales[2] = { 1.0f, 1.7f };
f32 bombStrengthScales[2] = { 1.0f, 1.7f };
u16 seekerTargetCategories[6] = { 0x001F, 0x0005, 0x0006, 0x0007, 0xFFFF, 0x0000 };
f32 secondaryProjectileScale[3] = { 1.0f, 1.0f, 1.0f };
f32 ionCannonCockpitOffset[3] = { 0.0f, -0.1f, -1.2f };
u32 D_mission_overlay_8010B4D8[2] = { 0x03C0E821, 0x8FBF0014 };

/* All ten crosshair ui_elements of a hud_struct (0x028..0x207), viewed as one array. */
struct HudUiElementView {
    u8 unk00[0x28];
    struct ui_element elements[10];
};

u8 configurePlayerSecondaryWeaponHud(u8 hudIdx, u8 weapon, u8 ammoCount, u8 isAdvanced) {
    u32 i;
    struct hud_struct *hud;

    hud = &gTargetingHuds[hudIdx];
    hud->secondaryWeapon = weapon;
    hud->secondaryWeaponCount = ammoCount;
    hud->secondaryWeaponReset = ammoCount;
    hud->secondaryWeaponIsAdvanced = isAdvanced;
    hud->crosshairOnOff = ((gGameSettings.unlockAndSettingsFlags[0] >> 7) & 1) && !rs64_hidden(RS64_HIDE_SIGHT);
    hud->fireOnRelease = (gMissionFlags >> 0xA) & 1;

    for (i = 0; i < 10; i++) {
        hud->texture_ids[i] = loadAndRelocateAsset(targetingHudTextureNames[i], 0, 0x2000);
    }

    hud->outerCrosshairRingElement.texture_count = 1;
    hud->outerCrosshairRingElement.tileRows = 1;
    hud->outerCrosshairRingElement.flags = 3;
    hud->outerCrosshairRingElement.zero = 0.0f;
    hud->outerCrosshairRingElement.texture_id_pointer = &hud->texture_ids[0];

    hud->innerCrosshairRingElement = hud->outerCrosshairRingElement;
    hud->innerCrosshairRingElement.texture_id_pointer = &hud->texture_ids[1];

    hud->seekerCrosshairRing1Element = hud->outerCrosshairRingElement;
    hud->seekerCrosshairRing1Element.texture_id_pointer = &hud->texture_ids[8];
    hud->seekerCrosshairRing1Element.rgba.r = 0xFF;
    hud->seekerCrosshairRing1Element.rgba.g = 0xD2;
    hud->seekerCrosshairRing1Element.rgba.b = 0;

    hud->seekerCrosshairRing2Element = hud->seekerCrosshairRing1Element;
    hud->seekerCrosshairRing2Element.texture_id_pointer = &hud->texture_ids[9];

    hud->bombCrosshairRingElement.texture_count = 1;
    hud->bombCrosshairRingElement.tileRows = 1;
    hud->bombCrosshairRingElement.flags = 3;
    hud->bombCrosshairRingElement.rgba.r = 0xFF;
    hud->bombCrosshairRingElement.rgba.g = 0xD2;
    hud->bombCrosshairRingElement.zero = 0.0f;
    hud->bombCrosshairRingElement.rgba.b = 0;
    hud->bombCrosshairRingElement.texture_id_pointer = &hud->texture_ids[2];

    /* elements[i + 3] is lockMarkerElements[i]; indexing from 0x28 gives the target's address arithmetic. */
    for (i = 0; i < 5; i++) {
        ((struct HudUiElementView *)hud)->elements[i + 3].texture_count = 1;
        ((struct HudUiElementView *)hud)->elements[i + 3].tileRows = 1;
        ((struct HudUiElementView *)hud)->elements[i + 3].zero = 0.0f;
        ((struct HudUiElementView *)hud)->elements[i + 3].flags = 3;
        ((struct HudUiElementView *)hud)->elements[i + 3].rgba.r = 0xFF;
        ((struct HudUiElementView *)hud)->elements[i + 3].rgba.g = 0;
        ((struct HudUiElementView *)hud)->elements[i + 3].rgba.b = 0;
        ((struct HudUiElementView *)hud)->elements[i + 3].rgba.a = 0xBE;
        ((struct HudUiElementView *)hud)->elements[i + 3].texture_id_pointer = &hud->texture_ids[i + 3];
    }

    switch (hud->secondaryWeapon) {
        case SECONDARY_WEAPON_SEEKER_MISSILES:
        case SECONDARY_WEAPON_SEEKER_TORPEDOS:
            hud->secondaryWeaponState = 0;
            hud->locked = 0;
            hud->fireUnguided = 0;
            break;
        case SECONDARY_WEAPON_ION_CANNON:
        case SECONDARY_WEAPON_MISSLES:
        case SECONDARY_WEAPON_BOMBS:
        case SECONDARY_WEAPON_PROTON_TORPEDOS:
            hud->secondaryWeaponState = 0;
            break;
    }

    if ((getPlayerVehicleId(0) == CRAFT_XWING) && !(areXwingSFoilsOpen(0))) {
        hud->alpha_scaling = 0.0f;
    } else {
        hud->alpha_scaling = 1.0f;
    }

    for (i = 0; i < 2; i++) {
        gTargetingHuds[i].audioActive = 0;
    }

    return hud->secondaryWeapon;
}

void resetHudInstancesAndUnbindNpcs(void) {
    u8 i;
    struct hud_struct *hud;
    struct hud_struct *seekerHud;

    for (i = 0; i < 2; i++) {
        seekerHud = &gTargetingHuds[i];
        if ((seekerHud->secondaryWeapon == SECONDARY_WEAPON_SEEKER_MISSILES) || (seekerHud->secondaryWeapon == SECONDARY_WEAPON_SEEKER_TORPEDOS)) {
            if (seekerHud->locked != 0) {
                destroyNpcSlotChain(seekerHud->lockSlot);
            }
        }
        hud = &gTargetingHuds[i];
        if (hud->audioActive != 0) {
            sndRemoveEmitter(&gTargetingHuds[i].node);
            hud->audioActive = 0;
        }
        switch (hud->secondaryWeapon) {
            case SECONDARY_WEAPON_SEEKER_MISSILES:
            case SECONDARY_WEAPON_SEEKER_TORPEDOS:
                hud->secondaryWeaponState = 0;
                hud->locked = 0;
                hud->fireUnguided = 0;
                break;
            case SECONDARY_WEAPON_ION_CANNON:
            case SECONDARY_WEAPON_MISSLES:
            case SECONDARY_WEAPON_BOMBS:
            case SECONDARY_WEAPON_PROTON_TORPEDOS:
                hud->secondaryWeaponState = 0;
                break;
        }
        if ((getPlayerVehicleId(0) == CRAFT_XWING) && !(areXwingSFoilsOpen(0))) {
            hud->alpha_scaling = 0.0f;
        } else {
            hud->alpha_scaling = 1.0f;
        }
    }
}

struct HudVec3 {
    f32 v[3];
};

/*
 * Full view of a hud_struct with the field types the targeting code uses. hud.h has 0x008 as a u16, 0x020 as a
 * u32, 0x208 as two u32 words, 0x218 as a u32 and 0x21C as a Vec3f array; the code stores bytes at 0x008, floats
 * at 0x020/0x20C/0x214/0x218 (0x214 is a u32 there too), a u16 at 0x208 and copies 0x21C as a 12-byte struct.
 */
struct HudInstance {
    /* 0x000 */ u8 secondaryWeapon;
    /* 0x001 */ u8 secondaryWeaponState;
    /* 0x002 */ u8 secondaryWeaponCount;
    /* 0x003 */ u8 secondaryWeaponReset;
    /* 0x004 */ u8 secondaryWeaponIsAdvanced;
    /* 0x005 */ u8 crosshairOnOff;
    /* 0x006 */ u8 fireOnRelease;
    /* 0x007 */ u8 released;
    /* 0x008 */ u8 fade;
    /* 0x009 */ u8 unk009;
    /* 0x00A */ u16 texture_ids[10];
    /* 0x020 */ f32 timer;
    /* 0x024 */ f32 alpha_scaling;
    /* 0x028 */ struct ui_element elements[10];
    /* 0x208 */ u16 target;
    /* 0x20A */ u16 unk20A;
    /* 0x20C */ f32 lockTimer;
    /* 0x210 */ u8 locked;
    /* 0x211 */ u8 unk211;
    /* 0x212 */ u16 lockSlot;
    /* 0x214 */ f32 switchTimer;
    /* 0x218 */ f32 chargeTime;
    /* 0x21C */ struct HudVec3 targetPos;
    /* 0x228 */ u8 hasImpact;
    /* 0x229 */ u8 unk229[3];
    /* 0x22C */ f32 holdTime;
    /* 0x230 */ struct SndEmitter node;
    /* 0x274 */ u8 audioActive;
}; // size 0x278

struct SndEmitterVoiceView;
s32 sndEmitterVoiceID(struct SndEmitterVoiceView *);

u16 findNearestTargetableNpcInRange(f32 *pos, u16 current, struct HudVec3 *out, struct HudInstance *hud, u8 *outGroup,
                                    f32 dt) {
    struct HudVec3 dir;
    struct HudVec3 npcPos;
    struct HudVec3 curPos UB_INIT({0});
    struct HudVec3 bestPos UB_INIT({0});
    struct findActiveNpcInSlotChain_arg1 iter;
    u8 bestGroup UB_INIT(0);
    u16 bestIdx;
    u8 foundCurrent;
    s32 categoryIdx;
    u16 npcIdx;
    u8 curGroup UB_INIT(0);
    f32 dist;
    f32 bestDist UB_INIT(0);
    struct NpcContext *ctx;

    bestIdx = 0xFFFF;
    foundCurrent = 0;
    categoryIdx = 0;
    if (seekerTargetCategories[0] != 0xFFFF) {
        do {
            for (npcIdx = findActiveNpcInSlotChain(gNpcCategoryHeads[seekerTargetCategories[categoryIdx]], &iter); npcIdx != 0xFFFF;
                 npcIdx = revalidateNpcSlotIterator(&iter)) {
                ctx = getNpcContextByIndex(npcIdx);
                if (ctx->flags & 0x100) {
                    continue;
                }
                if (ctx->mesh != 0) {
                    transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh, npcPos.v);
                } else {
                    npcPos = *(struct HudVec3 *)ctx->frame;
                }
                dir.v[0] = npcPos.v[0] - pos[0];
                dir.v[1] = npcPos.v[1] - pos[1];
                dir.v[2] = npcPos.v[2] - pos[2];
                dist = vec3Length(dir.v);
                if (0.0f < dist && dist < 20.0f) {
                    dir.v[0] /= dist;
                    dir.v[1] /= dist;
                    dir.v[2] /= dist;
                    if (vec3Dot(dir.v, pos + 3) > 0.985f) {
                        if (npcIdx == current) {
                            foundCurrent = 1;
                            curPos = npcPos;
                            curGroup = categoryIdx;
                        }
                        if (bestIdx == 0xFFFF || !(bestDist < dist)) {
                            bestIdx = npcIdx;
                            bestDist = dist;
                            bestPos = npcPos;
                            bestGroup = categoryIdx;
                        }
                    }
                }
            }
            categoryIdx++;
        } while (seekerTargetCategories[categoryIdx] != 0xFFFF);
    }
    if (foundCurrent && bestIdx != current) {
        hud->switchTimer += dt;
        if (hud->switchTimer < 2.0f) {
            *out = curPos;
            *outGroup = curGroup;
            return current;
        }
    }
    hud->switchTimer = 0.0f;
    if (bestIdx != 0xFFFF) {
        *out = bestPos;
        *outGroup = bestGroup;
    }
    return bestIdx;
}

/* Sizes of the two result buffers are taken from the stack layout; only the first three words are used here. */
struct HudTerrainHit {
    struct HudVec3 pos;
    u8 unk0C[0x1C];
};

struct HudModelPoint {
    struct HudVec3 pos;
    u8 unk0C[0x24];
};

struct MeshInstance;
extern u8 D_main_bss_80138058[];

s32 projectForwardTerrainImpactPoint(struct HudVec3 *out, f32 *mtx, struct MeshInstance *model) {
    struct HudTerrainHit hit;
    struct HudVec3 pos;
    struct HudVec3 next;
    struct HudVec3 dir;
    struct HudVec3 delta;
    Mat4x3 rot;
    struct HudModelPoint base;
    f32 t;

    computeAttachPointTransform(model, "a", 0, base.pos.v, rot, 0);
    pos = base.pos;
    dir.v[0] = mtx[3] * 4.0f + mtx[9];
    dir.v[1] = mtx[4] * 4.0f + mtx[10] + 2.0f;
    t = 0.0f;
    dir.v[2] = mtx[5] * 4.0f + mtx[11];
    do {
        next.v[0] = pos.v[0] + dir.v[0] * 0.1f;
        next.v[1] = pos.v[1] + dir.v[1] * 0.1f;
        next.v[2] = pos.v[2] + dir.v[2] * 0.1f;
        dir.v[1] += 1.2f;
        delta.v[0] = next.v[0] - pos.v[0];
        delta.v[1] = next.v[1] - pos.v[1];
        delta.v[2] = next.v[2] - pos.v[2];
        if (!raycastTerrain(pos.v, delta.v, D_main_bss_80138058, (f32 *)&hit)) {
            t += 0.1f;
            pos = next;
        } else {
            *out = hit.pos;
            return 1;
        }
    } while (t < 5.0f);
    return 0;
}

u8 updateSecondaryWeaponFireState(u8 idx, f32 dt, f32 *aim, struct MeshInstance *model, u8 fire,
                                     u16 *outTarget, u16 key) {
    struct HudInstance *h;
    struct HudVec3 foundPos;
    u8 group;
    u8 fired;
    u8 disabled;
    u16 npcIdx;
    struct NpcContext *ctx;
    u8 ammo;
    f32 alpha;

    fired = 0;
    h = (struct HudInstance *)&gTargetingHuds[idx];
    h->crosshairOnOff = ((gGameSettings.unlockAndSettingsFlags[0] >> 7) & 1) && !rs64_hidden(RS64_HIDE_SIGHT);
    if (getPlayerVehicleId(0) == CRAFT_XWING && !areXwingSFoilsOpen(0)) {
        disabled = 1;
        if (0.0f < h->alpha_scaling) {
            alpha = h->alpha_scaling - dt * 4.0f;
            h->alpha_scaling = alpha;
            if (alpha < 0.0f) {
                h->alpha_scaling = 0.0f;
            }
        }
    } else {
        if (h->alpha_scaling < 1.0f) {
            alpha = h->alpha_scaling + dt * 4.0f;
            h->alpha_scaling = alpha;
            if (1.0f < alpha) {
                h->alpha_scaling = 1.0f;
            }
        }
        disabled = 0;
    }
    switch (h->secondaryWeapon) {
    case SECONDARY_WEAPON_SEEKER_MISSILES:
    case SECONDARY_WEAPON_SEEKER_TORPEDOS:
        switch (h->secondaryWeaponState) {
        case 0:
            if (fire) {
                if (h->secondaryWeaponCount != 0 && !disabled) {
                    h->secondaryWeaponState = 1;
                    h->fade = 0;
                    h->released = 0;
                    h->chargeTime = 0.0f;
                    h->timer = 0.5f;
                } else {
                    sndFXStart(0x67, 0x5A, 0x40);
                    h->secondaryWeaponState = 4;
                }
            }
            break;
        case 1:
            if (!disabled) {
                h->chargeTime = h->chargeTime + dt;
                h->timer = h->timer - dt;
                if (0.0f < h->timer) {
                    h->fade = 190 - (u32)(h->timer * 190.0f * 2.0f);
                    if (h->fireOnRelease == 0) {
                        if (!fire) {
                            h->released = 1;
                            break;
                        }
                        if (h->released == 0) {
                            break;
                        }
                        if (h->chargeTime < 0.42f) {
                            h->released = 0;
                            fired = 1;
                            h->unk211 = 1;
                        } else {
                            h->released = 0;
                        }
                    } else {
                        if (fire) {
                            break;
                        }
                        h->released = 1;
                    }
                } else {
                    h->fade = 190;
                    h->secondaryWeaponState = 2;
                    h->target = 0xFFFF;
                    h->locked = 0;
                    h->lockSlot = 0xFFFF;
                    break;
                }
            }
            h->timer = 0.5f - h->timer;
            h->secondaryWeaponState = 3;
            break;
        case 2:
            if (disabled) {
                if (h->locked) {
                    destroyNpcSlotChain(h->lockSlot);
                }
                h->target = 0xFFFF;
                h->locked = 0;
                h->timer = 0.5f;
                h->secondaryWeaponState = 3;
                break;
            }
            npcIdx = findNearestTargetableNpcInRange(aim, h->target, &foundPos, h, &group, dt);
            if (h->locked == 0) {
                if (npcIdx != 0xFFFF && npcIdx == h->target) {
                    h->lockTimer = h->lockTimer - dt;
                    if (h->lockTimer < 0.0f) {
                        h->locked = 1;
                        h->targetPos = foundPos;
                        h->lockTimer = 2.5f;
                        h->lockSlot = createNpcReference(key, h->target);
                        if (group >= 4) {
                            sndFXStart(0x69, 0x6E, 0xFF);
                        } else {
                            sndFXStart(0x68, 0x6E, 0xFF);
                        }
                    }
                } else {
                    h->target = npcIdx;
                    h->lockTimer = 0.8f;
                }
            } else if (npcIdx != h->target) {
                h->lockTimer = h->lockTimer - dt;
                if (0.0f <= h->lockTimer) {
                    if (getNextNpcIndexInChain(h->lockSlot) != 0xFFFF) {
                        ctx = getNpcContextByIndex(h->target);
                        if (ctx) {
                            if (ctx->mesh != 0) {
                                transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh,
                                                           h->targetPos.v);
                            } else {
                                h->targetPos = *(struct HudVec3 *)ctx->frame;
                            }
                        }
                    } else {
                    shortDrop:
                        h->lockTimer = 0.8f;
                        goto drop;
                    }
                } else {
                drop:
                    h->locked = 0;
                    h->target = 0xFFFF;
                    destroyNpcSlotChain(h->lockSlot);
                }
            } else {
                h->targetPos = foundPos;
                h->lockTimer = 2.5f;
                if (getNextNpcIndexInChain(h->lockSlot) == 0xFFFF) {
                    goto shortDrop;
                }
            }
            if (h->fireOnRelease == 0) {
                if (!fire) {
                    h->released = 1;
                    break;
                }
                if (h->released == 0) {
                    break;
                }
                h->released = 0;
            } else if (fire) {
                break;
            }
            if (h->locked) {
                *outTarget = h->target;
                destroyNpcSlotChain(h->lockSlot);
                fired = 1;
            }
            h->target = 0xFFFF;
            h->locked = 0;
            h->timer = 0.5f;
            h->secondaryWeaponState = 3;
            break;
        case 3:
            h->timer = h->timer - dt;
            if (0.0f < h->timer) {
                h->fade = (u32)(h->timer * 190.0f * 2.0f);
                if (disabled) {
                    break;
                }
                if (h->fireOnRelease == 0) {
                    if (!fire) {
                        h->released = 1;
                        break;
                    }
                    if (h->released == 0) {
                        break;
                    }
                    h->released = 0;
                } else if (!fire) {
                    break;
                }
                if (h->secondaryWeaponCount == 0) {
                    break;
                }
                h->timer = 0.5f;
                h->secondaryWeaponState = 1;
            } else {
                h->fade = 0;
                h->secondaryWeaponState = 0;
            }
            break;
        case 4:
            if (!fire) {
                h->secondaryWeaponState = 0;
            }
            break;
        }
        break;
    case SECONDARY_WEAPON_BOMBS:
        switch (h->secondaryWeaponState) {
        case 0:
            if (fire) {
                if (h->secondaryWeaponCount != 0 && !disabled) {
                    if (0.0f < aim[7]) {
                        h->secondaryWeaponState = 1;
                        h->fade = 0;
                        h->released = 0;
                        h->timer = 0.5f;
                    }
                } else {
                    sndFXStart(0x67, 0x5A, 0x40);
                    h->secondaryWeaponState = 4;
                }
            }
            break;
        case 1:
            if (!disabled) {
                h->timer = h->timer - dt;
                if (0.0f < h->timer) {
                    h->fade = 200 - (u32)(h->timer * 200.0f * 2.0f);
                } else {
                    h->fade = 200;
                    h->secondaryWeaponState = 2;
                }
                h->hasImpact = projectForwardTerrainImpactPoint(&h->targetPos, aim, model);
                if (h->fireOnRelease == 0) {
                    if (!fire) {
                        h->released = 1;
                    } else if (h->released != 0) {
                        h->released = 0;
                        fired = 1;
                        goto bombArmedTail;
                    }
                } else if (!fire) {
                    fired = 1;
                    goto bombArmedTail;
                }
                if (!(aim[7] <= 0.0f)) {
                    break;
                }
            }
        bombArmedTail:
            h->timer = 0.5f - h->timer;
            h->secondaryWeaponState = 3;
            break;
        case 2:
            h->hasImpact = projectForwardTerrainImpactPoint(&h->targetPos, aim, model);
            if (!disabled) {
                if (h->fireOnRelease != 0) {
                    if (!fire) {
                        fired = 1;
                        goto bombReadyTail;
                    }
                } else if (!fire) {
                    h->released = 1;
                } else if (h->released != 0) {
                    h->released = 0;
                    fired = 1;
                    goto bombReadyTail;
                }
                if (!(aim[7] <= 0.0f)) {
                    break;
                }
            }
        bombReadyTail:
            h->timer = 0.5f;
            h->secondaryWeaponState = 3;
            break;
        case 3:
            h->timer = h->timer - dt;
            if (0.0f < h->timer) {
                h->fade = (u32)(h->timer * 200.0f * 2.0f);
            } else {
                h->fade = 0;
                if (fire) {
                    h->secondaryWeaponState = 4;
                } else {
                    h->secondaryWeaponState = 0;
                }
            }
            h->hasImpact = projectForwardTerrainImpactPoint(&h->targetPos, aim, model);
            if (disabled) {
                break;
            }
            if (h->secondaryWeaponCount == 0) {
                break;
            }
            if (!(0.0f < aim[7])) {
                break;
            }
            if (h->fireOnRelease == 0) {
                if (!fire) {
                    h->released = 1;
                    break;
                }
                if (h->released == 0) {
                    break;
                }
                h->released = 0;
            } else if (!fire) {
                break;
            }
            h->timer = 0.5f;
            h->secondaryWeaponState = 1;
            break;
        case 4:
            if (!fire) {
                h->secondaryWeaponState = 0;
            }
            break;
        }
        break;
    case SECONDARY_WEAPON_MISSLES:
    case SECONDARY_WEAPON_PROTON_TORPEDOS:
    case SECONDARY_WEAPON_CLUSTER_MISSILES:
    case SECONDARY_WEAPON_SEEKER_CLUSTER_MISSILES:
        switch (h->secondaryWeaponState) {
        case 0:
            if (fire) {
                if (h->secondaryWeaponCount != 0 && !disabled) {
                    fired = 1;
                } else {
                    sndFXStart(0x67, 0x5A, 0x40);
                }
                h->secondaryWeaponState = 1;
            }
            break;
        case 1:
            if (!fire) {
                h->secondaryWeaponState = 0;
            }
            break;
        }
        break;
    case SECONDARY_WEAPON_ION_CANNON:
        switch (h->secondaryWeaponState) {
        case 0:
            if (fire) {
                if (h->secondaryWeaponCount != 0 && !disabled) {
                    h->secondaryWeaponState = 1;
                    h->holdTime = 0.0f;
                    sndAddEmitter((struct SndEmitter *)&h->node, (struct SndFVector *)aim,
                                     (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 7, 0x3A, 0x64, 0x3C);
                    sndFXPitchBend(sndEmitterVoiceID((struct SndEmitterVoiceView *)&h->node), 0);
                    h->audioActive = 1;
                } else {
                    sndFXStart(0x67, 0x5A, 0x40);
                    h->secondaryWeaponState = 2;
                }
            }
            break;
        case 1:
            h->holdTime = h->holdTime + dt;
            dt = h->holdTime / 3.0f + 0.1f;
            if (1.0f < dt) {
                dt = 1.0f;
            }
            if (!fire || disabled) {
                sndRemoveEmitter(&h->node);
                h->audioActive = 0;
                if (disabled) {
                    h->secondaryWeaponState = 2;
                } else {
                    h->secondaryWeaponState = 0;
                    if (0.0f < h->holdTime) {
                        fired = 1;
                    }
                }
            } else {
                sndUpdateEmitter((struct SndEmitter *)&h->node, (struct SndFVector *)aim,
                                          (struct SndFVector *)(aim + 9), 0x64);
                sndFXPitchBend(sndEmitterVoiceID((struct SndEmitterVoiceView *)&h->node),
                                       (u32)(dt * 16383.0f));
            }
            break;
        case 2:
            if (!fire) {
                h->secondaryWeaponState = 0;
            }
            break;
        }
        break;
    }
    ammo = h->secondaryWeaponCount;
    if (ammo != 0xFF && fired && ammo != 0) {
        h->secondaryWeaponCount = ammo - 1;
    }
    return fired;
}


/* The view a HUD frame is drawn into: screen size, field of view, view matrix and the ui_element draw list. */
struct HudCam {
    /* 0x00 */ void *pad00[2];
    /* 0x08 */ struct ui_element *tail;
    /* 0x0C */ void *pad0C;
    /* 0x10 */ s32 width;
    /* 0x14 */ s32 height;
    /* 0x18 */ u8 pad18[8];
    /* 0x20 */ f32 fov;
    /* 0x24 */ f32 nearZ;
    /* 0x28 */ f32 farZ;
    /* 0x2C */ Mat4x3 mtx;
};

u8 isTowCableDetached(void);
f32 cosf(f32);
f32 sinf(f32);


static inline void setCrosshairRingColor(struct rgba *c, u8 on, u8 bomb, u8 seeker, u8 fade, f32 alpha) {
    if (on) {
        if (bomb) {
            c->r = 0;
            c->g = 0xFF;
            c->b = 0;
            c->a = (1.0f - fade / 200.0f) * 100.0f;
        } else if (seeker) {
            c->r = 0;
            c->g = 0xFF;
            c->b = 0;
            c->a = (1.0f - fade / 190.0f) * 100.0f;
        } else {
            c->r = 0;
            c->g = 0xFF;
            c->b = 0;
            c->a = 100;
        }
    }
    c->a = c->a * alpha;
}

/* Positions the crosshair rings (and the seeker lock and bomb markers) of HUD instance idx in the view *cam. */
void updatePlayerHudFrame(u8 idx, struct HudCam **cam, f32 *aim) {
    f32 screenPts[3][3]; /* only two points are used; three set the frame layout (viewPos at sp+0x38) */
    Vec3f viewPos;
    struct HudInstance *h;
    f32 scaleX;
    f32 scaleY;
    f32 focal;
    f32 markerScaleX;
    f32 markerScaleY;
    f32 *camMtx UB_INIT(0);
    u32 i;
    u8 seeker;
    u8 bomb;

    if (gMissionFlags & 0x100) {
        return;
    }
    h = (struct HudInstance *)&gTargetingHuds[idx];
    if (h->crosshairOnOff && getPlayerVehicleId(0) == CRAFT_SNOWSPEEDER && !isTowCableDetached()) {
        return;
    }
    scaleX = (f32)(*cam)->width / 320.0f;
    scaleY = (f32)(*cam)->height / 240.0f;
    if (h->crosshairOnOff || ((h->secondaryWeapon == SECONDARY_WEAPON_SEEKER_MISSILES ||
                               h->secondaryWeapon == SECONDARY_WEAPON_SEEKER_TORPEDOS) &&
                              h->secondaryWeaponState != 0)) {
        if (getPlayerVehicleId(0) == CRAFT_SNOWSPEEDER) {
            viewPos[0] = aim[6] * 0.35f;
            viewPos[1] = aim[7] * 0.35f;
            viewPos[2] = aim[8] * 0.35f;
        } else if (getPlayerVehicleId(0) == CRAFT_T16) {
            viewPos[0] = aim[6] * 0.7f;
            viewPos[1] = aim[7] * 0.7f;
            viewPos[2] = aim[8] * 0.7f;
        } else {
            viewPos[0] = viewPos[1] = viewPos[2] = 0.0f;
        }
        if (gSceneViewSlots[0].camera->viewMode != 3) {
            screenPts[0][0] = aim[0] + viewPos[0] * 0.3f + aim[3] * 2.0f;
            screenPts[0][1] = aim[1] + viewPos[1] * 0.3f + aim[4] * 2.0f;
            screenPts[0][2] = aim[2] + viewPos[2] * 0.3f + aim[5] * 2.0f;
            screenPts[1][0] = aim[0] + viewPos[0] + aim[3] * 6.0f;
            screenPts[1][1] = aim[1] + viewPos[1] + aim[4] * 6.0f;
            screenPts[1][2] = aim[2] + viewPos[2] + aim[5] * 6.0f;
        } else {
            // original game bug, kept to match: if vehicle slot 0 is inactive, camMtx is never set and camMtx[9..11] is
            // read unset (the same in the other camera-mode-3 block of this function).
            for (i = 0; i < 1; i++) {
                if (gSceneViewSlots[i].active) {
                    camMtx = gSceneViewSlots[i].camera->mtx.m[0];
                    break;
                }
            }
            if (getPlayerVehicleId(0) != CRAFT_SNOWSPEEDER) {
                screenPts[0][0] = screenPts[1][0] = camMtx[9] + aim[3] * 2.0f;
                screenPts[0][1] = screenPts[1][1] = camMtx[10] + aim[4] * 2.0f;
                screenPts[0][2] = screenPts[1][2] = camMtx[11] + aim[5] * 2.0f;
            } else {
                screenPts[0][0] = screenPts[1][0] = camMtx[9] + aim[3] * 2.0f;
                screenPts[0][1] = screenPts[1][1] = camMtx[10] + aim[4] * 2.0f + 0.2f;
                screenPts[0][2] = screenPts[1][2] = camMtx[11] + aim[5] * 2.0f;
            }
        }
        focal = (*cam)->fov * 0.008726646f;
        focal = cosf(focal) / sinf(focal);
        for (i = 0; i < 2; i++) {
            transformVec3ByMat34((*cam)->mtx, screenPts[i], viewPos);
            screenPts[i][0] = viewPos[0] * focal / viewPos[2] * 0.75f;
            screenPts[i][1] = viewPos[1] * focal / viewPos[2];
            screenPts[i][2] = viewPos[2];
        }
        h->elements[0].xpos = (f32)((*cam)->width / 2) * screenPts[0][0] - scaleX * 16.0f;
        h->elements[0].ypos = (f32)((*cam)->height / 2) * screenPts[0][1] - scaleY * 16.0f;
        h->elements[0].width_scale = (f32)(*cam)->width * 0.003125f;
        h->elements[0].height_scale = (f32)(*cam)->height * 0.004166667f;
        seeker = h->secondaryWeaponState != 0;
        bomb = 0;
        if (h->secondaryWeapon == SECONDARY_WEAPON_BOMBS) {
            bomb = seeker;
        }
        setCrosshairRingColor(&h->elements[0].rgba, h->crosshairOnOff, bomb, seeker, h->fade, h->alpha_scaling);
        h->elements[0].prev = (*cam)->tail;
        if (h->elements[0].prev != NULL) {
            (*cam)->tail->next = &h->elements[0];
        }
        h->elements[0].next = NULL;
        (*cam)->tail = &h->elements[0];
        h->elements[1].xpos = (f32)((*cam)->width / 2) * screenPts[1][0] - scaleX * 8.0f;
        h->elements[1].ypos = (f32)((*cam)->height / 2) * screenPts[1][1] - scaleY * 8.0f;
        h->elements[1].width_scale = (f32)(*cam)->width * 0.003125f;
        h->elements[1].height_scale = (f32)(*cam)->height * 0.004166667f;
        seeker = h->secondaryWeaponState != 0;
        bomb = 0;
        if (h->secondaryWeapon == SECONDARY_WEAPON_BOMBS) {
            bomb = seeker;
        }
        setCrosshairRingColor(&h->elements[1].rgba, h->crosshairOnOff, bomb, seeker, h->fade, h->alpha_scaling);
        h->elements[1].prev = (*cam)->tail;
        if (h->elements[1].prev != NULL) {
            (*cam)->tail->next = &h->elements[1];
        }
        h->elements[1].next = NULL;
        (*cam)->tail = &h->elements[1];
    }
    switch (h->secondaryWeapon) {
    case SECONDARY_WEAPON_SEEKER_MISSILES:
    case SECONDARY_WEAPON_SEEKER_TORPEDOS:
        if (h->secondaryWeaponState == 0) {
            break;
        }
        if (gSceneViewSlots[0].camera->viewMode != 3) {
            screenPts[0][0] = aim[0] + aim[3] * 2.0f;
            screenPts[0][1] = aim[1] + aim[4] * 2.0f;
            screenPts[0][2] = aim[2] + aim[5] * 2.0f;
            screenPts[1][0] = aim[0] + aim[3] * 6.0f;
            screenPts[1][1] = aim[1] + aim[4] * 6.0f;
            screenPts[1][2] = aim[2] + aim[5] * 6.0f;
        } else {
            // original game bug, kept to match: if vehicle slot 0 is inactive, camMtx is never set and camMtx[9..11] is
            // read unset (the same in the other camera-mode-3 block of this function).
            for (i = 0; i < 1; i++) {
                if (gSceneViewSlots[i].active) {
                    camMtx = gSceneViewSlots[i].camera->mtx.m[0];
                    break;
                }
            }
            if (getPlayerVehicleId(0) != CRAFT_SNOWSPEEDER) {
                screenPts[0][0] = screenPts[1][0] = camMtx[9] + aim[3] * 2.0f;
                screenPts[0][1] = screenPts[1][1] = camMtx[10] + aim[4] * 2.0f;
                screenPts[0][2] = screenPts[1][2] = camMtx[11] + aim[5] * 2.0f;
            } else {
                screenPts[0][0] = screenPts[1][0] = camMtx[9] + aim[3] * 2.0f;
                screenPts[0][1] = screenPts[1][1] = camMtx[10] + aim[4] * 2.0f + 0.2f;
                screenPts[0][2] = screenPts[1][2] = camMtx[11] + aim[5] * 2.0f;
            }
        }
        focal = (*cam)->fov * 0.008726646f;
        focal = cosf(focal) / sinf(focal);
        for (i = 0; i < 2; i++) {
            transformVec3ByMat34((*cam)->mtx, screenPts[i], viewPos);
            screenPts[i][0] = viewPos[0] * focal / viewPos[2] * 0.75f;
            screenPts[i][1] = viewPos[1] * focal / viewPos[2];
            screenPts[i][2] = viewPos[2];
        }
        h->elements[8].xpos = (f32)((*cam)->width / 2) * screenPts[0][0] - scaleX * 16.0f;
        h->elements[8].ypos = (f32)((*cam)->height / 2) * screenPts[0][1] - scaleY * 16.0f;
        h->elements[8].width_scale = (f32)(*cam)->width * 0.003125f;
        h->elements[8].height_scale = (f32)(*cam)->height * 0.004166667f;
        h->elements[8].rgba.a = h->fade * h->alpha_scaling;
        h->elements[8].prev = (*cam)->tail;
        if (h->elements[8].prev != NULL) {
            (*cam)->tail->next = &h->elements[8];
        }
        h->elements[8].next = NULL;
        (*cam)->tail = &h->elements[8];
        h->elements[9].xpos = (f32)((*cam)->width / 2) * screenPts[1][0] - scaleX * 8.0f;
        h->elements[9].ypos = (f32)((*cam)->height / 2) * screenPts[1][1] - scaleY * 8.0f;
        h->elements[9].width_scale = (f32)(*cam)->width * 0.003125f;
        h->elements[9].height_scale = (f32)(*cam)->height * 0.004166667f;
        h->elements[9].rgba.a = h->elements[8].rgba.a;
        h->elements[9].prev = (*cam)->tail;
        if (h->elements[9].prev != NULL) {
            (*cam)->tail->next = &h->elements[9];
        }
        h->elements[9].next = NULL;
        (*cam)->tail = &h->elements[9];
        if (!h->locked || getNextNpcIndexInChain(h->lockSlot) == 0xFFFF) {
            break;
        }
        *(struct HudVec3 *)screenPts[0] = h->targetPos;
        focal = (*cam)->fov * 0.008726646f;
        focal = cosf(focal) / sinf(focal);
        transformVec3ByMat34((*cam)->mtx, screenPts[0], viewPos);
        if (viewPos[2] < 0.1f) {
            goto lost;
        }
        screenPts[0][0] = viewPos[0] * focal / viewPos[2] * 0.75f;
        screenPts[0][1] = viewPos[1] * focal / viewPos[2];
        screenPts[0][2] = viewPos[2];
        if (fabsfAsm(screenPts[0][0]) > 1.1f || fabsfAsm(screenPts[0][1]) > 1.1f) {
        lost:
            destroyNpcSlotChain(h->lockSlot);
            h->locked = 0;
            h->target = 0xFFFF;
            break;
        }
        markerScaleX = focal * 3.0f / screenPts[0][2];
        markerScaleX = (markerScaleX < 1.0f) ? 1.0f : (markerScaleX > 5.0f) ? 5.0f : markerScaleX;
        markerScaleY = markerScaleX * (f32)(*cam)->height / 240.0f;
        markerScaleX = markerScaleX * ((f32)(*cam)->width / 320.0f);
        for (i = 0; i < 5; i++) {
            h->elements[i + 3].xpos = (f32)((*cam)->width / 2) * screenPts[0][0] + lockMarkerOffsets[i].x * markerScaleX -
                                      lockMarkerPixelAnchors[i].x * scaleX;
            h->elements[i + 3].ypos = (f32)((*cam)->height / 2) * screenPts[0][1] + lockMarkerOffsets[i].y * markerScaleY -
                                      lockMarkerPixelAnchors[i].y * scaleY;
            h->elements[i + 3].width_scale = (f32)(*cam)->width * 0.003125f;
            h->elements[i + 3].height_scale = (f32)(*cam)->height * 0.004166667f;
            h->elements[i + 3].prev = (*cam)->tail;
            if (h->elements[i + 3].prev != NULL) {
                (*cam)->tail->next = &h->elements[i + 3];
            }
            h->elements[i + 3].next = NULL;
            (*cam)->tail = &h->elements[i + 3];
        }
        break;
    case SECONDARY_WEAPON_BOMBS:
        if (h->secondaryWeaponState == 0 || !h->hasImpact) {
            break;
        }
        focal = (*cam)->fov * 0.008726646f;
        focal = cosf(focal) / sinf(focal);
        transformVec3ByMat34((*cam)->mtx, h->targetPos.v, screenPts[0]);
        if ((*cam)->nearZ < screenPts[0][2] && screenPts[0][2] < (*cam)->farZ) {
            screenPts[0][0] = screenPts[0][0] * focal / screenPts[0][2] * 0.75f;
            screenPts[0][1] = screenPts[0][1] * focal / screenPts[0][2];
            if (fabsfAsm(screenPts[0][0]) < 1.1f && fabsfAsm(screenPts[0][1]) < 1.1f) {
                h->elements[2].xpos = (f32)((*cam)->width / 2) * screenPts[0][0] - scaleX * 10.0f;
                h->elements[2].ypos = (f32)((*cam)->height / 2) * screenPts[0][1] - scaleY * 10.0f;
                h->elements[2].width_scale = (f32)(*cam)->width * 0.003125f;
                h->elements[2].height_scale = (f32)(*cam)->height * 0.004166667f;
                h->elements[2].rgba.a = h->fade;
                h->elements[2].prev = (*cam)->tail;
                if (h->elements[2].prev != NULL) {
                    (*cam)->tail->next = &h->elements[2];
                }
                h->elements[2].next = NULL;
                (*cam)->tail = &h->elements[2];
            }
        }
        break;
    }
}

void teardownHudInstancesAndUnbindNpcs(void) {
    u32 i;

    for (i = 0; i < 10;  i++) {
        releaseMaterialSlot(gTargetingHuds[0].texture_ids[i]);
    }
    for (i = 0; i < 2;  i++) {
        if (((gTargetingHuds[i].secondaryWeapon == SECONDARY_WEAPON_SEEKER_MISSILES)
            || (gTargetingHuds[i].secondaryWeapon == SECONDARY_WEAPON_SEEKER_TORPEDOS))
            && (gTargetingHuds[i].locked != 0)) {
            destroyNpcSlotChain(gTargetingHuds[i].lockSlot);
        }
        if (gTargetingHuds[i].audioActive != 0) {
            sndRemoveEmitter(&gTargetingHuds[i].node);
        }
    }
}

/*
 * Argument block of the 0xA message sent to a spawned missile's slot chain (0x20 bytes on the stack): the
 * GuidedSetMsg of guided_effect_npcs.c. steerPeriod is an f32 there; this file only ever stores integer 0.
 */
struct HudCueArgs {
    /* 0x00 */ s16 id;
    /* 0x02 */ u16 target;
    /* 0x04 */ s32 steerPeriod;
    /* 0x08 */ f32 lifetime;
    /* 0x0C */ f32 maxSpeed;
    /* 0x10 */ f32 turnRate;
    /* 0x14 */ u8 avoidTerrain;
    /* 0x15 */ u8 pad15[0xB];
};

void accumulateVectorInObjectFrame(f32 *out, f32 *local, f32 *frame);

void fireSecondaryWeapon(u8 idx, u16 owner, f32 *aim, struct MeshInstance *model, s32 weapon,
                                     s32 side, u16 target) {
    Mat4x3 muzzleFrame;
    Mat4x3 rot;
    Mat4x3 basis;
    struct HudCueArgs args;
    f32 scale[3];
    struct hud_struct *h;
    u16 cueSlot;
    f32 one;
    f32 charge;
    f32 sizeCharge;

    switch (weapon) {
    case SECONDARY_WEAPON_SEEKER_MISSILES:
    case SECONDARY_WEAPON_SEEKER_TORPEDOS:
        {
            struct hud_struct *huds = gTargetingHuds;

            h = &huds[idx];
        }
        if (h->fireUnguided != 0) {
            h->fireUnguided = 0;
            goto unguided;
        }
        computeAttachPointTransform(model, "scnd", side, muzzleFrame[0], rot, 0);
        if (weapon == SECONDARY_WEAPON_SEEKER_MISSILES) {
            cueSlot = dispatchCueByCategory(0xA, owner, muzzleFrame[0], secondaryProjectileScale, 1, 4.0f,
                                        seekerMissileStrengthScales[h->secondaryWeaponIsAdvanced]);
            args.maxSpeed = seekerMissileMaxSpeeds[h->secondaryWeaponIsAdvanced];
            args.turnRate = seekerMissileTurnRates[h->secondaryWeaponIsAdvanced];
        } else {
            cueSlot = dispatchCueByCategory(0xD, owner, muzzleFrame[0], secondaryProjectileScale, 1, 4.0f,
                                        seekerTorpedoStrengthScales[h->secondaryWeaponIsAdvanced]);
            args.maxSpeed = seekerTorpedoMaxSpeeds[h->secondaryWeaponIsAdvanced];
            args.turnRate = seekerTorpedoTurnRates[h->secondaryWeaponIsAdvanced];
        }
        args.id = 0;
        args.target = target;
        args.steerPeriod = 0;
        args.avoidTerrain = 0;
        args.lifetime = 10.0f;
        slotDispatcherIter(cueSlot, 0xA, &args);
        if (weapon == SECONDARY_WEAPON_SEEKER_MISSILES) {
            sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 0, 0x46,
                             0x78, 0);
        } else {
            sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 0, 0x46,
                             0x78, 0);
        }
        break;
    case SECONDARY_WEAPON_BOMBS:
        computeAttachPointTransform(model, "zb", 0, muzzleFrame[0], rot, 0);
        muzzleFrame[3][0] = aim[3] * 4.0f + aim[9];
        muzzleFrame[3][1] = aim[4] * 4.0f + aim[10] + 2.0f;
        muzzleFrame[3][2] = aim[5] * 4.0f + aim[11];
        dispatchCueByCategory(8, owner, muzzleFrame[0], NULL, 0, 0.0f,
                              bombStrengthScales[gTargetingHuds[idx].secondaryWeaponIsAdvanced]);
        sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 0, 0x47, 0x78,
                         0);
        break;
    case SECONDARY_WEAPON_MISSLES:
    case SECONDARY_WEAPON_PROTON_TORPEDOS:
    unguided:
        computeAttachPointTransform(model, "scnd", side, muzzleFrame[0], rot, 0);
        if (weapon == SECONDARY_WEAPON_MISSLES) {
            dispatchCueByCategory(0xA, owner, muzzleFrame[0], secondaryProjectileScale, 1,
                                  missileSpeeds[gTargetingHuds[idx].secondaryWeaponIsAdvanced],
                                  missileStrengthScales[gTargetingHuds[idx].secondaryWeaponIsAdvanced]);
            sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 0, 0x46,
                             0x78, 0);
        } else {
            dispatchCueByCategory(0xD, owner, muzzleFrame[0], secondaryProjectileScale, 1,
                                  torpedoSpeeds[gTargetingHuds[idx].secondaryWeaponIsAdvanced],
                                  torpedoStrengthScales[gTargetingHuds[idx].secondaryWeaponIsAdvanced]);
            sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 0, 0x46,
                             0x78, 0);
        }
        break;
    case SECONDARY_WEAPON_CLUSTER_MISSILES:
    case SECONDARY_WEAPON_SEEKER_CLUSTER_MISSILES:
        computeAttachPointTransform(model, "scnd", side, muzzleFrame[0], rot, 0);
        cueSlot = dispatchCueByCategory(0xE, owner, muzzleFrame[0], secondaryProjectileScale, 1,
                                    clusterMissileSpeeds[gTargetingHuds[idx].secondaryWeaponIsAdvanced],
                                    clusterMissileStrengthScales[gTargetingHuds[idx].secondaryWeaponIsAdvanced]);
        if (weapon == SECONDARY_WEAPON_SEEKER_CLUSTER_MISSILES) {
            args.id = 0;
            slotDispatcherIter(cueSlot, 0xA, &args);
        }
        sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 18.0f, 0.2f, 0, 0x46, 0x78,
                         0);
        break;
    case SECONDARY_WEAPON_ION_CANNON:
        computeAttachPointTransform(model, "scnd", side, muzzleFrame[0], rot, 0);
        if (gSceneViewSlots[gPlayers[0].inner.playerIndex].camera->viewMode == 3 && gPlayers[0].inner.craftType == 1) {
            accumulateVectorInObjectFrame(muzzleFrame[0], ionCannonCockpitOffset, (f32 *)&gPlayers[0].inner);
        }
        one = 1.0f;
        buildMat34FromFrame(basis, muzzleFrame, one);
        {
            struct HudInstance *huds = (struct HudInstance *)gTargetingHuds;

            charge = huds[idx].holdTime / 3.0f;
        }
        if (one < charge) {
            charge = one;
        }
        sizeCharge = charge;
        if (charge < 0.25f) {
            sizeCharge = 0.25f;
        }
        scale[0] = sizeCharge * 3.0f;
        scale[1] = sizeCharge * 3.0f;
        scale[2] = sizeCharge * 5.0f;
        charge = charge + 0.1f;
        if (one < charge) {
            charge = one;
        }
        dispatchCueByCategory(0xC, owner, muzzleFrame[0], scale, 1, 10.0f, charge * 4.0f);
        sndAddEmitter(NULL, (struct SndFVector *)aim, (struct SndFVector *)(aim + 9), 20.0f, 0.2f, 0, 0x34, 0x78,
                         0x3C);
        break;
    }
}

u8 refreshPlayerSecondaryWeaponHud(u8 hudIdx) {
    s32 isAdvanced;

    if (hudIdx == SECONDARY_WEAPON_UNUSED) {
        switch (gMissionState.secondaryWeapon) {
            case SECONDARY_WEAPON_MISSLES:
            case SECONDARY_WEAPON_SEEKER_MISSILES:
                isAdvanced = (gGameSettings.unlockAndSettingsFlags[0] >> 0xA) & 1;
                break;
            case SECONDARY_WEAPON_PROTON_TORPEDOS:
            case SECONDARY_WEAPON_SEEKER_TORPEDOS:
                isAdvanced = (gGameSettings.unlockAndSettingsFlags[0] >> 0xC) & 1;
                break;
            case SECONDARY_WEAPON_BOMBS:
                isAdvanced = (gGameSettings.unlockAndSettingsFlags[0] >> 0xF) & 1;
                break;
            default:
                isAdvanced = 0;
                break;
        }
    } else {
        isAdvanced = 0;
    }
    return configurePlayerSecondaryWeaponHud(hudIdx, gMissionState.secondaryWeapon, gMissionState.secondaryWeaponMax, isAdvanced);
}

void resetTargetingHudStates(void) {
    u8 i;
    struct hud_struct *hud;

    for (i = 0; i < 2;  i++) {
        hud = &gTargetingHuds[i];
        switch (hud->secondaryWeapon) {
        case SECONDARY_WEAPON_SEEKER_MISSILES:
        case SECONDARY_WEAPON_SEEKER_TORPEDOS:
            hud->secondaryWeaponState = 0;
            hud->locked = 0;
            hud->fireUnguided = 0;
            break;
        case SECONDARY_WEAPON_ION_CANNON:
        case SECONDARY_WEAPON_MISSLES:
        case SECONDARY_WEAPON_BOMBS:
        case SECONDARY_WEAPON_PROTON_TORPEDOS:
            hud->secondaryWeaponState = 0;
            break;
        }
        if (getPlayerVehicleId(0) != CRAFT_XWING) {
            hud->alpha_scaling = 1.0f;
        } else if (!areXwingSFoilsOpen(0U)) {
            hud->alpha_scaling = 0.0f;
        } else {
            hud->alpha_scaling = 1.0f;
        }
    }
}

void resetSecondaryWeaponCount(void) {
    u8 i;

    for (i = 0; i < 2; i++) {
        gTargetingHuds[i].secondaryWeaponCount = gTargetingHuds[i].secondaryWeaponReset;
    }
}

struct UnkHudVec3Words {
    s32 v[3];
};

s32 getBombImpactPoint(struct UnkHudVec3Words *out) {
    struct hud_struct *hud = gTargetingHuds;

    if (hud->secondaryWeapon == 4 && hud->secondaryWeaponState != 0 && hud->hasImpact != 0) {
        *out = *(struct UnkHudVec3Words *)hud->targetPos;
        return 1;
    }
    return 0;
}

u8 isBombSightActive(void) {
    s32 active;

    active = 0;
    if (gTargetingHuds[0].secondaryWeapon == SECONDARY_WEAPON_BOMBS) {
        active = gTargetingHuds[0].secondaryWeaponState > 0U;
    }
    return active;
}

u8 getHudSecondaryWeaponCount(void) {
    return gTargetingHuds[0].secondaryWeaponCount;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/hud_targeting", fake_func_800FEF04);

// DO NOT DELTE ME I AM REQUIRED FOR MATCHING
const u32 rodata_pad_0FCA20[] = {
    0x00000000,
    0x8FC20024,
};
