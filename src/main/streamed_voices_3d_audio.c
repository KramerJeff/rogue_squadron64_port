// MusyX (Factor 5's sound library) sample streams and 3D sound, in the shape of the GameCube MusyX stream.c and
// snd3d.c. Streams: streamInfo[] (one per synth voice), sndStreamAlloc / sndStreamMixParameter / sndStreamFree, and
// streamHandle / streamCorrectLoops, run from the audio frame. 3D sound: emitters (struct SndEmitter, MusyX
// SND_EMITTER) on s3dEmitterRoot and listeners (struct SndListener, SND_LISTENER) on s3dListenerRoot.
// Entry points: sndAddEmitter(Ex) / sndUpdateEmitter / sndRemoveEmitter / sndCheckEmitter / sndEmitterVoiceID,
// sndAddListener / sndUpdateListener / sndRemoveListener, and s3dHandle (per frame: volume, pan, doppler, start lists).
#include "rs64_native.h"
#include "fp_asm_helpers.h"
#include "common.h"

#include "main/streamed_voices_3d_audio.h"
#include "main/musyx_synth.h"
#include "main/8F970.h"
#include "main/vec3_matrix_utils.h"

struct StreamInfo {
    u8 state;
    u8 pad01[3];
    u8 (*updateFunction)(u16 *, u32, u16 *, u32, s32);
    u16 *buffer;
    u32 size;
    u32 last;
    s32 user;
};

extern u8 synthInfoVoiceNum;
struct RunList {
    struct RunList *next;
    f32 vol;
    struct SndEmitter *em;
};

struct StartList {
    struct StartList *next;
    f32 vol;
    f32 xPan;
    f32 yPan;
    f32 zPan;
    f32 pitch;
    struct SndEmitter *em;
};

struct StartGroup {
    s32 id;
    struct StartList *list;
    struct RunList *running;
};

struct StreamInfo streamInfo[32];
struct SndEmitter tmp_em;
u32 D_main_bss_80152D64;
u32 D_main_bss_80152D68;
u32 D_main_bss_80152D6C;
struct StartGroup startGroup[32];
u8 startGroupNum;
u8 D_main_bss_80152EF1;
u16 D_main_bss_80152EF2;
u32 D_main_bss_80152EF4;
u32 D_main_bss_80152EF8;
u32 D_main_bss_80152EFC;
struct StartList startListNum[32];
u8 startListNumnum;
u8 D_main_bss_80153281;
u16 D_main_bss_80153282;
u32 D_main_bss_80153284;
u32 D_main_bss_80153288;
u32 D_main_bss_8015328C;
struct RunList runList[32];
u8 runListNum;
struct SndEmitter *s3dEmitterRoot;
struct SndListener *s3dListenerRoot;
s32 gS3dEmitterCount;

void streamInit(void) {
    s32 i;

    for (i = 0; i < synthInfoVoiceNum; i++) {
        streamInfo[i].state = 0;
    }
}

u32 hwGetPos(s32);
void writebackDCacheHalfwords(u16 *, u32);

void streamHandle(void) {
    s32 i;
    u32 cur;
    u32 prev;

    for (i = 0; i < synthInfoVoiceNum; i++) {
        if (streamInfo[i].state == 1) {
            cur = hwGetPos(i);
            prev = streamInfo[i].last;
            if (prev != cur) {
                if (prev < cur) {
                    if (streamInfo[i].updateFunction(streamInfo[i].buffer + prev, cur - prev, NULL, 0, streamInfo[i].user)) {
                        writebackDCacheHalfwords(streamInfo[i].buffer + streamInfo[i].last, cur - streamInfo[i].last);
                    }
                } else {
                    if (streamInfo[i].updateFunction(streamInfo[i].buffer + prev, streamInfo[i].size - prev, streamInfo[i].buffer, cur, streamInfo[i].user)) {
                        writebackDCacheHalfwords(streamInfo[i].buffer + streamInfo[i].last, streamInfo[i].size - streamInfo[i].last);
                        writebackDCacheHalfwords(streamInfo[i].buffer, cur);
                    }
                }
            }
            streamInfo[i].last = cur;
        }
    }
}

void copyFourHalfwordsWriteback(u16 *, u32);

void streamCorrectLoops(void) {
    s32 i;

    for (i = 0; i < synthInfoVoiceNum; i++) {
        if (streamInfo[i].state == 1) {
            copyFourHalfwordsWriteback(streamInfo[i].buffer, streamInfo[i].size);
        }
    }
}

struct SampleInfo {
    u32 info;
    u32 addr;
    s32 offset;
    u32 length;
    s32 loop;
    u32 loopLength;
    u8 compType;
};

extern s32 synthInfoMixFrq;
void musyxSetVoicePitchBend(s32, u16);
void setVoiceModulationParams(s32, s32, s32, s32, s32);
void musyxTriggerVoiceAttack(s32);

s32 sndStreamAlloc(u8 prio, u16 *buffer, u32 size, u32 frq, u8 vol, u8 pan, u8 span, u8 fxVol, u8 (*updateFunction)(u16 *, u32, u16 *, u32, s32), s32 user) {
    struct SampleInfo sample;
    s32 voice;

    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        voice = voiceBlock(prio);
        if (voice != -1) {
            streamInfo[voice].buffer = buffer;
            streamInfo[voice].size = size;
            streamInfo[voice].updateFunction = updateFunction;
            streamInfo[voice].state = 1;
            streamInfo[voice].last = 0;
            streamInfo[voice].user = user;
            sample.info = frq | 0x400000;
            sample.addr = (u32)(uintptr_t)buffer;
            sample.offset = 0;
            sample.length = size;
            sample.loop = 0;
            sample.loopLength = size;
            sample.compType = 0;
            musyxInitVoiceFromSample(voice, &sample, 1);
            rs64_musyx_voice_in_ram(voice);
            musyxSetVoicePitchBend(voice, (u32)((f32)frq / (f32)synthInfoMixFrq * 4096.0f));
            setVoiceModulationParams(voice, vol << 16, pan << 16, span << 16, fxVol << 16);
            musyxTriggerVoiceAttack(voice);
        }
        hwEnableIrq();
        return voice;
    }
    return -1;
}

s32 sndStreamAllocLength(s32 num) {
    return (num + 4) * 2;
}

void sndStreamMixParameter(s32 stid, u8 vol, u8 pan, u8 span, u8 fxVol) {
    if ((gMusyXActiveFlag != 0) & (stid != -1)) {
        hwDisableIrq();
        setVoiceModulationParams(stid, vol << 16, pan << 16, span << 16, fxVol << 16);
        hwEnableIrq();
    }
}


void sndStreamFree(s32 stid) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        if (streamInfo[stid].state == 1) {
            streamInfo[stid].state = 0;
            voiceUnblock(stid);
        }
        hwEnableIrq();
    }
}

struct SndListener {
    struct SndListener *next;
    struct SndListener *prev;
    s32 flags;
    Vec3f pos;
    Vec3f vel;
    Vec3f up;
    Vec3f right;
    Vec3f back;
    Mat4x3 mat;
    f32 surroundDisFront;
    f32 surroundDisBack;
    f32 soundSpeed;
    f32 vol;
};

void CalcEmitter(struct SndEmitter *em, f32 *vol, f32 *doppler, f32 *xPan, f32 *yPan, f32 *zPanArg) {
    f32 *zPan = zPanArg;
    Vec3f delta;
    Vec3f relVel;
    Vec3f local;
    struct SndListener *li;
    f32 dist;
    f32 relSpeed;
    f32 frameTime;
    f32 distRatio;
    f32 zPanValue;

    *vol = 0.0f;
    *doppler = 1.0f;
    frameTime = 0.016666668f;
    for (li = s3dListenerRoot; li != NULL; li = li->next) {
        delta[0] = em->pos.v[0] - li->pos[0];
        delta[1] = em->pos.v[1] - li->pos[1];
        delta[2] = em->pos.v[2] - li->pos[2];
        dist = sqrtf_recomp(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
        if (dist <= em->maxDis) {
            distRatio = dist / em->maxDis;
            *vol += li->vol * (em->minVol + (em->maxVol - em->minVol) * (1.0f - ((1.0f - em->volPush) * distRatio + em->volPush * distRatio * distRatio)));
            if (!(em->flags & 0x80000)) {
                if ((em->flags & 8) || (li->flags & 1)) {
                    relVel[0] = li->vel[0] - em->vel.v[0];
                    relVel[1] = li->vel[1] - em->vel.v[1];
                    relVel[2] = li->vel[2] - em->vel.v[2];
                    relSpeed = sqrtf_recomp(relVel[0] * relVel[0] + relVel[1] * relVel[1] + relVel[2] * relVel[2]);
                    if (0.0f < relSpeed) {
                        delta[0] = (em->pos.v[0] + em->vel.v[0] * frameTime) - (li->pos[0] + li->vel[0] * frameTime);
                        delta[1] = (em->pos.v[1] + em->vel.v[1] * frameTime) - (li->pos[1] + li->vel[1] * frameTime);
                        delta[2] = (em->pos.v[2] + em->vel.v[2] * frameTime) - (li->pos[2] + li->vel[2] * frameTime);
                        if (sqrtf_recomp(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]) < dist) {
                            *doppler = li->soundSpeed / (li->soundSpeed - relSpeed);
                        } else {
                            *doppler = li->soundSpeed / (li->soundSpeed + relSpeed);
                        }
                    }
                }
                transformVec3ByAffineMatrix(li->mat, em->pos.v, local);
                if (0.0f <= local[2]) {
                    zPanValue = 1.0f;
                    if (local[2] < li->surroundDisFront) {
                        zPanValue = local[2] / li->surroundDisFront;
                    }
                } else {
                    zPanValue = -1.0f;
                    if (-li->surroundDisBack < local[2]) {
                        zPanValue = local[2] / li->surroundDisBack;
                    }
                }
                *zPan = zPanValue;
                if (!(local[0] == 0.0 && local[1] == 0.0 && local[2] == 0.0f)) {
                    normalizeVec3(local);
                }
                *xPan = local[0];
                *yPan = local[1];
            }
        }
    }
}


static inline u8 clip127(u8 value) {
    if (value > 0x7F) {
        return 0x7F;
    }
    return value;
}

static inline u16 clip3FFF(u32 value) {
    if (value > 0x3FFF) {
        return 0x3FFF;
    }
    return value;
}

void SetFXParameters(struct SndEmitter *em, f32 vol, f32 xPan, f32 yPan UNUSED, f32 zPan, f32 doppler) {
    s32 vid = em->vid;

    if (em->flags & 0x100000) {
        synthFXVolume(vid, clip127(f32ToU32TruncWS(em->fade * vol * 127.0f)));
    } else {
        synthFXVolume(vid, clip127(f32ToU32TruncWS(vol * 127.0f)));
    }
    synthFXPanning(vid, clip127(f32ToU32TruncWS((1.0f + xPan) * 64.0f)));
    synthFXSurroundPanning(vid, clip127(f32ToU32TruncWS((1.0f - zPan) * 64.0f)));
    synthFXDoppler(vid, clip3FFF(f32ToU32TruncWS(doppler * 8192.0f)));
}


s32 sndUpdateEmitter(struct SndEmitter *em, struct SndFVector *pos, struct SndFVector *vel, u8 maxVol) {
    f32 volume;

    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        volume = maxVol / 127.0f;
        em->pos = *pos;
        em->vel = *vel;
        em->maxVol = volume;
        if (volume < em->minVol) {
            em->minVol = volume;
        }
        hwEnableIrq();
        return 1;
    }
    return 0;
}


struct EmitterFlagBits {
    u8 pad0[8];
    u16 pad8 : 15;
    u16 active : 1;
};

u8 sndCheckEmitter(struct SndEmitter *em) {
    u16 result;

    if (gMusyXActiveFlag == 0) {
        result = 0;
    } else {
        result = ((struct EmitterFlagBits *)em)->active;
    }
    return result;
}


void CalcEmitter(struct SndEmitter *, f32 *, f32 *, f32 *, f32 *, f32 *);
void SetFXParameters(struct SndEmitter *, f32, f32, f32, f32, f32);

s32 sndAddEmitter(struct SndEmitter *emBuffer, struct SndFVector *pos, struct SndFVector *vel, f32 maxDis, f32 comp, s32 flags, u16 fxid, u8 maxVol, u8 minVol) {
    struct SndEmitter *em;
    s32 groupKey;
    f32 mix[5];
    f32 maxVolScale;
    f32 minVolScale;

    if (gMusyXActiveFlag != 0) {
        groupKey = fxid | 0x80000000;
        hwDisableIrq();
        em = emBuffer;
        if (em == NULL) {
            em = &tmp_em;
        }
        maxVolScale = maxVol / 127.0f;
        minVolScale = minVol / 127.0f;
        em->flags = flags;
        em->pos = *pos;
        em->vel = *vel;
        em->maxDis = maxDis;
        em->fxid = fxid;
        em->volPush = comp;
        em->group = groupKey;
        em->maxVol = maxVolScale;
        em->minVol = minVolScale;
        if (emBuffer == NULL) {
            CalcEmitter(em, &mix[0], &mix[1], &mix[2], &mix[3], &mix[4]);
            if (mix[0] != 0.0f) {
                em->vid = sndFXStart(em->fxid, 0x7F, 0x40);
                if (em->vid != -1) {
                    SetFXParameters(em, mix[0], mix[2], mix[3], mix[4], mix[1]);
                    hwEnableIrq();
                    return em->vid;
                }
            }
        } else {
            em->next = s3dEmitterRoot;
            if (s3dEmitterRoot != NULL) {
                s3dEmitterRoot->prev = em;
            }
            em->vid = -1;
            em->prev = NULL;
            s3dEmitterRoot = em;
            em->volLevelCnt = 0;
            em->flags |= 0x30000;
        }
        hwEnableIrq();
    }
    return -1;
}

s32 sndAddEmitterEx(struct SndEmitter *emBuffer, struct SndFVector *pos, struct SndFVector *vel, f32 maxDis, f32 comp, s32 flags, u16 fxid, u16 groupId, u8 maxVol, u8 minVol) {
    struct SndEmitter *em;
    f32 mix[5];
    f32 maxVolScale;
    f32 minVolScale;
    s32 groupKey;
    s32 group;

    if (gMusyXActiveFlag != 0) {
        /* Two copies on purpose: a single groupKey = groupId adds an andi that the target does not have. */
        group = groupId;
        groupKey = group;
        hwDisableIrq();
        em = emBuffer;
        if (em == NULL) {
            em = &tmp_em;
        }
        maxVolScale = maxVol / 127.0f;
        minVolScale = minVol / 127.0f;
        em->flags = flags;
        em->pos = *pos;
        em->vel = *vel;
        em->maxDis = maxDis;
        em->fxid = fxid;
        em->volPush = comp;
        em->group = groupKey;
        em->maxVol = maxVolScale;
        em->minVol = minVolScale;
        if (emBuffer == NULL) {
            CalcEmitter(em, &mix[0], &mix[1], &mix[2], &mix[3], &mix[4]);
            if (mix[0] != 0.0f) {
                em->vid = sndFXStart(em->fxid, 0x7F, 0x40);
                if (em->vid != -1) {
                    SetFXParameters(em, mix[0], mix[2], mix[3], mix[4], mix[1]);
                    hwEnableIrq();
                    return em->vid;
                }
            }
        } else {
            em->next = s3dEmitterRoot;
            if (s3dEmitterRoot != NULL) {
                s3dEmitterRoot->prev = em;
            }
            em->vid = -1;
            em->prev = NULL;
            s3dEmitterRoot = em;
            em->volLevelCnt = 0;
            em->flags |= 0x30000;
        }
        hwEnableIrq();
    }
    return -1;
}

s32 sndRemoveEmitter(struct SndEmitter *em) {

    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        if (em->next != NULL) {
            em->next->prev = em->prev;
        }
        if (em->prev != NULL) {
            em->prev->next = em->next;
        } else {
            s3dEmitterRoot = em->next;
        }
        em->flags = (u16)em->flags;
        if (em->vid != -1) {
            synthSendKeyOff(em->vid);
        }
        hwEnableIrq();
        return 1;
    }
    return 0;
}

struct SndEmitterVoiceView {
    void *link[2];
    u32 flags;
    u8 pad0C[0x28];
    s32 vid;
};

s32 sndEmitterVoiceID(struct SndEmitterVoiceView *em) {
    s32 result = -1;

    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        if (em->flags & 0x10000) {
            result = em->vid;
        }
        hwEnableIrq();
    }
    return result;
}

void s3dKillAllEmitter(void) {
    struct SndEmitter *em = s3dEmitterRoot;
    struct SndEmitter *next;

    while (em != NULL) {
        next = em->next;
        if (gMusyXActiveFlag != 0) {
            hwDisableIrq();
            if (em->next != NULL) {
                em->next->prev = em->prev;
            }
            if (em->prev != NULL) {
                em->prev->next = em->next;
            } else {
                s3dEmitterRoot = em->next;
            }
            em->flags = (u16)em->flags;
            if (em->vid != -1) {
                synthSendKeyOff(em->vid);
            }
            hwEnableIrq();
        }
        em = next;
    }
}


s32 sndUpdateListener(struct SndListener *li, f32 *pos, f32 *vel, f32 *up, f32 *forward, u8 vol) {
    Mat4x3 m;

    if (gMusyXActiveFlag == 0) {
        goto fail;
    } else {
        hwDisableIrq();
        *(struct SndFVector *)li->pos = *(struct SndFVector *)pos;
        *(struct SndFVector *)li->vel = *(struct SndFVector *)vel;
        *(struct SndFVector *)li->up = *(struct SndFVector *)up;
        li->back[0] = -forward[0];
        li->back[1] = -forward[1];
        li->back[2] = -forward[2];
        crossProductVec3(li->right, li->back, li->up);
        m[0][0] = li->right[0];
        m[1][0] = li->right[1];
        m[2][0] = li->right[2];
        m[0][1] = li->back[0];
        m[1][1] = li->back[1];
        m[2][1] = li->back[2];
        m[0][2] = li->up[0];
        m[1][2] = li->up[1];
        m[2][2] = li->up[2];
        m[3][0] = li->pos[0];
        m[3][1] = li->pos[1];
        m[3][2] = li->pos[2];
        invertOrientationMatrix(li->mat, m);
        li->vol = vol / 127.0f;
        hwEnableIrq();
    }
    return 1;
fail:
    return 0;
}

s32 sndAddListener(struct SndListener *li, f32 *pos, f32 *vel, f32 *up, f32 *forward, f32 surroundDisFront, f32 surroundDisBack, f32 soundSpeed, s32 flags, u8 vol) {
    Mat4x3 m;

    if (gMusyXActiveFlag == 0) {
        goto fail;
    } else {
        hwDisableIrq();
        li->next = s3dListenerRoot;
        if (s3dListenerRoot != NULL) {
            s3dListenerRoot->prev = li;
        }
        li->prev = NULL;
        s3dListenerRoot = li;
        *(struct SndFVector *)li->pos = *(struct SndFVector *)pos;
        *(struct SndFVector *)li->vel = *(struct SndFVector *)vel;
        *(struct SndFVector *)li->up = *(struct SndFVector *)up;
        li->back[0] = -forward[0];
        li->back[1] = -forward[1];
        li->back[2] = -forward[2];
        li->surroundDisFront = surroundDisFront;
        li->surroundDisBack = surroundDisBack;
        li->soundSpeed = soundSpeed;
        crossProductVec3(li->right, li->back, li->up);
        m[0][0] = li->right[0];
        m[1][0] = li->right[1];
        m[2][0] = li->right[2];
        m[0][1] = li->back[0];
        m[1][1] = li->back[1];
        m[2][1] = li->back[2];
        m[0][2] = li->up[0];
        m[1][2] = li->up[1];
        m[2][2] = li->up[2];
        m[3][0] = li->pos[0];
        m[3][1] = li->pos[1];
        m[3][2] = li->pos[2];
        invertOrientationMatrix(li->mat, m);
        li->flags = flags;
        li->vol = vol / 127.0f;
        hwEnableIrq();
    }
    return 1;
fail:
    return 0;
}

s32 sndRemoveListener(struct SndListener *li) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        if (li->next != NULL) {
            li->next->prev = li->prev;
        }
        if (li->prev != NULL) {
            li->prev->next = li->next;
        } else {
            s3dListenerRoot = li->next;
        }
        hwEnableIrq();
        return 1;
    }
    return 0;
}

void AddRunningEmitter(struct SndEmitter *em, f32 vol) {
    s32 i;
    struct RunList *cur;
    struct RunList *prev;

    for (i = 0; i < startGroupNum; i++) {
        if (em->group == startGroup[i].id) {
            break;
        }
    }
    if (i == startGroupNum) {
        startGroup[i].list = NULL;
        startGroup[i].running = NULL;
        startGroupNum++;
        startGroup[i].id = em->group;
    }
    prev = NULL;
    for (cur = startGroup[i].running; cur != NULL; cur = cur->next) {
        if (vol < cur->vol) {
            break;
        }
        prev = cur;
    }
    if (prev == NULL) {
        startGroup[i].running = &runList[runListNum];
    } else {
        prev->next = &runList[runListNum];
    }
    runList[runListNum].next = cur;
    runList[runListNum].em = em;
    runList[runListNum++].vol = vol;
}

u8 AddStartingEmitter(struct SndEmitter *em, f32 vol, f32 xPan, f32 yPan, f32 zPan, f32 pitch) {
    s32 i;
    struct StartList *cur;

    for (i = 0; i < startGroupNum; i++) {
        if (em->group == startGroup[i].id) {
            break;
        }
    }
    if (i == startGroupNum) {
        if (i == 32) {
            return 0;
        }
        startGroup[i].list = NULL;
        startGroup[i].running = NULL;
        startGroupNum++;
        startGroup[i].id = em->group;
    }
    if (startListNumnum == 32) {
        return 0;
    }
    cur = startGroup[i].list;
    if (cur != NULL) {
        while (cur->next != NULL) {
            if (cur->vol < vol) {
                break;
            }
            cur = cur->next;
        }
        startListNum[startListNumnum].next = cur->next;
        cur->next = &startListNum[startListNumnum];
    } else {
        startListNum[startListNumnum].next = NULL;
        startGroup[i].list = &startListNum[startListNumnum];
    }
    startListNum[startListNumnum].em = em;
    startListNum[startListNumnum].pitch = pitch;
    startListNum[startListNumnum].xPan = xPan;
    startListNum[startListNumnum].yPan = yPan;
    startListNum[startListNumnum].zPan = zPan;
    startListNum[startListNumnum++].vol = vol;
    return 1;
}


void StartContinousEmitters(void) {
    s32 i;
    struct StartList *sl;
    struct SndEmitter *em;
    f32 diff;

    for (i = 0; i < startGroupNum; i++) {
        for (sl = startGroup[i].list; sl != NULL; sl = sl->next) {
            if (startGroup[i].running != NULL) {
                diff = sl->vol - startGroup[i].running->vol;
                if (diff <= 0.08f) {
                    continue;
                }
                if (diff <= 0.15f) {
                    if (++sl->em->volLevelCnt < 20) {
                        continue;
                    }
                } else {
                    sl->em->volLevelCnt = 0;
                }
            }
            em = sl->em;
            em->vid = synthFXStart(em->fxid, 0x7F, 0x40);
            if (em->vid == -1) {
                if (!(em->flags & 2)) {
                    em->flags = (em->flags | 0x40000) & ~0x20000;
                }
                continue;
            }
            em->fade = 0;
            em->flags |= 0x100000;
            SetFXParameters(em, sl->vol, sl->xPan, sl->yPan, sl->zPan, sl->pitch);
            em->flags &= ~0x20000;
            if (startGroup[i].running != NULL) {
                startGroup[i].running = startGroup[i].running->next;
            }
        }
    }
}

extern f32 gS3dEmitterFadeLimit;

void s3dHandle(void) {
    struct SndEmitter *em;
    struct SndEmitter *next;
    f32 mix[5];

    gS3dEmitterCount = 0;
    startGroupNum = 0;
    startListNumnum = 0;
    runListNum = 0;
    for (em = s3dEmitterRoot; em != NULL; em = next) {
        next = em->next;
        gS3dEmitterCount++;
        if (em->flags & 0x40000) {
            if (em->next != NULL) {
                em->next->prev = em->prev;
            }
            if (em->prev != NULL) {
                em->prev->next = em->next;
            } else {
                s3dEmitterRoot = em->next;
            }
            em->flags = (u16)em->flags;
            if (em->vid != -1) {
                synthSendKeyOff(em->vid);
            }
        } else {
            /*
             * mix[] (vol, doppler, xPan, yPan, zPan, in CalcEmitter's order) is only filled when 0x20001 is set,
             * but mix[0] is read below without that test (the original does the same). Never reached: emitters
             * enter this list only through sndAddEmitter /
             * sndAddEmitterEx with a non-NULL emitter, every such caller passes flags 7 or 0xF, and bit 0
             * is never cleared while the emitter is listed, so the test is always true here.
             */
            if (em->flags & 0x20001) {
                CalcEmitter(em, &mix[0], &mix[1], &mix[2], &mix[3], &mix[4]);
            }
            if (!(em->flags & 0x80000)) {
            if (em->flags & 0x20000) {
                if (mix[0] == 0.0f && (em->flags & 4)) {
                    em->flags = (em->flags | 0x80000) & ~0x20000;
                } else if (em->flags & 1) {
                    if (AddStartingEmitter(em, mix[0], mix[2], mix[3], mix[4], mix[1]) != 0) {
                        continue;
                    }
                } else {
                    s32 handle = synthFXStart(em->fxid, 0x7F, 0x40);
                    em->vid = handle;
                    if (handle == -1) {
                        if (em->flags & 2) {
                            continue;
                        }
                        em->flags = (em->flags | 0x40000) & ~0x20000;
                    }
                }
            } else {
                s32 handle = sndFXCheck(em->vid);
                em->vid = handle;
                if (handle == -1) {
                    if (em->flags & 2) {
                        em->flags |= 0x20000;
                    } else {
                        em->flags |= 0x40000;
                    }
                }
            }
            if (em->vid != -1) {
                if (em->flags & 1) {
                    AddRunningEmitter(em, mix[0]);
                }
                if (mix[0] == 0.0f && (em->flags & 4)) {
                    em->flags |= 0x80000;
                    synthSendKeyOff(em->vid);
                    em->vid = -1;
                } else {
                    SetFXParameters(em, mix[0], mix[2], mix[3], mix[4], mix[1]);
                }
            }
            if (em->flags & 0x100000) {
                em->fade += 0.3f;
                if (gS3dEmitterFadeLimit <= em->fade) {
                    em->flags &= ~0x100000;
                }
            }
            } else if (mix[0] != 0.0f) {
                em->flags = (em->flags & ~0x80000) | 0x20000;
            }
        }
    }
    StartContinousEmitters();
}


void s3dInit(void) {
    s3dEmitterRoot = NULL;
    s3dListenerRoot = NULL;
}

void s3dExit(void) {
}

INCLUDE_RODATA("asm/nonmatchings/main/streamed_voices_3d_audio", gS3dEmitterFadeLimit);

INCLUDE_ASM("asm/nonmatchings/main/streamed_voices_3d_audio", fake_func_80099C4C);
