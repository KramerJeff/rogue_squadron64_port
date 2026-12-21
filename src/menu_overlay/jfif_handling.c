// Baseline JFIF (JPEG) decoder for the menu backdrops, with pieces taken from the IJG library (zigzag table,
// Huffman tables, float AAN IDCT, range-limit and YCbCr->RGB tables; those keep their IJG names).
// loadJfifAsset DMAs the file and parses the markers up to SOS into a JfifState; jfifReadTile then decodes
// MCU rows on demand and colour-converts one tileWidth x tileHeight tile per call (4/8-bit grey, RGBA5551 or
// RGB888); freeJfifDecodeState releases it. Used by format_text_elements.c.
#include "common.h"
#include "rs64_native.h"
#include "main/192E0.h"
#include "PR/ultratypes.h"
#include "main/main_heap.h"
#include "main/string_utils.h"
#include "menu_overlay/jfif_handling.h"


typedef struct JfifHuffTable {
    /* 0x00 */ u8 *bits;
    /* 0x04 */ s8 *huffsize;
    /* 0x08 */ s32 *huffcode;
    /* 0x0C */ u16 nvals;
    /* 0x0E */ u8 pad0E[2];
    /* 0x10 */ u8 *huffval;
    /* 0x14 */ s32 maxcode[18];
    /* 0x5C */ s32 valptr[18];
    /* 0xA4 */ u32 count;
} JfifHuffTable; // size 0xA8

typedef struct JfifComponent {
    /* 0x00 */ u8 id;
    /* 0x01 */ u8 h;
    /* 0x02 */ u8 v;
    /* 0x03 */ u8 tq;
    /* 0x04 */ u8 dcTable;
    /* 0x05 */ u8 acTable;
    /* 0x06 */ s16 lastDC;
    /* 0x08 */ s32 width;
    /* 0x0C */ s32 height;
    /* 0x10 */ void *buf;
    /* 0x14 */ s32 mcuW;
    /* 0x18 */ s32 mcuH;
    /* 0x1C */ s32 mcuBlocks;
    /* 0x20 */ s32 mcuPixW;
    /* 0x24 */ s32 heightBlocks;
    /* 0x28 */ s32 widthBlocks;
} JfifComponent; // size 0x2C

typedef struct JfifState {
    /* 0x000 */ u16 tileWidth;
    /* 0x002 */ u16 tileHeight;
    /* 0x004 */ u16 flags;
    /* 0x006 */ u8 pad006[0x2];
    /* 0x008 */ u32 mode;
    /* 0x00C */ u32 allocFlags;
    /* 0x010 */ s16 adjust[3];
    /* 0x016 */ u8 pad016[0x2];
    /* 0x018 */ f32 coef[4];
    /* 0x028 */ u16 scaleDivW;
    /* 0x02A */ u16 scaleDivH;
    /* 0x02C */ u8 pad02C[0x4];
    /* 0x030 */ u8 *data;
    /* 0x034 */ u8 *ptr;
    /* 0x038 */ u8 *start;
    /* 0x03C */ u16 width;
    /* 0x03E */ u16 height;
    /* 0x040 */ u16 srcTileWidth; // source pixels per output tile (tileWidth unless scaled, flags & 0x80)
    /* 0x042 */ u16 srcTileHeight;
    /* 0x044 */ u16 bitBuf;
    /* 0x046 */ u16 bitsLeft;
    /* 0x048 */ u8 huffMask;
    /* 0x049 */ u8 quantMask;
    /* 0x04A */ u8 maxH;
    /* 0x04B */ u8 maxV;
    /* 0x04C */ u8 ncomps;
    /* 0x04D */ u8 eoi;
    /* 0x04E */ u8 pad04E[0x2];
    /* 0x050 */ u8 *rangeLimit; // IJG sample_range_limit
    /* 0x054 */ u8 *rangeLimit5; // rangeLimit >> 3, for 5-bit (RGBA5551) output
    /* 0x058 */ JfifHuffTable huff[4];
    /* 0x2F8 */ f32 quant[4][64];
    /* 0x6F8 */ JfifComponent comp[3];
    /* 0x77C */ s16 *blocks[16];
    /* 0x7BC */ u8 mcuMembership[16];
    /* 0x7CC */ u16 mcusPerRow;
    /* 0x7CE */ u16 blocksInMcu;
    /* 0x7D0 */ u16 mcuRowsScan;
    /* 0x7D2 */ u16 mcuRowsDone;
    /* 0x7D4 */ u16 mcuRows;
    /* 0x7D6 */ u8 pad7D6[0x2];
    /* 0x7D8 */ s32 *crRTab; // Cr->R
    /* 0x7DC */ s32 *cbBTab; // Cb->B
    /* 0x7E0 */ s32 *crGTab; // Cr->G
    /* 0x7E4 */ s32 *cbGTab; // Cb->G
    /* 0x7E8 */ u16 tileX; // source position of the next tile
    /* 0x7EA */ u16 tileY;
    /* 0x7EC */ u16 bandRow;
    /* 0x7EE */ u16 rowsDecoded; // image rows decoded so far; bandRow is where the next MCU row lands in the planes
} JfifState;

unsigned short rs64_jfif_width(void *state) {
    return ((JfifState *)state)->width;
}

unsigned short rs64_jfif_height(void *state) {
    return ((JfifState *)state)->height;
}

void prepare_range_limit_table(JfifState *s);
void build_ycc_rgb_table(JfifState *s);
void jfifDecodeBlock(JfifState *s, u8 ci, s16 *block);
void jpeg_idct_float(JfifState *s, u8 ci, s16 *block, s32 x, s32 y);
s32 per_scan_setup(JfifState *s);

// JPEG zigzag order (64 entries + 16 bytes of 63 padding), shared with jfifDecodeBlock.
// Kept as INCLUDE_RODATA + extern: defining it in C here leaves gcc's section state at .rdata,
// so the next function's string literal lands inside the following INCLUDE_ASM .text block.
extern const u8 jpeg_natural_order[80];
// AAN IDCT scale factors.
extern const f64 aanscalefactor[8];

s32 jfifBuildHuffSizes(JfifState *s, u8 idx, u8 *bits);
s32 jfifBuildHuffCodes(JfifState *s, u8 idx);
u32 jfifGetBits(JfifState *s, u8 n);
s32 jpeg_huff_decode(JfifState *s, u8 idx);
s32 jfifBuildHuffLookup(JfifState *s, u8 idx);
s32 resetJfifDecodeState(JfifState *s, void *params);
s32 parseJfifSOIMarker(JfifState *s);
s32 parseJfifSOF0Marker(JfifState *s);
s32 parseJfifDQTMarker(JfifState *s);
s32 parseJfifDHTMarker(JfifState *s);
s32 parseJfifSOSMarker(JfifState *s);
struct UnkJfifCellOwner;
void jfifAllocMcuBlocks(struct UnkJfifCellOwner *owner);

struct ServiceMessage;
s32 findAssetAcrossSegments(OSId, struct ServiceMessage *, s32, char *, u16);
s32 teardownAssetDma(OSId, void *);
s32 get_asset_size_extra(s32, char *);
u8 setupAssetDma(OSId, struct ServiceMessage *, void *, u32, u32, void *);
extern s32 gDataManifestSlot;

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/jfif_handling", jpeg_natural_order);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/jfif_handling", aanscalefactor);

JfifState *loadJfifAsset(char *name, void *params, u8 *err, OSId dmaCtx) {
    JfifState *s;
    s32 size;
    void *asset;
    u8 r;
    u8 done;
    u32 len;
    u32 i;
    u8 marker;

    s = rs_malloc(sizeof(*s), 0);
    if (s == NULL) {
        goto nomem;
    }
    rs_memset(s, 0, sizeof(*s));
    r = resetJfifDecodeState(s, params);
    if (r != 0) {
        goto fail;
    }
    size = get_asset_size_extra(gDataManifestSlot, name);
    if (size == 0) {
        goto badsize;
    }
    if (size == -1) {
        goto badsize;
    }
    s->data = rs_malloc(size, s->allocFlags);
    if (s->data == NULL) {
        goto nomem;
    }
    asset = (void *)findAssetAcrossSegments(dmaCtx, NULL, gDataManifestSlot, name, 0);
    if (setupAssetDma(dmaCtx, NULL, asset, 0, size, s->data) != 0) {
        goto dmafail;
    }
    teardownAssetDma(dmaCtx, asset);
    jfifAllocMcuBlocks((struct UnkJfifCellOwner *)s);
    done = 0;
    s->ptr = s->data;
    do {
        if ((marker = *s->ptr++) != 0xFF) {
            goto badmarker;
        }
        while (*s->ptr == 0xFF) {
            s->ptr++;
        }
        marker = *s->ptr++;
        switch (marker) {
            case 0xD8:
                r = parseJfifSOIMarker(s);
                if (r != 0) {
                    goto fail;
                }
                break;
            case 0xC1:
            case 0xC2:
            case 0xC3:
            case 0xC5:
            case 0xC6:
            case 0xC7:
            case 0xC8:
            case 0xC9:
            case 0xCA:
            case 0xCB:
            case 0xCD:
            case 0xCE:
            case 0xCF:
                *err = 5;
                return NULL;
            case 0xC0:
                r = parseJfifSOF0Marker(s);
                if (r != 0) {
                    goto fail;
                }
                break;
            case 0xDB:
                r = parseJfifDQTMarker(s);
                if (r != 0) {
                    goto fail;
                }
                break;
            case 0xC4:
                r = parseJfifDHTMarker(s);
                if (r != 0) {
                    goto fail;
                }
                break;
            case 0xDA:
                r = parseJfifSOSMarker(s);
                if (r != 0) {
                    goto fail;
                }
                done = 1;
                s->start = s->ptr;
                break;
            case 0xFE: {
                s32 hi = s->ptr[0] << 8;
                len = (s->ptr[1] | hi) - 2;
            }
                s->ptr += 2;
                for (i = 0; i < len; i++) {
                    s->ptr++;
                }
                break;
            case 0xD9:
                *err = 0xB;
                goto out;
            case 0xDD:
                *err = 0xB;
                goto out;
            case 0xDC:
                *err = 0xB;
                goto out;
            default:
                *err = 0xB;
                goto out;
        }
    } while (done == 0);
    *err = 0;
    return s;
nomem:
    *err = 6;
    return NULL;
badsize:
    *err = 1;
    return NULL;
dmafail:
    *err = 2;
    return NULL;
badmarker:
    *err = 3;
    return NULL;
fail:
    *err = r;
out:
    return NULL;
}

s32 resetJfifDecodeState(JfifState *s, void *params) {
    zmemcpy(s, params, 0x30);
    if ((s->flags & 1) && (s->adjust[0] < -256 || s->adjust[0] > 256)) {
        return 0x12;
    }
    if ((s->flags & 2) && (s->adjust[1] < -256 || s->adjust[1] > 256)) {
        return 0x12;
    }
    if ((s->flags & 4) && (s->adjust[2] < -256 || s->adjust[2] > 256)) {
        return 0x12;
    }
    if (s->allocFlags != 0 && s->allocFlags != 4) {
        return 0x12;
    }
    if (s->rangeLimit != NULL) {
        s->rangeLimit -= 0x100;
        rs_free(s->rangeLimit);
    }
    if (s->rangeLimit5 != NULL) {
        s->rangeLimit5 -= 0x100;
        rs_free(s->rangeLimit5);
    }
    prepare_range_limit_table(s);
    if (s->crRTab != NULL) {
        rs_free(s->crRTab);
    }
    if (s->cbBTab != NULL) {
        rs_free(s->cbBTab);
    }
    if (s->crGTab != NULL) {
        rs_free(s->crGTab);
    }
    if (s->cbGTab != NULL) {
        rs_free(s->cbGTab);
    }
    build_ycc_rgb_table(s);
    if (s->mode - 2 >= 4) {
        return 0x16;
    }
    s->bitsLeft = 0;
    s->bandRow = 0;
    s->rowsDecoded = 0;
    s->mcuRowsDone = 0;
    s->tileX = 0;
    s->tileY = 0;
    s->eoi = 0;
    s->ptr = s->start;
    return 0;
}

void freeJfifDecodeState(JfifState *s) {
    u8 i;

    if (s != NULL) {
        for (i = 0; i < 4; i++) {
            if ((s->huffMask >> i) & 1) {
                rs_free(s->huff[i].huffsize);
                rs_free(s->huff[i].huffcode);
            }
        }
        for (i = 0; i < 3; i++) {
            if (s->comp[i].buf != NULL) {
                rs_free(s->comp[i].buf);
            }
        }
        if (s->blocks[0] != NULL) {
            rs_free(s->blocks[0]);
        }
        if (s->rangeLimit != NULL) {
            s->rangeLimit -= 0x100;
            rs_free(s->rangeLimit);
        }
        // original game bug, kept to match: rangeLimit5 is never freed (1408 bytes leaked per decode)
        if (s->crRTab != NULL) {
            rs_free(s->crRTab);
        }
        if (s->cbBTab != NULL) {
            rs_free(s->cbBTab);
        }
        if (s->crGTab != NULL) {
            rs_free(s->crGTab);
        }
        if (s->cbGTab != NULL) {
            rs_free(s->cbGTab);
        }
        if (s->data != NULL) {
            rs_free(s->data);
        }
    }
    rs_free(s);
}

s32 parseJfifSOIMarker(JfifState *s) {
    u8 marker[2] = { 0xFF, 0xE0 };
    u8 ident[5] = "JFIF";
    u32 i;
    s32 len;
    s32 version;
    u8 xthumb;
    u8 ythumb;

    for (i = 0; i < 2; i++) {
        if (*s->ptr++ != marker[i]) {
            return 3;
        }
    }
    len = (u16)((s->ptr[0] << 8) | s->ptr[1]);
    s->ptr += 2;
    for (i = 0; i < 5; i++) {
        if (*s->ptr++ != ident[i]) {
            return 3;
        }
    }
    version = (u16)((s->ptr[0] << 8) | s->ptr[1]);
    s->ptr += 2;
    if (version != 0x101) {
        return 4;
    }
    for (i = 0; i < 5; i++) {
        s->ptr++;
    }
    xthumb = *s->ptr++;
    ythumb = *s->ptr++;
    if (xthumb != 0 || ythumb != 0) {
        return 7;
    }
    return (s->ptr - s->data != len + 4) ? 8 : 0;
}

s32 parseJfifSOF0Marker(JfifState *s) {
    u8 precision;
    u8 i;
    u8 c;
    s32 q;
    JfifComponent *comp;

    s->ptr += 2;
    precision = *s->ptr++;
    if (precision != 8) {
        return 10;
    }
    s->height = (s->ptr[0] << 8) | s->ptr[1];
    s->ptr += 2;
    s->width = (s->ptr[0] << 8) | s->ptr[1];
    s->ptr += 2;
    if (!(s->flags & 0x40)) {
        if (s->width % s->tileWidth != 0 || s->height % s->tileHeight != 0) {
            return 0x15;
        }
    }
    c = *s->ptr++;
    s->ncomps = c;
    if (c != 3 && c != 1) {
        return 12;
    }
    for (i = 0; i < s->ncomps; i++) {
        s->comp[i].id = *s->ptr++;
        if (s->comp[i].id != i + 1) {
            return 0x13;
        }
        c = *s->ptr++;
        s->comp[i].h = c >> 4;
        s->comp[i].v = c & 0xF;
        s->comp[i].tq = *s->ptr++;
    }
    s->maxH = 1;
    s->maxV = 1;
    for (i = 0; i < s->ncomps; i++) {
        comp = &s->comp[i];
        s->maxH = (comp->h < s->maxH) ? s->maxH : comp->h;
        s->maxV = (comp->v < s->maxV) ? s->maxV : comp->v;
    }
    q = (s->height + (s->maxV * 8 - 1)) / (s->maxV * 8);
    s->mcuRows = (s->height + (q - 1)) / q;
    for (i = 0; i < s->ncomps; i++) {
        comp = &s->comp[i];
        comp->width = (s->width * comp->h + (s->maxH - 1)) / s->maxH;
        comp->height = (s->height * comp->v + (s->maxV - 1)) / s->maxV;
    }
    return 0;
}

s32 parseJfifDQTMarker(JfifState *s) {
    f32 tmp[64];
    u16 len;
    u16 id;
    u16 i;
    u16 j;
    u16 k;

    len = (u16)((s->ptr[0] << 8) | s->ptr[1]) - 2;
    s->ptr += 2;
    do {
        id = *s->ptr++;
        if (id >= 4) {
            return 9;
        }
        for (i = 0; i < 64; i++) {
            tmp[jpeg_natural_order[i]] = *s->ptr++;
        }
        s->quantMask |= 1 << id;
        i = 0;
        for (j = 0; j < 8; j++) {
            for (k = 0; k < 8; k++) {
                s->quant[id][i] = tmp[i] * aanscalefactor[j] * aanscalefactor[k];
                i++;
            }
        }
        len -= 65;
    } while (len != 0);
    return 0;
}

s32 parseJfifDHTMarker(JfifState *s) {
    u16 len;
    u16 total;
    u8 *bits;
    u8 i;
    u8 idx;
    u8 id;
    u32 class;
    u8 err;

    len = (u16)((s->ptr[0] << 8) | s->ptr[1]) - 2;
    s->ptr += 2;
    do {
        i = *s->ptr++;
        id = i & 0xF;
        class = i >> 4;
        bits = s->ptr;
        if (class >= 2 || id >= 2) {
            return 0xD;
        }
        idx = class + (i & 0xF) * 2;
        total = 0;
        for (i = 0; i < 16; i++) {
            total += *s->ptr++;
        }
        s->huff[idx].bits = bits;
        s->huff[idx].huffval = s->ptr;
        s->huff[idx].nvals = total;
        for (i = 0; i < total; i++) {
            s->ptr++;
        }
        err = jfifBuildHuffSizes(s, idx, bits);
        if (err) {
            return err;
        }
        err = jfifBuildHuffCodes(s, idx);
        if (err) {
            return err;
        }
        jfifBuildHuffLookup(s, idx);
        len -= 17 + total;
        s->huffMask |= 1 << idx;
    } while (len != 0);
    return 0;
}

s32 parseJfifSOSMarker(JfifState *s) {
    u8 n;
    u8 i;
    u8 c;
    u8 ss;
    u8 se;
    u8 a;
    u8 err;
    u8 ac;
    u16 rows;
    u16 q;

    s->ptr += 2;
    n = *s->ptr++;
    if (n != s->ncomps) {
        return 12;
    }
    for (i = 0; i < n; i++) {
        c = *s->ptr++;
        if (c != i + 1) {
            return 0xE;
        }
        c = *s->ptr++;
        ac = c & 0xF;
        s->comp[i].dcTable = c >> 4;
        s->comp[i].acTable = ac;
        if (!((s->huffMask >> (c >> 4)) & 1)) {
            return 0xF;
        }
        if (!((s->huffMask >> (ac + 1)) & 1)) {
            return 0xF;
        }
        s->srcTileWidth = s->tileWidth;
        s->srcTileHeight = s->tileHeight;
        if (s->flags & 0x80) {
            s->srcTileWidth = (s->width * s->tileWidth) / s->scaleDivW;
            s->srcTileHeight = (s->height * s->tileHeight) / s->scaleDivH;
        }
        q = (s->srcTileHeight + (s->mcuRows - 1)) / s->mcuRows;
        rows = q + (u16)(s->srcTileHeight % s->mcuRows != 0);
        rows *= s->mcuRows;
        rows = rows >> (s->maxV - s->comp[i].v);
        s->comp[i].buf = rs_malloc((u16)s->comp[i].width * rows, s->allocFlags);
    }
    ss = *s->ptr++;
    se = *s->ptr++;
    a = *s->ptr++;
    if (ss != 0 || se != 0x3F || a != 0) {
        return 0xE;
    }
    err = per_scan_setup(s);
    if (err) {
        return err;
    }
    return 0;
}

s32 jfifDecodeMcuRow(JfifState *s) {
    u8 mx;
    u8 b;
    u8 blk;
    u8 ci;
    u8 y;
    u8 x;
    s32 ypos;
    s32 xpos;
    JfifComponent *c;

    for (mx = 0; mx < s->mcusPerRow; mx++) {
        for (b = 0; b < s->blocksInMcu; b++) {
            jfifDecodeBlock(s, s->mcuMembership[b], s->blocks[b]);
        }
        blk = 0;
        for (ci = 0; ci < s->ncomps; ci++) {
            c = &s->comp[ci];
            ypos = s->bandRow >> (s->maxV - c->v);
            for (y = 0; y < c->mcuH; y++) {
                xpos = mx * c->mcuPixW;
                for (x = 0; x < c->mcuW; x++) {
                    jpeg_idct_float(s, ci, s->blocks[blk + x], xpos, ypos);
                    xpos += 8;
                }
                blk += c->mcuW;
                ypos += 8;
            }
        }
    }
    s->mcuRowsDone++;
    s->bandRow += s->mcuRows;
    return s->mcuRowsDone >= s->mcuRowsScan;
}

// Float AAN inverse DCT (libjpeg jidctflt.c), writing one 8x8 block into the component plane.
void jpeg_idct_float(JfifState *s, u8 ci, s16 *block, s32 x, s32 y) {
    f32 tmp0, tmp1, tmp2, tmp3, tmp4, tmp5, tmp6, tmp7;
    f32 tmp10, tmp11, tmp12, tmp13;
    f32 z5, z10, z11, z12, z13;
    s16 *inptr;
    f32 *quantptr;
    f32 *wsptr;
    u8 *outptr;
    u8 *range_limit;
    u32 ctr;
    f32 workspace[64];

    inptr = block;
    quantptr = s->quant[s->comp[ci].tq];
    range_limit = s->rangeLimit + 0x80;
    wsptr = workspace;
    for (ctr = 8; ctr > 0; ctr--) {
        if (inptr[8] == 0 && inptr[16] == 0 && inptr[24] == 0 && inptr[32] == 0 && inptr[40] == 0 &&
            inptr[48] == 0 && inptr[56] == 0) {
            f32 dcval = inptr[0] * quantptr[0];

            wsptr[0] = wsptr[8] = wsptr[16] = wsptr[24] = wsptr[32] = wsptr[40] = wsptr[48] = wsptr[56] = dcval;
            inptr++;
            quantptr++;
            wsptr++;
            continue;
        }

        tmp0 = inptr[0] * quantptr[0];
        tmp1 = inptr[16] * quantptr[16];
        tmp2 = inptr[32] * quantptr[32];
        tmp3 = inptr[48] * quantptr[48];

        tmp10 = tmp0 + tmp2;
        tmp11 = tmp0 - tmp2;

        tmp13 = tmp1 + tmp3;
        tmp12 = (tmp1 - tmp3) * 1.414213562f - tmp13;

        tmp0 = tmp10 + tmp13;
        tmp3 = tmp10 - tmp13;
        tmp1 = tmp11 + tmp12;
        tmp2 = tmp11 - tmp12;

        tmp4 = inptr[8] * quantptr[8];
        tmp5 = inptr[24] * quantptr[24];
        tmp6 = inptr[40] * quantptr[40];
        tmp7 = inptr[56] * quantptr[56];

        z13 = tmp6 + tmp5;
        z10 = tmp6 - tmp5;
        z11 = tmp4 + tmp7;
        z12 = tmp4 - tmp7;

        tmp7 = z11 + z13;
        tmp11 = (z11 - z13) * 1.414213562f;

        z5 = (z10 + z12) * 1.847759065f;
        tmp10 = 1.082392200f * z12 - z5;
        tmp12 = -2.613125930f * z10 + z5;

        tmp6 = tmp12 - tmp7;
        tmp5 = tmp11 - tmp6;
        tmp4 = tmp10 + tmp5;

        wsptr[0] = tmp0 + tmp7;
        wsptr[56] = tmp0 - tmp7;
        wsptr[8] = tmp1 + tmp6;
        wsptr[48] = tmp1 - tmp6;
        wsptr[16] = tmp2 + tmp5;
        wsptr[40] = tmp2 - tmp5;
        wsptr[32] = tmp3 + tmp4;
        wsptr[24] = tmp3 - tmp4;

        inptr++;
        quantptr++;
        wsptr++;
    }

    wsptr = workspace;
    for (ctr = 0; ctr < 8; ctr++) {
        outptr = (u8 *)s->comp[ci].buf + (x + (y + ctr) * s->comp[ci].width);

        tmp10 = wsptr[0] + wsptr[4];
        tmp11 = wsptr[0] - wsptr[4];

        tmp13 = wsptr[2] + wsptr[6];
        tmp12 = (wsptr[2] - wsptr[6]) * 1.414213562f - tmp13;

        tmp0 = tmp10 + tmp13;
        tmp3 = tmp10 - tmp13;
        tmp1 = tmp11 + tmp12;
        tmp2 = tmp11 - tmp12;

        z13 = wsptr[5] + wsptr[3];
        z10 = wsptr[5] - wsptr[3];
        z11 = wsptr[1] + wsptr[7];
        z12 = wsptr[1] - wsptr[7];

        tmp7 = z11 + z13;
        tmp11 = (z11 - z13) * 1.414213562f;

        z5 = (z10 + z12) * 1.847759065f;
        tmp10 = 1.082392200f * z12 - z5;
        tmp12 = -2.613125930f * z10 + z5;

        tmp6 = tmp12 - tmp7;
        tmp5 = tmp11 - tmp6;
        tmp4 = tmp10 + tmp5;

        outptr[0] = range_limit[(((s32)(tmp0 + tmp7) + 4) >> 3) & 0x3FF];
        outptr[7] = range_limit[(((s32)(tmp0 - tmp7) + 4) >> 3) & 0x3FF];
        outptr[1] = range_limit[(((s32)(tmp1 + tmp6) + 4) >> 3) & 0x3FF];
        outptr[6] = range_limit[(((s32)(tmp1 - tmp6) + 4) >> 3) & 0x3FF];
        outptr[2] = range_limit[(((s32)(tmp2 + tmp5) + 4) >> 3) & 0x3FF];
        outptr[5] = range_limit[(((s32)(tmp2 - tmp5) + 4) >> 3) & 0x3FF];
        outptr[4] = range_limit[(((s32)(tmp3 + tmp4) + 4) >> 3) & 0x3FF];
        outptr[3] = range_limit[(((s32)(tmp3 - tmp4) + 4) >> 3) & 0x3FF];

        wsptr += 8;
    }
}

s32 per_scan_setup(JfifState *s) {
    u32 ci;
    s32 n;
    s32 hb;
    s32 mcuW;
    JfifComponent *c;

    s->mcusPerRow = (s->width + (s->maxH * 8 - 1)) / (s->maxH * 8);
    s->mcuRowsScan = (s->height + (s->maxV * 8 - 1)) / (s->maxV * 8);
    s->blocksInMcu = 0;
    for (ci = 0; ci < s->ncomps; ci++) {
        c = &s->comp[ci];
        c->widthBlocks = (s->width * c->h + (s->maxH * 8 - 1)) / (s->maxH * 8);
        hb = (s->height * c->v + (s->maxV * 8 - 1)) / (s->maxV * 8);
        c->mcuW = c->h;
        c->mcuH = c->v;
        mcuW = c->mcuW;
        n = c->mcuW * c->mcuH;
        c->mcuBlocks = n;
        c->mcuPixW = mcuW * 8;
        c->heightBlocks = hb;
        if (s->blocksInMcu + n > 16) {
            return 0x11;
        }
        while (n-- > 0) {
            s->mcuMembership[s->blocksInMcu++] = ci;
        }
        c->lastDC = 0;
    }
    return 0;
}

void jfifDecodeBlock(JfifState *s, u8 ci, s16 *block) {
    s32 t;
    s32 diff;
    s32 k;
    s32 r;
    s32 v;
    u8 dcTbl;
    u8 acTbl;

    rs_memset(block, 0, 0x80);
    diff = 0;
    dcTbl = s->comp[ci].dcTable * 2;
    acTbl = s->comp[ci].acTable * 2 + 1;
    t = jpeg_huff_decode(s, dcTbl);
    if (t) {
        v = jfifGetBits(s, t);
        v = ((s16)v < (1 << (t - 1))) ? v + (s32)((~0U << t) + 1) : v;
        diff = v;
    }
    s->comp[ci].lastDC += diff;
    block[0] = s->comp[ci].lastDC;
    for (k = 1; k < 64; k++) {
        t = jpeg_huff_decode(s, acTbl);
        r = t >> 4;
        t &= 0xF;
        if (t) {
            k += r;
            r = jfifGetBits(s, t);
            r = (r < (1 << (t - 1))) ? r + (s32)((~0U << t) + 1) : r;
            block[jpeg_natural_order[k]] = r;
        } else {
            if (r != 15) {
                break;
            }
            k += 15;
        }
    }
}

s32 jfifBuildHuffSizes(JfifState *s, u8 idx, u8 *bits) {
    s32 total = 0;
    s32 l;
    s32 n;

    for (l = 1; l <= 16; l++) {
        n = bits[l - 1];
        if (n < 0 || total + n > 256) {
            return 16;
        }
        while (n--) {
            total++;
        }
    }
    s->huff[idx].huffsize = rs_malloc(total + 1, s->allocFlags);
    if (s->huff[idx].huffsize == NULL) {
        return 6;
    }
    total = 0;
    for (l = 1; l <= 16; l++) {
        n = bits[l - 1];
        while (n--) {
            s->huff[idx].huffsize[total++] = l;
        }
    }
    s->huff[idx].huffsize[total] = 0;
    s->huff[idx].count = total;
    return 0;
}

s32 jfifBuildHuffCodes(JfifState *s, u8 idx) {
    s32 p = 0;
    s32 code = 0;
    s32 si = s->huff[idx].huffsize[0];

    while (s->huff[idx].huffsize[p] != 0) {
        while (s->huff[idx].huffsize[p] == si) {
            p++;
            code++;
        }
        if (code >= (1 << si)) {
            return 16;
        }
        code <<= 1;
        si++;
    }
    s->huff[idx].huffcode = rs_malloc(p * 4, s->allocFlags);
    if (s->huff[idx].huffcode == NULL) {
        return 6;
    }
    p = 0;
    code = 0;
    si = s->huff[idx].huffsize[0];
    while (s->huff[idx].huffsize[p] != 0) {
        while (s->huff[idx].huffsize[p] == si) {
            s->huff[idx].huffcode[p++] = code++;
        }
        code <<= 1;
        si++;
    }
    return 0;
}

s32 jfifBuildHuffLookup(JfifState *s, u8 idx) {
    s32 p = 0;
    s32 l;
    JfifHuffTable *h = &s->huff[idx];
    u32 i;

    for (l = 1; l <= 16; l++) {
        if (h->bits[l - 1] != 0) {
            h->valptr[l] = p - h->huffcode[p];
            p += h->bits[l - 1];
            h->maxcode[l] = h->huffcode[p - 1];
        } else {
            h->maxcode[l] = -1;
            h->valptr[l] = -1;
        }
    }
    h->maxcode[17] = 0xFFFFF;
    if (!(idx & 1)) {
        for (i = 0; i <= h->count; i++) {
            if (h->huffval[i] >= 16) {
                return 16;
            }
        }
    }
    return 0;
}

// Refill the 8-bit bit buffer; an FF D9 (EOI) pair latches eoi so later reads return zeros.
static inline void jfifFillBits(JfifState *s) {
    s32 c;
    u8 m;

    s->bitsLeft = 8;
    if (s->eoi == 0) {
        c = *s->ptr++;
    } else {
        c = 0;
    }
    s->bitBuf = c;
    if (c == 0xFF) {
        m = *s->ptr++;
        if (m == 0xD9) {
            s->eoi = 1;
        }
    }
}

u32 jfifGetBits(JfifState *s, u8 n) {
    u32 result = 0;
    u8 i;

    for (i = 0; i < n; i++) {
        result <<= 1;
        if (s->bitsLeft == 0) {
            jfifFillBits(s);
            s->bitsLeft--;
            result += (s->bitBuf >> 7) & 1;
            s->bitBuf <<= 1;
        } else {
            s->bitsLeft--;
            s->bitBuf <<= 1;
            result += (s->bitBuf >> 8) & 1;
        }
    }
    return result;
}

s32 jpeg_huff_decode(JfifState *s, u8 idx) {
    s32 l = 1;
    JfifHuffTable *h = &s->huff[idx];
    s32 code;

    if (s->bitsLeft == 0) {
        jfifFillBits(s);
        s->bitsLeft--;
        code = (s->bitBuf >> 7) & 1;
        s->bitBuf <<= 1;
    } else {
        s->bitsLeft--;
        s->bitBuf <<= 1;
        code = (s->bitBuf >> 8) & 1;
    }
    while (code > h->maxcode[l]) {
        code <<= 1;
        if (s->bitsLeft == 0) {
            jfifFillBits(s);
            s->bitsLeft--;
            code |= (s->bitBuf >> 7) & 1;
            s->bitBuf <<= 1;
        } else {
            s->bitsLeft--;
            s->bitBuf <<= 1;
            code |= (s->bitBuf >> 8) & 1;
        }
        l++;
    }
    if (l >= 17) {
        code = 0;
        l = 1;
    }
    return h->huffval[code + h->valptr[l]];
}

void build_ycc_rgb_table(JfifState *s) {
    f32 coef[4];
    s32 i;
    s32 x;

    if (s->flags & 0x20) {
        for (i = 0; i < 4; i++) {
            coef[i] = s->coef[i];
        }
    } else {
        coef[0] = 1.402f;
        coef[1] = 1.772f;
        coef[2] = 0.71414f;
        coef[3] = 0.34414f;
    }
    s->crRTab = rs_malloc(0x400, s->allocFlags);
    s->cbBTab = rs_malloc(0x400, s->allocFlags);
    s->crGTab = rs_malloc(0x400, s->allocFlags);
    s->cbGTab = rs_malloc(0x400, s->allocFlags);
    for (i = 0, x = -128; i < 256; i++, x++) {
        s->crRTab[i] = ((s32)(coef[0] * 65536.0f + 0.5f) * x + 0x8000) >> 16;
        s->cbBTab[i] = ((s32)(coef[1] * 65536.0f + 0.5f) * x + 0x8000) >> 16;
        s->crGTab[i] = -(s32)(coef[2] * 65536.0f + 0.5f) * x;
        s->cbGTab[i] = -(s32)(coef[3] * 65536.0f + 0.5f) * x + 0x8000;
    }
}

// Colour-convert the decoded component planes into one output tile (4/8-bit grey, RGBA5551 or RGB888),
// decoding more MCU rows first when the tile reaches past the decoded band.

s32 jfifReadTile(JfifState *s, u8 *dst) {
    s16 n;
    s16 i;
    u8 *rl;
    u8 *gl;
    u8 *bl;
    s32 w0;
    s32 w1;
    s32 rowoff;
    u32 x;
    u16 row;
    u16 col;
    u8 hs;
    u8 vs;
    u16 sx;
    u16 sy;
    u16 y;
    s16 dx;
    s16 dy;
    u32 cb;
    u32 cr;
    s32 p;
    u16 flags;
    u32 mode;
    u8 r, g, b;

    if (*(s32 *)&s->tileX == *(s32 *)&s->width) {
        return 0;
    }
    if (s->rowsDecoded < s->tileY + s->srcTileHeight) {
        n = s->rowsDecoded - s->tileY;
        if (n > 0) {
            for (i = 0; i < s->ncomps; i++) {
                zmemcpy(s->comp[i].buf, (u8 *)s->comp[i].buf + s->comp[i].width * s->srcTileHeight, n * s->comp[i].width);
            }
            s->bandRow = n;
        } else {
            s->bandRow = 0;
        }
        while (s->rowsDecoded < s->tileY + s->srcTileHeight) {
            jfifDecodeMcuRow(s);
            s->rowsDecoded += s->mcuRows;
        }
    }
    rl = gl = bl = NULL;
    if (s->mode == 2) {
        flags = s->flags;
        rl = s->rangeLimit5;
        if (flags & 1) {
            rl += s->adjust[0];
        }
        gl = s->rangeLimit5;
        if (flags & 2) {
            gl += s->adjust[1];
        }
        bl = s->rangeLimit5;
        if (flags & 4) {
            bl += s->adjust[2];
        }
    } else if (s->mode == 3) {
        flags = s->flags;
        rl = s->rangeLimit;
        if (flags & 1) {
            rl += s->adjust[0];
        }
        gl = s->rangeLimit;
        if (flags & 2) {
            gl += s->adjust[1];
        }
        bl = s->rangeLimit;
        if (flags & 4) {
            bl += s->adjust[2];
        }
    }
    mode = s->mode;
    w0 = s->comp[0].width;
    x = 0;
    if (mode == 4 || mode == 5) {
        if (mode == 4) {
            for (row = 0; row < s->tileHeight; row++) {
                for (col = s->tileX; col < s->tileX + s->tileWidth; col++) {
                    y = ((u8 *)s->comp[0].buf)[col + row * w0];
                    if (col & 1) {
                        dst[x++] |= y & 0xF0;
                    } else {
                        dst[x] = y >> 4;
                    }
                }
            }
        } else {
            for (row = 0; row < s->tileHeight; row++) {
                for (col = s->tileX; col < s->tileX + s->tileWidth; col++) {
                    dst[x++] = ((u8 *)s->comp[0].buf)[col + row * w0];
                }
            }
        }
    } else {
        hs = s->maxH - s->comp[1].h;
        vs = s->maxV - s->comp[1].v;
        w1 = s->comp[1].width;
        if (mode == 2 && (s->flags & 8)) {
            if (s->flags & 0x80) {
                for (row = 0; row < s->tileHeight; row++) {
                    for (col = 0; col < s->tileWidth; col++) {
                        sy = (row * s->height) / s->scaleDivH;
                        sx = s->tileX + (col * s->width) / s->scaleDivW;
                        y = ((u8 *)s->comp[0].buf)[sx + sy * w0];
                        {
                            u32 cb2 = ((u8 *)s->comp[1].buf)[(sx >> hs) + (sy >> vs) * w1];
                            u32 cr2 = ((u8 *)s->comp[2].buf)[(sx >> hs) + (sy >> vs) * w1];
                            r = rl[y + s->crRTab[cr2]];
                            g = gl[y + ((s->cbGTab[cb2] + s->crGTab[cr2]) >> 16)];
                            b = bl[y + s->cbBTab[cb2]];
                        }
                        ((u16 *)dst)[x++] = b | (g << 5) | (r << 10);
                    }
                }
            } else {
                for (row = 0; row < s->tileHeight; row++) {
                    for (col = s->tileX; col < s->tileX + s->tileWidth; col++) {
                        y = ((u8 *)s->comp[0].buf)[col + row * w0];
                        {
                            u32 cb2 = ((u8 *)s->comp[1].buf)[(col >> hs) + (row >> vs) * w1];
                            u32 cr2 = ((u8 *)s->comp[2].buf)[(col >> hs) + (row >> vs) * w1];
                            r = rl[y + s->crRTab[cr2]];
                            g = gl[y + ((s->cbGTab[cb2] + s->crGTab[cr2]) >> 16)];
                            b = bl[y + s->cbBTab[cb2]];
                        }
                        ((u16 *)dst)[x++] = b | (g << 5) | (r << 10);
                    }
                }
            }
        } else if (mode == 2 && (s->flags & 0x10)) {
            if (s->flags & 0x80) {
                for (row = 0; row < s->tileHeight; row++) {
                    if (row != 0 && row != s->tileHeight - 1) {
                        dy = (row & 1) ? 1 : -1;
                    } else {
                        dy = 0;
                    }
                    for (col = 0; col < s->tileWidth; col++) {
                        sy = (row * s->height) / s->scaleDivH;
                        sx = s->tileX + (col * s->width) / s->scaleDivW;
                        p = (sx >> hs) + (sy >> vs) * w1;
                        y = ((u8 *)s->comp[0].buf)[sx + sy * w0];
                        dx = 0;
                        if (sx != 0 && sx != s->tileWidth - 1) {
                            dx = (sx & 1) ? 1 : -1;
                        }
                        {
                            u32 cb2, cr2;
                            u8 *cbp;
                            u8 *crp;
                            u8 *b0, *b1, *b2, *q0, *q1, *q2;
                            cbp = s->comp[1].buf;
                            crp = s->comp[2].buf;
                            b0 = cbp + p;
                            q0 = crp + p;
                            p += dx;
                            b1 = cbp + p;
                            q1 = crp + p;
                            p += dy * w1;
                            b2 = cbp + p;
                            q2 = crp + p;
                            {
                                u8 v0 = *b0, v1 = *b1, v2 = *b2, w0_ = *q0, w1_ = *q1, w2_ = *q2;
                                cb2 = ((v0 << 2) + v0) << 1;
                                cr2 = ((w0_ << 2) + w0_) << 1;
                                cb2 += v1 * 3;
                                cr2 += w1_ * 3;
                                cb2 += v2 * 3;
                                cr2 += w2_ * 3;
                            }
                            cb2 >>= 4;
                            cr2 >>= 4;
                            r = rl[y + s->crRTab[cr2]];
                            g = gl[y + ((s->cbGTab[cb2] + s->crGTab[cr2]) >> 16)];
                            b = bl[y + s->cbBTab[cb2]];
                        }
                        ((u16 *)dst)[x++] = b | (g << 5) | (r << 10);
                    }
                }
            } else {
                for (row = 0; row < s->tileHeight; row++) {
                    if (row != 0 && row != s->tileHeight - 1) {
                        dy = (row & 1) ? 1 : -1;
                    } else {
                        dy = 0;
                    }
                    for (col = s->tileX; col < s->tileX + s->tileWidth; col++) {
                        y = ((u8 *)s->comp[0].buf)[col + row * w0];
                        // a named row offset (a lower pseudo than hs) wins the exact global-alloc priority tie
                        // with hs, so the row offset is the one spilled, as in the target
                        rowoff = (row >> vs) * w1;
                        p = (col >> hs) + rowoff;
                        // original game bug, kept to match: col is the absolute column but is compared with the tile
                        // width, so at the image's right edge dx is not 0 and the smoothing reads one chroma byte
                        // past the buffer
                        if (col != 0 && col != s->tileWidth - 1) {
                            dx = (col & 1) ? 1 : -1;
                        } else {
                            dx = 0;
                        }
                        {
                            u32 cb2, cr2;
                            u8 *cbp;
                            u8 *crp;
                            u8 *b0, *b1, *b2, *q0, *q1, *q2;
                            cbp = s->comp[1].buf;
                            crp = s->comp[2].buf;
                            b0 = cbp + p;
                            q0 = crp + p;
                            p += dx;
                            b1 = cbp + p;
                            q1 = crp + p;
                            p += dy * w1;
                            b2 = cbp + p;
                            q2 = crp + p;
                            {
                                u8 v0 = *b0, v1 = *b1, v2 = *b2, w0_ = *q0, w1_ = *q1, w2_ = *q2;
                                cb2 = ((v0 << 2) + v0) << 1;
                                cr2 = ((w0_ << 2) + w0_) << 1;
                                cb2 += v1 * 3;
                                cr2 += w1_ * 3;
                                cb2 += v2 * 3;
                                cr2 += w2_ * 3;
                            }
                            cb2 >>= 4;
                            cr2 >>= 4;
                            r = rl[y + s->crRTab[cr2]];
                            g = gl[y + ((s->cbGTab[cb2] + s->crGTab[cr2]) >> 16)];
                            b = bl[y + s->cbBTab[cb2]];
                        }
                        ((u16 *)dst)[x++] = b | (g << 5) | (r << 10);
                    }
                }
            }
        } else {
            for (row = 0; row < s->tileHeight; row++) {
                if (row != 0 && row != s->tileHeight - 1) {
                    dy = (row & 1) ? 1 : -1;
                } else {
                    dy = 0;
                }
                for (col = s->tileX; col < s->tileX + s->tileWidth; col++) {
                    y = ((u8 *)s->comp[0].buf)[col + row * w0];
                    if ((s->flags & 0x18) == 8) {
                        cb = ((u8 *)s->comp[1].buf)[(col >> hs) + (row >> vs) * w1];
                        cr = ((u8 *)s->comp[2].buf)[(col >> hs) + (row >> vs) * w1];
                    } else {
                        p = (col >> hs) + (row >> vs) * w1;
                        // original game bug, kept to match: col is the absolute column but is compared with the tile
                        // width, so at the image's right edge dx is not 0 and the smoothing reads one chroma byte
                        // past the buffer
                        if (col != 0 && col != s->tileWidth - 1) {
                            dx = (col & 1) ? 1 : -1;
                        } else {
                            dx = 0;
                        }
                        {
                            u8 *cbp;
                            u8 *crp;
                            u8 *b0, *b1, *q0, *q1;
                            cbp = s->comp[1].buf;
                            crp = s->comp[2].buf;
                            b0 = cbp + p;
                            q0 = crp + p;
                            p += dx;
                            b1 = cbp + p;
                            q1 = crp + p;
                            p += dy * w1;
                            {
                                u8 v0 = *b0, v1 = *b1, w0_ = *q0, w1_ = *q1;
                                // the third sample is read in its own block after the first two terms are summed:
                                // that sets the sched1 order local-alloc needs (cb in t0, the b2 byte in a1)
                                cr = v0 * 10 + v1 * 3;
                                {
                                    u8 v2 = cbp[p];
                                    cr += v2 * 3;
                                }
                                cb = cr >> 4;
                                cr = w0_ * 10 + w1_ * 3;
                                {
                                    u8 w2_ = crp[p];
                                    cr += w2_ * 3;
                                }
                                cr >>= 4;
                            }
                        }
                    }
                    dst[x++] = rl[y + s->crRTab[cr]];
                    dst[x++] = gl[y + ((s->cbGTab[cb] + s->crGTab[cr]) >> 16)];
                    dst[x++] = bl[y + s->cbBTab[cb]];
                }
            }
        }
    }
#ifdef TARGET_NATIVE
    if (mode == 2 && (s->flags & 0x18)) {
        rs64_swap16(dst, x);
    }
#endif
    s->tileX += s->srcTileWidth;
    if (s->tileX == s->width) {
        s->tileX = 0;
        s->tileY += s->srcTileHeight;
    }
    return 1;
}

void prepare_range_limit_table(JfifState *s) {
    s32 size = 0x580;
    u8 *buf = rs_malloc(size, s->allocFlags);
    u8 *t;
    s32 i;

    rs_memset(buf, 0, size);
    t = buf + 0x100;
    s->rangeLimit = t;
    for (i = 0; i < 0x100; i++) {
        s->rangeLimit[i] = i;
    }
    t += 0x80;
    for (i = 0x80; i < 0x200; i++) {
        t[i] = 0xFF;
    }
    zmemcpy((t + 0x380), s->rangeLimit, 0x80);
    s->rangeLimit5 = rs_malloc(size, s->allocFlags);
    zmemcpy(s->rangeLimit5, buf, size);
    for (i = 0; i < size; i++) {
        s->rangeLimit5[i] >>= 3;
    }
    s->rangeLimit5 += 0x100;
}

struct UnkJfifCellOwner {
    u8 pad000[0xE];
    u16 allocFlags;
    u8 pad010[0x76C];
    u8 *blocks[16];
};

void jfifAllocMcuBlocks(struct UnkJfifCellOwner *owner) {
    JfifState *s = (JfifState *)owner;
    u8 *buf = rs_malloc(0x800, (u16)s->allocFlags);
    u8 i;

    for (i = 0; i < 16; i++) {
        s->blocks[i] = (s16 *)(buf + i * 0x80);
    }
}

// D_menu_overlay_800A78A8 (0.5f) is now emitted by build_ycc_rgb_table's literal pool; this is
// the word splat placed after it (offset 0x78AC), the last word of this file's .rodata.
const u32 D_menu_overlay_800A78AC = 0x0C020B28;
