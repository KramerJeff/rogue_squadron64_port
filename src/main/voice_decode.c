// GSM 06.10 full-rate speech decoder (the libgsm design; names follow libgsm: LARc, Nc, bc, Mc, xmaxc, xMc).
// decodeAndFillVoiceBlock reads one frame from a speech stream's packed-bit ring (with run/silence counts) and
// decodes it to 160 PCM samples; unpackAndDecodeGsmFrame does the same from a standard 33-byte frame.
// decodeGsmFrame is Gsm_Decoder; RPE decoding, long-term and short-term synthesis filtering are hand-written
// assembly in main/9E3D0.s. The decoder state is the start of a voice_pool.c speech stream (VoiceDecodeState).
// Entry point: decodeAndFillVoiceBlock, called by serviceStreamingVoice in voice_pool.c.
#include "common.h"
#include "PR/ultratypes.h"
#include "PR/os_libc.h"
#include "main/voice_decode.h"
#include "PR/os.h"
#include "rs64_native.h"

typedef struct {
    s16 v0, v1, v2, v3, v4, v5, v6, v7;
} GsmLarBlock;

typedef struct {
    u8 pad[0x168];
    GsmLarBlock LARpp[2];
    s16 j;
} GsmShortTermState;

void synthesizeGsmShortTermPhases(intptr_t, intptr_t, intptr_t);
void decodeGsmRpe(s16, s16, u8 *, void *);
void filterGsmLongTermSynthesis(intptr_t, s16, s16, void *);

void filterGsmShortTermSynthesis(intptr_t S, s16 *LARcr, intptr_t drp, intptr_t s);

void filterGsmShortTermSynthesis(intptr_t S, s16 *LARcr, intptr_t drp, intptr_t s) {
    GsmShortTermState *st = (GsmShortTermState *)S;
    const GsmLarBlock *LARc = (const GsmLarBlock *)LARcr;
    GsmLarBlock *LARppJ;

    LARppJ = &st->LARpp[st->j];
    LARppJ->v0 = (((((LARc->v0 - 0x20) << 10) * 0x3333) + 0x4000) >> 15) * 2;
    LARppJ->v1 = (((((LARc->v1 - 0x20) << 10) * 0x3333) + 0x4000) >> 15) * 2;
    LARppJ->v2 = (((((LARc->v2 << 10) - 0x5000) * 0x3333) + 0x4000) >> 15) * 2;
    LARppJ->v3 = (((((LARc->v3 << 10) - 0x2C00) * 0x3333) + 0x4000) >> 15) * 2;
    LARppJ->v4 = (((((LARc->v4 << 10) - 0x20BC) * 0x4B17) + 0x4000) >> 15) * 2;
    LARppJ->v5 = (((((LARc->v5 << 10) - 0x1200) * 0x4444) + 0x4000) >> 15) * 2;
    LARppJ->v6 = ((((((LARc->v6 - 4) << 10) + 0x2AA) * 0x7ADE) + 0x4000) >> 15) * 2;
    LARppJ->v7 = (((((LARc->v7 << 10) - 0x710) * 0x740C) + 0x4000) >> 15) * 2;
    synthesizeGsmShortTermPhases(S, drp, s);
    st->j ^= 1;
}

inline void decodeGsmFrame(intptr_t S, s16 *LARcr, s16 *Ncr, s16 *bcr, s16 *Mcr, s16 *xmaxcr, u8 *xMcr, intptr_t s) {
    u8 erp[0x50];
    s32 i;

    for (i = 0; i <= 3; i++, xmaxcr++, bcr++, Ncr++, Mcr++, xMcr += 0x1A) {
        decodeGsmRpe(*xmaxcr, *Mcr, xMcr, erp);
        filterGsmLongTermSynthesis(S, *Ncr, *bcr, erp);
    }
    filterGsmShortTermSynthesis(S, LARcr, S, s);
}

s32 unpackAndDecodeGsmFrame(intptr_t S, u8 *c, intptr_t s) {
    s16 LARc[8], Nc[4], Mc[4], bc[4], xmaxc[4], xmc[13 * 4];
    u8 *p;
    s32 j;

    LARc[0] = (c[1] >> 6) | ((c[0] & 0xF) << 2);
    LARc[1] = c[1] & 0x3F;
    LARc[2] = c[2] >> 3;
    LARc[3] = (c[3] >> 6) | ((c[2] & 7) << 2);
    LARc[4] = (c[3] >> 2) & 0xF;
    LARc[5] = (c[4] >> 6) | ((c[3] & 3) << 2);
    LARc[6] = (c[4] >> 3) & 7;
    LARc[7] = c[4] & 7;
    for (j = 0; j < 4; j++) {
        Nc[j] = (p = c + j * 7)[5] >> 1;
        bc[j] = ((p[5] & 1) << 1) | (p[6] >> 7);
        Mc[j] = (p[6] >> 5) & 3;
        xmaxc[j] = (p[7] >> 7) | ((p[6] & 0x1F) << 1);
        xmc[j * 13 + 0] = (p[7] >> 4) & 7;
        xmc[j * 13 + 1] = (p[7] >> 1) & 7;
        xmc[j * 13 + 2] = ((p[7] & 1) << 2) | (p[8] >> 6);
        xmc[j * 13 + 3] = (p[8] >> 3) & 7;
        xmc[j * 13 + 4] = p[8] & 7;
        xmc[j * 13 + 5] = p[9] >> 5;
        xmc[j * 13 + 6] = (p[9] >> 2) & 7;
        xmc[j * 13 + 7] = (p[10] >> 7) | ((p[9] & 3) << 1);
        xmc[j * 13 + 8] = (p[10] >> 4) & 7;
        xmc[j * 13 + 9] = (p[10] >> 1) & 7;
        xmc[j * 13 + 10] = ((p[10] & 1) << 2) | (p[11] >> 6);
        xmc[j * 13 + 11] = (p[11] >> 3) & 7;
        xmc[j * 13 + 12] = p[11] & 7;
    }
    decodeGsmFrame(S, LARc, Nc, bc, Mc, xmaxc, (u8 *)xmc, s);
    return 0;
}

typedef struct VoiceDecodeState {
    u8 pad0[0x18A];
    s16 runLeft;     /* 0x18A: frames left in the current coded run */
    s16 silenceLeft; /* 0x18C: silent frames left */
    u8 pad18E[0x12];
    u32 buf[0x400]; /* 0x1A0: ring buffer of packed bits */
    u8 pad11A0[0x10];
    OSMesgQueue dmaQueue;
    OSMesg dmaMsg[1];
    s32 pos; /* bit position in buf */
} VoiceDecodeState;

#define GET_BITS(dst, n)                                       \
    if (bits > (n)) {                                          \
        dst = word & ((1 << (n)) - 1);                         \
        word >>= (n);                                          \
        bits -= (n);                                           \
    } else {                                                   \
        dst = word & ((1 << bits) - 1);                        \
        pos += 32;                                             \
        word = buf[(pos >> 5) & mask];                         \
        if (bits != (n)) {                                     \
            dst |= (word & ((1 << ((n) - bits)) - 1)) << bits; \
        }                                                      \
        word >>= (n) - bits;                                   \
        bits += 32 - (n);                                      \
    }

s32 decodeAndFillVoiceBlock(VoiceDecodeState *S, u8 *out) {
    s16 LARc[8], Nc[4], Mc[4], bc[4], xmaxc[4], xmc[13 * 4];
    u32 *buf;
    s32 mask;
    s32 pos;
    s32 bits;
    u32 word;
    s32 flag;
    s32 j;

    pos = S->pos;
    buf = S->buf;
    mask = 0x3FF;
    word = buf[(pos >> 5) & mask] >> (pos & 0x1F);
    bits = 32 - (pos & 0x1F);
    if (S->runLeft == 0 && S->silenceLeft == 0) {
        GET_BITS(flag, 1);
        if (flag) {
            GET_BITS(S->silenceLeft, 4);
            S->silenceLeft++;
        } else {
            GET_BITS(S->runLeft, 7);
            S->runLeft++;
        }
    }
    if (S->silenceLeft != 0) {
        bzero(out, 0x140);
        S->silenceLeft--;
    } else {
        GET_BITS(LARc[0], 6);
        GET_BITS(LARc[1], 6);
        GET_BITS(LARc[2], 5);
        GET_BITS(LARc[3], 5);
        GET_BITS(LARc[4], 4);
        GET_BITS(LARc[5], 4);
        GET_BITS(LARc[6], 3);
        GET_BITS(LARc[7], 3);
        for (j = 0; j < 4; j++) {
            GET_BITS(Nc[j], 7);
            GET_BITS(bc[j], 2);
            GET_BITS(Mc[j], 2);
            GET_BITS(xmaxc[j], 6);
            GET_BITS(xmc[j * 13 + 0], 3);
            GET_BITS(xmc[j * 13 + 1], 3);
            GET_BITS(xmc[j * 13 + 2], 3);
            GET_BITS(xmc[j * 13 + 3], 3);
            GET_BITS(xmc[j * 13 + 4], 3);
            GET_BITS(xmc[j * 13 + 5], 3);
            GET_BITS(xmc[j * 13 + 6], 3);
            GET_BITS(xmc[j * 13 + 7], 3);
            GET_BITS(xmc[j * 13 + 8], 3);
            GET_BITS(xmc[j * 13 + 9], 3);
            GET_BITS(xmc[j * 13 + 10], 3);
            GET_BITS(xmc[j * 13 + 11], 3);
            GET_BITS(xmc[j * 13 + 12], 3);
        }
        S->runLeft--;
        decodeGsmFrame((intptr_t)S, LARc, Nc, bc, Mc, xmaxc, (u8 *)xmc, (intptr_t)out);
    }
    {
        s32 end = (pos & ~0x1F) + 32;
        S->pos = end - bits;
    }
    return 0;
}

INCLUDE_ASM("asm/nonmatchings/main/voice_decode", fake_func_8009D7CC);
