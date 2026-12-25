// Menu texture contexts (struct TextureContext: an image cut into tiles, one HMT texture per tile).
// Backdrop JPEGs ("backdrop/<name>", plus an optional "<name>alpha" mask) are decoded tile by tile with
// jfif_handling.c, either on the calling thread (loadBackdropTextureContext) or on a service worker
// (requestBackdropDecode / pollBackdropDecodeReply, runBackdropDecodeWorker).
// Also: the full-screen fade sprite (startScreenFade, stepScreenFade, isScreenFadeActive, endScreenFade) and
// drop shadows made of the GRAD1/GRAD2 gradient textures (attachDropShadow, updateDropShadow).
#include "common.h"

#include "compiler/gcc/string.h"

#include "game_config.h"

#include "main/main_heap.h"
#include "main/service_workers.h"
#include "main/string_utils.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/video_scheduler.h"
#include "main/texture_loader.h"
#include "main/lookup_tables_asset_load.h"
#include "main/model_projection_helpers.h"
#include "menu_overlay/format_text_elements.h"
#include "menu_overlay/jfif_handling.h"
#include "main/scene_slot_types.h"

char gAlphaAssetNameBuf[0x40];
u16 gGrad1TextureId;
u16 gGrad2TextureId;
f32 gScreenFadeRate;

u8  gTextureContextCount = 0;
u32 gBackdropRequestNextToken = 0x00000001;
OSId gBackdropWorkerId = 0xFFFFFFFF;
struct TextureContext *gScreenFadeActive = NULL;
u8  gScreenFadeHoldFrames = 0;
struct TextureContext *gScreenFadeSprite = NULL;
u32 data_junk_1197D0[] = {
    0x8FC200B4,
    0x27C30080,
};

struct BackdropTextureView {
    u8 pad0[offsetof(struct TextureContext, tileCount)];
    u32 tileCount;
    struct ui_element *uiElement;
    void *pad10;
    u16 *tileTextureIds;
    u8 pad18[offsetof(struct TextureContext, flags) - offsetof(struct TextureContext, tileTextureIds) - sizeof(u16 *)];
    u32 flags;
};
_Static_assert(offsetof(struct BackdropTextureView, uiElement) == offsetof(struct TextureContext, uiElement), "backdrop view");
_Static_assert(offsetof(struct BackdropTextureView, tileTextureIds) == offsetof(struct TextureContext, tileTextureIds), "backdrop view");
_Static_assert(offsetof(struct BackdropTextureView, flags) == offsetof(struct TextureContext, flags), "backdrop view");

struct FormatGlyphImage {
    u8 pad00[0x3C];
    u16 width;
    u16 height;
};

struct BackdropDecoder {
    char materialName[8];
    char textureName[8];
    s32 nextTile;
    struct material_entry mat;   /* 0x14 */
    struct texture_entry tex;    /* 0x38 */
    struct FormatGlyphImage *image;
    void *alphaImage;
    const char *name;
};

struct FormatMsgReq {
    u8 pad00[offsetof(struct ServiceMessage, senderId)];
    struct TextureContext *ctx;
    char name[0x40];
    OSId replyTo;
    u32 token;
}; // size 0x60

struct FormatMsgReply {
    u8 pad00[offsetof(struct ServiceMessage, senderId)];
    u32 token;
}; // size 0x18

#define BACKDROP_REPLIES (8 + 1)

int sprintf(char *, const char *, ...);
extern char strTileIndexFmt[];

struct JfifLoadParams {
    u16 width;      /* 0x00 */
    u16 height;     /* 0x02 */
    u16 flags;      /* 0x04 */
    u16 pad06;
    s32 format;     /* 0x08 */
    s32 allocFlags;       /* 0x0C */
    u8 pad10[0x18];
    u16 scaleDivW;      /* 0x28 */
    u16 scaleDivH;      /* 0x2A */
    u8 pad2C[4];
}; // size 0x30


void openBackdropDecode(struct TextureContext *ctx, struct BackdropDecoder *dec, char *name, OSId dmaWorker) {
    char path[0x30];
    struct JfifLoadParams params;
    u8 err[8];
    struct ui_element *elem;
    s32 tilePixels;
    s32 alphaSize;
    s32 colorSize;
    u16 tileRows;
    u32 i;

    params.width = ctx->width;
    params.height = ctx->height;
    params.scaleDivW = ctx->scaleDivW;
    params.scaleDivH = ctx->scaleDivH;
    params.format = ctx->image->flags_type.as_u16;
    params.allocFlags = 0;
    params.flags = 0x50;
    if ((u16)ctx->scaleDivW != 0 && (u16)ctx->scaleDivH != 0) {
        params.flags = 0xD0;
    }
    dec->name = name;
    sprintf(path, "backdrop/%s", name);
    dec->image = (struct FormatGlyphImage *)loadJfifAsset(path, &params, err, dmaWorker);
    if (ctx->image->image_pixel_width == 0) {
        ctx->image->image_pixel_width = rs64_jfif_width(dec->image);
        ctx->image->image_pixel_height = rs64_jfif_height(dec->image);
        switch (ctx->image->flags_type.as_u16) {
            case 2:
                ctx->nibblesPerPixel = 4;
                break;
            case 3:
                ctx->nibblesPerPixel = 8;
                break;
            case 4:
                ctx->nibblesPerPixel = 1;
                break;
            case 5:
                ctx->nibblesPerPixel = 2;
                break;
        }
        ctx->tileCount = (((ctx->image->image_pixel_width + ctx->width) - 1) / ctx->width) * (((ctx->image->image_pixel_height + ctx->height) - 1) / ctx->height);
        ctx->tileTextureIds = rs_malloc(ctx->tileCount * 2, 0U);
        for (i = 0; i < ctx->tileCount; i++) {
            ctx->tileTextureIds[i] = 0xFFFF;
        }
        if (ctx->uiElement == NULL) {
            ctx->uiElement = rs_malloc(sizeof(struct ui_element), 0U);
            rs_memset(ctx->uiElement, 0U, sizeof(struct ui_element));
        }
        elem = ctx->uiElement;
        elem->texture_id_pointer = rs_malloc(ctx->tileCount * 2, 0U);
        elem->texture_count = rs64_jfif_width(dec->image) / ctx->width;
        tileRows = rs64_jfif_height(dec->image) / ctx->height;
        elem->width_scale = 1.0f;
        elem->height_scale = 1.0f;
        elem->rgba.r = 0xFF;
        elem->rgba.g = 0xFF;
        elem->rgba.b = 0xFF;
        elem->rgba.a = 0xFF;
        elem->tileRows = tileRows;
    }
    strcpy(dec->materialName, "P____");
    strcpy(dec->textureName, "Q_____");
    dec->materialName[1] = ctx->nameIndex + 'A';
    dec->textureName[1] = ctx->nameIndex + 'A';
    rs_memset(&dec->mat, 0U, sizeof(struct material_entry));
    rs_memset(&dec->tex, 0U, sizeof(struct texture_entry));
    rs_strcpy(dec->mat.material_name, dec->materialName);
    dec->tex.texture_name_offset = dec->textureName;
    dec->tex.width = ctx->width;
    dec->tex.height = ctx->height;
    dec->tex.one = 1;
    dec->tex.flags_type = ctx->image->flags_type.as_u16;
    if (ctx->flags & 6) {
        if (ctx->flags & 2) {
            dec->tex.flags_type |= 0x800;
            params.format = 4;
        }
        if (ctx->flags & 4) {
            dec->tex.flags_type |= 0x400;
            params.format = 5;
        }
        params.width = ctx->width >> 1;
        params.height = ctx->height >> 1;
        dec->tex.bit_depth = 1;
        dec->alphaImage = (void *)loadJfifAsset(buildAlphaAssetName(path), &params, err, dmaWorker);
    }
    tilePixels = ctx->width * ctx->height;
    colorSize = (tilePixels * ctx->nibblesPerPixel) / 2;
    if (ctx->flags & 6) {
        alphaSize = tilePixels / 4;
    } else {
        alphaSize = 0;
    }
    dec->tex.pixel_offsets[0] = rs_malloc(colorSize, 0U);
    if (ctx->flags & 6) {
        dec->tex.pixel_offsets[1] = rs_malloc(alphaSize, 0U);
    }
    dec->nextTile = 0;
}

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/format_text_elements", strTileIndexFmt);

struct TextureContext *cloneTextureContextLayout(struct TextureContext *parent, u16 imageWidth, u16 imageHeight, s32 flags, s16 scaleDivW, s16 scaleDivH) {
    u16 format;
    u16 tileWidth;
    u16 tileHeight;
    struct ui_element *elem;
    struct TextureContext *ctx;
    struct TextureContext *newCtx;
    struct partial_image_header *header;

    format = parent->image->flags_type.as_u16;
    tileWidth = parent->width;
    tileHeight = parent->height;
    newCtx = rs_malloc(sizeof(struct TextureContext), 0U);
    rs_memset(newCtx, 0U, sizeof(struct TextureContext));
    newCtx->image = rs_malloc(0x10U, 0U);
    rs_memset(newCtx->image, 0U, 0x10U);
    newCtx->image->flags_type.as_u16 = format;
    newCtx->nameIndex = gTextureContextCount++;
    newCtx->flags = flags;
    newCtx->width = tileWidth;
    newCtx->height = tileHeight;
    gTextureContextCount--;
    ctx = newCtx;
    ctx->nameIndex = parent->nameIndex;
    ctx->image->image_pixel_width = imageWidth;
    ctx->image->image_pixel_height = imageHeight;
    ctx->scaleDivW = scaleDivW;
    ctx->scaleDivH = scaleDivH;
    switch (ctx->image->flags_type.as_u16) {
        case 2:
            ctx->nibblesPerPixel = 4;
            break;
        case 3:
            ctx->nibblesPerPixel = 8;
            break;
        case 4:
            ctx->nibblesPerPixel = 1;
            break;
        case 5:
            ctx->nibblesPerPixel = 2;
            break;
        
    }
    header = ctx->image;
    ctx->tileCount = (((header->image_pixel_width + ctx->width) - 1) / ctx->width) * (((header->image_pixel_height + ctx->height) - 1) / ctx->height);
    ctx->tileTextureIds = rs_malloc(ctx->tileCount * 2, 0U);
    ctx->uiElement = rs_malloc(sizeof(struct ui_element), 0U);
    rs_memset(ctx->uiElement, 0U, sizeof(struct ui_element));
    elem = ctx->uiElement;
    elem->texture_id_pointer = rs_malloc(ctx->tileCount * 2, 0U);
    elem->texture_count = imageWidth / ctx->width;
    elem->tileRows = imageHeight / ctx->height;
    elem->width_scale = 1.0f;
    elem->height_scale = 1.0f;
    elem->rgba.r = 0xFF;
    elem->rgba.g = 0xFF;
    elem->rgba.b = 0xFF;
    elem->rgba.a = 0xFF;
    return ctx;
}

void zmemcpy(void *, void *, u32);

struct TextureContext *loadNamedTextureDescriptor(char *name, u16 tileWidth, u16 tileHeight, u8 setFlag2000) {
    char name1[8];
    char name2[8];
    char path[0x40];
    struct texture_entry tex;
    struct material_entry mat;
    struct TextureContext *ctx;
    struct ui_element *elem;
    u8 *src;
    u16 flags;
    s32 format;
    u16 texId;
    u16 tileRows;
    u32 srcOffset;
    u32 i;
    s32 paletteSize;
    u32 row;
    u32 tilesPerRow;

    ctx = rs_malloc(sizeof(struct TextureContext), 0U);
    rs_memset(ctx, 0U, sizeof(struct TextureContext));
    sprintf(path, "backdrop/%s", name);
    ctx->image = load_asset(path);
    rs64_image_fix_partial(ctx->image);
    ctx->flags = 0;
    ctx->width = tileWidth;
    ctx->height = tileHeight;
    ctx->nibblesPerPixel = 2;
    ctx->nameIndex = gTextureContextCount++;
    paletteSize = 0x100;
    if (!(ctx->image->flags_type.as_u16 & 0xF)) {
        ctx->nibblesPerPixel = 1;
        paletteSize = 0x10;
    }
    if ((ctx->image->flags_type.as_u16 & 0xF) == 2) {
        ctx->nibblesPerPixel = 4;
    }
    if ((ctx->image->flags_type.as_u16 & 0xF) == 3) {
        ctx->nibblesPerPixel = 8;
    }
    ctx->tileCount = ((ctx->image->image_pixel_width + ctx->width) - 1) / ctx->width;
    ctx->tileCount *= ((ctx->image->image_pixel_height + ctx->height) - 1) / ctx->height;
    ctx->tileTextureIds = rs_malloc(ctx->tileCount * 2, 0U);
    for (i = 0; i < ctx->tileCount; i++) {
        ctx->tileTextureIds[i] = 0xFFFF;
    }
    elem = rs_malloc(sizeof(struct ui_element), 0U);
    ctx->uiElement = elem;
    rs_memset(elem, 0U, sizeof(struct ui_element));
    ctx->uiElement->texture_id_pointer = rs_malloc(ctx->tileCount * 2, 0U);
    strcpy(name1, "P____");
    strcpy(name2, "Q_____");
    name1[1] = ctx->nameIndex + 'A';
    name2[1] = ctx->nameIndex + 'A';
    rs_memset(&mat, 0U, sizeof(struct material_entry));
    rs_memset(&tex, 0U, sizeof(struct texture_entry));
    rs_strcpy(mat.material_name, name1);
    tex.texture_name_offset = name2;
    tex.width = ctx->width;
    tex.height = ctx->height;
    tex.one = 1;
    flags = ctx->image->flags_type.as_u16;
    if (setFlag2000) {
        flags |= 0x2000;
    }
    tex.flags_type = flags;
    tex.plte_offset = (u8 *)ctx->image + sizeof(struct partial_image_header);
    tex.pixel_offsets[0] = rs_malloc((ctx->width * ctx->height * ctx->nibblesPerPixel) / 2, 0U);
    src = (u8 *)ctx->image + sizeof(struct partial_image_header) + ((ctx->image->flags_type.as_u16 & 0x8000) ? paletteSize * 4 : paletteSize * 3);
    format = ctx->image->flags_type.as_u16 & 0xF;
    if ((format == 4 || format == 5) || (u16)format == 2 || (u16)format == 3) {
        src = (u8 *)ctx->image + sizeof(struct partial_image_header);
    }
    for (i = 0; i < ctx->tileCount; i++) {
        sprintf(mat.material_name + 2, strTileIndexFmt, i);
        sprintf(tex.texture_name_offset + 2, strTileIndexFmt, i);
        tilesPerRow = ctx->image->image_pixel_width / ctx->width;
        srcOffset = (i % tilesPerRow) * ctx->width;
        srcOffset += (i / tilesPerRow) * ctx->height * ctx->image->image_pixel_width;
        srcOffset *= ctx->nibblesPerPixel;
        srcOffset >>= 1;
        for (row = 0; row < ctx->height; row++) {
            zmemcpy((u8 *)tex.pixel_offsets[0] + ((row * ctx->width * ctx->nibblesPerPixel) >> 1),
                    src + (srcOffset + ((row * ctx->image->image_pixel_width * ctx->nibblesPerPixel) >> 1)),
                    (ctx->width * ctx->nibblesPerPixel) / 2);
        }
        texId = registerHmtTextureInTable(&mat, &tex, 1U);
        ctx->tileTextureIds[i] = elem->texture_id_pointer[i] = texId;
    }
    rs_free(tex.pixel_offsets[0]);
    elem->texture_count = ctx->image->image_pixel_width / ctx->width;
    tileRows = ctx->image->image_pixel_height / ctx->height;
    elem->width_scale = 1.0f;
    elem->height_scale = 1.0f;
    elem->rgba.r = 0xFF;
    elem->rgba.g = 0xFF;
    elem->rgba.b = 0xFF;
    elem->rgba.a = 0xFF;
    elem->tileRows = tileRows;
    rs_free(ctx->image);
    ctx->image = NULL;
    return ctx;
}

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/format_text_elements", strMenuAlpha);



struct TextureContext *allocBlankTextureContext(s16 width, s16 height) {
    static char rs64_tex_name[] = "P____";
    struct material_entry mat = {
        .material_type = 1,
        .texture_index = 0,
        .misc_float    = 1.0f,
        .one           = 1.0f,
        .zero          = 0.0f,
        .alwaysa       = 0,
        .pad           = {0},
        .material_name = "P____",
    };
    struct texture_entry tex = {
        .pixel_offsets       = {NULL},
        .plte_offset         = NULL,
        .texture_name_offset = rs64_tex_name,
        .width               = 0,
        .height              = 0,
        .one                 = 1,
        .bit_depth           = 0,
        .flags_type          = 4,
        .transparency_color  = {0, 0, 0, 0},
    };
    s32 tilesPerRow;
    s32 tileCount;
    s32 pixelBytes;
    u32 i;
    struct ui_element_mk2 *elem;
    struct TextureContext *ctx;

    ctx = rs_malloc(sizeof(struct TextureContext), 0U);
    rs_memset(ctx, 0U, sizeof(struct TextureContext));
    ctx->width = 0x40U;
    ctx->height = 0x10U;
    tilesPerRow = width / ctx->width;
    ctx->tileCount = tilesPerRow;
    tileCount = tilesPerRow * (height / ctx->height);
    ctx->tileCount = tileCount;
    ctx->nibblesPerPixel = 1U;
    ctx->tileTextureIds = rs_malloc(tileCount * sizeof(u16), 0U);
    elem = rs_malloc(sizeof(*elem), 0U);
    ctx->uiElement = (struct ui_element *)elem;
    rs_memset(elem, 0U, sizeof(*elem));
    elem->texture_id_pointer = rs_malloc(ctx->tileCount * sizeof(u16), 0U);
    pixelBytes = (ctx->width * ctx->height * ctx->nibblesPerPixel) / 2;
    tex.width = ctx->width;
    tex.height = ctx->height;
    tex.one = 1;
    tex.bit_depth = 0;
    tex.pixel_offsets[0] = rs_malloc(pixelBytes, 0U);
    rs_memset(tex.pixel_offsets[0], 0xFF, pixelBytes);
    tex.texture_name_offset[1] = gTextureContextCount + 'A';
    mat.material_name[1] = gTextureContextCount + 'A';
    elem->texture_id_pointer[0] = ctx->tileTextureIds[0] = registerHmtTextureInTable(&mat, &tex, 1U);
    rs_free(tex.pixel_offsets[0]);
    elem->texture_count = width / ctx->width;
    elem->tileRows = height / ctx->height;
    elem->height_scale = 1.0f;
    elem->width_scale = 1.0f;
    for (i = 1; i < ctx->tileCount; i++) {
        elem->texture_id_pointer[i] = elem->texture_id_pointer[0];
        ctx->tileTextureIds[i] = 0xFFFF;
    }
    ctx->nameIndex = gTextureContextCount++;
    return ctx;
}

void runBackdropDecodeWorker(OSId *workerId) {
    static struct FormatMsgReply replies[BACKDROP_REPLIES];
    struct FormatMsgReply *reply;
    u32 replyIndex = 0;
    struct BackdropDecoder dec;
    struct FormatMsgReq *msg;
    struct TextureContext *ctx;
    u16 *entry;
    u32 i;
    u32 j;

    while (1) {
        i = 0;
        msg = recvServiceMessage(*workerId);
        openBackdropDecode(msg->ctx, &dec, msg->name, *workerId);
        for (; i < msg->ctx->tileCount; i++) {
            ctx = msg->ctx;
            for (j = 0; j < 1; j++) {
                sprintf(dec.mat.material_name + 2, strTileIndexFmt, dec.nextTile);
                sprintf(dec.tex.texture_name_offset + 2, strTileIndexFmt, dec.nextTile);
                jfifReadTile((struct JfifState *)dec.image, (u8 *)dec.tex.pixel_offsets[0]);
                if (ctx->flags & 6) {
                    jfifReadTile((struct JfifState *)dec.alphaImage, (u8 *)dec.tex.pixel_offsets[1]);
                }
                entry = &ctx->tileTextureIds[dec.nextTile];
                rs64_gfx_set_pending_backdrop_tile(dec.name, dec.nextTile, ctx->width, ctx->height,
                                                   rs64_jfif_width(dec.image), rs64_jfif_height(dec.image));
                *entry = (*entry == 0xFFFF) ? registerHmtTextureInTable(&dec.mat, &dec.tex, 0U)
                                            : reloadMaterialSlot(*entry, &dec.mat, &dec.tex, 0);
                rs64_gfx_set_pending_asset_key(NULL);
                ctx->uiElement->texture_id_pointer[dec.nextTile] = ctx->tileTextureIds[dec.nextTile];
                dec.nextTile++;
            }
            yieldThreadRet1(*workerId);
        }
        if (msg->ctx->flags & 6) {
            rs_free(dec.tex.pixel_offsets[1]);
            freeJfifDecodeState((struct JfifState *)dec.alphaImage);
        }
        rs_free(dec.tex.pixel_offsets[0]);
        freeJfifDecodeState((struct JfifState *)dec.image);
        reply = &replies[replyIndex];
        replyIndex = (replyIndex + 1) % BACKDROP_REPLIES;
        reply->token = msg->token;
        sendServiceMessage(*workerId, msg->replyTo, (struct ServiceMessage *)reply, 0);
        rs_free(msg);
    }
}

void buildGradientTextures(f32 maxAlpha) {
    // u8 intensity[0x40][8];
    u8 intensity[0x200];
    u8 alphaV[0x40][8];
    u8 alphaH[8][0x40];
    struct material_entry grad1Mat = {
        .material_type = 1,
        .texture_index = 0,
        .misc_float    = 1.0f,
        .one           = 1.0f,
        .zero          = 0.0f,
        .alwaysa       = 0,
        .pad           = {0},
        .material_name = "GRAD1",
    };
    struct material_entry grad2Mat = {
        .material_type = 1,
        .texture_index = 0,
        .misc_float    = 1.0f,
        .one           = 1.0f,
        .zero          = 0.0f,
        .alwaysa       = 0,
        .pad           = {0},
        .material_name = "GRAD2",
    };
    struct texture_entry grad1Tex = {
        .pixel_offsets       = {NULL},
        .plte_offset         = NULL,
        .texture_name_offset = "GRAD1A",
        .width               = 0x40,
        .height              = 0x8,
        .one                 = 1,
        .bit_depth           = 0,
        .flags_type          = 0x0405,
        .transparency_color  = {0, 0, 0, 0},
    };
    struct texture_entry grad2Tex = {
        .pixel_offsets       = {NULL},
        .plte_offset         = NULL,
        .texture_name_offset = "GRAD2A",
        .width               = 0x8,
        .height              = 0x40,
        .one                 = 1,
        .bit_depth           = 0,
        .flags_type          = 0x0405,
        .transparency_color  = {0, 0, 0, 0},
    };
    f32 alpha;
    u32 ramp;
    u32 across;

    for (ramp = 0; ramp < 0x40; ramp++) {
        for (across = 0; across < 8; across++) {
            // intensity[ramp][across] = 0xFF;
            intensity[(ramp*8) + across] = 0xFF; // But why???
            alpha = quadraticEaseInOut(ramp / 64.0f) * 1746.0f;
            if (maxAlpha < alpha) {
                alpha = maxAlpha;
            }
            alphaV[ramp][across] = alpha;
            alphaH[across][ramp] = alpha;
        }
    }
    grad2Tex.pixel_offsets[0] = intensity;
    grad2Tex.pixel_offsets[1] = alphaV;
    grad1Tex.pixel_offsets[0] = intensity;
    grad1Tex.pixel_offsets[1] = alphaH;
    gGrad1TextureId = registerHmtTextureInTable(&grad1Mat, &grad1Tex, 1U);
    gGrad2TextureId = registerHmtTextureInTable(&grad2Mat, &grad2Tex, 1U);
}

struct TextureContext *loadBackdropTextureContext(char *name, s32 format, s16 tileWidth, s16 tileHeight, u32 flags, s32 dmaWorker) {
    struct BackdropDecoder dec;
    struct TextureContext *ctx;
    struct ui_element *elem;
    u16 tileRows;
    u32 i;

    ctx = ((struct TextureContext *(*)(s32, s32, s32, u32))allocTextureContext)(format, tileWidth, tileHeight, flags);
    openBackdropDecode(ctx, &dec, name, dmaWorker);
    decodeBackdropTiles((struct BackdropTextureView *)ctx, &dec, ((struct BackdropTextureView *)ctx)->tileCount);
    elem = ctx->uiElement;
    elem->texture_count = rs64_jfif_width(dec.image) / tileWidth;
    tileRows = rs64_jfif_height(dec.image) / tileHeight;
    elem->width_scale = 1.0f;
    elem->height_scale = 1.0f;
    elem->rgba.r = 0xFF;
    elem->rgba.g = 0xFF;
    elem->rgba.b = 0xFF;
    elem->rgba.a = 0xFF;
    elem->tileRows = tileRows;
    for (i = 0; i < ctx->tileCount; i++) {
        elem->texture_id_pointer[i] = ctx->tileTextureIds[i];
    }
    closeBackdropDecode((struct BackdropTextureView *)ctx, &dec);
    return ctx;
}

void decodeBackdrop(struct BackdropTextureView *ctx, s32 name, s32 dmaWorker) {
    struct BackdropDecoder dec;

    openBackdropDecode((struct TextureContext *)ctx, &dec, (char *)name, dmaWorker);
    decodeBackdropTiles(ctx, &dec, ctx->tileCount);
    closeBackdropDecode(ctx, &dec);
}

void releaseTextureContextIndex(struct TextureContext *ctx UNUSED) {
    gTextureContextCount--;
}

void setTextureContextPos(struct TextureContext *ctx, s16 x, s16 y) {
    ctx->uiElement->xpos = x;
    ctx->uiElement->ypos = y;
}

struct ui_element *getTextureContextUiElement(struct TextureContext *ctx) {
    return ctx->uiElement;
}


void decodeBackdropTiles(struct BackdropTextureView *ctx, struct BackdropDecoder *dec, u16 count) {
    u16 *entry;
    u32 i;

    for (i = 0; i < count; i++) {
        sprintf(dec->mat.material_name + 2, strTileIndexFmt, dec->nextTile);
        sprintf(dec->tex.texture_name_offset + 2, strTileIndexFmt, dec->nextTile);
        jfifReadTile((struct JfifState *)dec->image, (u8 *)dec->tex.pixel_offsets[0]);
        if (ctx->flags & 6) {
            jfifReadTile((struct JfifState *)dec->alphaImage, (u8 *)dec->tex.pixel_offsets[1]);
        }
        entry = (u16 *)(dec->nextTile * 2 + (s32)ctx->tileTextureIds);
        rs64_gfx_set_pending_backdrop_tile(dec->name, dec->nextTile, dec->tex.width, dec->tex.height,
                                           rs64_jfif_width(dec->image), rs64_jfif_height(dec->image));
        *entry = (*entry == 0xFFFF) ? registerHmtTextureInTable(&dec->mat, &dec->tex, 0U)
                                    : reloadMaterialSlot(*entry, &dec->mat, &dec->tex, 0);
        rs64_gfx_set_pending_asset_key(NULL);
        ctx->uiElement->texture_id_pointer[dec->nextTile] = ctx->tileTextureIds[dec->nextTile];
        dec->nextTile++;
    }
}


void closeBackdropDecode(struct BackdropTextureView *ctx, struct BackdropDecoder *dec) {
    if (ctx->flags & 6) {
        rs_free(dec->tex.pixel_offsets[1]);
        freeJfifDecodeState((struct JfifState *)dec->alphaImage);
    }
    rs_free(dec->tex.pixel_offsets[0]);
    freeJfifDecodeState((struct JfifState *)dec->image);
}

void initBackdropDecodeWorker(u8 priority) {

    gBackdropRequestNextToken = 1;
    gBackdropWorkerId = registerServiceWorker(8, 0x800, priority, runBackdropDecodeWorker);
    startServiceWorker(gBackdropWorkerId);
}

void shutdownBackdropDecodeWorker(void) {
    unregisterServiceWorker(gBackdropWorkerId);
}

u8 requestBackdropDecode(struct TextureContext *ctx, char *name) {
    struct FormatMsgReq *msg;

    msg = rs_malloc(sizeof(struct FormatMsgReq), 0U);
    rs_memset(msg, 0U, sizeof(struct FormatMsgReq));
    msg->ctx = ctx;
    msg->replyTo = gMainLoopWorkerId;
    msg->token = gBackdropRequestNextToken;
    rs_strcpy(msg->name, name);
    sendServiceMessage(gMainLoopWorkerId, gBackdropWorkerId, (struct ServiceMessage *)msg, 0);
    gBackdropRequestNextToken++;
    return msg->token;
}

s32 pollBackdropDecodeReply(u8 *token) {
    struct FormatMsgReply *msg = tryRecvServiceMessage(gMainLoopWorkerId);

    if (msg != NULL) {
        *token = (u8)msg->token;
    }
    return msg != NULL;
}

void initScreenFadeSprite(void) {
    gScreenFadeSprite = allocBlankTextureContext(0x40, 0x10);
}

struct TextOverlayDims {
    u8 pad00[offsetof(struct SceneViewCamera, width)];
    s32 screenWidth;
    s32 screenHeight;
};

void startScreenFade(struct UiLookupTable *uiTable, void *view, f32 rate) {
    struct TextOverlayDims *dims = view;
    struct ui_element *sprite;
    f32 halfY;
    f32 scaleX;

    if (gScreenFadeActive == NULL) {
        sprite = gScreenFadeSprite->uiElement;
        scaleX = 0.015625f; /* needed to match: literal through a local */
        sprite->width_scale = (f32) dims->screenWidth * scaleX;
        gScreenFadeHoldFrames = 0;
        gScreenFadeActive = gScreenFadeSprite;
        sprite->height_scale = (f32) dims->screenHeight * 0.0625f;
        sprite->xpos = -((f32) dims->screenWidth * 0.5f);
        gScreenFadeRate = rate * 30.0f;
        halfY = (f32) dims->screenHeight * 0.5f; /* needed to match: computed before the -100 store */
        sprite->zero = -100.0f;
        sprite->flags |= 0x02400003;
        sprite->ypos = -halfY;
        rs64_widescreen_stretch_set(sprite, 1);
        insertLookupEntry(uiTable, sprite, 0U);
        setLookupEntryActive(uiTable, sprite, 1U);
    }
    if (!(gBootConfig.memoryConfig.flags & 0x80)) {
        requestViFlagsClear(8);
    }
}

// camera is unused (callers pass their camera setup), so its exact type is immaterial
u8 stepScreenFade(struct UiLookupTable *uiTable UNUSED, UNIDENTIFIED_TYPE *camera UNUSED, f32 dt) {
    f32 alpha;
    struct ui_element *elem;
    struct ui_element *sprite;

    if (gScreenFadeActive != NULL) {
        sprite = gScreenFadeActive->uiElement;
        alpha = (gScreenFadeRate * dt) + sprite->rgba.a;
        if (alpha > 255.0f) {
            sprite->rgba.a = 0xFF;
            gScreenFadeHoldFrames++;
            if (gScreenFadeHoldFrames >= 7) {
                return 1;
            }
        } else {
            elem = sprite;
            elem->rgba.a = alpha;
        }
    }
    return 0;
}

f32 getScreenFadeBrightness(void) {
    f32 brightness;

    brightness = 1.0f;
    if (gScreenFadeActive != NULL) {
        brightness = 1.0f - (gScreenFadeActive->uiElement->rgba.a / 255.0f);
    }
    return brightness;
}

u8 isScreenFadeActive(void) {
    return gScreenFadeActive != NULL;
}

void endScreenFade(struct UiLookupTable *uiTable UNUSED, UNIDENTIFIED_TYPE *camera UNUSED) {
    if (gScreenFadeActive != NULL) {
        rs64_widescreen_stretch_set(gScreenFadeActive->uiElement, 0);
        removeLookupTableEntry(uiTable, (struct ui_element_mk2 *)gScreenFadeActive->uiElement);
        gScreenFadeActive = NULL;
        gTextureContextCount -= 1;
        if (!(gBootConfig.memoryConfig.flags & 0x80)) {
            requestViFlagsSet(8);
        }
    }
}

struct TextureContext *allocTextureContext(u16 format, u16 tileWidth, u16 tileHeight, u32 flags) {
    struct TextureContext *ctx;

    ctx = rs_malloc(sizeof(struct TextureContext), 0U);
    rs_memset(ctx, 0U, sizeof(struct TextureContext));
    ctx->image = rs_malloc(0x10U, 0U);
    rs_memset(ctx->image, 0U, 0x10U);
    ctx->image->flags_type.as_u16 = format;
    ctx->flags = flags;
    ctx->width = tileWidth;
    ctx->height = tileHeight;
    ctx->nameIndex = gTextureContextCount++;
    return ctx;
}

void copyTextureContextTiles(struct TextureContext *dst, struct TextureContext *src, u16 first) {
    u32 i;

    for (i = 0; i < dst->tileCount; i++) {
        dst->uiElement->texture_id_pointer[i] = \
        dst->tileTextureIds[i] = src->tileTextureIds[i + first];
    }
}

extern char strMenuAlpha[];

char *buildAlphaAssetName(char *name) {
    s32 len;
    char *suffix;
    u32 i;

    suffix = strMenuAlpha;
    rs_strcpy(gAlphaAssetNameBuf, name);
    len = strlen(gAlphaAssetNameBuf);
    for (i = 0; i < strlen(suffix) + 1; i++) {
        gAlphaAssetNameBuf[len + i] = suffix[i];
    }
    return gAlphaAssetNameBuf;
}

struct DropShadowImageSize {
    u8 pad0[4];
    u16 width;
    u16 height;
};

struct DropShadowTextureView {
    u8 pad00[offsetof(struct TextureContext, uiElement)];
    struct ui_element *uiElement;
    struct DropShadowImageSize *image;
    u8 pad14[offsetof(struct TextureContext, pad20) - offsetof(struct TextureContext, image) - sizeof(void *)];
    u8 shadow[1];
};
_Static_assert(offsetof(struct DropShadowTextureView, shadow) == offsetof(struct TextureContext, pad20), "shadow view");

struct DropShadow;

void attachDropShadow(void *uiTable, struct DropShadowTextureView *ctx, f32 size, u8 layer) {
    struct DropShadowImageSize *bounds = ctx->image;
    struct ui_element *elem = ctx->uiElement;

    createDropShadowSprites(uiTable, (struct DropShadow *)ctx->shadow, elem, bounds->width, bounds->height, size, layer);
}


void updateDropShadow(struct UiLookupTable *ownerTable, struct UiLookupTable *shadowTable, u8 *ctx, f32 offset) {
    layoutDropShadowSprites(ownerTable, shadowTable, (struct DropShadow *)(ctx + offsetof(struct TextureContext, pad20)), offset);
}

struct DropShadow {
    struct ui_element *bottom;
    struct ui_element *right;
    struct ui_element *owner;
    f32 size;
    u16 ownerWidth;
    u16 ownerHeight;
};

void createDropShadowSprites(void *uiTable, struct DropShadow *pair, struct ui_element *owner, s32 ownerWidth, s32 ownerHeight, f32 size, u8 layer) {
    struct ui_element *bottom;
    struct ui_element *right;

    bottom = rs_malloc(sizeof(struct ui_element), 0U);
    pair->bottom = bottom;
    right = rs_malloc(sizeof(struct ui_element), 0U);
    pair->right = right;
    rs_memset(bottom, 0U, sizeof(struct ui_element));
    rs_memset(right, 0U, sizeof(struct ui_element));
    pair->owner = owner;
    pair->ownerWidth = ownerWidth;
    pair->size = size;
    pair->ownerHeight = ownerHeight;
    bottom->texture_id_pointer = &gGrad1TextureId;
    right->texture_id_pointer = &gGrad2TextureId;
    right->tileRows = 1;
    right->texture_count = 1;
    bottom->tileRows = 1;
    bottom->texture_count = 1;
    right->flags = 0x23;
    bottom->flags = 0x23;
    insertLookupEntry((struct UiLookupTable *)uiTable, bottom, layer);
    insertLookupEntry((struct UiLookupTable *)uiTable, right, layer);
}



void layoutDropShadowSprites(struct UiLookupTable *ownerTable, struct UiLookupTable *shadowTable, struct DropShadow *pair, f32 offset) {
    struct ui_element *bottom;
    struct ui_element *right;
    struct ui_element *owner;
    u8 alpha;
    u8 visible;
    u32 active;

    bottom = pair->bottom;
    right = pair->right;
    owner = pair->owner;
    bottom->width_scale = ((f32) pair->ownerWidth + pair->size) * 0.015625f;
    bottom->height_scale = pair->size * 0.125f * 1.25f;
    right->width_scale = pair->size * 0.125f;
    right->height_scale = ((f32) pair->ownerHeight + (pair->size * 0.0f * 0.5f)) * 0.015625f;
    bottom->width_scale *= owner->width_scale;
    right->width_scale *= owner->width_scale;
    bottom->height_scale *= owner->height_scale;
    right->height_scale *= owner->height_scale;
    bottom->xpos = owner->xpos + offset;
    bottom->ypos = owner->ypos + offset + ((f32) pair->ownerHeight * owner->height_scale);
    right->xpos = owner->xpos + offset + ((f32) pair->ownerWidth * owner->width_scale);
    right->ypos = owner->ypos + offset;
    alpha = owner->rgba.a;
    right->rgba.a = alpha;
    bottom->rgba.a = alpha;
    if (alpha) {
        active = getLookupEntryActive(ownerTable, (struct ui_element_mk2 *)owner);
    } else {
        active = 0;
    }
    visible = active;
    setLookupEntryActive(shadowTable, bottom, visible);
    setLookupEntryActive(shadowTable, right, visible);
}

INCLUDE_ASM("asm/nonmatchings/menu_overlay/format_text_elements", fake_func_800B47C4);

const u32 rodata_junk_1197D0[] = {
    0x4602003E,
    0x00000000,
    0x45000003,
};
