// The snowspeeder tow cable. A ring of 60 TowCableSegment
// meshes ("gnrc_stuff/tow_cable", object "cable") is laid behind the speeder while the cable pays out, pulled
// toward the AT-AT's four leg points once the laps are done, and dropped onto the terrain when released.
// TowCableState is the state machine. Entry points, all called from player_snow_speeder.c: loadTowCableSegments,
// freeTowCableSegments, resetTowCable, fireTowCable, updateTowCable, renderTowCable, countTowCableLaps,
// releaseTowCable, tightenTowCable, dropTowCableOnAtAtFall, isTowCableDetached (also used by the HUD).
#include "common.h"
#include "game_settings.h"

#include "main/main_heap.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/terrain_sampling.h"
#include "mission_overlay/tow_cable.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "main/scene_slots.h"

f32 gTowCableUpAxis[3] = { 0.0f, 1.0f, 0.0f };
u32 D_mission_overlay_8010967C = 0x0C00A467;

struct TowCableSegment *gTowCableSegments;
struct TowCableState gTowCableState;

void computeTowCableEnd(struct TowCableState *state) {
    if (gTowCableSegments[state->head].active != 0) {
        state->endPos[0] = gTowCableSegments[state->head].pos[0] + gTowCableSegments[state->head].matrix[0][2];
        state->endPos[1] = gTowCableSegments[state->head].pos[1] + gTowCableSegments[state->head].matrix[1][2];
        state->endPos[2] = gTowCableSegments[state->head].pos[2] + gTowCableSegments[state->head].matrix[2][2];
    } else {
        state->endPos[0] = state->endPos[1] = state->endPos[2] = 0.0f;
    }
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/tow_cable", strTowCablePath);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/tow_cable", strTowCableObject);

extern u8 D_main_bss_80138058[];

typedef struct { f32 x, y, z; } CableV3;

/* Builds a segment matrix at pos pointing along dir (unit), scaled to len along z and thin across, into dst. */
static inline void buildTowSegmentMatrix(f32 *dir, f32 *pos, f32 len, struct TowCableSegment *dst) {
    Mat4x3 m;
    Mat4x3 scale;
    Vec3f right;
    Vec3f up;

    m[3][0] = pos[0];
    m[3][1] = pos[1];
    m[3][2] = pos[2];
    m[0][2] = dir[0];
    m[1][2] = dir[1];
    m[2][2] = dir[2];
    vec3Cross(right, gTowCableUpAxis, dir);
    normalize_vector(right);
    m[0][0] = right[0];
    m[1][0] = right[1];
    m[2][0] = right[2];
    vec3Cross(up, dir, right);
    m[0][1] = up[0];
    m[1][1] = up[1];
    m[2][1] = up[2];
    buildScaleMat34(scale, 0.00065f, 0.00065f, len);
    mat3x4Multiply(m, scale, dst->matrix);
}

void updateTowCable(f32 *cableOrigin, Mat4x3 *legPoints, f32 dt) {
    Vec3f d;
    Vec3f toLeg;
    f32 len;
    f32 legDist;
    f32 pullStep;
    f32 groundY;
    s32 i;
    s32 prevIdx;
    s32 idx;
    s32 leg;
    s32 anyAirborne;
    u8 stopWhenGrounded;
    struct TowCableSegment *first;
    struct TowCableState *st = &gTowCableState;

    switch (st->state) {
    case 1:
        if (st->hasTarget != 0) {
            st->hasTarget = 0;
        }
        d[0] = st->attachXform[0][0] - cableOrigin[0];
        d[1] = st->attachXform[0][1] - cableOrigin[1];
        d[2] = st->attachXform[0][2] - cableOrigin[2];
        len = vec3Length(d);
        if (len != 0.0f) {
            first = gTowCableSegments;
            d[0] /= len;
            d[1] /= len;
            d[2] /= len;
            buildTowSegmentMatrix(d, cableOrigin, len, first);
            *(CableV3 *)gTowCableSegments->pos = *(CableV3 *)cableOrigin;
            gTowCableSegments->fallSpeed = 0.0f;
            gTowCableSegments->grounded = 0;
            gTowCableSegments->active = 1;
            st->count = 1;
            st->state = 2;
        }
        return;
    case 2:
        if (st->hasTarget != 0) {
            st->hasTarget = 0;
        }
        d[0] = gTowCableSegments[st->head].pos[0] - cableOrigin[0];
        d[1] = gTowCableSegments[st->head].pos[1] - cableOrigin[1];
        d[2] = gTowCableSegments[st->head].pos[2] - cableOrigin[2];
        len = vec3Length(d);
        if (len != 0.0f) {
            gTowCableSegments[st->head].active = 1;
            d[0] /= len;
            d[1] /= len;
            d[2] /= len;
        }
        if (gTowCableSegments[st->head].active != 0) {
            struct TowCableSegment *cur = &gTowCableSegments[st->head];
            buildTowSegmentMatrix(d, cableOrigin, len, cur);
            if (0.33f <= len) {
                st->head = (st->head + 1) % 60;
                if (st->count < 0x3C) {
                    st->count += 1;
                }
                *(CableV3 *)gTowCableSegments[st->head].pos = *(CableV3 *)cableOrigin;
                gTowCableSegments[st->head].fallSpeed = 0.0f;
                gTowCableSegments[st->head].grounded = 0;
                gTowCableSegments[st->head].active = 0;
            }
        }
        /* fallthrough */
    case 3:
        if (legPoints == NULL) {
            return;
        }
        i = 2;
        pullStep = dt * 0.42f;
        if (i < st->count) {
            do {
                idx = st->head - i;
                if (idx < 0) {
                    idx += 60;
                }
                if (gTowCableSegments[idx].active != 0) {
                    legDist = 1000.0f;
                    leg = 0;
                    do {
                        d[0] = legPoints[leg][0][0] - gTowCableSegments[idx].pos[0];
                        d[1] = legPoints[leg][0][1] - gTowCableSegments[idx].pos[1];
                        d[2] = legPoints[leg][0][2] - gTowCableSegments[idx].pos[2];
                        len = vec3Length(d);
                        if (len < legDist) {
                            legDist = len;
                            *(CableV3 *)toLeg = *(CableV3 *)d;
                        }
                        leg++;
                    } while (leg < 4);
                    // original game bug, kept to match: if all four frames are 1000 or more away, toLeg was never
                    // set in this call and the stale (or, on the first pass, unset) vector is applied.
                    if (0.17f < legDist) {
                        f32 step = pullStep / legDist;
                        gTowCableSegments[idx].pos[0] += toLeg[0] * step;
                        gTowCableSegments[idx].pos[1] += toLeg[1] * step;
                        gTowCableSegments[idx].pos[2] += toLeg[2] * step;
                    }
                }
                i++;
            } while (i < st->count);
        }
        i = 1;
        computeTowCableEnd(st);
        stopWhenGrounded = 0;
        break;
    case 4:
        i = 0;
        if (st->count != 0) {
            do {
                idx = st->head - i;
                if (idx < 0) {
                    idx += 60;
                }
                if (gTowCableSegments[idx].active != 0) {
                    struct TowCableSegment *cur = &gTowCableSegments[idx];
                    cur->pos[1] += cur->fallSpeed * dt;
                    cur->fallSpeed += dt * 0.22f;
                    groundY = sampleTerrainHeightAtWorldXz(cur->pos[0], cur->pos[2], D_main_bss_80138058, 0);
                    if (groundY < cur->pos[1]) {
                        gTowCableSegments[idx].pos[1] = groundY;
                        gTowCableSegments[idx].grounded = 1;
                    }
                }
                i++;
            } while (i < st->count);
        }
        st->endPos[1] += *(f32 *)&st->endFallSpeed * dt;
        *(f32 *)&st->endFallSpeed += dt * 0.22f;
        groundY = sampleTerrainHeightAtWorldXz(st->endPos[0], st->endPos[2], D_main_bss_80138058, 0);
        if (groundY < st->endPos[1]) {
            st->endPos[1] = groundY;
        }
        i = 0;
        stopWhenGrounded = 1;
        break;
    default:
        return;
    }
    anyAirborne = 0;
    for (; i < st->count; i++) {
        idx = st->head - i;
        if (idx < 0) {
            idx += 60;
        }
        if (gTowCableSegments[idx].active != 0) {
            if (i != 0) {
                prevIdx = st->head - (i - 1);
                if (prevIdx < 0) {
                    prevIdx += 60;
                }
                d[0] = gTowCableSegments[prevIdx].pos[0] - gTowCableSegments[idx].pos[0];
                d[1] = gTowCableSegments[prevIdx].pos[1] - gTowCableSegments[idx].pos[1];
                d[2] = gTowCableSegments[prevIdx].pos[2] - gTowCableSegments[idx].pos[2];
            } else {
                d[0] = st->endPos[0] - gTowCableSegments[idx].pos[0];
                d[1] = st->endPos[1] - gTowCableSegments[idx].pos[1];
                d[2] = st->endPos[2] - gTowCableSegments[idx].pos[2];
            }
            anyAirborne |= gTowCableSegments[idx].grounded == 0;
            len = normalize_vector(d);
            buildTowSegmentMatrix(d, gTowCableSegments[idx].pos, len, &gTowCableSegments[idx]);
        }
    }
    if (anyAirborne == 0 && stopWhenGrounded != 0) {
        st->state = 0;
    }
}

static inline f32 (*towSegmentMeshMtx(struct TowCableSegment *seg))[3] {
    return seg->mesh.meshdef0[0].mtx;
}

void renderTowCable(s32 *renderMsg) {
    Mat4x3 m;
    Vec3f toCamera;
    Vec3f pos;
    f32 width;
    s32 i;
    struct TowCableSegment *seg;
    s32 idx;
    struct TowCableState *st = &gTowCableState;

    if (st->state != 0 && st->count != 0) {
        i = 0;
        do {
            idx = st->head - i;
            if (idx < 0) {
                idx += 60;
            }
            if (gTowCableSegments[idx].active != 0) {
                struct CameraObject *cam;
                seg = &gTowCableSegments[idx];
                cam = gSceneViewSlots[0].camera;
                toCamera[0] = seg->pos[0] - cam->pos.f[0];
                toCamera[1] = seg->pos[1] - cam->pos.f[1];
                toCamera[2] = seg->pos[2] - cam->pos.f[2];
                width = (vec3Length(toCamera) - 1.2f) * 6.2f;
                if (width < 1.0f) {
                    width = 1.0f;
                } else if (15.0f < width) {
                    width = 15.0f;
                }
                pos[0] = seg->pos[0] + seg->matrix[2][0] * 0.165f;
                pos[1] = seg->pos[1] + seg->matrix[2][1] * 0.165f;
                pos[2] = seg->pos[2] + seg->matrix[2][2] * 0.165f;
                buildScaleMat34(m, width, width, 1.0f);
                mat3x4Multiply(seg->matrix, m, towSegmentMeshMtx(seg));
                submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)renderMsg, &seg->mesh, pos, 0.33f);
            }
            i++;
        } while (i < st->count);
    }
}

/* Bug in the original: nearest ($s1) is only written when a point is closer than 1000. With all four points that
 * far away and maxDist >= 1000 the game compares and stores the caller's $s1. The only caller passes 3.2f, so
 * the game returns before reading it. This version leaves it unset too. i is also reused for the expected next point. */
s32 countTowCableLaps(f32 *speederPos, u8 *wrapState, f32 *legPoints, f32 maxDist, u8 *lapCount) {
    Vec3f d;
    f32 nearestDist = 1000.0f;
    f32 len;
    u8 i;
    u8 nearest UB_INIT(0); /* original game bug, kept to match: unset if all four points are 1000 or more away */

    for (i = 0; i < 4; i++) {
        d[0] = legPoints[i * 12] - speederPos[0];
        d[1] = legPoints[i * 12 + 1] - speederPos[1];
        d[2] = legPoints[i * 12 + 2] - speederPos[2];
        len = vec3Length(d);
        if (len < nearestDist) {
            nearestDist = len;
            nearest = i;
        }
    }

    if (maxDist < nearestDist) {
        return 0;
    }
    if (nearest == wrapState[1]) {
        return 1;
    }
    switch (wrapState[0]) {
        case 0:
            if (wrapState[1] != 3) i = wrapState[1] + 1; else i = 0;
            if (nearest == i) {
                wrapState[1] = nearest;
                wrapState[0] = 1;
                return 1;
            }
            if (wrapState[1] != 0) i = wrapState[1] - 1; else i = 3;
            if (nearest != i) {
                return 0;
            }
            wrapState[1] = nearest;
            wrapState[0] = 2;
            return 1;

        case 1:
            if (wrapState[1] != 3) i = wrapState[1] + 1; else i = 0;
            if (nearest != i) {
                return 0;
            }
            if (nearest == 0) {
                (*lapCount)++;
            }
            wrapState[1] = i;
            return 1;

        case 2:
            if (wrapState[1] != 0) i = wrapState[1] - 1; else i = 3;
            if (nearest != i) {
                return 0;
            }
            if (nearest == 3) {
                (*lapCount)++;
            }
            wrapState[1] = i;
            return 1;

        default:
            return 0;
    }
}

extern char strTowCablePath[];
extern char strTowCableObject[];

void loadTowCableSegments(void) {
    struct object_entry *obj;
    u32 i;

    gTowCableSegments = rs_malloc(0x3C * sizeof(*gTowCableSegments), 0);
    load_hmt_and_hob(strTowCablePath, 0, 0, 0);
    obj = getHobObjectByName(strTowCableObject);
    for (i = 0; i < 0x3C; i++) {
        createMeshInstanceFromSource(obj, &gTowCableSegments[i].mesh);
    }
    if (!(gGameSettings.unlockAndSettingsFlags[1] & 1)) {
        setMeshInstanceFlags(&gTowCableSegments->mesh, NULL, 0x30000000, 0);
    }
    gTowCableState.attachId = 0;
}

void resetTowCable(void) {
    gTowCableState.state = 0;
}

void freeTowCableSegments(void) {
    u32 i;

    for (i = 0; i < 0x3C; i++) {
        releaseMeshInstance(&gTowCableSegments[i].mesh);
    }
    rs_free(gTowCableSegments);
}

s32 getTowCableAttachId(void) {
    return gTowCableState.attachId;
}

typedef struct TowCableXform12 { s32 m[12]; } TowCableXform12;
typedef struct TowCableVec3 { f32 x, y, z; } TowCableVec3;
void fireTowCable(TowCableXform12 *xf, TowCableVec3 *target, u8 *wrapState) {
    u8 *s = (u8 *)&gTowCableState;

    if (target != NULL) {
        *(TowCableVec3 *)(s + 0x34) = *target;
        s[3] = 1;
    } else {
        s[3] = 0;
    }
    s[0] = 1;
    *(TowCableXform12 *)(s + 4) = *xf;
    s[1] = 0;
    s[2] = 0;
    wrapState[0] = 0;
    wrapState[1] = 0;
    *(s32 *)(s + 0x50) += 1;
}

void releaseTowCable(void) {
    gTowCableState.state = 4;
    computeTowCableEnd(&gTowCableState);
    gTowCableState.endFallSpeed = 0;
}

void tightenTowCable(void) {
    gTowCableState.state = 3;
    computeTowCableEnd(&gTowCableState);
    gTowCableState.endFallSpeed = 0;
}

void dropTowCableOnAtAtFall(s32 attachId) {
    if ((gTowCableState.state == 3) && (gTowCableState.attachId == (u32)attachId)) {
        gTowCableState.state = 4;
    }
}

u8 isTowCableDetached(void) {
    return ((gTowCableState.state == 0) || (gTowCableState.state == 4));
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/tow_cable", fake_func_800AE3E4);
