#include "PR/ultratypes.h"
#include <stdio.h>
#include <string.h>

#include "textures.h"

char strFontGlyphTexName[4] = "___";
extern char strBlankGlyphTexName[];
extern struct material_entry gFontGlyphMaterialTemplate;
extern struct texture_entry gFontGlyphTextureTemplate;
extern struct material_entry gBlankGlyphMaterialTemplate;
extern struct texture_entry gBlankGlyphTextureTemplate;

#include "rs64_test.h"

TEST(glyph_templates) {
    check(gFontGlyphMaterialTemplate.material_type == 1 && gFontGlyphMaterialTemplate.texture_index == 0, "font material type");
    check(gFontGlyphMaterialTemplate.misc_float == 1.0f && gFontGlyphMaterialTemplate.one == 1.0f, "font material floats");
    check(strcmp(gFontGlyphMaterialTemplate.material_name, "___") == 0, "font material name");
    check(gFontGlyphTextureTemplate.texture_name_offset == strFontGlyphTexName, "font texture name");
    check(gFontGlyphTextureTemplate.one == 1 && gFontGlyphTextureTemplate.bit_depth == 0, "font texture one");
    check(gFontGlyphTextureTemplate.flags_type == 4, "font texture flags");
    check(gBlankGlyphMaterialTemplate.material_type == 1 && gBlankGlyphMaterialTemplate.one == 1.0f, "blank material");
    check(gBlankGlyphMaterialTemplate.material_name[0] == 0, "blank material name");
    check(strcmp(gBlankGlyphTextureTemplate.texture_name_offset, "ZA_fnt") == 0, "blank texture name");
    check(gBlankGlyphTextureTemplate.texture_name_offset == strBlankGlyphTexName, "blank texture name storage");
    check(gBlankGlyphTextureTemplate.flags_type == 5, "blank texture flags");
    strBlankGlyphTexName[0] = 'Q';
    check(gBlankGlyphTextureTemplate.texture_name_offset[0] == 'Q', "blank texture name writable");
}
