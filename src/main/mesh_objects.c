// HOB/HMT model objects and their mesh instances. load_hmt_and_hob loads a model's textures/materials and its HOB
// objects, relocates them and registers each object by name (hobObjectListItems, hashed in hobObjectHashMap).
// A mesh instance (struct MeshInstance: object, node tree, meshdef1 list) comes from instantiateHobObjectByName
// (the 96-entry gMeshInstancePool or the heap), instantiateNamedMeshInstance or createMeshInstanceFromSource.
// Per frame, submitMeshInstanceIfVisible / selectMeshLodAndSubmitForRender cull an instance, pick its LOD
// (rebuildMeshInstanceNodesInline) and link it into the render list. Also: named node and attach-point lookups.
#include "common.h"
#include "game_settings.h"
#include "player.h"

#include "main/main_heap.h"
#include "main/string_utils.h"
#include "main/display_list_builder.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/image_downscale.h"
#include "textures.h"
#include "main/texture_loader.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "main/asset_dma_manifest.h"
u8 isSphereInViewFrustumN64(void *camera, void *mat, void *center, f32 radius, f32 *outDepth);

// Interim BSS externs
struct hobObjectListItem hobObjectListItems[0x60];

// You could alternatively consider this the next open hobObjectList index
// In practice this always ends up tracking the number of loaded objects
u16 numHobObjectsLoaded;

/*
A hashmap, of sorts
object names have their characters sum'd and then %25'd.
The entires in this array are indices of entries in hobObjectListItems, representing the 
*/
u8 D_main_bss_80139488[8];
u16 hobObjectHashMap[25];
u16 gVisibilityBucketEvenCount;
u16 gVisibilityBucketOddCount;
struct MeshInstance *gMeshInstancePool;
u8 gMeshInstancePoolFreeList[0x60];
u8 gMeshInstancePoolFreeCount;
s32 gMeshInstancePoolUsedCount;

struct UnkMeshExcludeEntry {
    struct meshdef1 *mesh;
    u32 name0; // the entry's 8-byte name, as UnkModelChildNode reads it
    u32 name4;
};

f32 gDefaultMeshLodDistances[] = {
    19.5f,
    32.0f,
    100.0f,
    200.0f,
};

extern u16 gMeshInstanceIdFreeTop;
extern u8 gMeshInstanceIdFreeList[];

void initMeshObjectTables(void) {
    s32 i;

    for (i = 0; i < 0x60; i++) {
        hobObjectListItems[i].nextIndex = i + 1;
    }
    hobObjectListItems[0x5F].nextIndex = 0xFFFF;
    for (i = 0; i < 25; i++) {
        hobObjectHashMap[i] = 0xFFFF;
    }
    for (i = 0; i < 0x80; i++) {
        gMeshInstanceIdFreeList[i] = i + 1;
    }
    gMeshInstanceIdFreeTop = 0x7F;
    numHobObjectsLoaded = 0;
    gVisibilityBucketOddCount = 0;
    gVisibilityBucketEvenCount = 0;
    gMeshInstancePool = rs_malloc(0x60 * sizeof(struct MeshInstance), 0);
    for (i = 0; i < 0x60; i++) {
        gMeshInstancePoolFreeList[i] = i;
    }
    gMeshInstancePoolFreeCount = 0x60;
    gMeshInstancePoolUsedCount = 0;
}

struct HmtTextureSection {
    u16 count;                     /* 0x00 */
    u16 pad02;                     /* 0x02 */
    struct texture_entry ents[1];  /* 0x04 */
};

struct HmtFile {
    u16 material_count;                 /* 0x00 */
    u16 pad02;                          /* 0x02 */
    struct HmtTextureSection *textures; /* 0x04 an offset in the file */
    struct material_entry materials[1]; /* 0x08 */
};

struct HobFile {
    u16 object_count;                /* 0x00 */
    u16 pad02;                       /* 0x02 */
    u32 size;                        /* 0x04 */
    struct object_entry objects[1];  /* 0x08 */
};

int sprintf(char *, const char *, ...);
s32 get_manifest_entry_type(u32, char *);
s32 get_asset_size_extra(s32, char *);
void decrypt_ns_hmt(u8 *, s32, u32);
void processMeshTreeExcludingList(struct meshdef0 *node, struct UnkMeshExcludeEntry *excl);
extern s32 gDataManifestSlot;
extern OSId gMainLoopWorkerId;
extern s16 gHighResTextureVariant;

void load_hmt_and_hob(char *name, Vec3f animColors, s16 flags, u32 matFlags) {
    char path[0x50];
    struct HobFile *hob;
    struct HobFile *orig UB_INIT(0);
    char *slash UB_INIT(0);
    u16 *remap;
    s32 i;
    s32 variant;
    u8 *base;
    u8 *origBase;
    u8 copyMode;
    struct HmtTextureSection *tex;
    struct HmtFile *hmt;
    struct UnkMeshExcludeEntry *excl;
    struct meshdef1_prelude *pre1;
    struct meshdef0_prelude *pre0;
    struct meshdef0 *n0;
    struct meshdef1 *m1;
    void *handle;
    u32 size;
    s32 j;
    s32 k;
    s32 l;
    s32 lod;

    tex = NULL;
    variant = gHighResTextureVariant;
    copyMode = flags & 1;
    sprintf(path, "%s_HMT", name);
    if (variant > 0) {
        for (i = 0, slash = path; path[i] != 0; i++) {
            if (path[i] == '/') {
                slash = &path[i + 1];
            }
        }
        *slash = variant + '0';
        if (get_manifest_entry_type(gDataManifestSlot, (char *)path) != 1) {
            sprintf(path, "%s_HMT", name);
            variant = 0;
        }
    }
    size = get_asset_size_extra(gDataManifestSlot, path);
    hmt = rs_malloc(size, 4);
    if (hmt == NULL) {
        hmt = rs_malloc(size, 0);
    }
    handle = (void *)findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, path, 0);
    setupAssetDma(gMainLoopWorkerId, NULL, handle, 0, size, hmt);
    teardownAssetDma(gMainLoopWorkerId, handle);
    if (rs_strcmp((char *)name, "pl_crafts/koelsch") == 0) {
        decrypt_ns_hmt((u8 *)hmt, size, gGameSettings.nabooStarfighterCheatHash);
        animColors = NULL;
    }
    {
        struct HmtFile *rs64_hmt = rs64_hmt_load((u8 *)hmt, size, 4);
        if (rs64_hmt == NULL) {
            rs64_hmt = rs64_hmt_load((u8 *)hmt, size, 0);
        }
        rs_free(hmt);
        hmt = rs64_hmt;
        if (rs_strcmp((char *)name, "pl_crafts/koelsch") == 0) {
            rs64_hmt_naboo_note(hmt);
        }
    }
    if (hmt->textures != NULL) {
        tex = hmt->textures;
        for (i = 0; i < tex->count; i++) {
            if (flags & 2) {
                downscaleImageHalfResBoxFilter((struct HalfImg *)&tex->ents[i]);
                if (flags & 4) {
                    downscaleImageHalfResBoxFilter((struct HalfImg *)&tex->ents[i]);
                }
            }
        }
    }
    if (hmt->material_count != 0) {
        remap = rs_malloc(hmt->material_count * 2, 4);
        if (remap == NULL) {
            remap = rs_malloc(hmt->material_count * 2, 0);
        }
        for (i = 0; i < hmt->material_count; i++) {
            if (hmt->materials[i].material_type & 1) {
                {
                    u16 tidx = hmt->materials[i].texture_index;
                    struct HmtTextureSection *rs64_tex = hmt->textures;
                    const char *tname = (rs64_tex != NULL && tidx < rs64_tex->count) ? rs64_tex->ents[tidx].texture_name_offset : NULL;
                    rs64_gfx_set_pending_hmt_key(path, (unsigned)tidx, tname);
                }
                remap[i] = registerHmtTextureInTable(&hmt->materials[i], &tex->ents[hmt->materials[i].texture_index], 0);
                rs64_gfx_set_pending_asset_key(NULL);
            } else {
                remap[i] = registerHmtTextureInTable(&hmt->materials[i], NULL, 0);
            }
        }
        rs_free(hmt);
        sprintf(path, "%s_HOB", name);
        if (variant > 0) {
            *slash = variant + '0';
        }
        size = get_asset_size_extra(gDataManifestSlot, path);
        hob = rs_malloc(size, copyMode ? 4 : 16);
        if (hob == NULL) {
            hob = rs_malloc(size, 16);
        }
        base = origBase = (u8 *)hob;
        handle = (void *)findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, path, 0);
        setupAssetDma(gMainLoopWorkerId, NULL, handle, 0, size, hob);
        teardownAssetDma(gMainLoopWorkerId, handle);
        {
            struct HobFile *rs64_hob = rs64_hob_load((u8 *)hob, size, copyMode ? 4 : 16);
            if (rs64_hob == NULL) {
                rs64_hob = rs64_hob_load((u8 *)hob, size, 16);
            }
            rs_free(hob);
            hob = rs64_hob;
        }
        base = origBase = (u8 *)hob;
        for (i = 0; i < hob->object_count; i++) {
            hob->objects[i].ashort = 1;
            hob->objects[i].bshort = 0;
            *(u32 *)&hob->objects[i].afloat_list[0] = gFrameCounter;
            excl = hob->objects[i].offs.hdr.namedEntryTables[1];
            if (hob->objects[i].meshdef0_prelude_offset != NULL) {
                pre0 = hob->objects[i].meshdef0_prelude_offset;
                if (*(u32 *)pre0 != 0x10001) {
                    hob->objects[i].ashort &= ~1;
                }
            }
            for (lod = 0; lod < 4; lod++) {
                if (hob->objects[i].offs.hdr.meshdef1_prelude_offsets[lod] != NULL) {
                    pre1 = hob->objects[i].offs.hdr.meshdef1_prelude_offsets[lod];
                    k = 0;
                    for (j = 0; j < pre1->meshdef0_count; j++, k++) {
                        while (pre1->meshdef1_offsets_mostly[k] != 0) {
                            if (lod > 0) {
                                pre1->meshdef1_offsets_mostly[k]->next_meshdef1_pointer = NULL;
                                meshdef1_offset_convert(pre1->meshdef1_offsets_mostly[k], (u32)base, (u32)origBase, (u32)remap, (u32)excl);
                                if (animColors != NULL) {
                                    applyMeshdef1AnimColors(pre1->meshdef1_offsets_mostly[k], animColors);
                                }
                                if (matFlags != 0) {
                                    setMeshdef1ListFlags(pre1->meshdef1_offsets_mostly[k], matFlags, 0);
                                }
                            }
                            k++;
                        }
                    }
                }
            }
            meshdef0_offset_convert(hob->objects[i].meshdef0, (u32)base, (u32)origBase, (u32)remap, (u32)excl);
            if (matFlags != 0) {
                setMeshTreeFlags(hob->objects[i].meshdef0, matFlags, 0);
            }
            if (animColors != NULL) {
                walkMeshdef0TreeApplyAnimColors(hob->objects[i].meshdef0, animColors);
            }
            if (hob->objects[i].offs.hdr.meshdef1_prelude_offsets[1] != NULL) {
                setMeshTreeFlags(hob->objects[i].meshdef0, 0x10000, 0);
            }
            if (copyMode) {
                n0 = hob->objects[i].meshdef0;
                if (n0 != NULL) {
                    do {
                        if (n0->inner.meshdef1_pointer != NULL) {
                            m1 = n0->inner.meshdef1_pointer;
                            do {
                                for (l = 0; excl[l].mesh != NULL; l++) {
                                    if (m1 == excl[l].mesh) {
                                        break;
                                    }
                                }
                                if (excl[l].mesh == NULL) {
                                    processMeshdef1ForLod(m1, 0, 0);
                                }
                                m1 = m1->next_meshdef1_pointer;
                            } while (m1 != NULL);
                        }
                        if (n0->inner.firstChild != NULL) {
                            processMeshTreeExcludingList(n0->inner.firstChild, excl);
                        }
                        n0 = n0->inner.next_meshdef0_pointer;
                    } while (n0 != NULL);
                }
                for (lod = 1; lod < 4; lod++) {
                    if (hob->objects[i].offs.hdr.meshdef1_prelude_offsets[lod] != NULL) {
                        pre1 = hob->objects[i].offs.hdr.meshdef1_prelude_offsets[lod];
                        k = 0;
                        for (j = 0; j < pre1->meshdef0_count; j++, k++) {
                            while (pre1->meshdef1_offsets_mostly[k] != 0) {
                                processMeshdef1ForLod(pre1->meshdef1_offsets_mostly[k], 0, 0);
                                k++;
                            }
                        }
                    }
                }
                hob->objects[i].bshort = 1;
                hob->objects[i].ashort |= 2;
            }
            j = 0;
            for (k = 0; k < 16; k++) {
                if ((u8)hob->objects[i].object_name[k] == 0) {
                    break;
                }
                j += (u8)hob->objects[i].object_name[k];
            }
            j %= 25;
            k = numHobObjectsLoaded;
            numHobObjectsLoaded = hobObjectListItems[k].nextIndex;
            hobObjectListItems[k].nextIndex = hobObjectHashMap[j];
            hobObjectHashMap[j] = k;
            hobObjectListItems[k].object_entry = &hob->objects[i];
            if (i == 0) {
                hobObjectListItems[k].hob_file = (void *)hob;
            } else {
                hobObjectListItems[k].hob_file = NULL;
            }
        }
        rs_free(remap);
    }
}

u8 isHobObjectLoaded(char *nameStr) {
    u8 *name = (u8 *)nameStr;
    u8 *p;
    u8 *e;
    s32 sum;
    s32 i;
    u16 idx;

    sum = 0;
    p = name;
    while (*p != 0) {
        sum += *p++;
    }
    idx = hobObjectHashMap[sum % 25];
    while (idx != 0xFFFF) {
        e = (u8 *)hobObjectListItems[idx].object_entry->object_name;
        i = 0;
        while (i < 16 && name[i] != 0 && name[i] == e[i]) {
            i++;
        }
        if (name[i] == e[i]) {
            break;
        }
        idx = hobObjectListItems[idx].nextIndex;
    }
    return idx != 0xFFFF;
}

struct MeshInstance *instantiateHobObjectByName(char *name) {
    struct MeshInstance *inst;
    struct meshdef0_prelude *p0;
    struct meshdef0_inner *n0;
    struct meshdef0 *src;
    struct meshdef1 *m;
    struct meshdef1 *prev;
    void *tmp;
    struct meshdef1 **offs;
    u32 flags;
    u8 *p;
    u8 *e;
    s32 i;
    s32 idx;
    s32 four;

    p = (u8 *)name;
    i = 0;
    while (*p != 0) {
        i += *p++;
    }
    idx = hobObjectHashMap[i % 25];
    while (idx != 0xFFFF) {
        e = (u8 *)hobObjectListItems[idx].object_entry->object_name;
        i = 0;
        while (i < 16 && name[i] != 0 && name[i] == e[i]) {
            i++;
        }
        if (name[i] == e[i]) {
            break;
        }
        idx = hobObjectListItems[idx].nextIndex;
    }
    if (idx != 0xFFFF) {
        p0 = hobObjectListItems[idx].object_entry->meshdef0_prelude_offset;
        offs = hobObjectListItems[idx].object_entry->offs.hdr.meshdef1_prelude_offsets[0]->meshdef1_offsets_mostly;
        if ((hobObjectListItems[idx].object_entry->ashort & 1) && gMeshInstancePoolFreeCount != 0) {
            inst = &gMeshInstancePool[gMeshInstancePoolFreeList[--gMeshInstancePoolFreeCount]];
            inst->flags = 4;
            gMeshInstancePoolUsedCount++;
        } else {
            inst = rs_malloc(offsetof(struct MeshInstance, meshdef0) + p0->meshdef0_count * sizeof(struct meshdef0_inner) + p0->meshdef1_count * sizeof(struct meshdef1), 0);
            inst->flags = 0;
        }
        hobObjectListItems[idx].object_entry->bshort++;
        inst->object_entry = hobObjectListItems[idx].object_entry;
        inst->lodDistances = NULL;
        inst->currentLod = 0;
        inst->id = 0;
        n0 = inst->meshdef0;
        m = (struct meshdef1 *)&n0[p0->meshdef0_count];
        for (idx = 0; idx < p0->meshdef1_count; idx++) {
            m[idx].flags = 4;
            resetMeshFrameStamp(&m[idx]);
        }
        four = 4; // needed to match: a call-crossing pseudo that gets no register, so reload rematerializes 4 in t2
        for (i = 0; i < p0->meshdef0_count; i++) {
            flags = p0->ents[i].flags;
            if (flags & 0x3F000000) {
                n0[i].next_meshdef0_pointer = (struct meshdef0 *)&n0[((flags >> 24) & 0x3F) - 1];
            } else {
                n0[i].next_meshdef0_pointer = NULL;
            }
            if (flags & 0xFC0000) {
                n0[i].prev_meshdef0_pointer = (struct meshdef0 *)&n0[((flags >> 18) & 0x3F) - 1];
            } else {
                n0[i].prev_meshdef0_pointer = NULL;
            }
            if (flags & 0x3F000) {
                n0[i].parent = (struct meshdef0 *)&n0[((flags >> 12) & 0x3F) - 1];
            } else {
                n0[i].parent = NULL;
            }
            if (flags & 0xFC0) {
                n0[i].firstChild = (struct meshdef0 *)&n0[((flags >> 6) & 0x3F) - 1];
            } else {
                n0[i].firstChild = NULL;
            }
            src = p0->ents[i].meshdef0_offset;
            *(u32 *)&n0[i].two_floats[0] = *(u32 *)&src->inner.two_floats[0];
            *(u32 *)&n0[i].two_floats[1] = *(u32 *)&src->inner.two_floats[1];
            zmemcpy(n0[i].mtx, src->inner.mtx, 0x30);
            prev = NULL;
            if (*offs != 0) {
                n0[i].meshdef1_pointer = m;
            loop:
                tmp = NULL;
                if (offs[1] != 0) {
                    tmp = m + 1;
                }
                m->next_meshdef1_pointer = tmp;
                m->prev_meshdef1_pointer = prev;
                prev = m;
                m->sourceMesh = *offs;
                m->flags = four;
                m++;
                offs++;
                if (*offs != 0) {
                    goto loop;
                }
            } else {
                n0[i].meshdef1_pointer = NULL;
            }
            offs++;
        }
        return inst;
    }
    return NULL;
}

struct MeshInstance *instantiateNamedMeshInstance(char *name) {
    struct MeshInstance *inst;
    struct meshdef1 *src;
    struct meshdef1 *m;
    struct object_entry *oe;
    u8 *p;
    u8 *e;
    s32 sum;
    s32 i;
    u32 idx;

    sum = 0;
    p = (u8 *)name;
    while (*p != 0) {
        sum += *p++;
    }
    idx = hobObjectHashMap[sum % 25];
    while (idx != 0xFFFF) {
        e = (u8 *)hobObjectListItems[idx].object_entry->object_name;
        i = 0;
        while (i < 16 && name[i] != 0 && name[i] == e[i]) {
            i++;
        }
        if (name[i] == e[i]) {
            break;
        }
        idx = hobObjectListItems[idx].nextIndex;
    }
    if (idx != 0xFFFF) {
        src = hobObjectListItems[idx].object_entry->offs.hdr.meshdef1_prelude_offsets[0]->meshdef1_offsets_mostly[0];
        inst = rs_malloc(((u32 *)src)[-1] + offsetof(struct MeshInstance, meshdef1), 0);
        m = inst->meshdef1;
        zmemcpy(m, src, ((u32 *)src)[-1]);
        oe = hobObjectListItems[idx].object_entry;
        inst->flags = 0x1001;
        inst->lodDistances = NULL;
        inst->currentLod = 0;
        inst->id = 0;
        inst->meshdef0[0].firstChild = NULL;
        inst->meshdef0[0].parent = NULL;
        inst->meshdef0[0].next_meshdef0_pointer = NULL;
        inst->meshdef0[0].prev_meshdef0_pointer = NULL;
        inst->meshdef0[0].meshdef1_pointer = m;
        inst->meshdef0[0].two_floats[0] = 0.0f;
        inst->meshdef1[0].prev_meshdef1_pointer = NULL;
        inst->meshdef1[0].next_meshdef1_pointer = NULL;
        inst->object_entry = oe;
        inst->meshdef1[0].flags &= ~8;
        inst->meshdef1[0].facegroup_pointer = (struct facegroup *)((u8 *)inst + ((u8 *)inst->meshdef1[0].facegroup_pointer - (u8 *)src + offsetof(struct MeshInstance, meshdef1)));
        inst->meshdef1[0].facegroup_pointer->face_offset = (struct face *)((u8 *)inst + ((u8 *)inst->meshdef1[0].facegroup_pointer->face_offset - (u8 *)src + offsetof(struct MeshInstance, meshdef1)));
        resetMeshFrameStamp(m);
        return inst;
    }
    return NULL;
}

void applyRgbaTintToMeshVertices(struct MeshInstance *inst, struct rgba *tint) {
    s32 scaleA;
    s32 scaleB;
    s32 scaleG;
    s32 scaleR;
    struct face *curFace;
    struct face *srcFace;
    struct facegroup *fg;
    u32 offset;
    s32 n;
    struct rgba *srcColor;
    struct rgba *dstColor;

    fg = inst->meshdef0[0].meshdef1_pointer->facegroup_pointer;
    curFace = fg->face_offset;
    srcFace = inst->object_entry->meshdef0->inner.meshdef1_pointer->facegroup_pointer->face_offset;
    scaleR = (tint->r << 8) / 255;
    scaleG = (tint->g << 8) / 255;
    scaleB = (tint->b << 8) / 255;
    scaleA = (tint->a << 8) / 255;
    for (n = fg->face_count; n > 0; n--) {
        offset = (curFace->stuffed_data & 0x3F000) >> 0xA;
        srcColor = (struct rgba *)((u32) srcFace + offset);
        dstColor = (struct rgba *)((u32) curFace + offset);
        dstColor[0].r = (srcColor[0].r * scaleR) >> 8;
        dstColor[0].g = (srcColor[0].g * scaleG) >> 8;
        dstColor[0].b = (srcColor[0].b * scaleB) >> 8;
        dstColor[0].a = (srcColor[0].a * scaleA) >> 8;
        if (curFace->flags & 0x10) {
            dstColor[1].r = (srcColor[1].r * scaleR) >> 8;
            dstColor[1].g = (srcColor[1].g * scaleG) >> 8;
            dstColor[1].b = (srcColor[1].b * scaleB) >> 8;
            dstColor[1].a = (srcColor[1].a * scaleA) >> 8;
            dstColor[2].r = (srcColor[2].r * scaleR) >> 8;
            dstColor[2].g = (srcColor[2].g * scaleG) >> 8;
            dstColor[2].b = (srcColor[2].b * scaleB) >> 8;
            dstColor[2].a = (srcColor[2].a * scaleA) >> 8;
            if (curFace->flags & 8) {
                dstColor[3].r = (srcColor[0].r * scaleR) >> 8;
                dstColor[3].g = (srcColor[0].g * scaleG) >> 8;
                dstColor[3].b = (srcColor[0].b * scaleB) >> 8;
                dstColor[3].a = (srcColor[0].a * scaleA) >> 8;
            }
        }
        offset = (curFace->stuffed_data & 0x3F000000) >> 0x16;
        curFace = (struct face *)((u32) curFace + offset);
        srcFace = (struct face *)((u32) srcFace + offset);
    }
}


static inline void releaseFlaggedObjectMeshes(struct object_entry *e) {
    struct meshdef1_prelude *prelude;
    struct meshdef1 **offs;
    struct meshdef1 *m;
    s32 lod;
    s32 n;

    for (lod = 0; lod < 4; lod++) {
        prelude = e->offs.hdr.meshdef1_prelude_offsets[lod];
        if (prelude == NULL) {
            break;
        }
        offs = prelude->meshdef1_offsets_mostly;
        for (n = prelude->meshdef0_count; n > 0; n--) {
            while ((m = *offs) != NULL) {
                if (m->flags & 0x10) {
                    enqueueMeshForDeferredRelease(m);
                    m->flags |= 8;
                }
                offs++;
            }
            offs++;
        }
    }
}

void releaseMeshInstance(struct MeshInstance *inst) {
    struct object_entry *e = inst->object_entry;

    if (!(inst->flags & 0x1000)) {
        if (--e->bshort == 0) {
            releaseFlaggedObjectMeshes(e);
        }
    }
    if (inst->id != 0) {
        gMeshInstanceIdFreeList[++gMeshInstanceIdFreeTop] = inst->id;
    }
    if (inst->flags & 0x80) {
        gVisibilityBucketEvenCount--;
    }
    if (inst->flags & 0x100) {
        gVisibilityBucketOddCount--;
    }
    if (inst->flags & 4) {
        gMeshInstancePoolFreeList[gMeshInstancePoolFreeCount++] = (inst - gMeshInstancePool);
        gMeshInstancePoolUsedCount--;
        return;
    }
    if ((*(u32 *)&inst->flags & 0x10010000) != 0x10000) {
        rs_free(inst);
    }
}

void releaseFlaggedMeshInstanceMeshes(struct MeshInstance *inst) {
    s32 i;
    u32 idx;

    if (inst == NULL) {
        for (i = 0; i < 25; i++) {
            for (idx = hobObjectHashMap[i]; idx != 0xFFFF; idx = hobObjectListItems[idx].nextIndex) {
                if (!(hobObjectListItems[idx].object_entry->ashort & 2)) {
                    releaseFlaggedObjectMeshes(hobObjectListItems[idx].object_entry);
                }
            }
        }
    } else {
        releaseFlaggedObjectMeshes(inst->object_entry);
    }
}

struct object_entry *getHobObjectByName(char *name) {
    u8 *p;
    u8 *e;
    s32 sum;
    s32 i;
    u32 idx;

    sum = 0;
    p = (u8 *)name;
    while (*p != 0) {
        sum += *p++;
    }
    idx = hobObjectHashMap[sum % 25];
    while (idx != 0xFFFF) {
        e = (u8 *)hobObjectListItems[idx].object_entry->object_name;
        i = 0;
        while (i < 16 && name[i] != 0 && name[i] == e[i]) {
            i++;
        }
        if (name[i] == e[i]) {
            break;
        }
        idx = hobObjectListItems[idx].nextIndex;
    }
    if (idx != 0xFFFF && (hobObjectListItems[idx].object_entry->ashort & 1)) {
        return hobObjectListItems[idx].object_entry;
    }
    return NULL;
}

struct UnkRenderCtx {
    struct meshdef0_inner *head; /* 0x00 */
    void *pad08[3];
    s32 pad20[4];
    f32 pad30[2];
    f32 farDistance;
};


// TODO(revisit): matching trick accepted by the owner 2026-12-06 (ISSUES.md section 11).
// Matching trick, no legitimate form found yet: the four do { } while (0) nests below (10 levels) only weight
// register-allocation priorities: flow counts each reference with its loop depth, and global alloc ranks pseudos
// by floor_log2(refs) * refs / live length. The target order is tmp > count > m > offs > prev > giv(&m->unk08) >
// n > i (> the caller's lod). Each nest is sized so that all three users (setMesh..., addNpc..., selectMesh...)
// get that order; see the mesh_objects report. Tried 2026-12-06 without the nests: a plain nested for/do-while
// (score 21 in each caller: loop.c reduces &m->unk08 in the inner loop, and count loses v1), the goto inner
// loop with a for, a do/while or a while outer loop (23, 27, 32), m taken as n + count (32). Second look the same
// day: plain C gives count 7 weighted refs where the target order needs about 21, so a macro wrapper, count reuse,
// a `pre` local, index/pointer-walk loops and a separate next pointer all stay at 23-34 (permuter: only count++/--).
static inline void rebuildMeshInstanceNodesInline(struct MeshInstance *inst, s32 lod) {
    void *tmp;
    struct meshdef1 **offs;
    struct meshdef1 *m;
    struct meshdef1 *prev;
    struct meshdef0_inner *n;
    s32 i;
    s32 count;
    s32 more;

    tmp = inst->object_entry->offs.lod_scan[lod];
    if (tmp == NULL) {
        return;
    }
    if (inst->object_entry->meshdef0_prelude_offset->meshdef1_count < ((struct meshdef1_prelude *)tmp)->meshdef1_count) {
        return;
    }
    offs = ((struct meshdef1_prelude *)tmp)->meshdef1_offsets_mostly;
    do { do { do {
        count = inst->object_entry->meshdef0_prelude_offset->meshdef0_count;
    } while (0); } while (0); } while (0);
    i = 0; // between the two nests, so it stays after the count load as in the target
    do { do {
        m = (struct meshdef1 *)&inst->meshdef0[count]; // a third level would rank selectMesh's inst above e
    } while (0); } while (0);
    n = inst->meshdef0;
    if (count != 0) { // with a for loop, combine moves i = 0 down to the exit test, past the nests
        do {
            do { do {
                prev = NULL;
            } while (0); } while (0);
            if (*offs != 0) {
                n->meshdef1_pointer = m;
            loop: // a goto loop, so loop.c treats the outer loop as innermost and hoists &m->unk08
                tmp = NULL;
                if (offs[1] != 0) {
                    tmp = m + 1;
                }
                m->next_meshdef1_pointer = tmp;
                m->prev_meshdef1_pointer = prev;
                prev = m;
                m->sourceMesh = *offs;
                m++; // m++ before offs++ puts m += 92 ahead of the *offs load, as in the target
                offs++;
                if (*offs != 0) {
                    goto loop;
                }
            } else {
                n->meshdef1_pointer = NULL;
            }
            i++;
            n++;
            offs++;
            do { do { do {
                more = i < count; // weights count (and i) without touching the caller's lod
            } while (0); } while (0); } while (0);
        } while (more);
    }
    count = lod;
    inst->currentLod = count;
}

extern u8 gCinematicActive;

s32 submitMeshInstanceIfVisible(struct UnkRenderCtx *ctx, struct MeshInstance *inst, Vec3f pos, f32 radius) {
    struct object_entry *e;
    struct meshdef0_inner *head;
    f32 dist UB_INIT(0);
    f32 *lods;
    s32 lod;

    e = inst->object_entry;
    lod = -1;
    if (inst->id != 0 && !(inst->flags & 0x20)) {
        gMeshInstanceIdFreeList[++gMeshInstanceIdFreeTop] = inst->id;
        inst->id = 0;
    }
    if (gCinematicActive == 0) {
        if (gFrameCounter & 1) {
            if (inst->flags & 0x80) {
                goto check;
            }
            if (!(inst->flags & 0x180)) {
                if (gVisibilityBucketEvenCount < gVisibilityBucketOddCount) {
                    inst->flags |= 0x80;
                    gVisibilityBucketEvenCount++;
                } else {
                    inst->flags |= 0x100;
                    gVisibilityBucketOddCount++;
                }
            }
            if (!isSphereInViewFrustum(ctx, 0, pos, radius, &dist)) {
                inst->flags &= ~0x200;
                return 0;
            }
            lod = 0;
            inst->flags |= 0x200;
        } else {
            if (inst->flags & 0x100) {
                goto check;
            }
            if (!(inst->flags & 0x180)) {
                if (gVisibilityBucketEvenCount < gVisibilityBucketOddCount) {
                    inst->flags |= 0x80;
                    gVisibilityBucketEvenCount++;
                } else {
                    inst->flags |= 0x100;
                    gVisibilityBucketOddCount++;
                }
            }
            if (!isSphereInViewFrustum(ctx, 0, pos, radius, &dist)) {
                inst->flags &= ~0x200;
                return 0;
            }
            lod = 0;
            inst->flags |= 0x200;
        }
    } else if (isSphereInViewFrustum(ctx, 0, pos, radius, &dist)) {
        inst->flags |= 0x200;
    } else {
        inst->flags &= ~0x200;
    }
check:
    if (!(inst->flags & 0x200)) {
        return 0;
    }
    if (e->offs.hdr.meshdef1_prelude_offsets[1] != NULL && lod == 0) {
        lods = (f32 *)inst->lodDistances;
        if (lods == NULL) {
            lods = gDefaultMeshLodDistances;
        }
        // Original bug: at lod == 3 the target reads object_entry+0x28 (index 4, i.e. offs.hdr.namedEntryTables[0], which
        // load_hmt_and_hob always relocates, so it is non-null) and can select lod 4. See the 56F50 report.
        for (; lod < 4; lod++) {
            if (e->offs.lod_scan[lod + 1] == NULL || dist < lods[lod]) {
                break;
            }
        }
        if (lod != inst->currentLod) {
            rebuildMeshInstanceNodesInline(inst, lod);
        }
    }
    if ((*(u32 *)&inst->flags & 0x8FF00) == 0x80000 && *(u32 *)&e->afloat_list[0] <= gFrameCounter) {
        *(u32 *)&e->afloat_list[0] = gFrameCounter + 1;
        e->ashort ^= 0x10;
        if (e->ashort & 0x10) {
            setMeshTreeFlags(e->meshdef0, 0x120, 0x100000);
        } else {
            setMeshTreeFlags(e->meshdef0, 0xA0, 0x100000);
        }
    }
    head = ctx->head;
    inst->meshdef0[0].next_meshdef0_pointer = (struct meshdef0 *)head;
    if (head != NULL) {
        head->prev_meshdef0_pointer = (struct meshdef0 *)&inst->meshdef0[0];
    }
    inst->meshdef0[0].prev_meshdef0_pointer = NULL;
    ctx->head = &inst->meshdef0[0];
    rs64_sun_submit(&inst->meshdef0[0], inst == gPlayers[0].inner.object, e->object_name);
    return 1;
}

s32 selectMeshLodAndSubmitForRender(struct UnkRenderCtx *ctx, struct MeshInstance *inst, Mat4x3 mtx, f32 scale, f32 extraScale) {
    struct object_entry *e;
    struct meshdef0_inner *head;
    f32 dist;
    f32 *lods;
    s32 lod;

    e = inst->object_entry;
    if (inst->id != 0 && !(inst->flags & 0x20)) {
        gMeshInstanceIdFreeList[++gMeshInstanceIdFreeTop] = inst->id;
        inst->id = 0;
    }
    if (isSphereInViewFrustum(ctx, 0, mtx, e->afloat_list[2] * (scale + extraScale), &dist)) {
        if (e->offs.hdr.meshdef1_prelude_offsets[1] != NULL) {
            lods = (f32 *)inst->lodDistances;
            lod = 0;
            if (lods == NULL) {
                lods = gDefaultMeshLodDistances;
            }
            for (; lod < 4; lod++) { // same index-4 read as in submitMeshInstanceIfVisible
                if (e->offs.lod_scan[lod + 1] == NULL || dist < lods[lod]) {
                    break;
                }
            }
            if (lod != inst->currentLod) {
                rebuildMeshInstanceNodesInline(inst, lod);
            }
        }
        if ((*(u32 *)&inst->flags & 0x8FF00) == 0x80000 && *(u32 *)&e->afloat_list[0] <= gFrameCounter) {
            *(u32 *)&e->afloat_list[0] = gFrameCounter + 1;
            e->ashort ^= 0x10;
            if (e->ashort & 0x10) {
                setMeshTreeFlags(e->meshdef0, 0x120, 0x100000);
            } else {
                setMeshTreeFlags(e->meshdef0, 0xA0, 0x100000);
            }
        }
        dist = dist / rs64_n64_far(ctx->farDistance);
        if (!isSphereInViewFrustumN64(ctx, 0, mtx, e->afloat_list[2] * (scale + extraScale), NULL)) {
            dist = 0.0f;
        } else if (dist > 1.0f) {
            dist = extraScale;
        } else {
            dist = dist * extraScale;
        }
        buildMat34FromFrame(inst->meshdef0[0].mtx, mtx, scale + dist);
        head = ctx->head;
        inst->meshdef0[0].next_meshdef0_pointer = (struct meshdef0 *)head;
        if (head != NULL) {
            head->prev_meshdef0_pointer = (struct meshdef0 *)&inst->meshdef0[0];
        }
        inst->meshdef0[0].prev_meshdef0_pointer = NULL;
        ctx->head = &inst->meshdef0[0];
        rs64_sun_submit(&inst->meshdef0[0], 0, e->object_name);
        return 1;
    }
    buildMat34FromFrame(inst->meshdef0[0].mtx, mtx, scale);
    return 0;
}

struct UnkHmtTexNode {
    u8 name[6];
    u8 meshIndex;
    u8 count;
};

s32 computeAttachPointTransform(struct MeshInstance *inst, char *name, s32 idx, f32 *out, Mat4x3 nodeMtx, s32 useNodeMtx) {
    Mat4x3 chainMtx[2];
    struct UnkHmtTexNode *node;
    struct meshdef0_inner *m0;
    f32 *src;
    f32 *mtx;
    f32 *in;
    s32 i;

    node = inst->object_entry->offs.hdr.namedEntryTables[2];
    while (node->name[0] != 0) {
        for (i = 0; i < 6; i++) {
            if (node->name[i] != name[i] || node->name[i] == 0) {
                break;
            }
        }
        if (node->name[i] == name[i] && node->name[i] == 0) {
            if (idx < node->count) {
                src = (f32 *)((u8 *)node + idx * 36 + 8);
            } else {
                src = (f32 *)((u8 *)node + (node->count - 1) * 36 + 8);
            }
            if (nodeMtx != NULL && useNodeMtx != 0) {
                mtx = (f32 *)nodeMtx;
            } else {
                m0 = &inst->meshdef0[node->meshIndex];
                if (m0->parent == NULL) {
                    if (nodeMtx != NULL) {
                        mtx = (f32 *)nodeMtx;
                        zmemcpy(mtx, m0->mtx, 0x30);
                    } else {
                        mtx = (f32 *)m0->mtx;
                    }
                } else {
                    in = (f32 *)m0->mtx;
                    m0 = (struct meshdef0_inner *)m0->parent;
                    do {
                        if (m0->parent == NULL && nodeMtx != NULL) {
                            mtx = (f32 *)nodeMtx;
                        } else {
                            i++;
                            mtx = (f32 *)chainMtx[i & 1];
                        }
                        mat3x4Multiply(m0->mtx, (f32 (*)[3])in, (f32 (*)[3])mtx);
                        in = mtx;
                        m0 = (struct meshdef0_inner *)m0->parent;
                    } while (m0 != NULL);
                }
            }
            transformVec3ByMat34((f32 (*)[3])mtx, src, out);
            rotateVec3ByMat3x3((f32 (*)[3])mtx, src + 3, out + 3);
            normalize_vector(out + 3);
            rotateVec3ByMat3x3((f32 (*)[3])mtx, src + 6, out + 6);
            normalize_vector(out + 6);
            return 1;
        }
        node = (struct UnkHmtTexNode *)((u8 *)node + node->count * 36 + 8);
    }
    return 0;
}

s32 computeNamedAttachPointTransform(struct MeshInstance *inst, u8 *name, s32 idx, s32 *entryIndex, f32 *out, Mat4x3 nodeMtx, s32 useNodeMtx) {
    Mat4x3 chainMtx[2];
    struct UnkHmtTexNode *node;
    struct meshdef0_inner *m0;
    f32 *src;
    f32 *mtx;
    f32 *in;
    s32 i UB_INIT(0);
    s32 count;

    node = inst->object_entry->offs.hdr.namedEntryTables[2];
    count = 0;
    if (name == NULL) {
        for (count = *entryIndex; count > 0; count--) {
            node = (struct UnkHmtTexNode *)((u8 *)node + node->count * 36 + 8);
        }
        // Original game bug, kept to match: i is never set on this path (the target uses $s2 as the caller left
        // it). Only its parity is read below.
        goto found;
    }
    while (node->name[0] != 0) {
        for (i = 0; i < 6; i++) {
            if (node->name[i] != name[i] || node->name[i] == 0) {
                break;
            }
        }
        if (node->name[i] == name[i] && node->name[i] == 0) {
        found:
            if (idx < node->count) {
                src = (f32 *)((u8 *)node + idx * 36 + 8);
            } else {
                src = (f32 *)((u8 *)node + (node->count - 1) * 36 + 8);
            }
            if (nodeMtx != NULL && useNodeMtx != 0) {
                mtx = (f32 *)nodeMtx;
            } else {
                m0 = &inst->meshdef0[node->meshIndex];
                if (m0->parent == NULL) {
                    if (nodeMtx != NULL) {
                        mtx = (f32 *)nodeMtx;
                        zmemcpy(mtx, m0->mtx, 0x30);
                    } else {
                        mtx = (f32 *)m0->mtx;
                    }
                } else {
                    in = (f32 *)m0->mtx;
                    m0 = (struct meshdef0_inner *)m0->parent;
                    do {
                        if (m0->parent == NULL && nodeMtx != NULL) {
                            mtx = (f32 *)nodeMtx;
                        } else {
                            i++;
                            mtx = (f32 *)chainMtx[i & 1];
                        }
                        mat3x4Multiply(m0->mtx, (f32 (*)[3])in, (f32 (*)[3])mtx);
                        in = mtx;
                        m0 = (struct meshdef0_inner *)m0->parent;
                    } while (m0 != NULL);
                }
            }
            transformVec3ByMat34((f32 (*)[3])mtx, src, out);
            rotateVec3ByMat3x3((f32 (*)[3])mtx, src + 3, out + 3);
            normalize_vector(out + 3);
            rotateVec3ByMat3x3((f32 (*)[3])mtx, src + 6, out + 6);
            normalize_vector(out + 6);
            if (name != NULL) {
                *entryIndex = count;
            }
            return 1;
        }
        count++;
        node = (struct UnkHmtTexNode *)((u8 *)node + node->count * 36 + 8);
    }
    return 0;
}

void meshdef1_offset_convert(struct meshdef1 *mesh, u32 base, u32 origBase, u32 remapAddr, u32 exclAddr) {
    u16 *materials = (u16 *)(uintptr_t)remapAddr;
    struct facegroup *fg;
    struct face *f;
    u32 j;

    while (mesh != NULL) {
        mesh->flags |= 0x100008;
        for (fg = mesh->facegroup_pointer; fg != NULL; fg = fg->next_facegroup) {
            if (fg->face_offset != NULL && materials != NULL) {
                f = fg->face_offset;
                for (j = 0; j < fg->face_count; j++) {
                    f->material.as_word = materials[f->material.as_pair.material_index] << 16;
                    f = (struct face *)((u8 *)f + ((f->stuffed_data & 0x3F000000) >> 0x16));
                }
            }
        }
        mesh = mesh->next_meshdef1_pointer;
    }
}

void meshdef0_offset_convert(struct meshdef0 *node, u32 base, u32 origBase, u32 remapAddr, u32 exclAddr) {
    if (node != NULL) {
        do {
            if (node->inner.meshdef1_pointer != 0) {
                meshdef1_offset_convert(node->inner.meshdef1_pointer, base, origBase, remapAddr, exclAddr);
            }
            if (node->inner.firstChild != 0) {
                meshdef0_offset_convert(node->inner.firstChild, base, origBase, remapAddr, exclAddr);
            }
            setMat34Identity(node->inner.mtx);
            if (node->flags & 1) {
                translateMat34(node->inner.mtx, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
            }
            if (node->flags & 2) {
                applyScaleToMat3x4(node->inner.mtx, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
            }
            if (node->flags & 4) {
                rotateMat34ByQuat(node->inner.mtx, node->somequat0);
            }
            if ((node->flags & 9) == 9) {
                translateMat34(node->inner.mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1], node->somevector2[2] + node->somevector0[2]);
            } else if ((node->flags & 9) == 8) {
                translateMat34(node->inner.mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
            } else if ((node->flags & 9) & 1) {
                translateMat34(node->inner.mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
            }
            node = node->inner.next_meshdef0_pointer;
        } while (node != NULL);
    }
}

// The v0 -> t1/t0 copies come from testing the loaded field before assigning it to the loop variable.

#define clamp(x,y,floattmp,u8tmp) do { \
    floattmp = x * y;                  \
    if (floattmp < 0.0f ) {            \
        u8tmp = 0;                     \
    } else if (floattmp >= 256.0f) {   \
        u8tmp = 0xFF;                  \
    } else {                           \
        u8tmp = floattmp;              \
    }                                  \
    x = u8tmp;                         \
} while(0)

void applyMeshdef1AnimColors(struct meshdef1 *mesh, Vec3f colorScale) {
    u32 faceIdx;
    f32 scaled;
    u8 byteVal;
    struct rgba *colors;
    struct face *curFace;
    struct facegroup *fg;

    while (mesh != NULL) {
        if (mesh->facegroup_pointer != NULL) {
            fg = mesh->facegroup_pointer;
            do {
                if (fg->face_offset != NULL) {
                    curFace = fg->face_offset;
                    for (faceIdx = 0; faceIdx < fg->face_count; faceIdx++) {
                        colors = (struct rgba *)((u32)curFace + (((u32) curFace->stuffed_data >> 0xC) & 0x3F)*4);
                        if (curFace->flags & 0x10) {
                            clamp(colors[0].r, colorScale[0], scaled, byteVal);
                            clamp(colors[0].g, colorScale[1], scaled, byteVal);
                            clamp(colors[0].b, colorScale[2], scaled, byteVal);
                            clamp(colors[1].r, colorScale[0], scaled, byteVal);
                            clamp(colors[1].g, colorScale[1], scaled, byteVal);
                            clamp(colors[1].b, colorScale[2], scaled, byteVal);
                            clamp(colors[2].r, colorScale[0], scaled, byteVal);
                            clamp(colors[2].g, colorScale[1], scaled, byteVal);
                            clamp(colors[2].b, colorScale[2], scaled, byteVal);
                            if (curFace->flags & 8) {
                                clamp(colors[3].r, colorScale[0], scaled, byteVal);
                                clamp(colors[3].g, colorScale[1], scaled, byteVal);
                                clamp(colors[3].b, colorScale[2], scaled, byteVal);
                            }
                        } else {
                            clamp(colors[0].r, colorScale[0], scaled, byteVal);
                            clamp(colors[0].g, colorScale[1], scaled, byteVal);
                            clamp(colors[0].b, colorScale[2], scaled, byteVal);
                        }
                        curFace = (struct face *)((u32)curFace + (((u32) curFace->stuffed_data >> 0x16) & 0xFC));
                    }
                }
                fg = fg->next_facegroup;
            } while (fg != NULL);
        }
        mesh = mesh->next_meshdef1_pointer;
    }
}

#undef clamp

void freeAllHobFiles(void) {
    s32 i;
    s32 idx;
    struct hobObjectListItem *item;

    for (i = 0; i < 25; i++) {
        idx = hobObjectHashMap[i];
        while (idx != 0xFFFF) {
            item = &hobObjectListItems[idx];
            if (item->hob_file != NULL) {
                rs64_mesh_forget(item->hob_file, ((u32 *)item->hob_file)[1]);
                rs_free(item->hob_file);
            }
            hobObjectHashMap[i] = item->nextIndex;
            idx = hobObjectHashMap[i];
        }
    }
}

struct MeshInstance *createMeshInstanceFromSource(struct object_entry *entry, struct MeshInstance *buffer) {
    struct MeshInstance *inst;
    struct meshdef1 *mesh;

    inst = buffer;
    if (inst == NULL) {
        inst = rs_malloc(sizeof(struct MeshInstance), 0U);
    }
    inst->object_entry = entry;
    mesh = inst->meshdef1;
    entry->bshort += 1;
    inst->lodDistances = NULL;
    inst->flags = 1;
    inst->currentLod = 0;
    inst->id = 0;
    inst->meshdef0[0].firstChild = NULL;
    inst->meshdef0[0].parent = NULL;
    inst->meshdef0[0].next_meshdef0_pointer = NULL;
    inst->meshdef0[0].prev_meshdef0_pointer = NULL;
    inst->meshdef0[0].meshdef1_pointer = mesh;
    inst->meshdef0[0].two_floats[0] = 0.0f;
    inst->meshdef1[0].prev_meshdef1_pointer = NULL;
    inst->meshdef1[0].next_meshdef1_pointer = NULL;
    inst->meshdef1[0].sourceMesh = entry->offs.hdr.meshdef1_prelude_offsets[0]->meshdef1_offsets_mostly[0];
    inst->meshdef1[0].flags = 4;
    resetMeshFrameStamp(mesh);
    return inst;
}

void setMeshInstanceLodAndRebuildNodes(struct MeshInstance *inst, s32 lod) {
    rebuildMeshInstanceNodesInline(inst, lod);
}


s32 isMeshSphereVisible(void *ctx, s32 unused UNUSED, void *pos, f32 radius) {
    f32 dist[2];

    return isSphereInViewFrustumN64(ctx, 0, pos, radius, dist);
}

struct UnkHmtMaterialName {
    u8 name[9];
    u8 index;
};

struct UnkHmtEntry {
    s32 srcNode;
    s32 unk4;
};

struct UnkHmtEntryTable {
    u8 pad0[8];
    struct UnkHmtEntry entries[1];
};

struct UnkHmtMaterial {
    u8 data[76];
};

struct UnkHmtOwnerInner {
    u8 pad00[0x14];
    struct UnkHmtEntryTable *meshdef0Prelude;
    u8 pad18[0x10];
    struct UnkHmtMaterialName *nodeNames;
};

struct UnkHmtOwner {
    struct UnkHmtOwnerInner *objectEntry;
    u8 pad4[8];
    struct UnkHmtMaterial nodes[1];
};

void *findMeshInstanceNodeByName(struct UnkHmtOwner *inst, char *name, s32 *outSrcNode) {
    struct MeshInstance *mi = (struct MeshInstance *)inst;
    struct UnkHmtMaterialName *entry = mi->object_entry->offs.hdr.namedEntryTables[0];
    s32 i;

    if (entry == NULL) {
        return NULL;
    }
    for (; entry->name[0] != 0; entry++) {
        for (i = 0; i < 9; i++) {
            if (entry->name[i] != name[i]) {
                break;
            }
            if (entry->name[i] == 0) {
                if (outSrcNode != NULL) {
                    *outSrcNode = (s32)(intptr_t)mi->object_entry->meshdef0_prelude_offset->ents[entry->index].meshdef0_offset;
                }
                return &mi->meshdef0[entry->index];
            }
        }
    }
    return NULL;
}

struct UnkFloatAt34 {
    u8 pad00[offsetof(struct object_entry, afloat)];
    f32 afloat;
};

f32 getNpcContextFloatAt34(struct UnkFloatAt34 **inst) {
    return (*inst)->afloat;
}

struct UnkModelChildNode {
    void *mesh;
    u8 name[8];
};

struct UnkModelChildOwnerInner {
    u8 pad00[offsetof(struct object_entry, offs.hdr.namedEntryTables[1])];
    struct UnkModelChildNode *namedMeshes;
};

struct UnkModelChildOwner {
    struct UnkModelChildOwnerInner *objectEntry;
};

struct UnkModelChildNode *findModelChildNodeByName(struct MeshInstance *mesh, u8 *name) {
    struct UnkModelChildOwner *inst = (struct UnkModelChildOwner *)mesh;
    struct UnkModelChildNode *node = inst->objectEntry->namedMeshes;
    u32 i;

    if (node == NULL) {
        return NULL;
    }
    while (node->mesh != NULL) {
        for (i = 0; i < 7; i++) {
            if (node->name[i] != name[i]) {
                break;
            }
            if (node->name[i] == 0) {
                return node;
            }
        }
        node++;
    }
    return NULL;
}

void setMeshInstanceFlags(struct MeshInstance *inst, struct meshdef1 *mesh, u32 setBits, u32 clearBits) {
    if (inst != NULL) {
        setMeshTreeFlags(inst->object_entry->meshdef0, setBits, clearBits);
    } else {
        setMeshdef1ListFlags(mesh, setBits, clearBits);
    }
}

void remapMeshFaceMaterial(struct meshdef1 *mesh, u16 oldMaterial, u16 newMaterial) {
    struct face *curFace;
    struct facegroup *fg;
    s32 n;

    fg = mesh->facegroup_pointer;
    while (fg != NULL) {
        curFace = fg->face_offset;
        for (n = fg->face_count; n > 0; n--) {
            if ((oldMaterial == 0xFFFF) || (curFace->material.as_pair.material_index == oldMaterial)) {
                curFace->material.as_word = curFace->material.as_pair.unk0A | (newMaterial << 0x10);
            }
            curFace = (struct face *)((u32) curFace + ((u32) (curFace->stuffed_data & 0x3F000000) >> 0x16));
        }
        fg = fg->next_facegroup;
    }
}

struct UnkSceneObjectMeshOwner {
    u8 unk00[0x10];
    struct meshdef0 *meshdef0;
};

void releaseMeshInstanceTree(struct UnkSceneObjectMeshOwner **inst) {
    recursivelyReleaseMeshTree((*inst)->meshdef0);
}

void recursivelyReleaseMeshTree(struct meshdef0 *node) {
    struct meshdef1 *first;
    struct meshdef1 *mesh;

    if (node != NULL) {
        do {
            first = node->inner.meshdef1_pointer;
            if (first != NULL) {
                mesh = first;
                do {
                    if (mesh->flags & 0x10) {
                        enqueueMeshForDeferredRelease(mesh);
                        mesh->flags |= 8;
                    }
                    mesh = mesh->next_meshdef1_pointer;
                } while (mesh != NULL);
            }
            if (node->inner.firstChild != NULL) {
                recursivelyReleaseMeshTree(node->inner.firstChild);
            }
            node = node->inner.next_meshdef0_pointer;
        } while (node != NULL);
    }
}

void walkMeshdef0TreeApplyAnimColors(struct meshdef0 *node, f32 *colorScale) {
    if (node != NULL) {
        do {
            if (node->inner.meshdef1_pointer != NULL) {
                applyMeshdef1AnimColors(node->inner.meshdef1_pointer, colorScale);
            }
            if (node->inner.firstChild != NULL) {
                walkMeshdef0TreeApplyAnimColors(node->inner.firstChild, colorScale);
            }
            node = node->inner.next_meshdef0_pointer;
        } while (node != NULL);
    }
}

struct UnkNameTreeNode {
    char name[7];
    u8 count;
};

struct UnkNameTreeCursor {
    char name[6];
    u16 count;
    u8 *next;
};

struct UnkNameTreeOwnerInner {
    u8 pad00[offsetof(struct object_entry, offs.hdr.namedEntryTables[2])];
    struct UnkNameTreeNode *attachPoints;
};

struct UnkNameTreeOwner {
    struct UnkNameTreeOwnerInner *objectEntry;
};

s32 findAttachPointByName(struct UnkNameTreeOwner *inst, u8 *name, s32 *outIndex) {
    struct UnkNameTreeNode *node = inst->objectEntry->attachPoints;
    s32 idx = 0;
    s32 i;

    while (node->name[0] != 0) {
        for (i = 0; i < 6; i++) {
            if (node->name[i] != name[i] || node->name[i] == 0) {
                break;
            }
        }
        if (node->name[i] == name[i] && node->name[i] == 0) {
            if (outIndex != NULL) {
                *outIndex = idx;
            }
            return node->count;
        }
        idx++;
        node = (struct UnkNameTreeNode *)((u8 *)node + node->count * 36 + 8);
    }
    return 0;
}

u8 *getAttachPointEntry(struct UnkNameTreeOwner *inst, u8 *name, s32 entryIdx) {
    struct UnkNameTreeNode *node = inst->objectEntry->attachPoints;
    s32 i;

    while (node->name[0] != 0) {
        for (i = 0; i < 6; i++) {
            if (node->name[i] != name[i] || node->name[i] == 0) {
                break;
            }
        }
        if (node->name[i] == name[i] && node->name[i] == 0) {
            return (u8 *)node + entryIdx * 36 + 8;
        }
        node = (struct UnkNameTreeNode *)((u8 *)node + node->count * 36 + 8);
    }
    return NULL;
}


u8 readFirstAttachPoint(struct UnkNameTreeOwner *inst, struct UnkNameTreeCursor *cursor) {
    struct UnkNameTreeNode *node;

    cursor->next = NULL;
    cursor->name[0] = 0;
    cursor->count = 0;
    node = inst->objectEntry->attachPoints;
    if (node == NULL) {
        return 0;
    }
    if (node->name[0] == 0) {
        return 0;
    }
    rs_strcpy(cursor->name, node->name);
    cursor->count = node->count;
    cursor->next = (u8 *)node + node->count * 36 + 8;
    return 1;
}

u8 readNextAttachPoint(struct UnkNameTreeCursor *cursor) {
    struct UnkNameTreeNode *node = (struct UnkNameTreeNode *)cursor->next;

    if (node != NULL && node->name[0] != 0) {
        rs_strcpy(cursor->name, node->name);
        cursor->count = node->count;
        cursor->next = (u8 *)node + node->count * 36 + 8;
        return 1;
    }
    cursor->next = NULL;
    cursor->name[0] = 0;
    cursor->count = 0;
    return 0;
}



void releaseMeshInstanceId(struct MeshInstance *inst) {
    if (inst->id != 0 && !(inst->flags & 0x20)) {
        gMeshInstanceIdFreeList[++gMeshInstanceIdFreeTop] = inst->id;
        inst->id = 0;
    }
}

void setMeshdef1ListFlags(struct meshdef1 *mesh, u32 setBits, u32 clearBits) {
    if (mesh != NULL) {
        do {
            mesh->flags = (mesh->flags & ~clearBits) | setBits;
            mesh = mesh->next_meshdef1_pointer;
        } while (mesh != NULL);
    }
}

void setMeshTreeFlags(struct meshdef0 *root, u32 setBits, u32 clearBits) {
    struct meshdef1 *first;
    struct meshdef0 *node;
    struct meshdef1 *mesh;

    node = root;
    while (node != NULL) {
        // Possibly an inlined copy of `setMeshdef1ListFlags`; calling it as a static inline did not match.
        first = node->inner.meshdef1_pointer;
        if (first != NULL) {
            mesh = first;
            while (mesh != NULL) {
                mesh->flags = ((mesh->flags & ~clearBits) | setBits);
                mesh = mesh->next_meshdef1_pointer;
            }
        }
        if (node->inner.firstChild != NULL) {
            setMeshTreeFlags(node->inner.firstChild, setBits, clearBits);
        }
        node = node->inner.next_meshdef0_pointer;
    }
}


void processMeshTreeExcludingList(struct meshdef0 *node, struct UnkMeshExcludeEntry *excl) {
    struct meshdef1 *mesh;
    s32 i;

    if (node != NULL) {
        do {
            if (node->inner.meshdef1_pointer != NULL) {
                mesh = node->inner.meshdef1_pointer;
                do {
                    for (i = 0; excl[i].mesh != NULL; i++) {
                        if (mesh == excl[i].mesh) {
                            break;
                        }
                    }
                    if (excl[i].mesh == NULL) {
                        processMeshdef1ForLod(mesh, 0, 0);
                    }
                    mesh = mesh->next_meshdef1_pointer;
                } while (mesh != NULL);
            }
            if (node->inner.firstChild != NULL) {
                processMeshTreeExcludingList(node->inner.firstChild, excl);
            }
            node = node->inner.next_meshdef0_pointer;
        } while (node != NULL);
    }
}

INCLUDE_ASM("asm/nonmatchings/main/mesh_objects", fake_func_80059B4C);
