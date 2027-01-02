#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "trace.h"
#include "convert.h"
#include "hmt.h"

void *rs_malloc(u32 size, u16 flags);

#define N64_MATERIAL 0x24
#define N64_TEXTURE 0x34
#define N64_IMAGE_HEADER 4
#define N64_TEXTURE_PIXELS 0x00
#define N64_TEXTURE_NAME 0x24
#define NABOO_MAX_TEXTURES 40
#define ALIGN8(x) (((x) + 7) & ~(size_t)7)

static const Rs64Field material_fields[] = {
    {RS64_F_U16, 0x00, offsetof(struct material_entry, material_type), 2, NULL},
    {RS64_F_U32, 0x04, offsetof(struct material_entry, misc_float), 3, NULL},
    {RS64_F_BYTES, 0x10, offsetof(struct material_entry, alwaysa), 0x14, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct material_struct = {"material", N64_MATERIAL, sizeof(struct material_entry), material_fields};

static const Rs64Field texture_fields[] = {
    {RS64_F_OFFSET, 0x00, offsetof(struct texture_entry, pixel_offsets), 10, NULL},
    {RS64_F_U16, 0x28, offsetof(struct texture_entry, width), 2, NULL},
    {RS64_F_BYTES, 0x2C, offsetof(struct texture_entry, one), 2, NULL},
    {RS64_F_U16, 0x2E, offsetof(struct texture_entry, flags_type), 1, NULL},
    {RS64_F_BYTES, 0x30, offsetof(struct texture_entry, transparency_color), 4, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct texture_struct = {"texture", N64_TEXTURE, sizeof(struct texture_entry), texture_fields};

struct Rs64HmtFile *rs64_hmt_load(const u8 *file, u32 size, u16 heap_flags) {
    u32 materials;
    u32 tex_off;
    u32 tex_count = 0;
    size_t head;
    size_t section = 0;
    u8 *block;
    u8 *raw;
    struct Rs64HmtFile *h;
    int bad = 0;

    if (size < 8) {
        return NULL;
    }
    materials = be16(file);
    tex_off = be32(file + 4);
    if (8 + (u64)materials * N64_MATERIAL > size) {
        fprintf(stderr, "rs64: HMT has %u materials past its end (size 0x%X)\n", materials, size);
        return NULL;
    }
    if (tex_off != 0) {
        if ((u64)tex_off + 4 > size) {
            fprintf(stderr, "rs64: HMT texture offset 0x%X past its end (size 0x%X)\n", tex_off, size);
            return NULL;
        }
        tex_count = be16(file + tex_off);
        if ((u64)tex_off + 4 + (u64)tex_count * N64_TEXTURE > size) {
            fprintf(stderr, "rs64: HMT has %u textures past its end (size 0x%X)\n", tex_count, size);
            return NULL;
        }
        section = ALIGN8(offsetof(struct Rs64HmtTextureSection, ents) + tex_count * sizeof(struct texture_entry));
    }
    head = ALIGN8(offsetof(struct Rs64HmtFile, materials) + materials * sizeof(struct material_entry));
    block = rs_malloc((u32)(head + section + size), heap_flags);
    if (block == NULL) {
        return NULL;
    }
    memset(block, 0, head + section);
    raw = block + head + section;
    memcpy(raw, file, size);
    h = (struct Rs64HmtFile *)block;
    h->material_count = (u16)materials;
    rs64_convert_into(&material_struct, materials, file + 8, h->materials, raw, size);
    if (tex_off != 0) {
        struct Rs64HmtTextureSection *s = (struct Rs64HmtTextureSection *)(block + head);
        s->count = (u16)tex_count;
        bad = rs64_convert_into(&texture_struct, tex_count, file + tex_off + 4, s->ents, raw, size);
        h->textures = s;
    }
    if (bad) {
        fprintf(stderr, "rs64: HMT texture has an offset past its end (size 0x%X)\n", size);
    }
    asset_trace("hmt size 0x%X materials %u textures %u\n", size, materials, tex_count);
    return h;
}

static int naboo_offset_ok(const u8 *file, u32 size, u32 at) {
    u32 v;
    if ((u64)at + 4 > size) {
        return 0;
    }
    v = be32(file + at);
    return v != 0 && (v & 3) == 0 && v <= size;
}

int rs64_hmt_naboo_check(const u8 *file, u32 size) {
    u32 off;
    u32 count;
    u32 i;
    if (size < 8) {
        return 0;
    }
    off = be32(file + 4);
    if (off > size || (off & 3) != 0 || (u64)off + 2 > size) {
        return 0;
    }
    count = be16(file + off);
    if (count > NABOO_MAX_TEXTURES) {
        return 0;
    }
    for (i = 0; i < count; i++, off += N64_TEXTURE) {
        u32 entry = off + N64_IMAGE_HEADER;
        if (off >= size) {
            break;
        }
        if (!naboo_offset_ok(file, size, entry + N64_TEXTURE_PIXELS)) {
            break;
        }
        if (!naboo_offset_ok(file, size, entry + N64_TEXTURE_NAME)) {
            break;
        }
    }
    return i == count;
}

void rs64_hmt_naboo_note(const void *hmt) {
    const struct Rs64HmtFile *h = hmt;
    if (h != NULL) {
        printf("rs64: Naboo Starfighter HMT loaded with %u textures\n", h->textures != NULL ? h->textures->count : 0);
        fflush(stdout);
    }
}

#define TEXTURE_NAME 16
#define NAME_KEPT 12

struct texture_entry *rs64_hmt_own_texture(const void *textures, unsigned int index) {
    static struct texture_entry own;
    static char name[TEXTURE_NAME + 1];
    const struct Rs64HmtTextureSection *t = textures;
    unsigned int owner = index;
    unsigned int first = index;
    unsigned int i;

    own = t->ents[index];
    if (own.texture_name_offset == NULL) {
        return &own;
    }
    for (i = index; i-- > 0;) {
        const struct texture_entry *e = &t->ents[i];

        if (e->texture_name_offset == NULL || strncmp(e->texture_name_offset, own.texture_name_offset, TEXTURE_NAME) != 0) {
            continue;
        }
        first = i;
        if (e->pixel_offsets[0] == own.pixel_offsets[0] && e->plte_offset == own.plte_offset) {
            owner = i;
        }
    }
    if (owner != first) {
        snprintf(name, sizeof(name), "%.*s~%u", NAME_KEPT, own.texture_name_offset, owner % 1000);
        own.texture_name_offset = name;
    }
    return &own;
}
