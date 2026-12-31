// Texture assets read from the data blob and registered in the texture table (registerHmtTextureInTable):
// loadAssetAndIterateSubchunks (a file of several images), loadSpriteSheetTextureFrames (one image cut into
// frames of equal height) and loadAndRelocateAsset (one image). Each turns the file-relative pixel, palette and
// name offsets of its texture_entry into pointers first (full_header_image_offset_convert does that alone).
#include "common.h"

#include "textures.h"

#include "main/asset_subchunk_loading.h"
#include "main/lookup_tables_asset_load.h"
#include "main/main_heap.h"
#include "main/texture_loader.h"
#include "main/asset_dma_manifest.h"
#include "main/string_utils.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "common_variables.h"

enum PlayerCraft dDefaultCraftForLevel[NUM_LEVELS] = { 0, 0, 2, 4, 0, 0, 4, 1, 0, 0, 2, 4, 0, 1, 0, 3, 7, 0, 4 };
u32 D_main_8009EC9C = 0x8FC2001C;


u16 *loadAssetAndIterateSubchunks(char *assetName, char *prefix, u16 *out, s32 flags, s32 every) {
    struct material_entry mat;
    struct full_image_header *file;
    struct full_image_header *hdr;
    struct texture_entry *tex;
    u16 *list;
    s32 size;
    s32 handle;
    u32 off;
    s32 count;
    s32 i;
    s32 j;
    u32 base;
    s32 rem;

    size = get_asset_size_extra(gDataManifestSlot, assetName);
    file = rs_malloc(size, 4);
    if (file == NULL) {
        file = rs_malloc(size, 0);
    }
    size = get_asset_size_simple(gDataManifestSlot, assetName);
    hdr = file;
    off = 0;
    count = 0;
    handle = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, assetName, 0);
    setupAssetDma(gMainLoopWorkerId, NULL, (void *)handle, 0, size, file);
    teardownAssetDma(gMainLoopWorkerId, (void *)handle);
    file = rs64_image_file_replace(file, size, (u32 *)&size);
    hdr = file;
    while (off < (u32)(size - 0x10)) {
        count++;
        off += (hdr->image_size + 7) & ~3;
        hdr = (struct full_image_header *)((u8 *)file + off);
    }
    list = out;
    if (list == NULL) {
        list = rs_malloc((count + 1) * 2, 0);
    }
    hdr = file;
    off = 0;
    i = 0;
    mat.material_type = 1;
    mat.zero = 0;
    mat.alwaysa = 1;
    mat.misc_float = 0.2f;
    mat.one = 1.0f;
    if (count > 0) {
        do {
            tex = &hdr->ent;
            if (every == 0 || (rem = i % every) == 0) {
                rs64_gfx_set_pending_hud_key(assetName, i, hdr->ent.texture_name_offset);
                hdr->ent.flags_type |= flags;
                if (prefix != NULL) {
                    sprintf(mat.material_name, "%s%d", prefix, (int)i);
                    hdr->ent.texture_name_offset = mat.material_name;
                } else {
                    rs_strncpy(mat.material_name, hdr->ent.texture_name_offset, 0x10);
                }
                list[i] = registerHmtTextureInTable(&mat, &hdr->ent, 0);
                rs64_gfx_set_pending_asset_key(NULL);
            } else {
                list[i] = list[i - rem]; /* rem is set: this branch needs every != 0 and a non-zero remainder */
            }
            i++;
            off += (hdr->image_size + 7) & ~3;
            hdr = (struct full_image_header *)((u8 *)file + off);
        } while (i < count);
    }
    if (out == NULL) {
        list[i] = 0xFFFF;
    }
    rs_free(file);
    return list;
}

void loadSpriteSheetTextureFrames(char *assetName, char *prefix, u16 frameHeight, u16 *out, s32 maxFrames, s32 flags) {
    struct material_entry mat;
    struct full_image_header *file;
    struct texture_entry *tex;
    u32 base;
    s32 size;
    s32 handle;
    s32 i;
    s32 j;
    s32 n;
    s32 row;
    char rs64_name[17];
    u16 rs64_sheet_height;

    size = get_asset_size_extra(gDataManifestSlot, assetName);
    file = rs_malloc(size, 0);
    handle = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, assetName, 0);
    setupAssetDma(gMainLoopWorkerId, NULL, (void *)handle, 0, size, file);
    teardownAssetDma(gMainLoopWorkerId, (void *)handle);
    file = rs64_image_single_replace(file);
    rs_strncpy(rs64_name, file->ent.texture_name_offset, 16);
    rs64_name[16] = 0;
    rs64_sheet_height = file->ent.height;
    tex = &file->ent;
    n = (s16)file->ent.height / frameHeight;
    if (maxFrames < n) {
        n = maxFrames;
    }
    file->ent.height = frameHeight;
    switch (file->ent.flags_type & 0xF) {
    case 2:
        row = (s16)file->ent.width * 2;
        break;
    case 3:
        if (file->ent.flags_type & 0x8000) {
            row = (s16)file->ent.width * 4;
        } else {
            row = (s16)file->ent.width * 3;
        }
        break;
    case 4:
        if (file->ent.flags_type & 0x8000) {
            row = (s16)file->ent.width;
        } else {
            row = ((s16)file->ent.width + 1) >> 1;
        }
        break;
    case 1:
    case 5:
        row = (s16)file->ent.width;
        break;
    case 0:
        row = ((s16)file->ent.width + 1) >> 1;
        break;
    default:
        row = 0;
        break;
    }
    row = row * frameHeight;
    mat.material_type = 1;
    mat.zero = 0;
    mat.alwaysa = 1;
    mat.misc_float = 0.2f;
    mat.one = 1.0f;
    file->ent.flags_type |= flags;
    for (i = 0; i < n; i++) {
        sprintf(mat.material_name, "%s_%d", prefix, (int)i);
        rs_strcpy((char *)file->ent.texture_name_offset, (char *)mat.material_name);
        rs64_gfx_set_pending_hud_frame(assetName, rs64_name, i, file->ent.width, frameHeight, rs64_sheet_height);
        *out = registerHmtTextureInTable(&mat, &file->ent, 0);
        rs64_gfx_set_pending_asset_key(NULL);
        file->ent.pixel_offsets[0] += row;
        out++;
    }
    rs_free(file);
}

void full_header_image_offset_convert(struct texture_entry *texture_entry, u32 file_base_addr) {
    s32 i;

    for (i = 0; i < 8; i++) {
        if (texture_entry->pixel_offsets[i] != NULL) {
            texture_entry->pixel_offsets[i] += file_base_addr;
        }
    }
    if (texture_entry->plte_offset != NULL) {
        texture_entry->plte_offset += file_base_addr;
    }
    if (texture_entry->texture_name_offset != NULL) {
        texture_entry->texture_name_offset += file_base_addr;
    }
}

u16 loadAndRelocateAsset(char *assetName, char *textureName, u32 flags) {
    u16 textureId;
    s32 i;
    u32 base_addr;
    struct material_entry mat;
    struct full_image_header *file;
    struct texture_entry *tex;

    file = rs64_image_single_replace(load_asset(assetName));
    tex = &file->ent;
    mat.material_type = 1;
    mat.zero = 0;
    mat.alwaysa = 1;
    mat.misc_float = 0.2f;
    mat.one = 1.0f;
    rs64_gfx_set_pending_hud_key(assetName, 0, file->ent.texture_name_offset);
    file->ent.flags_type |= flags;
    if (textureName != NULL) {
        rs_strncpy(mat.material_name, textureName, 0x10U);
        file->ent.texture_name_offset = mat.material_name;
    } else {
        rs_strncpy(mat.material_name, file->ent.texture_name_offset, 0x10U);
    }
    textureId = registerHmtTextureInTable(&mat, &file->ent, 0U);
    rs64_gfx_set_pending_asset_key(NULL);
    rs_free(file);
    return textureId;
}

INCLUDE_ASM("asm/nonmatchings/main/asset_subchunk_loading", fake_func_800555E8);
