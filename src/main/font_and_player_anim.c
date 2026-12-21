// Fonts and text: gFonts holds the 12 font descriptors (struct Font, include/font.h). loadFont loads a
// font's glyph sheets and registers one texture per glyph ('A' and/or 'S' material sets); loadFontIcons loads the six
// icon glyphs (char codes 1..6). layoutFontText lays a string out into one of a font's text slots (ui
// elements), with the wrap / align settings of setTextLayout. On top of that: TextCrossFade cross-fades
// two slots (createTextCrossFade / crossFadeToText / updateTextCrossFade) and
// TypewriterText types text out letter by letter (createTypewriterText / ...Flagged / ...Looping).
#include "common.h"
#include "rs64_native.h"

#include "PR/os.h"

#include "font.h"
#include "main/main_heap.h"
#include "main/string_utils.h"
#include "main/asset_dma_manifest.h"
#include "main/192E0.h"
#include "main/texture_loader.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/font_and_player_anim.h"
#include "main/lookup_tables_asset_load.h"

s8  gTextLayoutFlags;
u8  bss_pad0_61FC0;
s16 gTextAlignWidth;
s16 gTextWrapWidth;
u16 bss_pad1_61FC0;
s16 (*gTextLineStartCallback)(s16);
u16 gFontIconTextureIdsS[6];
u16 gFontIconTextureIdsA[6];

int sprintf(char *, const char *, ...);
extern struct material_entry gFontGlyphMaterialTemplate;
extern struct texture_entry gFontGlyphTextureTemplate;

static inline void buildCharLookupTable(u8 fontId) {
    struct Font *font;
    u32 c;
    u32 i;
    u8 glyph;

    font = gFonts[fontId];
    font->charToGlyph = rs_malloc(0x100, 0);
    for (c = 0; c < 0x100; c++) {
        glyph = 0xFF;
        if (c - 1 < 6) {
            glyph = 0;
        } else {
            for (i = 0; i < font->symbolCount; i++) {
                if ((u32)font->symbolList[i] == c) {
                    glyph = i;
                    break;
                }
            }
        }
        font->charToGlyph[c] = glyph;
    }
}

char *fontIconTextureNames[6] = {
    "yellow_bnt",
    "m_bronze",
    "m_silver",
    "m_gold",
    "tm",
    "r",
};
s8 fontIconAdvances[8] = { 11, 32, 32, 32, 20, 22, 0, 0 };
struct xy_offset fontIconOffsets[6] = {
    { 0, -1 },
    { -16, -20 },
    { -16, -20 },
    { -16, -20 },
    { 0, 0 },
    { 0, 0 },
};
u8 gFontItalic35GlyphWidths[0x38] = {
    0x11, 0x11, 0x10, 0x11, 0x10, 0x0F, 0x10, 0x11, 0x0B, 0x0C, 0x11, 0x0E,
    0x15, 0x11, 0x11, 0x11, 0x10, 0x11, 0x10, 0x0D, 0x0F, 0x0E, 0x14, 0x10,
    0x0E, 0x0F, 0x0E, 0x11, 0x10, 0x0F, 0x10, 0x10, 0x0F, 0x10, 0x0F, 0x0C,
    0x0A, 0x10, 0x07, 0x12, 0x10, 0x0E, 0x11, 0x0A, 0x0E, 0x0F, 0x11, 0x16,
    0x16, 0x11, 0x11, 0x13, 0x13, 0x11, 0x00, 0x00,
};
struct Font gFontItalic35 = {
    0x36, 22, 35, 33, -2, 4,
    "ABCDEFGHIJKLMNOPQRSTUVWXY0123456789;:_'/&\"Z,!?-<>{}\304\326\334",
    "italic35",
    0,
    gFontItalic35GlyphWidths,
    0xFA, 1, 1, 1,
};
struct Font gFontItalic35A = {
    0x36, 22, 35, 33, -2, 4,
    "ABCDEFGHIJKLMNOPQRSTUVWXY0123456789;:_'/&\"Z,!?-<>{}\304\326\334",
    "italic35",
    0,
    gFontItalic35GlyphWidths,
    0xFA, 1, 1, 0,
};
u8 gFontNormal10GlyphWidths[0x38] = {
    0x09, 0x07, 0x06, 0x07, 0x06, 0x07, 0x07, 0x07, 0x05, 0x08, 0x08, 0x07,
    0x09, 0x08, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x08, 0x09, 0x09, 0x08,
    0x08, 0x06, 0x06, 0x06, 0x06, 0x07, 0x06, 0x07, 0x06, 0x06, 0x06, 0x06,
    0x03, 0x06, 0x06, 0x05, 0x03, 0x03, 0x09, 0x06, 0x07, 0x06, 0x06, 0x06,
    0x03, 0x03, 0x03, 0x03, 0x03, 0x08, 0x08, 0x08,
};
struct Font gFontNormal10 = {
    0x38, 10, 14, 14, 1, 4,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#&*()_-=+\\/,.;:'\304\326\334",
    "normal10",
    0,
    gFontNormal10GlyphWidths,
    0xFA, 1, 1, 1,
};
struct Font gFontNormal10Tight = {
    0x38, 10, 14, 14, 1, 1,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#&*()_-=+\\/,.;:'\304\326\334",
    "normal10",
    0,
    gFontNormal10GlyphWidths,
    0xFA, 1, 1, 1,
};
u8 gFontNormal11GlyphWidths[0x38] = {
    0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x03, 0x03, 0x06, 0x05,
    0x07, 0x05, 0x06, 0x06, 0x06, 0x05, 0x05, 0x05, 0x05, 0x05, 0x07, 0x05,
    0x05, 0x04, 0x05, 0x04, 0x05, 0x05, 0x05, 0x05, 0x05, 0x04, 0x05, 0x05,
    0x03, 0x05, 0x06, 0x04, 0x02, 0x04, 0x04, 0x07, 0x03, 0x05, 0x04, 0x04,
    0x03, 0x05, 0x02, 0x02, 0x06, 0x06, 0x06, 0x00,
};
struct Font gFontNormal11 = {
    0x37, 8, 15, 15, 1, 2,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#&\"'()_-?/\\,?.:\304\326\334",
    "normal11",
    0,
    gFontNormal11GlyphWidths,
    0xFC, 1, 1, 1,
};
struct Font gFontNormal11Tight = {
    0x37, 8, 15, 15, 1, 1,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#&\"'()_-?/\\,?.:\304\326\334",
    "normal11",
    0,
    gFontNormal11GlyphWidths,
    0xFC, 1, 1, 1,
};
u8 gFontStarwars50GlyphWidths[0x68] = {
    0x1A, 0x1B, 0x1A, 0x1B, 0x18, 0x17, 0x1A, 0x1A, 0x0D, 0x10, 0x1C, 0x17,
    0x21, 0x1A, 0x1B, 0x1B, 0x1B, 0x1B, 0x19, 0x18, 0x19, 0x19, 0x24, 0x19,
    0x18, 0x16, 0x17, 0x18, 0x17, 0x18, 0x17, 0x11, 0x18, 0x17, 0x0C, 0x0C,
    0x18, 0x0C, 0x22, 0x17, 0x18, 0x18, 0x18, 0x13, 0x15, 0x13, 0x17, 0x16,
    0x1E, 0x16, 0x16, 0x15, 0x19, 0x14, 0x18, 0x18, 0x18, 0x18, 0x19, 0x16,
    0x19, 0x19, 0x0F, 0x17, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x15, 0x15, 0x10,
    0x21, 0x14, 0x12, 0x1C, 0x1D, 0x1B, 0x1A, 0x1A, 0x1A, 0x1A, 0x1A, 0x1A,
    0x1A, 0x1A, 0x1A, 0x14, 0x14, 0x14, 0x14, 0x1A, 0x1A, 0x1A, 0x1A, 0x1A,
    0x1A, 0x14, 0x1A, 0x1A, 0x18, 0x00, 0x00, 0x00,
};
struct Font gFontStarwars50 = {
    0x65, 64, 64, 64, 1, 2,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!?,.:;'/\\-_()\304\326\334\344\366\374\337\342\340\341\350\351\354\355\356\357\353\352\363\364\372\373\241\277\307\347",
    "starwars50",
    0,
    gFontStarwars50GlyphWidths,
    0xEC, 1, 1, 0,
};
u8 gFontSubtitle8GlyphWidths[0x34] = {
    0x05, 0x05, 0x05, 0x05, 0x04, 0x04, 0x05, 0x05, 0x02, 0x04, 0x05, 0x04,
    0x06, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x04, 0x05, 0x05, 0x06, 0x05,
    0x05, 0x04, 0x05, 0x03, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
    0x02, 0x04, 0x05, 0x03, 0x05, 0x03, 0x06, 0x06, 0x05, 0x05, 0x05, 0x05,
    0x04, 0x02, 0x05, 0x00,
};
struct Font gFontSubtitle8 = {
    0x33, 6, 12, 10, 1, -2,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!?.,\"'#$\304\326\334\321\277\241-",
    "subtitle8",
    0,
    gFontSubtitle8GlyphWidths,
    0xFE, 1, 0, 1,
};
u8 gFontSubtitle12GlyphWidths[0x34] = {
    0x0A, 0x0A, 0x0A, 0x0A, 0x08, 0x08, 0x0A, 0x0A, 0x04, 0x08, 0x0A, 0x08,
    0x0C, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A, 0x08, 0x0A, 0x0A, 0x0C, 0x0A,
    0x0A, 0x08, 0x0A, 0x06, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A,
    0x04, 0x08, 0x0A, 0x06, 0x0A, 0x06, 0x0C, 0x0C, 0x0A, 0x0A, 0x0A, 0x0A,
    0x08, 0x04, 0x0A, 0x00,
};
struct Font gFontSubtitle12 = {
    0x33, 12, 12, 10, 1, -2,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!?.,\"'#$\304\326\334\321\277\241-",
    "subtitle12",
    0,
    gFontSubtitle12GlyphWidths,
    0xFE, 1, 0, 1,
};
u8 gFontSubtitle20GlyphWidths[0x34] = {
    0x08, 0x07, 0x07, 0x07, 0x06, 0x06, 0x07, 0x07, 0x03, 0x07, 0x07, 0x06,
    0x0A, 0x08, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x08, 0x0A, 0x08,
    0x09, 0x07, 0x05, 0x07, 0x07, 0x07, 0x08, 0x07, 0x07, 0x06, 0x07, 0x07,
    0x03, 0x03, 0x03, 0x03, 0x07, 0x03, 0x04, 0x04, 0x0A, 0x0A, 0x08, 0x07,
    0x07, 0x08, 0x07, 0x03,
};
struct Font gFontSubtitle20 = {
    0x34, 10, 20, 15, 2, -3,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:;.,?!-'#$\304\326\334\321\277\241",
    "subtitle20",
    0,
    gFontSubtitle20GlyphWidths,
    0xFA, 1, 0, 1,
};
u8 gFontHatten13GlyphWidths[0x34] = {
    0x07, 0x06, 0x06, 0x06, 0x05, 0x05, 0x06, 0x06, 0x03, 0x06, 0x07, 0x05,
    0x09, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x05, 0x06, 0x06, 0x09, 0x07,
    0x06, 0x06, 0x06, 0x04, 0x06, 0x06, 0x07, 0x06, 0x06, 0x06, 0x06, 0x06,
    0x02, 0x02, 0x02, 0x03, 0x05, 0x03, 0x03, 0x03, 0x07, 0x04, 0x04, 0x05,
    0x05, 0x07, 0x07, 0x07,
};
struct Font gFontHatten13 = {
    0x34, 10, 20, 15, 2, -3,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:;.,?!-'&()/%\304\326\334",
    "hatten13",
    0,
    gFontHatten13GlyphWidths,
    0xFA, 1, 1, 0,
};
u8 gFontCreditsGlyphWidths[0x58] = {
    0x17, 0x16, 0x15, 0x17, 0x13, 0x13, 0x16, 0x15, 0x09, 0x0B, 0x17, 0x12,
    0x1C, 0x15, 0x17, 0x15, 0x17, 0x16, 0x15, 0x14, 0x15, 0x17, 0x1E, 0x17,
    0x17, 0x14, 0x10, 0x12, 0x10, 0x11, 0x12, 0x0B, 0x12, 0x11, 0x08, 0x08,
    0x12, 0x08, 0x1B, 0x11, 0x12, 0x12, 0x11, 0x0C, 0x10, 0x0B, 0x11, 0x10,
    0x19, 0x12, 0x11, 0x10, 0x15, 0x12, 0x14, 0x14, 0x15, 0x14, 0x15, 0x14,
    0x15, 0x15, 0x09, 0x09, 0x09, 0x0D, 0x07, 0x0E, 0x09, 0x09, 0x18, 0x0A,
    0x08, 0x1A, 0x09, 0x18, 0x18, 0x1C, 0x17, 0x17, 0x17, 0x10, 0x11, 0x11,
    0x12, 0x00, 0x00, 0x00,
};
struct Font gFontCredits = {
    0x55, 30, 38, 27, 0, -5,
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789,./*'\":;@()&-$%^\304\326\334\344\366\374\351",
    "credits",
    0,
    gFontCreditsGlyphWidths,
    0xEC, 1, 1, 0,
};
struct Font *gFonts[12] = {
    &gFontItalic35,
    &gFontNormal10,
    &gFontNormal11,
    &gFontStarwars50,
    &gFontSubtitle8,
    &gFontItalic35A,
    &gFontNormal10Tight,
    &gFontNormal11Tight,
    &gFontHatten13,
    &gFontCredits,
    &gFontSubtitle12,
    &gFontSubtitle20,
};

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", gFontGlyphMaterialTemplate);

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", strFontGlyphTexName);

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", gFontGlyphTextureTemplate);

void loadFont(u32 uiList, u16 fontId, u16 slotCount, u16 maxGlyphs) {
    char path[0x40];
    struct material_entry mat;
    struct texture_entry tex;
    void *mipBufs[8];
    char suffix[8];
    u8 mipCount;
    s32 size;
    struct Font *font;
    u32 i;
    u32 k;
    u32 div;
    void *handle;
    u16 width;
    u16 row;
    struct ui_element_mk2 *elem;

    mipCount = 0;
    mat = gFontGlyphMaterialTemplate;
    tex = gFontGlyphTextureTemplate;
    font = gFonts[fontId];
    buildCharLookupTable(fontId);
    font->glyphTextureIdsS = rs_malloc(font->symbolCount * 2, 0);
    font->glyphTextureIdsA = rs_malloc(font->symbolCount * 2, 0);
    for (i = 0; i < 8; i++) {
        mipBufs[i] = NULL;
    }
    for (i = 0; i < font->mipLevelCount; i++) {
        suffix[0] = 0;
        if (i != 0) {
            sprintf(suffix, "_mm%ld", i);
        }
        sprintf(path, "fonts/%s%s", font->fontName, suffix);
        size = get_asset_size_extra(-1, path);
        if (size == -1) {
            break;
        }
        if (size == 0) {
            break;
        }
        mipBufs[i] = rs_malloc(size, 0);
        handle = (void *)findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, path, 0);
        setupAssetDma(gMainLoopWorkerId, NULL, handle, 0, size, mipBufs[i]);
        teardownAssetDma(gMainLoopWorkerId, handle);
        mipCount = i + 1;
    }
    tex.transparency_color.r = ((struct partial_image_header *)mipBufs[0])->transparency_color.r;
    tex.transparency_color.g = ((struct partial_image_header *)mipBufs[0])->transparency_color.g;
    tex.transparency_color.b = ((struct partial_image_header *)mipBufs[0])->transparency_color.b;
    tex.height = font->textureHeight;
    tex.texture_name_offset[0] = font->materialPrefix;
    mat.material_name[0] = font->materialPrefix;
    for (i = 0; i < font->symbolCount; i++) {
        mat.material_name[1] = font->symbolList[i];
        tex.texture_name_offset[1] = font->symbolList[i];
        for (k = 0; k < mipCount; k++) {
            div = 1U << k;
            tex.pixel_offsets[k] = (u8 *)mipBufs[k] + sizeof(struct partial_image_header) +
                (((((u16)font->glyphWidth / div) + 1) >> 1) * (u16)font->glyphHeight / div) * i;
        }
        if (mipCount == 1 && fontId != 3) {
            width = font->glyphWidths[i];
            if (fontId == 0 || fontId == 5) {
                width += 3;
                if ((u16)font->glyphWidth < width) {
                    width = font->glyphWidth;
                }
            }
            width = (width + 1) & 0xFFFE;
            for (row = 0; row < (u16)font->textureHeight; row++) {
                zmemcpy((u8 *)tex.pixel_offsets[0] + (row * width) / 2, (u8 *)tex.pixel_offsets[0] + (row * (u16)font->glyphWidth) / 2, width / 2);
            }
            tex.width = width;
        } else {
            tex.width = font->glyphWidth;
        }
        tex.one = mipCount;
        if (font->makeTexturesS == 1) {
            mat.material_name[2] = 'S';
            tex.texture_name_offset[2] = 'S';
            tex.flags_type = 0x4004;
            font->glyphTextureIdsS[i] = registerHmtTextureInTable(&mat, &tex, 0);
        } else {
            font->glyphTextureIdsS[i] = 0xFFFF;
        }
        if (font->makeTexturesA == 1) {
            mat.material_name[2] = 'A';
            tex.texture_name_offset[2] = 'A';
            tex.flags_type = 0x2004;
            font->glyphTextureIdsA[i] = registerHmtTextureInTable(&mat, &tex, 0);
        } else {
            font->glyphTextureIdsA[i] = 0xFFFF;
        }
    }
    for (i = 0; i < 8; i++) {
        if (mipBufs[i] != NULL) {
            rs_free(mipBufs[i]);
            mipBufs[i] = NULL;
        }
    }
    for (i = 0; i < 0x14; i++) {
        font->slotUsesSetS[i] = 1;
        font->slots[i] = NULL;
    }
    for (i = 0; i < slotCount; i++) {
        font->slots[i] = rs_malloc(sizeof(struct ui_element), 0);
    }
    for (i = 0; i < slotCount; i++) {
        elem = font->slots[i];
        rs_memset(elem, 0, sizeof(struct ui_element));
        elem->tileRows = 1;
        elem->texture_count = 1;
        elem->width_scale = 1.0f;
        elem->height_scale = 1.0f;
        elem->flags = 0x12;
        elem->rgba.r = 0xFF;
        elem->rgba.g = 0xFF;
        elem->rgba.b = 0xFF;
        elem->rgba.a = 0xFF;
    }
    font->slotCount = slotCount;
    font->usedSlotMask = 0;
    font->uiList = (struct UiLookupTable *)uiList;
    font->tabStops = NULL;
    *(u16 *)&font->maxGlyphs = maxGlyphs;
    font->glyphPosPool = rs_malloc((maxGlyphs * sizeof(struct xy_offset)) * slotCount, 0);
    font->glyphIdPool = rs_malloc((maxGlyphs * sizeof(u16)) * slotCount, 0);
    font->useSetS = font->makeTexturesS;
}

extern char strFontGlyphTexName[]; /* "___" */

void loadFontIcons(u8 alphaOnly) {
    char path[0x40];
    struct material_entry mat;
    struct texture_entry tex;
    u32 i;
    struct partial_image_header *image;

    mat = gFontGlyphMaterialTemplate;
    rs_memset(&tex, 0U, sizeof(tex));
    tex.texture_name_offset = strFontGlyphTexName;
    tex.one = 1;
    for (i = 0; i < 6; i++) {
        sprintf(path, "fonts/%s", fontIconTextureNames[i]);
        image = load_asset(path);
        rs64_image_fix_partial(image);
        tex.transparency_color.r = image->transparency_color.r;
        tex.transparency_color.g = image->transparency_color.g;
        tex.transparency_color.b = image->transparency_color.b;
        tex.width = image->image_pixel_width;
        tex.height = image->image_pixel_height;
        tex.texture_name_offset[0] = 'X';
        tex.texture_name_offset[1] = '0' + i;
        mat.material_name[0] = 'X';
        mat.material_name[1] = '0' + i;
        mat.material_name[2] = 'A';
        tex.pixel_offsets[0] = (u8 *)image + sizeof(struct partial_image_header);
        tex.texture_name_offset[2] = 'A';
        tex.flags_type = 0x8002;
        gFontIconTextureIdsA[i] = registerHmtTextureInTable(&mat, &tex, 0U);
        if (alphaOnly == 0) {
            mat.material_name[2] = 'S';
            tex.texture_name_offset[2] = 'S';
            tex.flags_type = 0x4002;
            gFontIconTextureIdsS[i] = registerHmtTextureInTable(&mat, &tex, 0U);
        } else {
            gFontIconTextureIdsS[i] = gFontIconTextureIdsA[i];
        }
        rs_free(image);
    }
}

void setFontTextAlpha(u16 fontId, u16 slot, u8 alpha) {
    u32 visible;
    u32 j;
    u32 i;
    struct ui_element_mk2 *elem;
    struct Font *font;

    font = gFonts[fontId];
    if (font->usedSlotMask & (1 << slot)) {
        if ((alpha == 0xFF) && (font->makeTexturesS == 0)) {
            alpha = 0xFE;
        }
        elem = getFontTextElement(fontId, slot);
        if (alpha == 0xFF) {
            if (font->slotUsesSetS[slot] == 0) {
                for (i = 0; i < elem->texture_count; i++) {
                    for (j = 0; j < font->symbolCount; j++) {
                        if (elem->texture_id_pointer[i] == font->glyphTextureIdsA[j]) {
                            elem->texture_id_pointer[i] = font->glyphTextureIdsS[j];
                            break;
                        }
                    }
                    for (j = 0; j < 6; j++) {
                        if (elem->texture_id_pointer[i] == gFontIconTextureIdsA[j]) {
                            elem->texture_id_pointer[i] = gFontIconTextureIdsS[j];
                            break;
                        }
                    }
                }
                font->slotUsesSetS[slot] = 1;
            }
            elem->flags &= ~1;
        } else {
            if (font->slotUsesSetS[slot] != 0) {
                for (i = 0; i < elem->texture_count; i++) {
                    for (j = 0; j < font->symbolCount; j++) {
                        if (elem->texture_id_pointer[i] == font->glyphTextureIdsS[j]) {
                            elem->texture_id_pointer[i] = font->glyphTextureIdsA[j];
                            break;
                        }
                    }
                    for (j = 0; j < 6; j++) {
                        if (elem->texture_id_pointer[i] == gFontIconTextureIdsS[j]) {
                            elem->texture_id_pointer[i] = gFontIconTextureIdsA[j];
                            break;
                        }
                    }
                }
                font->slotUsesSetS[slot] = 0;
            }
            elem->flags |= 1;
        }
        elem->rgba.a = alpha;
        if (font->uiList != NULL) {
            visible = 0;
            if (elem->rgba.a) {
                visible = elem->texture_count > 0;
            }
            setLookupEntryActive(font->uiList, elem, visible);
        }
    }
}

f32 scaleFontTextAboutCenter(u16 fontId, u16 slot, f32 scale) {
    s16 right;
    s16 i;
    s16 maxX;
    s16 minX;
    f32 midx UNUSED;
    f32 midy;
    f32 shrink;
    struct Font *font;
    struct ui_element_mk2 *elem;

    minX = 0x2710;
    font = gFonts[fontId];
    maxX = -0x2710;
    elem = font->slots[slot];
    for (i = 0; i < elem->texture_count; i++) {
        right = elem->xy_offset_pointer[i].x + getGlyphWidthByTextureId(fontId, elem->texture_id_pointer[i]);
        if (right > maxX) {
            maxX = right;
        }
        if (elem->xy_offset_pointer[i].x < minX) {
            minX = elem->xy_offset_pointer[i].x;
        }
    }
    shrink = 1.0f - scale;
    midx = (maxX - minX) * 0.5f;
    midy = shrink * (f32)((elem->xy_offset_pointer[elem->texture_count - 1].y + (u16)font->textureHeight) - elem->xy_offset_pointer[0].y);
    elem->width_scale = scale;
    elem->height_scale = scale;
    elem->xpos = font->slotPos[slot].x + (shrink * ((maxX - minX) * 0.5f + minX));
    elem->ypos = font->slotPos[slot].y + midy * 0.5f;
    return midy * 0.5f;
}


/* Printable-glyph path of layoutFontText, inlined there. */
static inline void placeFontGlyph(struct Font *font, u16 *ids, struct xy_offset *pos, s16 x, s16 y, s32 c) {
    u16 *tbl;

    tbl = (font->useSetS != 0) ? font->glyphTextureIdsS : font->glyphTextureIdsA;
    *ids++ = tbl[c];
    pos->x = x;
    pos->y = y;
}

static inline s32 glyphAdvance(struct Font *font, s32 x, u8 c) {
    s32 w = ((*(u8 *)&font->fixedWidth != 0) ? (u16)font->glyphWidth : (c + font->glyphWidths)[0]) + font->glyphSpacing;

    return x + w;
}

void layoutFontText(u16 fontId, struct ui_element_mk2 *elem, u16 maxGlyphs UNUSED, char *text, s16 elemX, s16 elemY) {
    struct Font *font;
    struct xy_offset *pos;
    u32 count;
    u16 *ids;
    s16 y;
    u8 tab;
    struct xy_offset *posBase;
    u16 *idsBase;
    s16 x;
    u8 c;
    s32 g;
    s32 i;
    s16 j;
    s16 k;
    s16 w;
    s32 d;
    char *str;

    tab = 0;
    y = 0;
    count = 0;
    font = gFonts[fontId];
    idsBase = elem->texture_id_pointer;
    posBase = elem->xy_offset_pointer;
    x = getTextLineStartX(0);
    str = text;
    ids = idsBase;
    pos = posBase;
    while (1) {
        c = *str++;
        switch (c) {
            case 0:
                goto end;
            case ' ':
                x += (s8)font->spaceExtra + (font->glyphWidth + font->glyphSpacing);
                continue;
            case '\t':
                if (font->tabStops != NULL) {
                    x = ((s16 *)font->tabStops)[tab];
                    if (tab < *(s16 *)&font->tabStopCount - 1) {
                        tab++;
                    }
                }
                continue;
            case '~':
                y++;
                x = getTextLineStartX(y);
                tab = 0;
                continue;
            case '\n':
                tab = 0;
                y += font->glyphHeight + font->lineSpacing;
                x = getTextLineStartX(y);
                continue;
        }
        if (c >= 0x20) {
            c = font->charToGlyph[c];
            g = c;
            if (g == 0xFF) {
                goto advance;
            }
            placeFontGlyph(font, ids, pos, x, y, g);
            x = glyphAdvance(font, x, c);
        } else if (c >= 7) {
        advance:
            x += font->glyphWidth + font->glyphSpacing;
            continue;
        } else {
            *ids = gFontIconTextureIdsS[c - 1];
            pos->x = x + fontIconOffsets[c - 1].x;
            pos->y = y + fontIconOffsets[c - 1].y;
            x += fontIconAdvances[c - 1] + font->glyphSpacing;
        }
        pos++;
        ids++;
        count++;
        if ((gTextLayoutFlags & 4) && x > gTextWrapWidth) {
            while (1) {
                str--;
                c = *str;
                if (font->charToGlyph[c] != 0xFF) {
                    pos--;
                    ids--;
                    count--;
                }
                if (c == ' ') {
                    *str = '\n';
                    break;
                }
            }
        }
    }
end:
    elem->texture_count = count;
    elem->xpos = elemX;
    elem->ypos = elemY;
    if (gTextLayoutFlags & 0x12) {
        for (i = 0; (u32)i < count; i = j) {
            for (j = i; (u32)j < count;) {
                if ((u32)j++ < count - 1 && posBase[j].x <= posBase[j - 1].x) {
                    break;
                }
            }
            w = posBase[j - 1].x + getGlyphWidthByTextureId(fontId, idsBase[j - 1]);
            for (k = i; k < j; k++) {
                d = gTextAlignWidth - w;
                posBase[k].x += (gTextLayoutFlags & 2) ? d / 2 : d;
            }
        }
    }
}

void layoutFontText(u16 fontId, struct ui_element_mk2 *elem, u16 maxGlyphs, char *text, s16 elemX, s16 elemY);

/* Body of setFontText, which is defined later but inlined into the
   crossFadeToText* functions. */
static inline struct ui_element_mk2 *setPlayerSlotAnimationFlagInline(u16 fontId, char *text, u16 slot, s16 x, s16 y) {
    struct Font *font;
    struct ui_element_mk2 *elem;

    font = gFonts[fontId];
    font->usedSlotMask |= 1 << slot;
    font->slotUsesSetS[slot] = font->makeTexturesS;
    elem = font->slots[slot];
    elem->xy_offset_pointer = (struct xy_offset *)font->glyphPosPool + *(u16 *)&font->maxGlyphs * slot;
    elem->texture_id_pointer = (u16 *)font->glyphIdPool + *(u16 *)&font->maxGlyphs * slot;
    layoutFontText(fontId, elem, *(u16 *)&font->maxGlyphs, text, x, y);
    if (font->uiList != NULL) {
        setLookupEntryActive(font->uiList, font->slots[slot], elem->texture_count != 0);
    }
    if (font->makeTexturesS == 0) {
        elem->flags |= 1;
    }
    font->slotPos[slot].x = x;
    font->slotPos[slot].y = y;
    return font->slots[slot];
}

/* 0x18-byte cross-fade between two text slots of one font (createTextCrossFade): the new text goes into
   slot + shownOffset, the previous one into the other slot, and fadeLevel moves from one to the other. */
struct TextCrossFade {
    u8 shownOffset;                    /* 0x00 0 or 1: which of the two slots holds the current text */
    s8 fadeDir;                        /* 0x01 +1 / -1 while fading, 0 when done */
    u8 pad2[2];
    f32 fadeLevel;                     /* 0x04 0..255: alpha of slot + 1 (slot gets 255 - fadeLevel) */
    u8 fontId;                         /* 0x08 index into gFonts */
    u8 slot;                           /* 0x09 first of the two text slots */
    u16 x;                             /* 0x0A */
    u16 y;                             /* 0x0C */
    u8 fadeSpeed;                      /* 0x0E fade step per 1/30 s */
    u8 padF;
    char *text;                        /* 0x10 the current text */
    struct UiLookupTable *uiList;  /* 0x14 the font's ui list */
};

/* 0x458-byte typewriter text (createTypewriterText): reveals a text slot glyph by glyph, draws the last
   trailGlyphs glyphs again scaled (elem, at trailOffsets) and a cursor cell after the last one; in scrolling mode
   it removes the first line every 0.05 s. */
struct TypewriterText {
    struct ui_element elem;            /* 0x000 the scaled trailing glyphs */
    f32 revealTimer;                   /* 0x030 seconds since the reveal (or the last scroll step) began */
    f32 trailTimer;                    /* 0x034 after the full reveal: drops one trailing glyph every 1/30 s */
    f32 scale;                         /* 0x038 scale of the trailing glyphs */
    u8 fontId;                         /* 0x03C index into gFonts */
    u8 slot;                           /* 0x03D text slot of that font */
    u16 revealed;                      /* 0x03E glyphs revealed */
    u16 x;                             /* 0x040 */
    u16 y;                             /* 0x042 */
    s16 glyphCount;                    /* 0x044 glyphs in the text */
    u8 glyphsPerSecond;                /* 0x046 reveal speed */
    u8 trailGlyphs;                    /* 0x047 number of trailing glyphs drawn scaled */
    u8 trailAlpha;                     /* 0x048 their alpha */
    u8 pad49;                          /* 0x049 */
    struct xy_offset trailOffsets[256]; /* 0x04A */
    u8 pad44A[2];                      /* 0x44A */
    struct ui_element_mk2 *cursor;     /* 0x44C blank cell drawn after the last glyph */
    struct UiLookupTable *uiList;  /* 0x450 the font's ui list */
    u8 scrolling;                      /* 0x454 line-scroll mode (startTypewriterScroll) */
    u8 doneReported;                   /* 0x455 the "fully revealed" result (2) was returned once */
    u8 active;                         /* 0x456 revealing or showing the trailing glyphs */
};


struct TextCrossFade *createTextCrossFade(u16 fontId, char *text, u16 fadeSpeed, u16 slot, s16 x, s16 y) {
    struct Font *font;
    struct TextCrossFade *fade;

    font = gFonts[fontId];
    setPlayerSlotAnimationFlagInline(fontId, text, slot, x, y);
    setPlayerSlotAnimationFlagInline(fontId, text, slot + 1, x, y);
    fade = rs_malloc(sizeof(struct TextCrossFade), 0);
    fade->shownOffset = 0;
    fade->fadeDir = 0;
    fade->fadeLevel = 0;
    fade->fontId = fontId;
    fade->slot = slot;
    fade->x = x;
    fade->y = y;
    fade->fadeSpeed = fadeSpeed;
    fade->text = text;
    fade->uiList = font->uiList;
    updateTextCrossFade(fade, 1.0f, 0.0f);
    return fade;
}

u8 crossFadeToText(struct TextCrossFade *fade, char *text) {
    fade->shownOffset = 1 - fade->shownOffset;
    setPlayerSlotAnimationFlagInline(fade->fontId, text, fade->shownOffset + fade->slot, fade->x, fade->y);
    setPlayerSlotAnimationFlagInline(fade->fontId, fade->text, fade->slot - (fade->shownOffset - 1), fade->x, fade->y);
    if (fade->fadeDir != 0) {
        fade->fadeLevel = (fade->fadeDir != -1) ? 255.0f : 0.0f;
    }
    fade->fadeDir = (fade->fadeLevel == 255.0f) ? -1 : 1;
    fade->text = text;
    return fade->shownOffset + fade->slot;
}


void updateTextCrossFade(struct TextCrossFade *fade, f32 alphaScale, f32 dt) {
    if (fade->fadeDir != 0) {
        fade->fadeLevel += (f32)(fade->fadeDir * fade->fadeSpeed) * dt * 30.0f;
        if (fade->fadeLevel < 0.0f || 255.0f < fade->fadeLevel) {
            fade->fadeDir = 0;
            if (fade->fadeLevel < 0.0f) {
                fade->fadeLevel = 0.0f;
            }
            if (255.0f < fade->fadeLevel) {
                fade->fadeLevel = 255.0f;
            }
        }
    }
    setFontTextAlpha(fade->fontId, fade->slot, alphaScale * (255.0f - fade->fadeLevel));
    setFontTextAlpha(fade->fontId, fade->slot + 1, alphaScale * fade->fadeLevel);
}

extern char strEmptyText[]; /* "" */

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", strEmptyText);

struct TypewriterText *createTypewriterText(u16 fontId, s8 glyphsPerSecond, u16 slot, s16 x, s16 y, u8 alpha, f32 scale) {
    struct Font *font;
    struct TypewriterText *tw;

    font = gFonts[fontId];
    tw = rs_malloc(sizeof(struct TypewriterText), 0);
    rs_memset(tw, 0, sizeof(struct TypewriterText));
    tw->fontId = fontId;
    tw->slot = slot;
    tw->x = x;
    tw->glyphsPerSecond = glyphsPerSecond;
    tw->y = y;
    tw->trailAlpha = alpha;
    tw->scale = scale;
    tw->uiList = font->uiList;
    tw->cursor = createBlankGlyphElement(font->glyphWidth, font->textureHeight);
    tw->cursor->rgba.a = 0;
    tw->elem.flags = 0x12;
    tw->elem.texture_count = 1;
    tw->elem.tileRows = 1;
    tw->elem.width_scale = 1.0f;
    tw->elem.height_scale = 1.0f;
    if (font->makeTexturesS == 0) {
        tw->elem.flags |= 1;
    }
    if (font->uiList != NULL) {
        insertLookupEntry(font->uiList, tw, 10);
        insertLookupEntry(font->uiList, tw->cursor, 10);
        setLookupEntryActive(font->uiList, tw, 0);
        setLookupEntryActive(font->uiList, tw->cursor, 0);
    }
    setPlayerSlotAnimationFlagInline(tw->fontId, strEmptyText, tw->slot, tw->x, tw->y);
    return tw;
}

void startTypewriterText(struct TypewriterText *tw, char *text, s8 trailGlyphs) {
    struct ui_element_mk2 *elem;

    if (tw->scrolling == 0) {
        tw->revealTimer = 0;
        tw->trailTimer = 0;
        tw->trailGlyphs = trailGlyphs;
        tw->doneReported = 0;
        setPlayerSlotAnimationFlagInline(tw->fontId, text, tw->slot, tw->x, tw->y);
        elem = gFonts[tw->fontId]->slots[tw->slot];
        setLookupEntryActive(tw->uiList, elem, 0);
        tw->glyphCount = elem->texture_count;
        tw->active = 1;
    }
}

/* Scales a colour channel and saturates it at 255 (inlined six times below). */
static inline u8 clampColor255(u8 c, f32 s) {
    f32 f = c * s;
    u8 v = 255;

    if (!(255.0f < f)) {
        v = f;
    }
    return v;
}

u8 updateTypewriterText(struct TypewriterText *tw, f32 dt) {
    struct ui_element_mk2 *cursor;
    struct ui_element_mk2 *src;
    struct ui_element *e;
    struct Font *font;
    u8 ret;
    u16 i;
    u16 n;
    u16 y0;
    s8 alpha;
    f32 k;
    f32 ox;
    f32 oy;

    cursor = tw->cursor;
    ret = 0;
    if (tw->scrolling != 0) {
        if (tw->revealTimer == 0.0f) {
            ret = 3;
        }
        tw->revealTimer += dt;
        if (!(0.05f < tw->revealTimer)) {
            goto end;
        }
        tw->revealTimer = 0.0f;
        src = gFonts[tw->fontId]->slots[tw->slot];
        y0 = src->xy_offset_pointer[0].y;
        i = 0;
        if (ret != 3) {
            ret = 4;
        }
        while (src->xy_offset_pointer[i].y == y0) {
            i++;
            if (src->texture_count == i) {
                tw->scrolling = 0;
                if (tw->uiList != NULL) {
                    setLookupEntryActive(tw->uiList, gFonts[tw->fontId]->slots[tw->slot], 0);
                    setLookupEntryActive(tw->uiList, cursor, 0);
                    setLookupEntryActive(tw->uiList, tw, 0);
                }
                return 5;
            }
        }
        src->texture_id_pointer += i;
        src->xy_offset_pointer += i;
        src->texture_count -= i;
        y0 = src->xy_offset_pointer[0].y;
        i = 0;
        while (src->xy_offset_pointer[i].y == y0) {
            if (src->texture_count == i) {
                return ret;
            }
            i++;
        }
        n = i;
        e = &tw->elem;
    } else {
        if (tw->active == 0) {
            goto end;
        }
        src = gFonts[tw->fontId]->slots[tw->slot];
        if (tw->revealTimer == 0.0f) {
            ret = 1;
        }
        tw->revealTimer += dt;
        tw->revealed = tw->revealTimer * tw->glyphsPerSecond;
        if (tw->revealed == 0) {
            tw->revealed = 1;
        }
        if (tw->revealed > tw->glyphCount) {
            tw->revealed = tw->glyphCount;
        }
        n = src->texture_count = tw->revealed;
        e = &tw->elem;
        if (tw->trailGlyphs < n) {
            n = tw->trailGlyphs;
        }
    }
    font = gFonts[tw->fontId];
    k = tw->scale - 1.0f;
    ox = ((u16)font->glyphWidth * k) / (tw->scale + tw->scale);
    oy = ((u16)font->textureHeight * k) / (tw->scale + tw->scale);
    for (i = 0; i < n; i++) {
        if (tw->scrolling == 0) {
            tw->trailOffsets[i].x = (src->xy_offset_pointer[src->texture_count - n + i].x - ox) / tw->scale + 0.5f;
            tw->trailOffsets[i].y = (src->xy_offset_pointer[src->texture_count - n + i].y - oy) / tw->scale + 0.5f;
        } else {
            tw->trailOffsets[i].x = (src->xy_offset_pointer[i].x - ox) / tw->scale + 0.5f;
            tw->trailOffsets[i].y = (src->xy_offset_pointer[i].y - oy) / tw->scale + 0.5f;
        }
    }
    e->xy_offset_pointer = tw->trailOffsets;
    e->texture_count = n;
    e->texture_id_pointer = (tw->scrolling != 0) ? src->texture_id_pointer : src->texture_id_pointer + (src->texture_count - n);
    e->xpos = src->xpos;
    e->ypos = src->ypos;
    e->rgba.r = clampColor255(src->rgba.r, 1.2f);
    e->rgba.g = clampColor255(src->rgba.g, 1.2f);
    e->rgba.b = clampColor255(src->rgba.b, 1.2f);
    e->rgba.a = tw->trailAlpha;
    e->width_scale = tw->scale;
    e->height_scale = tw->scale;
    cursor->xpos = src->xpos + src->xy_offset_pointer[src->texture_count - 1].x;
    cursor->ypos = src->ypos + src->xy_offset_pointer[src->texture_count - 1].y;
    cursor->rgba.r = clampColor255(src->rgba.r, 1.8f);
    cursor->rgba.g = clampColor255(src->rgba.g, 1.8f);
    cursor->rgba.b = clampColor255(src->rgba.b, 1.8f);
    alpha = 0;
    if (tw->scrolling == 0) {
        alpha = 0x80;
    }
    cursor->rgba.a = alpha;
    if (tw->uiList != NULL) {
        setLookupEntryActive(tw->uiList, cursor, cursor->rgba.a != 0);
        setLookupEntryActive(tw->uiList, tw, e->texture_count != 0);
        setLookupEntryActive(tw->uiList, src, tw->revealed != 0);
    }
    if (tw->scrolling == 0 && tw->revealed == tw->glyphCount) {
        if (tw->uiList != NULL) {
            setLookupEntryActive(tw->uiList, cursor, 0);
        }
        if (tw->doneReported == 0) {
            tw->doneReported = 1;
            ret = 2;
        }
        if (tw->trailGlyphs != 0) {
            tw->trailTimer += dt;
            if (0.033333335f < tw->trailTimer) {
                tw->trailTimer = 0.0f;
                tw->trailGlyphs--;
            }
        } else {
            tw->active = 0;
        }
    }
end:
    return ret;
}

extern struct material_entry gBlankGlyphMaterialTemplate;
extern struct texture_entry gBlankGlyphTextureTemplate;

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", gBlankGlyphMaterialTemplate);

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", strZAFnt);

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", strBlankGlyphTexName);

INCLUDE_RODATA("asm/nonmatchings/main/font_and_player_anim", gBlankGlyphTextureTemplate);

struct ui_element_mk2 *createBlankGlyphElement(s16 width, s16 height) {
    struct material_entry mat;
    struct texture_entry tex;
    struct ui_element_mk2 *elem;

    mat = gBlankGlyphMaterialTemplate;
    tex = gBlankGlyphTextureTemplate;
    elem = rs_malloc(sizeof(struct ui_element_mk2), 0U);
    rs_memset(elem, 0U, sizeof(struct ui_element_mk2));
    tex.width = width;
    tex.height = height;
    tex.pixel_offsets[0] = rs_malloc(width * height, 0U);
    rs_memset(tex.pixel_offsets[0], 0xFFU, width * height);
    elem->inlineTextureId = registerHmtTextureInTable(&mat, &tex, 0U);
    rs_free(tex.pixel_offsets[0]);
    elem->texture_count = elem->tileRows = 1;
    elem->flags = 3;
    elem->prev = elem->next = NULL;
    elem->xy_offset_pointer = NULL;
    elem->texture_id_pointer = &elem->inlineTextureId;
    elem->rgba.r = elem->rgba.g = elem->rgba.b = elem->rgba.a = 0xFF;
    elem->xpos = elem->ypos = 0.0f;
    elem->width_scale = elem->height_scale = 1.0f;
    elem->zero = 0.0f;
    return elem;
}


s16 getGlyphWidthByTextureId(u16 fontId, u16 textureId) {
    u16 i;
    u16 j;
    struct Font *font;

    font = gFonts[fontId];
    for (i = 0; i < font->symbolCount; i++) {
        if (font->glyphTextureIdsA[i] == textureId || font->glyphTextureIdsS[i] == textureId) {
            if (*(u8 *)&font->fixedWidth != 0) {
                return font->glyphWidth;
            }
            return font->glyphWidths[i];
        }
    }
    for (j = 0; j < 6; j++) {
        if (gFontIconTextureIdsS[j] == textureId) {
            return fontIconAdvances[j];
        }
    }
    return 0;
}

void initFonts(void) {
    u32 j;
    u32 i;
    struct Font *font;

    for (i = 0; i < 0xC; i++) {
        font = gFonts[i];
        font->charToGlyph = NULL;
        font->glyphTextureIdsA = NULL;
        font->glyphTextureIdsS = NULL;
        font->slotCount = 0;
        font->usedSlotMask = 0;
        for (j = 0; j < 0x14; j++) {
            font->slots[j] = NULL;
            font->slotUsesSetS[j] = 0;
        }
        font->materialPrefix = i + 'A';
        font->glyphPosPool = NULL;
        font->glyphIdPool = NULL;
        font->uiList = NULL;
        font->tabStops = NULL;
    }
    gTextLayoutFlags = 1;
    gTextAlignWidth = 0x140;
    gTextWrapWidth = 0x140;
}

void clearFontGlyphTables(u16 fontId) {
    struct Font *font;

    font = gFonts[fontId];
    font->glyphTextureIdsS = NULL;
    font->glyphTextureIdsA = NULL;
    font->charToGlyph = NULL;
    font->usedSlotMask = 0;
}

u8 *getFontCharToGlyph(u8 fontId) {
    return gFonts[fontId]->charToGlyph;
}

struct ui_element_mk2 *getFontTextElement(u16 fontId, u16 slot) {
    return gFonts[fontId]->slots[slot];
}

void insertFontTextElements(u16 fontId, u8 key) {
    u32 i;
    struct Font *font;

    font = gFonts[fontId];
    if (font->uiList == 0) return;
    for (i = 0; i < font->slotCount; i++) {
            insertLookupEntry(font->uiList, font->slots[i], key);
    }
}


struct ui_element *setFontText(u16 fontId, char *text, u16 slot, s16 x, s16 y) {
    struct Font *font;
    struct ui_element_mk2 *elem;

    font = gFonts[fontId];
    font->usedSlotMask |= 1 << slot;
    font->slotUsesSetS[slot] = font->makeTexturesS;
    elem = font->slots[slot];
    elem->xy_offset_pointer = (struct xy_offset *)font->glyphPosPool + *(u16 *)&font->maxGlyphs * slot;
    elem->texture_id_pointer = (u16 *)font->glyphIdPool + *(u16 *)&font->maxGlyphs * slot;
    layoutFontText(fontId, elem, *(u16 *)&font->maxGlyphs, text, x, y);
    if (font->uiList != NULL) {
        setLookupEntryActive(font->uiList, font->slots[slot], elem->texture_count != 0);
    }
    if (font->makeTexturesS == 0) {
        elem->flags |= 1;
    }
    font->slotPos[slot].x = x;
    font->slotPos[slot].y = y;
    return (struct ui_element *)font->slots[slot];
}

void setTextLayout(s8 flags, s16 alignWidth, s16 wrapWidth) {
    gTextLayoutFlags = flags;
    gTextAlignWidth = alignWidth;
    gTextWrapWidth = wrapWidth;
}

void setTextLineStartCallback(s16 (*callback)(s16)) {
    gTextLineStartCallback = callback;
}

void setFontTextColor(u16 fontId, u16 slot, struct rgba *color) {
    struct ui_element_mk2 *elem;

    elem = gFonts[fontId]->slots[slot];
    elem->rgba.r = color->r;
    elem->rgba.g = color->g;
    elem->rgba.b = color->b;
}

void setFontTabStops(u16 fontId, UNIDENTIFIED_TYPE *tabStops, u8 count) {
    struct Font *font;

    font = gFonts[fontId];
    font->tabStops = tabStops;
    font->tabStopCount = count;
}

void clearFontTabStops(u16 fontId) {
    struct Font *font;

    font = gFonts[fontId];
    font->tabStops = NULL;
    font->tabStopCount = 0;
}

u8 isTextCrossFadeActive(s8 *fade) {
    return fade[1] != 0;
}

/* The TextCrossFade fields these two read (the cross-fade's current and previous text slots). */
struct UnkAnimChannelRef {
    u8 shownOffset;
    u8 pad1[7];
    u8 fontId;
    u8 slot;
};

struct ui_element_mk2 *getCrossFadeCurrentElement(struct UnkAnimChannelRef *fade) {
    return gFonts[fade->fontId]->slots[fade->shownOffset + fade->slot];
}

struct ui_element_mk2 *getCrossFadePreviousElement(struct UnkAnimChannelRef *fade) {
    s32 last = fade->shownOffset - 1;
    u16 idx = fade->slot - last;

    return gFonts[fade->fontId]->slots[idx];
}

s32 identityReturnArg(s32 value) {
    return value;
}

/* TypewriterText seen as far as its cursor element. */
struct UnkAnimChannelCount {
    u8 pad000[0x44C];
    s32 cursor;
};

s32 getTypewriterCursor(struct UnkAnimChannelCount *tw) {
    return tw->cursor;
}

/* TypewriterText seen as far as its state bytes (revealTimer is the f32 at 0x30, stored as a zero word). */
struct UnkInitOnceStruct {
    u8 pad000[0x30];
    s32 revealTimer;
    u8 pad034[0x420];
    u8 scrolling;
    u8 doneReported;
    u8 active;
};

void startTypewriterScroll(struct UnkInitOnceStruct *tw) {
    if (tw->scrolling == 0) {
        tw->active = 0;
        tw->scrolling = 1;
        tw->revealTimer = 0;
    }
}

u8 isTypewriterIdle(struct UnkInitOnceStruct *tw) {
    return (*(u32 *)&tw->scrolling & 0xFF00FF00) == 0;
}

u16 getGlyphTextureIdS(u16 fontId, u8 c) {
    u16 i;
    struct Font *font;

    font = gFonts[fontId];
    for (i = 0; i < font->symbolCount; i++) {
        if (font->symbolList[i] == c) return font->glyphTextureIdsS[i];
    }
    return 0xFFFF;
}

u16 getGlyphTextureIdA(u16 fontId, s32 charCode) {
    u16 i;
    struct Font *font;
    u8 c = charCode;

    font = gFonts[fontId];
    for (i = 0; i < font->symbolCount; i++) {
        if (font->symbolList[i] == c) return font->glyphTextureIdsA[i];
    }
    for (i = 0; i < 6; i++) {
        if (c == (u8)(i + 1)) return gFontIconTextureIdsA[i];
    }
    return 0xFFFF;
}

s16 getGlyphWidth(u16 fontId, u8 c) {
    u16 i;
    struct Font *font;

    font = gFonts[fontId];
    for (i = 0; i < font->symbolCount; i++) {
        if (font->symbolList[i] == c) return font->glyphWidths[i];
    }
    return 0;
}

s16 getFontTextureHeight(u16 fontId) {
    return gFonts[fontId]->textureHeight;
}

s16 getFontTextHeight(u16 fontId, u16 slot) {
    struct Font *font;
    struct ui_element_mk2 *elem;
    struct xy_offset *pos;
    s16 height;

    font = gFonts[fontId];
    elem = font->slots[slot];
    pos = elem->xy_offset_pointer;
    height = font->textureHeight + (pos[elem->texture_count - 1].y - pos[0].y);
    return height * elem->height_scale;
}

s16 getFontLineHeight(u16 fontId) {
    struct Font *font;

    font = gFonts[fontId];
    return font->glyphHeight + font->lineSpacing;
}

void setFontUseTexturesA(u16 fontId, u8 useTexturesA) {
    gFonts[fontId]->useSetS = useTexturesA == 0;
}

s16 getTextLineStartX(s16 line) {
    s16 x;

    if (gTextLayoutFlags & 8) {
        x = gTextLineStartCallback(line);
    } else {
        x = 0;
    }
    return x;
}

INCLUDE_ASM("asm/nonmatchings/main/font_and_player_anim", fake_func_80064294);

/* Alignment padding the original linker left after this file's last rodata object (D_main_8003B828);
 * emitted so the next file starts at the same offset. Not referenced. */
const u32 rodata_padding_font_and_player_anim[] = { 0x19C00016 };
