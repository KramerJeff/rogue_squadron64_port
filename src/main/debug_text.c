// Debug text overlay: a bitmap font (the "dbg_font" asset of "dbg_data", 21 cells of 8x7 texels per row) drawn with
// copy-mode texture rectangles. loadDebugAssets loads the font and registers it as a material;
// setDebugTextCursor / drawDebugTextString queue glyphs (struct glyph_pos, up to 0x800 per frame) at a pixel
// cursor; flushDebugTextOverlay emits the queued glyphs into the display list and empties the queue.
#include "common.h"
#include "rs64_native.h"
#include "main/main_heap.h"

#include "compiler/gcc/string.h"

#include "textures.h"

#include "main/asset_dma_manifest.h"
#include "main/display_list_builder.h"
#include "main/debug_text.h"
#include "main/texture_loader.h"

struct glyph_pos {
    s16 ulx;
    s16 uly;
    u8  glyph;
};

u8  gDebugTextEnabled;
u8  bss_pad_24D30; // Why is this necessary???
u16 gDebugFontMaterial;
struct glyph_pos gDebugTextGlyphs[0x800];
s16 gDebugTextGlyphCount;
u16 gDebugTextCursorX;
u16 gDebugTextCursorY;

char *gDebugFontCharset = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+-=()!\"$%&/:.,#\\_;<>";

u32 data_pad_24D30[] = {
    0x8E020034,
    0x10400003,
    0x00A08821,
};

extern Gfx *gDLChunkEnd;

#define DBG_DL_CHECK(dl)                         \
    if ((dl) >= gDLChunkEnd) {           \
        gSPLine3D((dl), 0, 0, 0);                \
        (dl) = allocateDisplayListBuffer();      \
    }

Gfx *flushDebugTextOverlay(Gfx *dl) {
    s16 i;
    u8 c;
    char *s;
    s32 col;
    u8 row;
    s32 cellTop;

    if (gDebugTextGlyphCount != 0) {
        DBG_DL_CHECK(dl);
        gDPPipeSync(dl++);
        dl = findOrCreateMaterial(dl, gMaterialSlots[gDebugFontMaterial].textureSlot, 2);
        DBG_DL_CHECK(dl);
        gDPSetRenderMode(dl++, G_RM_NOOP, G_RM_NOOP2);
        DBG_DL_CHECK(dl);
        gDPSetCycleType(dl++, G_CYC_COPY);
        DBG_DL_CHECK(dl);
        gDPSetTextureFilter(dl++, G_TF_POINT);
        DBG_DL_CHECK(dl);
        gDPSetTexturePersp(dl++, G_TP_NONE);
        DBG_DL_CHECK(dl);
        gDPSetAlphaCompare(dl++, G_AC_THRESHOLD);
        DBG_DL_CHECK(dl);
        gDPSetBlendColor(dl++, 0, 0, 0, 0);
        for (i = 0; i < gDebugTextGlyphCount; i++) {
            c = gDebugTextGlyphs[i].glyph;
            if ((u32)(c - 'a') < 26) {
                c -= 0x20;
            }
            s = strchr(gDebugFontCharset, c);
            if (s != NULL) {
                c = s - gDebugFontCharset;
                col = (u8)(c % 21);
                row = c / 21;
                cellTop = row * 7;
                if (dl + 1 >= gDLChunkEnd) {
                    gSPLine3D(dl, 0, 0, 0);
                    dl = allocateDisplayListBuffer();
                }
                gDPTextureRectangle(dl, gDebugTextGlyphs[i].ulx * 4, gDebugTextGlyphs[i].uly * 4,
                                    (gDebugTextGlyphs[i].ulx + 7) * 4, (gDebugTextGlyphs[i].uly + 6) * 4,
                                    G_TX_RENDERTILE, (col * 8) << 5, cellTop << 5, 0x1000, 0x400);
                dl += 2;
            }
        }
        gDebugTextGlyphCount = 0;
    }
    gDebugTextCursorX = 0x28;
    gDebugTextCursorY = 0x10;
    return dl;
}

void queueDebugTextGlyph(u16 x, u16 y, s8 glyph) {
    if ((gDebugTextGlyphCount < 0x800) && (gDebugTextEnabled != 0)) {
        gDebugTextGlyphs[gDebugTextGlyphCount].ulx   = x;
        gDebugTextGlyphs[gDebugTextGlyphCount].uly   = y;
        gDebugTextGlyphs[gDebugTextGlyphCount].glyph = glyph;
        gDebugTextGlyphCount += 1;
    }
}

void setDebugTextCursor(s32 col, s32 row) {
    gDebugTextCursorX = ((col << 0x10) >> 0xD) + 0x28;
    gDebugTextCursorY = ((row << 0x10) >> 0xD) + 0x10;
}

void drawDebugTextString(u8 *str) {
    while(*str) {
        switch (*str) {
            case ' ':
                gDebugTextCursorX += 8;
                break;
            case '\n':
                gDebugTextCursorX = 0x28;
                gDebugTextCursorY += 8;
                break;
            case '\t':
                gDebugTextCursorX = (((gDebugTextCursorX >> 3) & 0x1FF8) + 8) * 8;
                break;
            default:
                queueDebugTextGlyph(gDebugTextCursorX, gDebugTextCursorY, *str);
                gDebugTextCursorX += 8;
                break;
        }
        str++;
    }
    gDebugTextCursorX = 0x28;
    gDebugTextCursorY += 8;
}

// These are here to enable 100% matching. If that isn't a concern, you make these
// proper string literals in `loadDebugAssets`, removing the `\0crun` part of dbgfontmat
const char dbgdata[]        = {"dbg_data"};
const char dbgfont[]        = {"dbg_font"};
const char dbgfonttext[]    = {"dbg_fonttex"};
const char dbgfontmat[0x10] = {"dbg_fontmat\0crun"};

void loadDebugAssets(OSId threadId) {
    struct material_entry mat;
    struct texture_entry tex;
    s32 manifestIdx;
    u32 fontSize;
    struct partial_image_header *font;
    void *fontRom;

    gDebugTextEnabled = 0;
    gDebugTextGlyphCount = 0;
    manifestIdx = loadDataBlockManifest((char *)dbgdata);
    if (manifestIdx != -1) {
        fontSize = get_asset_size_extra(manifestIdx, (char *)dbgfont);
        font = rs_malloc(fontSize, 8U);
        fontRom = (void *)findAssetAcrossSegments(threadId, NULL, manifestIdx, (char *)dbgfont, 0U);
        setupAssetDma(threadId, NULL, fontRom, 0U, fontSize, font);
        teardownAssetDma(threadId, fontRom);
        rs64_image_fix_partial(font);
        // This is hacky on my part, but it works and can't really be done any other way
        tex.pixel_offsets[0] = (void *)((u32)font + 0x3C);
        tex.plte_offset = (void *)((u32)font + 0xC);
        tex.texture_name_offset = (char *)dbgfonttext;
        tex.width = font->image_pixel_width;
        tex.height = font->image_pixel_height;
        tex.one = 1;
        tex.flags_type = (font->flags_type.as_u16 >> 8) | 0x4000;
        tex.transparency_color.r = 0;
        tex.transparency_color.g = 0;
        tex.transparency_color.b = 0;
        memcpy(mat.material_name, dbgfontmat, 0xC);
        gDebugFontMaterial = registerHmtTextureInTable(&mat, &tex, 1U);
        rs_free(font);
        freeManifestSegmentAssets(manifestIdx);
        gDebugTextCursorX = 0x28;
        gDebugTextCursorY = 0x10;
        gDebugTextEnabled = 1;
    }
}

INCLUDE_ASM("asm/nonmatchings/main/debug_text", fake_func_80024878);
