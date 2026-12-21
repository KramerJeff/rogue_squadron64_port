// Keyframed model animation. A slot (32 of them, the table at gActiveModelAnimSlots, addressed by per-field symbols)
// binds an animation header (channels, each with one key track per node) to a flattened list of node matrices.
// Entry points: flattenAnimTreeAndAllocateSlot / releaseModelAnimSlot, the handle functions (slot << 16 | channel)
// that mark, seek and time a channel, and applyModelAnimSlotToNodes, which interpolates position, scale, rotation
// (quaternion slerp) and pivot keys into each node's matrix. model_animation_offset_convert relocates a loaded file.
#include "rs64_native.h"
#include "common.h"

#include "main/model_animation.h"
#include "main/math_vec_trig.h"

struct UnkAnimKeyState {
    s32 keyIndex;
    f32 frac;
};

struct UnkAnimSlotEntry {
    f32 phase;
    f32 duration;
    u8 flags;
    u8 pad9[3];
    struct UnkAnimKeyState *keyStates;
};

struct UnkAnimKey {
    s32 count;
    s32 flags;
    s16 *times;
    u8 pad0C[4 * sizeof(void *)];
};

struct UnkAnimTrack {
    struct UnkAnimKey *keys;
    s32 flags;
    s16 vec[3];
    u16 nodeCount;
};

struct UnkAnimHeader {
    u32 count;
    struct UnkAnimTrack *tracks;
};

void *rs_malloc(u32, u16);
void rs_free(void *);

struct UnkModelAnimSlot {
    s32 nodeMatrices;
    s32 nodeCount;
    struct UnkAnimHeader *header;
    struct UnkAnimSlotEntry *channels;
    u8 active;
    u8 ownsBuffer;
    u8 pad12[2];
};

struct UnkModelAnimSlot gActiveModelAnimSlots[32];

static inline s16 isAnimSlotActiveInline(u32 slot) {
    s32 result = 0;

    if (slot != 0 && slot <= 32) {
        result = gActiveModelAnimSlots[slot - 1].active == 1;
    }
    return result;
}


static inline s16 isAnimSlotActive(u32 slot) {
    s32 result = 0;

    if (slot != 0 && slot <= 32) {
        result = gActiveModelAnimSlots[slot - 1].active == 1;
    }
    return result;
}

void findModelAnimKeyframeByPhase(u32 slot, u32 channel, f32 phase);

INCLUDE_RODATA("asm/nonmatchings/main/model_animation", D_main_8003DB10);

void findModelAnimKeyframeByPhase(u32 slot, u32 channel, f32 phase) {
    s16 frame;
    struct UnkAnimTrack *track;
    struct UnkAnimKey *key;
    u32 node;
    s32 hi;
    s32 lo;
    s32 mid;
    s16 *times;

    frame = phase * 4096.0f;
    track = &gActiveModelAnimSlots[slot - 1].header->tracks[channel];
    for (node = 0; node < track->nodeCount; node++) {
        if (track->keys[node].count != 0) {
            key = &track->keys[node];
            times = key->times;
            lo = 1;
            hi = key->count;
            do {
                mid = (lo + hi) >> 1;
                if (times[mid - 1] == frame) {
                    goto found;
                }
                if (frame < times[mid - 1]) {
                    hi = mid - 1;
                } else {
                    lo = mid + 1;
                }
            } while (lo < hi);
            mid = lo - (frame < times[lo - 1]);
        found:
            mid--;
            gActiveModelAnimSlots[slot - 1].channels[channel].keyStates[node].keyIndex = mid;
            if (mid == key->count - 1) {
                goto zero;
            }
            gActiveModelAnimSlots[slot - 1].channels[channel].keyStates[node].frac =
                (f32)(frame - key->times[mid]) / (f32)(key->times[mid + 1] - key->times[mid]);
        } else {
            // The do-while (0) (found by the permuter, 2026-12-01) changes only register allocation: without it
            // gcc 2.7.2 swaps t2/t3/t4. The goto above jumps into it; no plain-C form found yet.
            do {
                gActiveModelAnimSlots[slot - 1].channels[channel].keyStates[node].keyIndex = 0;
            zero:
                gActiveModelAnimSlots[slot - 1].channels[channel].keyStates[node].frac = 0.0f;
            } while (0);
        }
    }
    gActiveModelAnimSlots[slot - 1].channels[channel].phase = phase;
}


s32 resetModelAnimSlotTable(void) {
    u16 i;

    for (i = 0; i < 32; i++) {
        gActiveModelAnimSlots[i].nodeMatrices = 0;
        gActiveModelAnimSlots[i].nodeCount = 0;
        gActiveModelAnimSlots[i].header = 0;
        gActiveModelAnimSlots[i].active = 0;
    }
    return 1;
}

u32 allocateModelAnimSlot(u8 **nodeMatrices, struct UnkAnimHeader *hdr, u32 nodeCount) {
    u32 slot = 0;
    u32 i;

    for (i = 0; i < 32; i++) {
        if (gActiveModelAnimSlots[i].active == 0) {
            slot = i + 1;
            break;
        }
    }
    if (slot != 0) {
        gActiveModelAnimSlots[slot - 1].nodeMatrices = (s32)nodeMatrices;
        gActiveModelAnimSlots[slot - 1].nodeCount = nodeCount;
        gActiveModelAnimSlots[slot - 1].header = hdr;
        gActiveModelAnimSlots[slot - 1].channels = rs_malloc(hdr->count * sizeof(struct UnkAnimSlotEntry), 0);
        gActiveModelAnimSlots[slot - 1].active = 1;
        gActiveModelAnimSlots[slot - 1].ownsBuffer = 0;
        for (i = 0; i < gActiveModelAnimSlots[slot - 1].header->count; i++) {
            gActiveModelAnimSlots[slot - 1].channels[i].phase = 0.0f;
            gActiveModelAnimSlots[slot - 1].channels[i].duration = 1.0f;
            gActiveModelAnimSlots[slot - 1].channels[i].flags = 0;
            gActiveModelAnimSlots[slot - 1].channels[i].keyStates = rs_malloc(nodeCount * sizeof(struct UnkAnimKeyState), 0);
            gActiveModelAnimSlots[slot - 1].channels[i].keyStates->keyIndex = 0;
            gActiveModelAnimSlots[slot - 1].channels[i].keyStates->frac = 0.0f;
        }
    }
    return slot;
}

struct UnkAnimHandleNode {
    struct UnkAnimHandleNode *nextSibling;
    void *pad04[2];
    struct UnkAnimHandleNode *firstChild;
    void *pad10;
    f32 pad14[2];
    u8 mtx[4];
};

u8 **gModelAnimFlattenCursor;

void appendAnimHandleAndDescendantsToBuffer(struct UnkAnimHandleNode *node) {
    *gModelAnimFlattenCursor++ = node->mtx;
    if (node->firstChild != NULL) {
        appendAnimHandleAndDescendantsToBuffer(node->firstChild);
    }
    if (node->nextSibling != NULL) {
        appendAnimHandleAndDescendantsToBuffer(node->nextSibling);
    }
}


u32 flattenAnimTreeAndAllocateSlot(struct UnkAnimHandleNode *node, struct UnkAnimHeader *hdr) {
    u32 nodeCount = hdr->tracks->nodeCount;
    u8 **nodeMatrices = rs_malloc(nodeCount * sizeof(u8 *), 0);
    u32 slot;

    gModelAnimFlattenCursor = nodeMatrices + 1;
    nodeMatrices[0] = node->mtx;
    if (node->firstChild != NULL) {
        appendAnimHandleAndDescendantsToBuffer(node->firstChild);
    }
    if (node->nextSibling != NULL) {
        appendAnimHandleAndDescendantsToBuffer(node->nextSibling);
    }
    slot = allocateModelAnimSlot(nodeMatrices, hdr, nodeCount);
    if (slot != 0) {
        gActiveModelAnimSlots[slot - 1].ownsBuffer = 1;
    }
    return slot;
}


struct UnkAnimFileKey {
    u8 pad00[8];
    s32 times;
    s32 pos;
    s32 scl;
    s32 rot;
    s32 piv;
};

struct UnkAnimFileTrack {
    s32 keys;
    u8 pad04[0xA];
    u16 nodeCount;
};

struct UnkAnimFile {
    u32 count;
    s32 tracks;
};

void model_animation_offset_convert(struct UnkAnimFile *file) {
    u32 i;
    u32 j;
    struct UnkAnimFileKey *key;

    if (file->tracks != 0) {
        file->tracks += (s32)file;
        for (i = 0; i < file->count; i++) {
            if (((struct UnkAnimFileTrack *)file->tracks)[i].keys != 0) {
                ((struct UnkAnimFileTrack *)file->tracks)[i].keys += (s32)file;
                for (j = 0; j < ((struct UnkAnimFileTrack *)file->tracks)[i].nodeCount; j++) {
                    key = (struct UnkAnimFileKey *)(j * sizeof(struct UnkAnimFileKey) + ((struct UnkAnimFileTrack *)file->tracks)[i].keys);
                    if (key->times != 0) {
                        key->times += (s32)file;
                    }
                    key = (struct UnkAnimFileKey *)(j * sizeof(struct UnkAnimFileKey) + ((struct UnkAnimFileTrack *)file->tracks)[i].keys);
                    if (key->pos != 0) {
                        key->pos += (s32)file;
                    }
                    key = (struct UnkAnimFileKey *)(j * sizeof(struct UnkAnimFileKey) + ((struct UnkAnimFileTrack *)file->tracks)[i].keys);
                    if (key->scl != 0) {
                        key->scl += (s32)file;
                    }
                    key = (struct UnkAnimFileKey *)(j * sizeof(struct UnkAnimFileKey) + ((struct UnkAnimFileTrack *)file->tracks)[i].keys);
                    if (key->rot != 0) {
                        key->rot += (s32)file;
                    }
                    key = (struct UnkAnimFileKey *)(j * sizeof(struct UnkAnimFileKey) + ((struct UnkAnimFileTrack *)file->tracks)[i].keys);
                    if (key->piv != 0) {
                        key->piv += (s32)file;
                    }
                }
            }
        }
    }
}

void releaseModelAnimSlot(u32 slot) {
    u32 i;
    u32 slotIdx = slot - 1;

    for (i = 0; i < gActiveModelAnimSlots[slotIdx].header->count; i++) {
        rs_free(gActiveModelAnimSlots[slotIdx].channels[i].keyStates);
    }
    rs_free(gActiveModelAnimSlots[slotIdx].channels);
    if (gActiveModelAnimSlots[slotIdx].ownsBuffer != 0) {
        rs_free((void *)gActiveModelAnimSlots[slotIdx].nodeMatrices);
    }
    gActiveModelAnimSlots[slotIdx].nodeMatrices = 0;
    gActiveModelAnimSlots[slotIdx].nodeCount = 0;
    gActiveModelAnimSlots[slotIdx].header = NULL;
    gActiveModelAnimSlots[slotIdx].active = 0;
}

u32 markModelAnimChannelEntryActive(u32 slot, u32 channel) {
    u32 ret = 0;

    if (isAnimSlotActive(slot)) {
        gActiveModelAnimSlots[slot - 1].channels[channel].flags |= 1;
        ret = (slot << 16) + channel;
    }
    return ret;
}

void clearModelAnimChannelEntry(u32 handle) {
    u32 slot = handle >> 16;
    u32 channel = handle & 0xFFFF;

    if (isAnimSlotActive(slot)) {
        gActiveModelAnimSlots[slot - 1].channels[channel].flags = 0;
    }
}

void seekModelAnimChannelToTime(u32 handle, f32 t) {
    u32 slot = handle >> 16;
    u32 channel = handle & 0xFFFF;

    if (isAnimSlotActive(slot)) {
        if (t < 0.0f) {
            t = 0.0f;
        } else if (gActiveModelAnimSlots[slot - 1].channels[channel].duration < t) {
            t = gActiveModelAnimSlots[slot - 1].channels[channel].duration;
        }
        findModelAnimKeyframeByPhase(slot, channel, t / gActiveModelAnimSlots[slot - 1].channels[channel].duration);
    }
}

void seekAllModelAnimChannelsInSlotToTime(u32 slot, f32 t) {
    u32 i;
    f32 clamped;

    if (isAnimSlotActive(slot)) {
        for (i = 0; i < gActiveModelAnimSlots[slot - 1].header->count; i++) {
            if (t < 0.0f) {
                clamped = 0.0f;
            } else if (gActiveModelAnimSlots[slot - 1].channels[i].duration < t) {
                clamped = gActiveModelAnimSlots[slot - 1].channels[i].duration;
            } else {
                clamped = t;
            }
            findModelAnimKeyframeByPhase(slot, i, clamped / gActiveModelAnimSlots[slot - 1].channels[i].duration);
        }
    }
}

void setModelAnimChannelEntryDuration(u32 handle, f32 duration) {
    u32 slot = handle >> 16;
    u32 channel = handle & 0xFFFF;

    if (isAnimSlotActive(slot)) {
        gActiveModelAnimSlots[slot - 1].channels[channel].duration = duration;
    }
}

f32 getModelAnimChannelEntryDuration(u32 handle) {
    u32 slot = handle >> 16;
    u32 channel = handle & 0xFFFF;
    f32 ret;

    if (isAnimSlotActive(slot)) {
        ret = gActiveModelAnimSlots[slot - 1].channels[channel].duration;
    } else {
        ret = 1.0f;
    }
    return ret;
}
void setModelAnimSlotCycleDuration(u32 slot, f32 duration) {
    u32 i;

    if (isAnimSlotActiveInline(slot)) {
        for (i = 0; i < gActiveModelAnimSlots[slot - 1].header->count; i++) {
            gActiveModelAnimSlots[slot - 1].channels[i].duration = duration;
        }
    }
}

s32 sampleModelAnimKeyframeVec3(u32 handle, f32 *out) {
    u32 slot = handle >> 16;
    u32 channel = handle & 0xFFFF;

    if (isAnimSlotActive(slot)) {
        if (gActiveModelAnimSlots[slot - 1].header->tracks[channel].flags & 1) {
            out[0] = gActiveModelAnimSlots[slot - 1].header->tracks[channel].vec[0] * gActiveModelAnimSlots[slot - 1].channels[channel].phase * (1.0f / 256.0f);
            out[1] = gActiveModelAnimSlots[slot - 1].header->tracks[channel].vec[1] * gActiveModelAnimSlots[slot - 1].channels[channel].phase * (1.0f / 256.0f);
            out[2] = gActiveModelAnimSlots[slot - 1].header->tracks[channel].vec[2] * gActiveModelAnimSlots[slot - 1].channels[channel].phase * (1.0f / 256.0f);
            return 1;
        }
        return 0;
    }
    return 0;
}

#include "common_types.h"

struct UnkAnimKeyFull {
    s32 count;
    s32 flags;
    s16 *times;
    s16 (*pos)[3];
    s16 (*scl)[3];
    s16 (*rot)[4];
    s16 (*piv)[3];
};

void applyModelAnimSlotToNodes(u32 slot) {
    u32 channel;
    u32 node;
    struct UnkAnimKeyFull *key;
    f32 *out;
    s32 k0;
    struct UnkAnimKeyState *state;
    s32 k1;
    f32 t;
    f32 u;
    f32 px, py, pz;
    f32 sx, sy, sz;
    f32 vx, vy, vz;
    Mat4x3 m;
    Vec4f qr;
    Vec4f qa;
    Vec4f qb;

    if (!isAnimSlotActive(slot)) {
        return;
    }
    for (channel = 0; channel < gActiveModelAnimSlots[slot - 1].header->count; channel++) {
        if (gActiveModelAnimSlots[slot - 1].channels[channel].flags != 1) {
            continue;
        }
        for (node = 0; node < gActiveModelAnimSlots[slot - 1].header->tracks[channel].nodeCount; node++) {
            // needed to match: this statement order (key, state, out, k0, k1, t, u) decides sched1 and so the a2/v0 choice
            key = &((struct UnkAnimKeyFull *)gActiveModelAnimSlots[slot - 1].header->tracks[channel].keys)[node];
            state = &gActiveModelAnimSlots[slot - 1].channels[channel].keyStates[node];
            out = ((f32 **)gActiveModelAnimSlots[slot - 1].nodeMatrices)[node];
            k0 = state->keyIndex;
            k1 = k0 + (k0 != key->count - 1);
            t = state->frac;
            u = 1.0f - t;
            if (key->flags & 1) {
                px = (u * key->pos[k0][0] + t * key->pos[k1][0]) * 0.00390625f;
                py = (u * key->pos[k0][1] + t * key->pos[k1][1]) * 0.00390625f;
                pz = (u * key->pos[k0][2] + t * key->pos[k1][2]) * 0.00390625f;
            } else {
                px = key->pos[0][0] * 0.00390625f;
                py = key->pos[0][1] * 0.00390625f;
                pz = key->pos[0][2] * 0.00390625f;
            }
            if (key->flags & 2) {
                sx = (u * key->scl[k0][0] + t * key->scl[k1][0]) * 0.000244140625f;
                sy = (u * key->scl[k0][1] + t * key->scl[k1][1]) * 0.000244140625f;
                sz = (u * key->scl[k0][2] + t * key->scl[k1][2]) * 0.000244140625f;
            } else {
                sx = key->scl[0][0] * 0.000244140625f;
                sy = key->scl[0][1] * 0.000244140625f;
                sz = key->scl[0][2] * 0.000244140625f;
            }
            if (key->flags & 4) {
                qa[1] = key->rot[k0][0] * 0.000244140625f;
                qa[2] = key->rot[k0][1] * 0.000244140625f;
                qa[3] = key->rot[k0][2] * 0.000244140625f;
                qa[0] = key->rot[k0][3] * 0.000244140625f;
                qb[1] = key->rot[k1][0] * 0.000244140625f;
                qb[2] = key->rot[k1][1] * 0.000244140625f;
                qb[3] = key->rot[k1][2] * 0.000244140625f;
                qb[0] = key->rot[k1][3] * 0.000244140625f;
                slerpQuaternions(qa, qb, t, qr);
                quatToRotationMatrix(qr, m);
            } else {
                qa[1] = key->rot[0][0] * 0.000244140625f;
                qa[2] = key->rot[0][1] * 0.000244140625f;
                qa[3] = key->rot[0][2] * 0.000244140625f;
                qa[0] = key->rot[0][3] * 0.000244140625f;
                quatToRotationMatrix(qa, m);
            }
            if (key->flags & 8) {
                vx = (u * key->piv[k0][0] + t * key->piv[k1][0]) * 0.00390625f;
                vy = (u * key->piv[k0][1] + t * key->piv[k1][1]) * 0.00390625f;
                vz = (u * key->piv[k0][2] + t * key->piv[k1][2]) * 0.00390625f;
            } else {
                vx = key->piv[0][0] * 0.00390625f;
                vy = key->piv[0][1] * 0.00390625f;
                vz = key->piv[0][2] * 0.00390625f;
            }
            // needed to match: per-row temporaries in this order (the chained out[n] = a = ... form does not)
            {
                f32 a0, e0, a1, e1, a2;
                a0 = m[0][0] * sx;
                out[0] = a0;
                e0 = px * a0;
                a1 = m[0][1] * sy;
                e1 = py * a1;
                out[1] = a1;
                a2 = m[0][2] * sz;
                out[2] = a2;
                out[9] = px + vx - e0 - e1 - pz * a2;
            }
            {
                f32 a0, e0, a1, e1, a2;
                a0 = m[1][0] * sx;
                out[3] = a0;
                e0 = px * a0;
                a1 = m[1][1] * sy;
                e1 = py * a1;
                out[4] = a1;
                a2 = m[1][2] * sz;
                out[5] = a2;
                out[10] = py + vy - e0 - e1 - pz * a2;
            }
            {
                f32 a0, e0, a1, e1, a2;
                a0 = m[2][0] * sx;
                out[6] = a0;
                e0 = px * a0;
                a1 = m[2][1] * sy;
                e1 = py * a1;
                out[7] = a1;
                a2 = m[2][2] * sz;
                out[8] = a2;
                out[11] = pz + vz - e0 - e1 - pz * a2;
            }
        }
    }
}

INCLUDE_ASM("asm/nonmatchings/main/model_animation", fake_func_80083C28);
