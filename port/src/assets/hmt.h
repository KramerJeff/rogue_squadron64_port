#ifndef RS64_ASSETS_HMT_H
#define RS64_ASSETS_HMT_H

#include "PR/ultratypes.h"
#include "textures.h"

struct Rs64HmtTextureSection {
    u16 count;
    u16 pad02;
    struct texture_entry ents[1];
};

struct Rs64HmtFile {
    u16 material_count;
    u16 pad02;
    struct Rs64HmtTextureSection *textures;
    struct material_entry materials[1];
};

struct Rs64HmtFile *rs64_hmt_load(const u8 *file, u32 size, u16 heap_flags);
int rs64_hmt_naboo_check(const u8 *file, u32 size);
void rs64_hmt_naboo_note(const void *hmt);
struct texture_entry *rs64_hmt_own_texture(const void *textures, unsigned int index);

#endif
