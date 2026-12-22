// Texture memory and material render-state cache. Texel data is converted to TMEM layout (parseImageFile) into an
// arena that grows up from gTextureArenaStart; RGBA5551 palettes (TLUTs) grow down from gTextureArenaEnd. Each
// loaded texture is a struct TextureDataSlot entry; gMaterialSlots map material ids to those slots.
// findOrCreateMaterial emits a material's load/render-state DL, cached per texture in MaterialPoolEntry nodes
// (gMaterialPool, aged out by tickTextureMaterialExpiry). Entry points: parseHmtMaterials /
// registerHmtTextureInTable (load), releaseMaterialSlot (free), findOrCreateMaterial (draw).
#include "common.h"

#include "compiler/gcc/memory.h"

#include "PR/os.h"
#include "PR/mbi.h"
#include "PR/sptask.h"
#include "PR/ultratypes.h"
#include "main/display_list_builder.h"
#include "main/video_scheduler.h"
#include "main/overlay_loading.h"
#include "main/main_heap.h"
#include "main/texture_loader.h"
#include "main/string_utils.h"

Gfx gMaterialCombineModes[512] = {
    { { 0xFC127E24, 0xFFFFFFFF } },
    { { 0xFC127E24, 0xFFFFF9FC } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC121824, 0xFF33FFFF } },
    { { 0xFC16FE04, 0x2FFCFFFF } },
    { { 0xFC16FE04, 0x2FFCF9FC } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169004, 0x2F10A3FF } },
    { { 0xFCFFFFFF, 0xFFFCFE7F } },
    { { 0xFCFFFFFF, 0xFFFCF87C } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF279 } },
    { { 0xFC16FFFF, 0x2FFCFE3F } },
    { { 0xFC16FFFF, 0x2FFCF838 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117E04, 0xFFFFFFFF } },
    { { 0xFC117E04, 0xFFFFF9F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111404, 0xFF13FFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117FFF, 0xFFFFFE3F } },
    { { 0xFC117FFF, 0xFFFFF838 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC127E24, 0xFFFFF3F9 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169004, 0x2FFCA3F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF279 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111404, 0xFFFFFFF8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC127FFF, 0xFFFFFE3F } },
    { { 0xFC127FFF, 0xFFFFF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1217FF, 0xFFFFFE38 } },
    { { 0xFC16FE04, 0x2FFCFFFF } },
    { { 0xFC16FE04, 0x2FFCF7FB } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169004, 0x2F0CA3FF } },
    { { 0xFCFFFFFF, 0xFFFCFE3F } },
    { { 0xFCFFFFFF, 0xFFFCF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF238 } },
    { { 0xFC16FFFF, 0x2FFCFE3F } },
    { { 0xFC16FFFF, 0x2FFCF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1227FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF438 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117E04, 0xFFFFFFFF } },
    { { 0xFC117E04, 0xFFFFF7F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111404, 0xFF0FFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117FFF, 0xFFFFFE3F } },
    { { 0xFC117FFF, 0xFFFFF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC127FFF, 0xFFFFF238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169004, 0x2FFCA3F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111404, 0xFFFFFFF8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC11FE23, 0xFFFFFFFF } },
    { { 0xFC11FE23, 0xFFFFF7FB } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC119623, 0xFF2FFFFF } },
    { { 0xFC16FE03, 0x2FFCFFFF } },
    { { 0xFC16FE03, 0x2FFCF7FB } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169003, 0x2F0CA3FF } },
    { { 0xFCFFFFFF, 0xFFFCFE7F } },
    { { 0xFCFFFFFF, 0xFFFCF67B } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF279 } },
    { { 0xFC16FFFF, 0x2FFCFE3F } },
    { { 0xFC16FFFF, 0x2FFCF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117E03, 0xFFFFFFFF } },
    { { 0xFC117E03, 0xFFFFF7F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111403, 0xFF0FFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117FFF, 0xFFFFFE3F } },
    { { 0xFC117FFF, 0xFFFFF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC11FE23, 0xFFFFF3F9 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169003, 0x2FFCA3F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF279 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111403, 0xFFFFFFF8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC11FFFF, 0xFFFFFE3F } },
    { { 0xFC11FFFF, 0xFFFFF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1197FF, 0xFFFFFE38 } },
    { { 0xFC16FE03, 0x2FFCFFFF } },
    { { 0xFC16FE03, 0x2FFCF7FB } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169003, 0x2F0CA3FF } },
    { { 0xFCFFFFFF, 0xFFFCFE3F } },
    { { 0xFCFFFFFF, 0xFFFCF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF238 } },
    { { 0xFC16FFFF, 0x2FFCFE3F } },
    { { 0xFC16FFFF, 0x2FFCF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC11A7FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF438 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117E03, 0xFFFFFFFF } },
    { { 0xFC117E03, 0xFFFFF7F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111403, 0xFF0FFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC117FFF, 0xFFFFFE3F } },
    { { 0xFC117FFF, 0xFFFFF638 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC11FFFF, 0xFFFFF238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC169003, 0x2FFCA3F8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFCF238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1691FF, 0x2FFCA238 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC111403, 0xFFFFFFF8 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFC1115FF, 0xFFFFFE38 } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
    { { 0xFCFFFFFF, 0xFFFFFFFF } },
};
u8 gMaterialCycleTypes[0x80] = {
    0x01, 0x01, 0x01, 0x01, 0x02, 0x02, 0x02, 0x02, 0x01, 0x01, 0x01, 0x01, 0x02, 0x02, 0x02, 0x02,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x01, 0x01, 0x01, 0x01, 0x02, 0x02, 0x02, 0x02,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

struct TexBytes4 {
    u8 b[4];
};

struct TextureDescriptor {
    u16 id;                  /* 0x00 */
    u8  ownsData;            /* 0x02 */
    u8  pad03;               /* 0x03 */
    u16 format;              /* 0x04 */
    struct TexBytes4 transColor; /* 0x06 */
    u8  pad0A[2];            /* 0x0A */
    u32 size;                /* 0x0C */
    u8 *data;                /* 0x10 */
}; // size 0x14

u8 *parseImageFile(u8 *, u16, u16, u16, u8, u8 *, void *);

u16 gTextureSlotCount;
u16 bass_pad0_1EE30;
struct MaterialPoolEntry   *gMaterialPool;
struct MaterialPoolEntry   *gMaterialPoolFreeList;
u16 **gTextureTluts;
struct MaterialPoolEntry  **gTextureMaterialLists;
u16 gTextureTlutSlotCount;
u16 bass_pad1_1EE30;
struct TextureDataSlot *gTextureDataSlots;

void initTextureLUTAndAllocBuffers(u16 textureSlots, u16 tlutSlots) {
    s32 i;

    gTextureTlutSlotCount = tlutSlots;
    gTextureSlotCount = textureSlots;
    gTextureDataSlots = rs_malloc(textureSlots * sizeof(struct TextureDataSlot), 0U);
    gTextureTluts = rs_malloc(gTextureTlutSlotCount * sizeof(u16*), 0U);
    gTextureMaterialLists = rs_malloc(gTextureSlotCount * sizeof(struct MaterialPoolEntry*), 0U);
    for (i = 0; i < gTextureSlotCount; i++) {
        gTextureDataSlots[i].format = 0;
    }
    for (i = 0; i < gTextureTlutSlotCount; i++) {
        gTextureTluts[i] = NULL;
    }
    gTextureArenaNext = gTextureArenaStart;
    gTlutArenaLow = gTextureArenaEnd;
    rs64_gfx_clear_texture_tags();
}

void destroyTextureLUTs(void) {
    rs_free(gTextureDataSlots);
    rs_free(gTextureTluts);
}

u16 *packTlutEntriesRgba5551(u16 *dst, u16 flags, u8 *src, s16 count, u8 *trans) {
    s16 i;
    u8 r, g, b;

    if (flags & 0x8000) {
        for (i = 0; i < count; i++, dst++, src += 4) {
            if (src[3] != 0) {
                *dst = GPACK_RGBA5551(src[0], src[1], src[2], 1);
            } else {
                *dst = GPACK_RGBA5551(src[0], src[1], src[2], 0);
            }
        }
    } else if (flags & 0x4000) {
        r = trans[0];
        g = trans[1];
        b = trans[2];
        for (i = 0; i < count; i++, dst++, src += 3) {
            if (r != src[0] || g != src[1] || b != src[2]) {
                *dst = GPACK_RGBA5551(src[0], src[1], src[2], 1);
            } else {
                *dst = GPACK_RGBA5551(src[0], src[1], src[2], 0);
            }
        }
    } else {
        for (i = 0; i < count; i++, dst++, src += 3) {
            *dst = GPACK_RGBA5551(src[0], src[1], src[2], 1);
        }
    }
#ifdef TARGET_NATIVE
    if (count > 0) {
        rs64_swap16(dst - count, (unsigned long)count);
    }
#endif
    return dst;
}

inline u16 allocTextureTlutBlock(u16 slot, u8 *src, u16 flags, u8 *trans) {
    u16 size;

    switch (flags & 0xF) {
        case 0:
            size = 0x10;
            break;
        case 1:
            size = 0x100;
            break;
        default:
            return 0xFFFF;
    }
    if ((uintptr_t)src < 0x10000) {
        return (u32)(uintptr_t)src;
    }
    if (slot == 0xFFFF) {
        for (slot = 0; slot < gTextureTlutSlotCount; slot++) {
            if (gTextureTluts[slot] == NULL) {
                break;
            }
        }
        if (slot == gTextureTlutSlotCount) {
            return 0xFFFF;
        }
        gTlutArenaLow -= size * 2;
        gTextureTluts[slot] = (u16 *)gTlutArenaLow;
        packTlutEntriesRgba5551((u16 *)gTlutArenaLow, flags, src, size, trans);
    } else {
        packTlutEntriesRgba5551(gTextureTluts[slot], flags, src, size, trans);
    }
    return slot;
}

void freeTextureTlutBlock(u16 tlutSlot, u16 format) {
    u32 size;
    u16 *base;
    u32 *src;
    u32 *dst;
    u16 i;

    size = 0x100;
    if ((format & 0x3F) == 1) {
        size = 0x10;
    }
    base = gTextureTluts[tlutSlot];
    src = (u32 *)base;
    dst = (u32 *)(base + size);
    while ((u8 *)src != gTlutArenaLow) {
        src--;
        dst--;
        *dst = *src;
    }
    gTextureTluts[tlutSlot] = NULL;
    gTlutArenaLow += size * 2;
    for (i = 0; i < gTextureTlutSlotCount; i++) {
        if (gTextureTluts[i] != NULL && gTextureTluts[i] < base) {
            gTextureTluts[i] += size;
        }
    }
}

void freeTextureDataSlot(u16 slot) {
    u8 *data;
    u8 *end;
    u8 *dst;
    s32 n;
    s32 i;
    u16 tlut;

    unlinkTextureMaterialList(slot);
    end = gTextureDataSlots[slot].texture_data + gTextureDataSlots[slot].texture_size;
    data = gTextureDataSlots[slot].texture_data;
    rs64_gfx_on_texture_arena_free((u32)(uintptr_t)data, gTextureDataSlots[slot].texture_size,
                                   (u32)(uintptr_t)gTextureArenaNext);
    n = gTextureArenaNext - end;
    gTextureDataSlots[slot].format = 0;
    if (n != 0) {
        dst = data;
        i = n;
        while (i > 0) {
            *(u32 *)dst = *(u32 *)end;
            end += 4;
            dst += 4;
            i -= 4;
        }
    }
    gTextureArenaNext = gTextureDataSlots[slot].texture_data + n;
    for (i = 0; i < gTextureSlotCount; i++) {
        if (gTextureDataSlots[i].format != 0 && gTextureDataSlots[i].texture_data > gTextureDataSlots[slot].texture_data) {
            gTextureDataSlots[i].texture_data -= gTextureDataSlots[slot].texture_size;
        }
    }
    tlut = gTextureDataSlots[slot].tlutSlot;
    if (tlut != 0xFFFF) {
        for (i = 0; i < gTextureSlotCount; i++) {
            if (gTextureDataSlots[i].format != 0 && gTextureDataSlots[i].tlutSlot == tlut) {
                return;
            }
        }
        /* Original game bug, kept to match: i == gTextureSlotCount here, so this reads one entry past the
         * table (the table holds exactly that many entries). */
        freeTextureTlutBlock(tlut, gTextureDataSlots[i].format);
    }
}

/*
 * textureFormatToImageType / imageTypeToTextureFormat leave ret unset for a type the switch does not list, as the
 * original does (it ORs the flags into whatever $v1 held on entry; initialising ret adds an instruction).
 * Not reached with game data: the size decoder's only input is an HMT texture's flags_type, whose type nibble
 * is 0-5 (docs/image_files), all listed; its output (1-6 plus flag bits) is the format decoder's only input.
 */
u16 textureFormatToImageType(u16 format) {
    u32 ret UB_INIT(0);
    switch (format & 0x3F) {
        case 1:
            ret = 0;
            break;
        case 2:
            ret = 1;
            break;
        case 3:
            ret = 2;
            break;
        case 4:
            ret = 3;
            break;
        case 5:
            ret = 4;
            break;
        case 6:
            ret = 5;
            break;
    }
    if (format & 0x8000) {
        ret |= 0x8000;
    }
    if (format & 0x4000) {
        ret |= 0x4000;
    }
    if (format & 0x2000) {
        ret |= 0x2000;
    }
    if (format & 0x1000) {
        ret |= 0x1000;
    }
    if (format & 0x800) {
        ret |= 0x800;
    }
    if (format & 0x400) {
        ret |= 0x400;
    }
    if (format & 0x200) {
        ret |= 0x200;
    }
    if (format & 0x100) {
        ret |= 0x100;
    }
    if (format & 0x80) {
        ret |= 0x80;
    }
    if (format & 0x40) {
        ret |= 0x40;
    }
    return ret;
}

u16 imageTypeToTextureFormat(u16 format) {
    u32 ret UB_INIT(0);
    switch (format & 0xF) {
        case 4:
            ret = 5;
            break;
        case 0:
            ret = 1;
            break;
        case 5:
            ret = 6;
            break;
        case 1:
            ret = 2;
            break;
        case 2:
            ret = 3;
            break;
        case 3:
            ret = 4;
            break;
    }
    if (format & 0x8000) {
        ret |= 0x8000;
    }
    if (format & 0x4000) {
        ret |= 0x4000;
    }
    if (format & 0x2000) {
        ret |= 0x2000;
    }
    if (format & 0x1000) {
        ret |= 0x1000;
    }
    if (format & 0x800) {
        ret |= 0x800;
    }
    if (format & 0x400) {
        ret |= 0x400;
    }
    if (format & 0x200) {
        ret |= 0x200;
    }
    if (format & 0x100) {
        ret |= 0x100;
    }
    if (format & 0x80) {
        ret |= 0x80;
    }
    if (format & 0x40) {
        ret |= 0x40;
    }
    return ret;
}

u8 *swizzleTextureRowsToTmem(u8 *dst, u8 *src, u32 width, u32 stride, u32 height);

/*
 * Copies every mip level of an image into TMEM layout at dst and returns the end. pixels is an array of
 * per-level source pointers, trans the transparent key colour. Each row is padded to the level's stride, and
 * odd rows get the TMEM odd-row word swap (x ^ swap). Matching notes: swap is a row-block local (u8 in the
 * 4-bit copy), the 16-bit loops advance src in the for increment, and alpha is its own variable so that
 * px | alpha is not folded into a branch.
 */
static inline void rs64_tex_put16(u8 *p, u32 v) {
    p[0] = (u8)(v >> 8);
    p[1] = (u8)v;
}

u8 *parseImageFile(u8 *dst, u16 fmt, u16 w, u16 h, u8 levels, u8 *pixels, void *trans) {
    u16 stride;
    s32 lvl;
    s32 y;
    s32 x;
    u8 *src;
    u8 v;
    s32 alpha;
    u8 key;
    u16 key16;
    u16 px UB_INIT(0);
    u8 k0, k1, k2;

    switch (fmt & 0xF) {
        case 4:
            if (fmt & 0x8000) {
                stride = (w + 7) & ~7;
                for (lvl = 0; lvl < levels; lvl++) {
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 2;
                        for (x = 0; x < w; x++) {
                            dst[x ^ swap] = *src++;
                        }
                        for (; x < stride; x++) {
                            dst[x ^ swap] = 0;
                        }
                        dst += stride;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 7) & ~7;
                }
            } else if (fmt & 0x4000) {
                stride = (w + 7) & ~7;
                for (lvl = 0; lvl < levels; lvl++) {
                    key = ((u8 *)trans)[0] & 0xF0;
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 2;
                        for (x = 0; x < w; x++) {
                            if (x & 1) {
                                v = (*src++ & 0xF) << 4;
                            } else {
                                v = *src & 0xF0;
                            }
                            dst[x ^ swap] = v | ((v != key) ? 0xF : 0);
                        }
                        for (; x < stride; x++) {
                            dst[x ^ swap] = 0;
                        }
                        dst += stride;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 7) & ~7;
                }
            } else {
                stride = (w + 15) & ~15;
                for (lvl = 0; lvl < levels; lvl++) {
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        u8 swap = (y & 1) << 2;
                        for (x = 0; x < (w + 1) >> 1; x++) {
                            dst[x ^ swap] = *src++;
                        }
                        for (; x < stride >> 1; x++) {
                            dst[x ^ swap] = 0;
                        }
                        dst += stride >> 1;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 15) & ~15;
                }
            }
            break;
        case 0:
            stride = (w + 15) & ~15;
            if (((u32)dst & 7) == 0) {
                for (lvl = 0; lvl < levels; lvl++) {
                    dst = swizzleTextureRowsToTmem(dst, ((u8 **)pixels)[lvl], w, stride, h);
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 15) & ~15;
                }
            } else {
                for (lvl = 0; lvl < levels; lvl++) {
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 2;
                        for (x = 0; x < (w + 1) >> 1; x++) {
                            dst[x ^ swap] = *src++;
                        }
                        for (; x < stride >> 1; x++) {
                            dst[x ^ swap] = 0;
                        }
                        dst += stride >> 1;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 15) & ~15;
                }
            }
            break;
        case 5:
            if (fmt & 0x8000) {
                stride = (w + 3) & ~3;
                for (lvl = 0; lvl < levels; lvl++) {
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++) {
                            dst[((x ^ swap) << 1)] = *src++;
                            dst[((x ^ swap) << 1) + 1] = *src++;
                        }
                        for (; x < stride; x++) {
                            *(u16 *)&dst[((x ^ swap) << 1)] = 0;
                        }
                        dst += stride * 2;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 3) & ~3;
                }
            } else if (fmt & 0x4000) {
                stride = (w + 3) & ~3;
                key = ((u8 *)trans)[0];
                for (lvl = 0; lvl < levels; lvl++) {
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++) {
                            dst[((x ^ swap) << 1)] = *src;
                            dst[((x ^ swap) << 1) + 1] = -(key != *src);
                            src++;
                        }
                        for (; x < stride; x++) {
                            *(u16 *)&dst[((x ^ swap) << 1)] = 0;
                        }
                        dst += stride * 2;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 3) & ~3;
                }
            } else {
                stride = (w + 7) & ~7;
                for (lvl = 0; lvl < levels; lvl++) {
                    src = ((u8 **)pixels)[lvl];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 2;
                        for (x = 0; x < w; x++) {
                            dst[x ^ swap] = *src++;
                        }
                        for (; x < stride; x++) {
                            dst[x ^ swap] = 0;
                        }
                        dst += stride;
                    }
                    w >>= 1;
                    h >>= 1;
                    stride = ((stride >> 1) + 7) & ~7;
                }
            }
            break;
        case 1:
            stride = (w + 7) & ~7;
            for (lvl = 0; lvl < levels; lvl++) {
                src = ((u8 **)pixels)[lvl];
                for (y = 0; y < h; y++) {
                    s32 swap = (y & 1) << 2;
                    for (x = 0; x < w; x++) {
                        dst[x ^ swap] = *src++;
                    }
                    for (; x < stride; x++) {
                        dst[x ^ swap] = 0;
                    }
                    dst += stride;
                }
                w >>= 1;
                h >>= 1;
                stride = ((stride >> 1) + 7) & ~7;
            }
            break;
        case 2:
            stride = (w + 3) & ~3;
            for (lvl = 0; lvl < levels; lvl++) {
                src = ((u8 **)pixels)[lvl];
                if (fmt & 0x8000) {
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++, src += 2) {
                            px = (src[0] >> 7) | ((src[0] << 9) | (src[1] << 1));
                            rs64_tex_put16(&dst[((x ^ swap) << 1)], px);
                        }
                        for (; x < stride; x++) {
                            rs64_tex_put16(&dst[((x ^ swap) << 1)], px);
                        }
                        dst += stride * 2;
                    }
                } else if (fmt & 0x4000) {
                    key16 = GPACK_RGBA5551(((u8 *)trans)[0], ((u8 *)trans)[1], ((u8 *)trans)[2], 0);
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++, src += 2) {
                            px = (src[0] << 9) | (src[1] << 1);
                            alpha = px != key16;
                            rs64_tex_put16(&dst[((x ^ swap) << 1)], px | alpha);
                        }
                        px = (px != key16) ? px | 1 : px;
                        for (; x < stride; x++) {
                            rs64_tex_put16(&dst[((x ^ swap) << 1)], px);
                        }
                        dst += stride * 2;
                    }
                } else {
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++, src += 2) {
                            px = (src[0] << 9) | (src[1] << 1) | 1;
                            rs64_tex_put16(&dst[((x ^ swap) << 1)], px);
                        }
                        for (; x < stride; x++) {
                            rs64_tex_put16(&dst[((x ^ swap) << 1)], px);
                        }
                        dst += stride * 2;
                    }
                }
                w >>= 1;
                h >>= 1;
                stride = ((stride >> 1) + 3) & ~3;
            }
            break;
        case 3:
            stride = (w + 3) & ~3;
            for (lvl = 0; lvl < levels; lvl++) {
                src = ((u8 **)pixels)[lvl];
                if (fmt & 0x8000) {
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++) {
                            dst[((x ^ swap) << 2)] = *src++;
                            dst[((x ^ swap) << 2) + 1] = *src++;
                            dst[((x ^ swap) << 2) + 2] = *src++;
                            dst[((x ^ swap) << 2) + 3] = *src++;
                        }
                        for (; x < stride; x++) {
                            *(u32 *)&dst[((x ^ swap) << 2)] = 0;
                        }
                        dst += stride * 4;
                    }
                } else if (fmt & 0x4000) {
                    k0 = ((u8 *)trans)[0];
                    k1 = ((u8 *)trans)[1];
                    k2 = ((u8 *)trans)[2];
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++) {
                            dst[((x ^ swap) << 2)] = *src++;
                            dst[((x ^ swap) << 2) + 1] = *src++;
                            dst[((x ^ swap) << 2) + 2] = *src++;
                            /* the original compares the key with the next pixel's bytes */
                            dst[((x ^ swap) << 2) + 3] = (src[0] != k0 || src[1] != k1 || src[2] != k2) ? 0xFF : 0;
                        }
                        for (; x < stride; x++) {
                            *(u32 *)&dst[((x ^ swap) << 2)] = 0;
                        }
                        dst += stride * 4;
                    }
                } else {
                    for (y = 0; y < h; y++) {
                        s32 swap = (y & 1) << 1;
                        for (x = 0; x < w; x++) {
                            dst[((x ^ swap) << 2)] = *src++;
                            dst[((x ^ swap) << 2) + 1] = *src++;
                            dst[((x ^ swap) << 2) + 2] = *src++;
                            dst[((x ^ swap) << 2) + 3] = 0xFF;
                        }
                        for (; x < stride; x++) {
                            *(u32 *)&dst[((x ^ swap) << 2)] = 0xFF;
                        }
                        dst += stride * 4;
                    }
                }
                w >>= 1;
                h >>= 1;
                stride = ((stride >> 1) + 3) & ~3;
            }
            break;
    }
    return dst;
}

u16 loadTextureToMemory(void *pixels, void *plte, u16 width, u16 height, u16 fmt, u8 levels, u8 lod, u16 slot,
                        struct rgba *trans, char *name) {
    u8 *dst;
    s32 i;
    u8 *next;

    if (slot == 0xFFFF) {
        for (i = 0; i < gTextureSlotCount; i++) {
            if (gTextureDataSlots[i].format != 0 &&
                rs_strncmp(gTextureDataSlots[i].texture_name, name, 16) == 0) {
                rs64_gfx_set_pending_asset_key(NULL);
                return i;
            }
        }
        for (i = 0; i < gTextureSlotCount; i++) {
            if (gTextureDataSlots[i].format == 0) {
                break;
            }
        }
        dst = gTextureArenaNext;
    } else {
        i = slot;
        dst = gTextureDataSlots[slot].texture_data;
    }
    if (i != gTextureSlotCount) {
    rs_strncpy(gTextureDataSlots[i].texture_name, name, 16);
    gTextureDataSlots[i].levels = levels;
    gTextureDataSlots[i].format = imageTypeToTextureFormat(fmt);
    gTextureDataSlots[i].width = width;
    gTextureDataSlots[i].height = height;
    gTextureDataSlots[i].texture_data = dst;
    gTextureDataSlots[i].subImageShift = lod;
    if (trans != NULL) {
        *(struct TexBytes4 *)&gTextureDataSlots[i].transColor = *(struct TexBytes4 *)trans;
    }
    next = parseImageFile(dst, fmt, width, height, levels, pixels, trans);
    if (fmt & 0x800) {
        next = parseImageFile(next, 4, width >> lod, height >> lod, 1, (u8 *)pixels + sizeof(void *), NULL);
    } else if (fmt & 0x400) {
        next = parseImageFile(next, 5, width >> lod, height >> lod, 1, (u8 *)pixels + sizeof(void *), NULL);
    }
    dst = (u8 *)(((u32)next + 15) & ~15);
    if (fmt & 0x20) {
        switch (fmt & 0xF) {
            case 0:
                dst += 0x20;
                break;
            case 1:
                dst += 0x200;
                break;
        }
    }
    gTextureDataSlots[i].texture_size = dst - gTextureDataSlots[i].texture_data;
    if (slot == 0xFFFF) {
        gTextureArenaNext = dst;
        gTextureDataSlots[i].tlutSlot = allocTextureTlutBlock(0xFFFF, plte, fmt, (u8 *)trans);
    } else {
        allocTextureTlutBlock(gTextureDataSlots[i].tlutSlot, plte, fmt, (u8 *)trans);
    }
    rs64_gfx_commit_pending_asset_tag((u32)(uintptr_t)gTextureDataSlots[i].texture_data, width, height);
    return i;
    }
    rs64_gfx_set_pending_asset_key(NULL);
    return 0xFFFF;
}

extern Gfx *gDLChunkEnd;
extern u8 gAlphaCompareOn;
extern u8 gCurMaterialRenderMode;

#define CHECK_DL_SPACE(g)                   \
    if ((g) >= gDLChunkEnd) {       \
        gSPLine3D((g), 0, 0, 0);            \
        (g) = allocateDisplayListBuffer();  \
    }

/* gDPLoadBlock with the lrs clamp written as x > max ? max : x (the gbi.h MIN compares the other way) */
#define LOAD_BLOCK(pkt, lrs)                                                                  \
    {                                                                                         \
        Gfx *_g = (Gfx *)(pkt);                                                               \
        s32 _l;                                                                               \
        _g->words.w0 = _SHIFTL(G_LOADBLOCK, 24, 8);                                           \
        _l = (lrs);                                                                           \
        if (_l > G_TX_LDBLK_MAX_TXL) {                                                        \
            _l = G_TX_LDBLK_MAX_TXL;                                                          \
        }                                                                                     \
        _g->words.w1 = _SHIFTL(G_TX_LOADTILE, 24, 3) | _SHIFTL(_l, 12, 12);                   \
    }

Gfx *loadTextureTile(Gfx *gfx, struct TextureDataSlot *tex, u8 lod, u8 first, u8 loadTlut, u16 *tmemp,
                     u8 **datap) {
    u16 w;
    u16 tmem;
    u8 *data;
    u8 cms;
    s32 masks;
    s32 maskt;
    s32 cmt;
    u32 tile;
    u16 stride;
    u16 h;

    data = *datap;
    tmem = *tmemp;
    if (tex->format & 0x200) {
        tile = (tex->width >> lod) - 1;
        masks = 0;
        while (tile != 0) {
            tile >>= 1;
            masks++;
        }
        cms = (tex->format >> 7) & 1;
    } else {
        cms = 0;
        masks = 0;
    }
    cmt = 0;
    if (tex->format & 0x100) {
        tile = (tex->height >> lod) - 1;
        maskt = 0;
        while (tile != 0) {
            tile >>= 1;
            maskt++;
        }
        cmt = (tex->format >> 6) & 1;
    } else {
        maskt = 0;
    }
    if (first != 0) {
        if (tex->format & 0x800) {
            goto fmt5;
        }
        if (tex->format & 0x400) {
            goto fmt6;
        }
    }
    switch (tex->format & 0x3F) {
        case 1:
            if (loadTlut) {
                CHECK_DL_SPACE(gfx);
                gDPLoadSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureImage(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, gTextureTluts[tex->tlutSlot]);
                CHECK_DL_SPACE(gfx);
                gDPTileSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, 0, 0, 0, 0x1F0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
                CHECK_DL_SPACE(gfx);
                gDPLoadTLUTCmd(gfx++, G_TX_LOADTILE, 15);
                CHECK_DL_SPACE(gfx);
                gDPPipeSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureLUT(gfx++, G_TT_RGBA16);
            }
            stride = ((tex->width >> lod) + 15) & ~15;
            h = tex->height >> lod;
            w = tex->width >> lod;
            for (tile = first; tile < tex->levels + first; tile++) {
                s32 size;
                CHECK_DL_SPACE(gfx);
                gDPLoadSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureImage(gfx++, G_IM_FMT_CI, G_IM_SIZ_16b, 1, data);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_CI, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                           G_TX_CLAMP, 0, 0);
                CHECK_DL_SPACE(gfx);
                size = stride * h;
                LOAD_BLOCK(gfx++, (size >> 2) - 1);
                CHECK_DL_SPACE(gfx);
                gDPPipeSync(gfx++);
                CHECK_DL_SPACE(gfx);
                /* the u8 casts add RTL that keeps loop.c from hoisting the cms term out of this loop only */
                gDPSetTile(gfx++, G_IM_FMT_CI, G_IM_SIZ_4b, stride >> 4, tmem, tile, 15, (u8)cmt, (u8)maskt, lod, cms,
                           (u8)masks, lod);
                CHECK_DL_SPACE(gfx);
                gDPSetTileSize(gfx++, tile, 0, 0, (w - 1) << 2, (h - 1) << 2);
                data += size >> 1;
                tmem += size >> 4;
                stride = ((stride >> 1) + 15) & ~15;
                w >>= 1;
                h >>= 1;
                masks--;
                maskt--;
                lod++;
            }
            break;
        case 5:
        fmt5:
            h = tex->height >> lod;
            if (tex->format & 0xC000) {
                stride = ((tex->width >> lod) + 7) & ~7;
                for (tile = first; tile < tex->levels + first; tile++) {
                    s32 size;
                    CHECK_DL_SPACE(gfx);
                    gDPLoadSync(gfx++);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_IA, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                               G_TX_CLAMP, 0, 0);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTextureImage(gfx++, G_IM_FMT_IA, G_IM_SIZ_16b, 1, data);
                    CHECK_DL_SPACE(gfx);
                    size = stride * h;
                    LOAD_BLOCK(gfx++, (size >> 1) - 1);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_IA, G_IM_SIZ_8b, stride >> 3, tmem, tile, 0, cmt, maskt, lod, cms,
                               masks, lod);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                    data += size;
                    tmem += size >> 3;
                    stride = ((stride >> 1) + 7) & ~7;
                    h >>= 1;
                    masks--;
                    maskt--;
                    lod++;
                }
            } else {
                stride = ((tex->width >> lod) + 15) & ~15;
                for (tile = first; tile < tex->levels + first; tile++) {
                    s32 size;
                    CHECK_DL_SPACE(gfx);
                    gDPLoadSync(gfx++);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTextureImage(gfx++, G_IM_FMT_I, G_IM_SIZ_16b, 1, data);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_I, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                               G_TX_CLAMP, 0, 0);
                    CHECK_DL_SPACE(gfx);
                    size = stride * h;
                    LOAD_BLOCK(gfx++, (size >> 2) - 1);
                    CHECK_DL_SPACE(gfx);
                    gDPPipeSync(gfx++);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_I, G_IM_SIZ_4b, stride >> 4, tmem, tile, 0, cmt, maskt, lod, cms,
                               masks, lod);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                    data += size >> 1;
                    tmem += size >> 4;
                    stride = ((stride >> 1) + 15) & ~15;
                    h >>= 1;
                    masks--;
                    maskt--;
                    lod++;
                }
            }
            if (loadTlut) {
                CHECK_DL_SPACE(gfx);
                gDPSetTextureLUT(gfx++, G_TT_NONE);
            }
            break;
        case 2:
            if (loadTlut) {
                CHECK_DL_SPACE(gfx);
                gDPLoadSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureImage(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, gTextureTluts[tex->tlutSlot]);
                CHECK_DL_SPACE(gfx);
                gDPTileSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, 0, 0, 0, 0x100, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
                CHECK_DL_SPACE(gfx);
                gDPLoadTLUTCmd(gfx++, G_TX_LOADTILE, 255);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureLUT(gfx++, G_TT_RGBA16);
            }
            stride = ((tex->width >> lod) + 7) & ~7;
            h = tex->height >> lod;
            for (tile = first; tile < tex->levels + first; tile++) {
                s32 size;
                CHECK_DL_SPACE(gfx);
                gDPLoadSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_CI, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                           G_TX_CLAMP, 0, 0);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureImage(gfx++, G_IM_FMT_CI, G_IM_SIZ_16b, 1, data);
                CHECK_DL_SPACE(gfx);
                size = stride * h;
                LOAD_BLOCK(gfx++, (size >> 1) - 1);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_CI, G_IM_SIZ_8b, stride >> 3, tmem, tile, 0, cmt, maskt, lod, cms,
                           masks, lod);
                CHECK_DL_SPACE(gfx);
                gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                data += size;
                tmem += size >> 3;
                stride = ((stride >> 1) + 7) & ~7;
                h >>= 1;
                masks--;
                maskt--;
                lod++;
            }
            break;
        case 6:
        fmt6:
            h = tex->height >> lod;
            if (tex->format & 0xC000) {
                stride = ((tex->width >> lod) + 3) & ~3;
                for (tile = first; tile < tex->levels + first; tile++) {
                    s32 size;
                    CHECK_DL_SPACE(gfx);
                    gDPLoadSync(gfx++);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_IA, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                               G_TX_CLAMP, 0, 0);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTextureImage(gfx++, G_IM_FMT_IA, G_IM_SIZ_16b, 1, data);
                    CHECK_DL_SPACE(gfx);
                    size = stride * h;
                    LOAD_BLOCK(gfx++, size - 1);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_IA, G_IM_SIZ_16b, stride >> 2, tmem, tile, 0, cmt, maskt, lod, cms,
                               masks, lod);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                    data += size << 1;
                    tmem += size >> 2;
                    stride = ((stride >> 1) + 3) & ~3;
                    h >>= 1;
                    masks--;
                    maskt--;
                    // original game bug, kept to match: no lod++ here, so every mip level after the first
                    // gets the first level's shift values in its SetTile

                }
            } else {
                stride = ((tex->width >> lod) + 7) & ~7;
                for (tile = first; tile < tex->levels + first; tile++) {
                    s32 size;
                    CHECK_DL_SPACE(gfx);
                    gDPLoadSync(gfx++);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_I, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                               G_TX_CLAMP, 0, 0);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTextureImage(gfx++, G_IM_FMT_I, G_IM_SIZ_16b, 1, data);
                    CHECK_DL_SPACE(gfx);
                    size = stride * h;
                    LOAD_BLOCK(gfx++, (size >> 1) - 1);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTile(gfx++, G_IM_FMT_I, G_IM_SIZ_8b, stride >> 3, tmem, tile, 0, cmt, maskt, lod, cms,
                               masks, lod);
                    CHECK_DL_SPACE(gfx);
                    gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                    data += size;
                    tmem += size >> 3;
                    stride = ((stride >> 1) + 7) & ~7;
                    h >>= 1;
                    masks--;
                    maskt--;
                    lod++;
                }
            }
            if (loadTlut) {
                CHECK_DL_SPACE(gfx);
                gDPSetTextureLUT(gfx++, G_TT_NONE);
            }
            break;
        case 3:
            stride = ((tex->width >> lod) + 3) & ~3;
            h = tex->height >> lod;
            for (tile = first; tile < tex->levels + first; tile++) {
                s32 size;
                CHECK_DL_SPACE(gfx);
                gDPLoadSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                           G_TX_CLAMP, 0, 0);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureImage(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, data);
                CHECK_DL_SPACE(gfx);
                size = stride * h;
                LOAD_BLOCK(gfx++, size - 1);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_16b, stride >> 2, tmem, tile, 0, cmt, maskt, lod, cms,
                           masks, lod);
                CHECK_DL_SPACE(gfx);
                gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                data += size << 1;
                tmem += size >> 2;
                stride = ((stride >> 1) + 3) & ~3;
                h >>= 1;
                masks--;
                maskt--;
                lod++;
            }
            if (loadTlut) {
                CHECK_DL_SPACE(gfx);
                gDPSetTextureLUT(gfx++, G_TT_NONE);
            }
            break;
        case 4:
            stride = ((tex->width >> lod) + 3) & ~3;
            h = tex->height >> lod;
            for (tile = first; tile < tex->levels + first; tile++) {
                s32 size;
                CHECK_DL_SPACE(gfx);
                gDPLoadSync(gfx++);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_32b, 0, tmem, G_TX_LOADTILE, 0, G_TX_CLAMP, 0, 0,
                           G_TX_CLAMP, 0, 0);
                CHECK_DL_SPACE(gfx);
                gDPSetTextureImage(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_32b, 1, data);
                CHECK_DL_SPACE(gfx);
                size = stride * h;
                LOAD_BLOCK(gfx++, size - 1);
                CHECK_DL_SPACE(gfx);
                gDPSetTile(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_32b, stride >> 2, tmem, tile, 0, cmt, maskt, lod, cms,
                           masks, lod);
                CHECK_DL_SPACE(gfx);
                gDPSetTileSize(gfx++, tile, 0, 0, (stride - 1) << 2, (h - 1) << 2);
                data += size << 1;
                tmem += size >> 2;
                stride = ((stride >> 1) + 3) & ~3;
                h >>= 1;
                masks--;
                maskt--;
                lod++;
            }
            if (loadTlut) {
                CHECK_DL_SPACE(gfx);
                gDPSetTextureLUT(gfx++, G_TT_NONE);
            }
            break;
    }
    *tmemp = tmem;
    *datap = data;
    return gfx;
}

Gfx *emitMaterialRenderStateDL(Gfx *gfx, u16 idx, u32 key, u8 *out) {
    struct TextureDataSlot *tex;
    u32 mode;
    u16 tmem;
    u8 *data;
    u8 rm;

    tex = &gTextureDataSlots[idx];
    tmem = 0;
    data = tex->texture_data;
    gfx = loadTextureTile(gfx, tex, 0, 0, 1, &tmem, &data);
    if (tex->format & 0x1C00) {
        gfx = loadTextureTile(gfx, tex, tex->subImageShift, 1, 0, &tmem, &data);
    }
    CHECK_DL_SPACE(gfx);
    if (tex->levels >= 2) {
        gDPSetTextureLOD(gfx++, G_TL_LOD);
        mode = 4;
    } else {
        gDPSetTextureLOD(gfx++, G_TL_TILE);
        mode = 0;
    }
    if (key & 1) {
        mode |= 1;
    }
    if (tex->format & 0xA000) {
        mode |= 2;
    }
    if (tex->format & 0xC00) {
        mode |= 0x12;
    }
    if (key & 2) {
        mode |= 8;
    }
    if (key & 4) {
        mode |= 0x100;
    }
    CHECK_DL_SPACE(gfx);
    if (tex->format & 0x4000) {
        gDPSetAlphaCompare(gfx++, G_AC_THRESHOLD);
        gAlphaCompareOn = 1;
        mode |= 0x40;
    } else {
        gDPSetAlphaCompare(gfx++, G_AC_NONE);
        gAlphaCompareOn = 0;
    }
    *out = rm = gMaterialCycleTypes[mode & 0x7F];
    if (gCurMaterialRenderMode & 0x80) {
        mode |= 0x80;
    } else {
        gCurMaterialRenderMode = rm;
        if ((rm & 0x7F) != 2) {
            if (tex->format & 0x1C00) {
                mode |= 0x80;
                gCurMaterialRenderMode = 2;
                *out = 2;
            }
        } else {
            mode |= 0x80;
        }
    }
    CHECK_DL_SPACE(gfx);
    *gfx++ = gMaterialCombineModes[(u16)mode];
    CHECK_DL_SPACE(gfx);
    gSPTexture(gfx++, 0, 0, tex->levels - 1, 0, G_ON);
    if (gfx + 2 >= gDLChunkEnd) {
        gSPLine3D(gfx, 0, 0, 0);
        gfx = allocateDisplayListBuffer();
    }
    gfx->words.w0 = 0x03820000;
    gfx->words.w1 = 0;
    ((u32 *)gfx)[2] = ((((u32)((tex->width - 1) << 9)) >> 16) << 16) | (((u32)((tex->height - 1) << 9)) >> 16);
    ((u32 *)gfx)[3] = ((((u32)((tex->width - 1) << 9)) >> 16) << 16) | (((u32)((tex->height - 1) << 9)) >> 16);
    ((u32 *)gfx)[4] = (((tex->width - 1) << 9) << 16) | (((tex->height - 1) << 9) & 0xFFFF);
    ((u32 *)gfx)[5] = (((tex->width - 1) << 9) << 16) | (((tex->height - 1) << 9) & 0xFFFF);
    return gfx + 3;
}

void resetMaterialPool(void) {
    u32 i;

    for (i = 0; i < gTextureSlotCount; i++) {
        gTextureMaterialLists[i] = NULL;
    }

    gMaterialPoolFreeList = gMaterialPool;
    gMaterialPool[0].prev = NULL;
    for (i = 1; i < 0x200; i++) {
        gMaterialPool[i - 1].next = &gMaterialPool[i];
        gMaterialPool[i].prev = &gMaterialPool[i - 1];
    }
    gMaterialPool[i - 1].next = NULL;
}

u8 buildMaterialFreeList(void) {
    u32 i;

    for (i = 0; i < gTextureSlotCount; i++) {
        gTextureMaterialLists[i] = NULL;
    }

    gMaterialPoolFreeList = gMaterialPool;
    gMaterialPool[0].prev = NULL;
    for (i = 1; i < 0x200; i++) {
        gMaterialPool[i - 1].next = &gMaterialPool[i];
        gMaterialPool[i].prev = &gMaterialPool[i - 1];
    }
    gMaterialPool[i - 1].next = NULL;
    return 1;
}

s32 createMaterialPool(void) {
    gMaterialPool = rs_malloc(sizeof(struct MaterialPoolEntry) * 0x200, 0x80U);
    if (gMaterialPool != NULL) {
        return buildMaterialFreeList();
    } else {
        return 0;
    }
}

s32 unlinkTextureMaterialList(u16 slot) {
    struct MaterialPoolEntry *next;
    struct MaterialPoolEntry *node;

    node = gTextureMaterialLists[slot];
    while (node != NULL) {
        next = node->next;
        heapFreeListInsert(node->dl);
        if (node->prev != NULL) {
            node->prev->next = node->next;
        } else {
            gTextureMaterialLists[slot] = node->next;
        }
        if (node->next != NULL) {
            node->next->prev = node->prev;
        }
        node->next = gMaterialPoolFreeList;
        if (gMaterialPoolFreeList != NULL) {
            gMaterialPoolFreeList->prev = node;
        }
        node->prev = NULL;
        gMaterialPoolFreeList = node;
        node = next;
    }
    return 1;
}

void tickTextureMaterialExpiry(void) {
    u32 slot;
    struct MaterialPoolEntry *next;
    struct MaterialPoolEntry *node;

    for(slot = 0; slot < gTextureSlotCount; slot++) {
        node = gTextureMaterialLists[slot];
        while (node != NULL) {
            next = node->next;
            if (node->age < 0x708U) {
                node->age++;
            } else {
                heapFreeListInsert(node->dl);
                if (node->prev != NULL) {
                    node->prev->next = node->next;
                } else {
                    gTextureMaterialLists[slot] = node->next;
                }
                if (node->next != NULL) {
                    node->next->prev = node->prev;
                }
                node->next = gMaterialPoolFreeList;
                if (gMaterialPoolFreeList != NULL) {
                    gMaterialPoolFreeList->prev = node;
                }
                node->prev = NULL;
                gMaterialPoolFreeList = node;
            }
            node = next;
        }
    }
}

extern struct DisplayListBuffer **gCurDLChunkHead;
extern struct DisplayListBuffer *gFrameDLChunkHeads[];

inline struct MaterialPoolEntry *findCachedMaterialNode(u16 slot, u32 key) {
    struct MaterialPoolEntry *node;

    if (gCurDLChunkHead == &gFrameDLChunkHeads[gFrameRenderState.frameIndex]) {
        for (node = gTextureMaterialLists[slot]; node != NULL; node = node->next) {
            if (node->key == (key & 7)) {
                if ((((node->renderMode & 0x7F) == 2) && (gCurMaterialRenderMode & 0x80)) ||
                    ((node->renderMode == node->tableRenderMode) && !(gCurMaterialRenderMode & 0x80))) {
                    node->age = 0;
                    return node;
                }
            }
        }
    }
    return NULL;
}

struct DisplayListBuffer *evictOldestMaterialNode(void) {
    u32 slot;
    struct MaterialPoolEntry *oldest;
    struct MaterialPoolEntry *node;

    oldest = NULL;
    for (slot = 0; slot < gTextureSlotCount; slot++) {
        node = gTextureMaterialLists[slot];
        while (node != NULL) {
            if ((node->age != 0) && ((oldest == NULL) || (node->age >= oldest->age))) {
                oldest = node;
            }
            node = node->next;
        }
    }
    if (oldest != NULL) {
        if (oldest->prev != NULL) {
            oldest->prev->next = oldest->next;
        } else {
            gTextureMaterialLists[oldest->textureSlot] = oldest->next;
        }
        if (oldest->next != NULL) {
            oldest->next->prev = oldest->prev;
        }
        oldest->prev = NULL;
        oldest->next = gMaterialPoolFreeList;
        if (gMaterialPoolFreeList != NULL) {
            gMaterialPoolFreeList->prev = oldest;
        }
        gMaterialPoolFreeList = oldest;
        return oldest->dl;
    } else {
        return NULL;
    }
}

inline struct MaterialPoolEntry *popMaterialNodeIntoBucket(u16 slot) {
    struct MaterialPoolEntry *node;

    node = gMaterialPoolFreeList;
    if (gMaterialPoolFreeList != NULL) {
        gMaterialPoolFreeList = gMaterialPoolFreeList->next;
        if (gMaterialPoolFreeList != NULL) {
            gMaterialPoolFreeList->prev = NULL;
        }
        node->next = gTextureMaterialLists[slot];
        if (node->next != NULL) {
            node->next->prev = node;
        }
        gTextureMaterialLists[slot] = node;
    }
    return node;
}

extern struct DisplayListBuffer **gCurDLChunkTail;
extern struct DisplayListBuffer *gFrameDLChunkTails[];

Gfx *allocOrEvictMaterialNode(Gfx *gfx, u16 id, u32 key) {
    struct DisplayListBuffer *tail;
    u8 state;
    struct MaterialPoolEntry *node;
    Gfx *savedEnd;
    Gfx *dl;
    Gfx *g;
    u32 *w;

    if (gCurDLChunkHead == &gFrameDLChunkHeads[gFrameRenderState.frameIndex]) {
        node = popMaterialNodeIntoBucket(id);
        if (node == NULL) {
            struct DisplayListBuffer *evicted = evictOldestMaterialNode();
            if (evicted != NULL) {
                heapFreeListInsert(evicted);
                node = popMaterialNodeIntoBucket(id);
            }
        }
        if (node != NULL) {
            savedEnd = gDLChunkEnd;
            gCurDLChunkHead = &node->dl;
            node->dl = NULL;
            gCurDLChunkTail = &tail;
            dl = allocateDisplayListBuffer();
            g = emitMaterialRenderStateDL(dl, id, key, &node->tableRenderMode);
            if (g >= gDLChunkEnd) {
                gSPLine3D(g, 0, 0, 0);
                g = allocateDisplayListBuffer();
            }
            w = (u32 *)g;
            *w++ = 0xB8000000;
            *w = 0;
            gDLChunkEnd = savedEnd;
            gCurDLChunkHead = &gFrameDLChunkHeads[gFrameRenderState.frameIndex];
            gCurDLChunkTail = &gFrameDLChunkTails[gFrameRenderState.frameIndex];
            node->renderMode = gCurMaterialRenderMode;
            node->alphaCompare = gAlphaCompareOn;
            node->age = 0;
            node->textureSlot = id;
            node->key = key & 7;
            if (gfx >= gDLChunkEnd) {
                gSPLine3D(gfx, 0, 0, 0);
                gfx = allocateDisplayListBuffer();
            }
            gSPDisplayList(gfx++, dl - 1);
            return gfx;
        }
    }
    return emitMaterialRenderStateDL(gfx, id, key, &state);
}

Gfx *findOrCreateMaterial(Gfx *gfx, u16 id, u32 key) {
    struct MaterialPoolEntry *mat;

    mat = findCachedMaterialNode(id, key);
    if (mat == NULL) {
        gfx = allocOrEvictMaterialNode(gfx, id, key);
    } else {
        if (gfx >= gDLChunkEnd) {
            gSPLine3D(gfx, 0, 0, 0);
            gfx = allocateDisplayListBuffer();
        }
        gSPDisplayList(gfx++, (Gfx *)mat->dl - 1);
        gCurMaterialRenderMode = mat->renderMode;
        gAlphaCompareOn = mat->alphaCompare;
    }
    return gfx;
}

u16 getTextureSlotWidth(u16 slot) {
    return gTextureDataSlots[slot].width;
}

u16 getTextureSlotHeight(u16 slot) {
    return gTextureDataSlots[slot].height;
}

s32 releaseMaterialSlot(u16 materialId) {
    u16 i;
    u16 texSlot;
    u16 type;
    s32 ret;

    if (materialId != 0) {
        type = gMaterialSlots[materialId].material_type;
        if (type != 0) {
            gMaterialSlots[materialId].material_type = 0;
            if (type & 1) {
                texSlot = gMaterialSlots[materialId].textureSlot;
                for (i = 0; i < gFrameRenderState.nMats; i++) {
                    if (!((gMaterialSlots[i].material_type == 0) || (gMaterialSlots[i].textureSlot != texSlot))) return 1;
                }
                freeTextureDataSlot(texSlot);
                return 1;
            }
            ret = 1;
        } else {
            ret = 0;
        }
    } else {
        ret = 0;
    }
    return ret;
}

s32 initTextureMaterialPools(void) {
    s32 i;
    u16 *nMats;
    u16 slotCount, tlutSlotCount;

    slotCount = gTextureSlotCount;
    tlutSlotCount = gTextureTlutSlotCount;
    gTextureSlotCount = slotCount;
    gTextureTlutSlotCount = tlutSlotCount;
    gTextureDataSlots = rs_malloc(gTextureSlotCount * 9 * sizeof(struct TextureDataSlot*), 0U);
    gTextureTluts = rs_malloc(gTextureTlutSlotCount * sizeof(u16*), 0U);
    gTextureMaterialLists = rs_malloc(gTextureSlotCount * sizeof(struct MaterialPoolEntry*), 0U);
    for (i = 0; i < gTextureSlotCount; i++) {
        gTextureDataSlots[i].format = 0;
    }
    for (i = 0; i < gTextureTlutSlotCount; i++) {
        gTextureTluts[i] = 0;
    }
    gTextureArenaNext = gTextureArenaStart;
    gTlutArenaLow = gTextureArenaEnd;
    rs64_gfx_clear_texture_tags();
    buildMaterialFreeList();
    nMats = &gFrameRenderState.nMats; // ???
    for (i = 1; i < *nMats; i++) {
        gMaterialSlots[i].material_type = 0;
    }
    return 1;
}

s32 getTextureDimsBySlot(u16 materialId, u16 *width, u16 *height) {
    u32 texSlot;

    if (gMaterialSlots[materialId].material_type & 1) {
        texSlot = gMaterialSlots[materialId].textureSlot;
        *width = gTextureDataSlots[texSlot].width;
        *height = gTextureDataSlots[texSlot].height;
        return 1;
    } else {
        return 0;
    }
}

struct MaterialParams {
    f32 misc_float;
    f32 one;
    u32 zero;
    u8  alwaysa;
    u8  pad[3];
}; // size 0x10

extern f32 D_main_800009F0; // 1.0f in this file's .rodata

u16 parseHmtMaterials(s32 slot, struct material_entry *mat, struct texture_entry *tex, u8 initParams, u8 reuseTexture) {
    u16 texIndex;

    if ((slot != gFrameRenderState.nMats) & (slot != 0xFFFF)) {
        if (initParams != 0) {
            mat->misc_float = D_main_800009F0;
            mat->one = D_main_800009F0;
            mat->zero = 0;
            mat->alwaysa = 0;
            mat->material_type = 2;
        }
        if (tex != NULL) {
            texIndex = loadTextureToMemory(tex->pixel_offsets, tex->plte_offset, tex->width, tex->height,
                                           tex->flags_type, tex->one, tex->bit_depth,
                                           reuseTexture ? gMaterialSlots[slot].textureSlot : 0xFFFF,
                                           &tex->transparency_color, tex->texture_name_offset);
            if (texIndex == 0xFFFF) {
                return 0xFFFF;
            }
            mat->texture_index = texIndex;
            mat->material_type |= 1;
        }
        if (gMaterialParamsTable != NULL) {
            ((struct MaterialParams *)gMaterialParamsTable)[slot] = *(struct MaterialParams *)&mat->misc_float;
        }
        if (gMaterialNames != NULL) {
            rs_strncpy((char *)gMaterialNames + slot * 16, (char *)mat->material_name, 16);
        }
        gMaterialSlots[slot].material_type = mat->material_type;
        gMaterialSlots[slot].textureSlot = mat->texture_index;
        return slot;
    }
    return 0xFFFF;
}

u16 registerHmtTextureInTable(struct material_entry *mat, struct texture_entry *tex, u8 initParams) {
    s32 slot;
    struct gMaterialSlots *entry;

    for (slot = 0; slot < gFrameRenderState.nMats; slot++) {
        entry = &gMaterialSlots[slot];
        if (entry->material_type == 0) break;
    }
    return parseHmtMaterials(slot, mat, tex, initParams, 0U);
}

struct TexDims {
    s16 width;
    s16 height;
};

u16 reloadMaterialSlot(u16 slot, struct material_entry *mat, struct texture_entry *tex, u8 initParams) {
    struct TexDims dims;
    u16 type;
    u16 w, h;
    u32 fmt;

    type = gMaterialSlots[slot].material_type;
    if (type == 0) {
        return 0xFFFF;
    }
    if (type & 1) {
        if (tex != NULL) {
            w = gTextureDataSlots[gMaterialSlots[slot].textureSlot].width;
            h = gTextureDataSlots[gMaterialSlots[slot].textureSlot].height;
            dims.width = w;
            dims.height = h;
            if (dims.width == (s16)tex->width && dims.height == (s16)tex->height) {
                fmt = tex->flags_type;
                if (fmt == textureFormatToImageType(gTextureDataSlots[gMaterialSlots[slot].textureSlot].format)) {
                    return parseHmtMaterials(slot, mat, tex, initParams, 1);
                }
            }
        }
    } else if (tex == NULL) {
        return parseHmtMaterials(slot, mat, tex, initParams, 0);
    }
    if ((u8)releaseMaterialSlot(slot) == 0) {
        return 0xFFFF;
    }
    return parseHmtMaterials(slot, mat, tex, initParams, 0);
}


u16 findTextureByName(char *name) {
    u16 i;
    u16 type;

    for (i = 0; i < gFrameRenderState.nMats; i++) {
        type = gMaterialSlots[i].material_type;
        if (type != 0) {
            if (gMaterialNames != NULL) {
                if (type & 2) {
                    if (rs_strncmp((char *)gMaterialNames + i * 16, name, 16) == 0) {
                        return i;
                    }
                } else {
                    if (rs_strncmp(gTextureDataSlots[gMaterialSlots[i].textureSlot].texture_name, name, 16) == 0) {
                        return i;
                    }
                }
            } else if (type & 1) {
                if (rs_strncmp(gTextureDataSlots[gMaterialSlots[i].textureSlot].texture_name, name, 16) == 0) {
                    return i;
                }
            }
        }
    }
    return 0xFFFF;
}

s32 copyTextureDescriptorWithData(u16 materialId, struct TextureDescriptor *desc, u8 **buf) {
    u16 idx;

    if (gMaterialSlots[materialId].material_type & 1) {
        idx = gMaterialSlots[materialId].textureSlot;
        desc->id = materialId;
        desc->size = gTextureDataSlots[idx].texture_size;
        desc->data = gTextureDataSlots[idx].texture_data;
        desc->transColor = *(struct TexBytes4 *)&gTextureDataSlots[idx].transColor;
        desc->format = textureFormatToImageType(gTextureDataSlots[idx].format);
        if (*buf == NULL) {
            *buf = rs_malloc(desc->size, 0);
            if (*buf == NULL) {
                return 0;
            }
            desc->ownsData = 1;
        } else {
            desc->ownsData = 0;
        }
        memcpy(buf, desc->data, desc->size);
        return 1;
    }
    return 0;
}

s32 fillTextureDescriptorNoCopy(u16 materialId, struct TextureDescriptor *desc) {
    u16 idx;

    if (gMaterialSlots[materialId].material_type & 1) {
        idx = gMaterialSlots[materialId].textureSlot;
        desc->id = materialId;
        desc->size = gTextureDataSlots[idx].texture_size;
        desc->data = gTextureDataSlots[idx].texture_data;
        desc->transColor = *(struct TexBytes4 *)&gTextureDataSlots[idx].transColor;
        desc->format = textureFormatToImageType(gTextureDataSlots[idx].format);
        desc->ownsData = 0;
        return 1;
    }
    return 0;
}


s32 loadAndDecodeTexture(struct TextureDescriptor *desc, u8 **buf, u8 *pixels, u8 *pal) {
    u16 fmt;
    s16 idx;
    u16 width;
    u16 height;
    u8 lod;
    u8 *next;
    u8 *data;

    if (*buf == NULL) {
        *buf = rs_malloc(desc->size, 0);
        if (*buf == NULL) {
            return 0;
        }
        desc->ownsData = 1;
    } else {
        desc->ownsData = 0;
    }
    idx = gMaterialSlots[desc->id].textureSlot;
    data = *buf;
    fmt = desc->format;
    lod = gTextureDataSlots[idx].subImageShift;
    width = gTextureDataSlots[idx].width;
    height = gTextureDataSlots[idx].height;
    next = parseImageFile(data, fmt, width, height, gTextureDataSlots[idx].levels, pixels, &desc->transColor);
    if (fmt & 0x800) {
        parseImageFile(next, 4, width >> lod, height >> lod, 1, pixels + 4, NULL);
    } else if (fmt & 0x400) {
        parseImageFile(next, 5, width >> lod, height >> lod, 1, pixels + 4, NULL);
    }
    allocTextureTlutBlock(gTextureDataSlots[idx].tlutSlot, pal, desc->format, (u8 *)&desc->transColor);
    return 1;
}

s32 uploadTextureDescriptorData(struct TextureDescriptor *desc, u8 *data) {
    if (gMaterialSlots[desc->id].material_type & 1) {
        memcpy(desc->data, data, desc->size);
        if (desc->ownsData & 1) {
            rs_free(data);
        }
        return 1;
    }
    return 0;
}

u8 *getTextureDataByMaterialId(u16 materialId) {
    return gTextureDataSlots[gMaterialSlots[materialId].textureSlot].texture_data;
}

s32 returnOne_80023334(u16 id UNUSED, void *data UNUSED) {
    return 1;
}

u16 *getTextureTlutEntry(u16 tlutSlot) {
    return gTextureTluts[tlutSlot];
}

s32 returnOne_8002335C(u16 id UNUSED, void *data UNUSED) {
    return 1;
}

u16 getMaterialTlutSlot(u16 materialId) {
    if (gMaterialSlots[materialId].material_type & 1) {
        return gTextureDataSlots[gMaterialSlots[materialId].textureSlot].tlutSlot;
    } else {
        return 0xFFFF;
    }
}

u16 texPackTlutAtAllocSlot(u8 *src, u8 fmt, u8 alpha, u8 *trans) {
    u16 flags;

    flags = fmt != 0x10;
    if (trans != NULL) {
        flags |= 0x4000;
    }
    if (alpha != 0) {
        flags |= 0x8000;
    }
    return allocTextureTlutBlock(0xFFFF, src, flags, trans);
}

u16 texPackTlutSlotOrAlloc(u16 slot, u8 *src, u8 fmt, u8 alpha, u8 *trans) {
    u16 flags;

    flags = fmt != 0x10;
    if (trans != NULL) {
        flags |= 0x4000;
    }
    if (alpha != 0) {
        flags |= 0x8000;
    }
    return allocTextureTlutBlock(slot, src, flags, trans);
}

s32 texPackTlutAtIndex(u16 tlutSlot, u8 *colors, u8 start, u8 count, u8 hasAlpha, u8 *trans) {
    u8 *src;
    u16 flags;
    u16 transFlag;

    transFlag = (trans != NULL) ? 0x4000 : 0;
    flags = transFlag;
    if (hasAlpha != 0) {
        src = colors + start * 4;
        flags = transFlag | 0x8000;
    } else {
        src = colors + start * 3;
    }
    packTlutEntriesRgba5551(&gTextureTluts[tlutSlot][start], flags, src, count, trans);
    return 1;
}

s32 unpackTlutToRgbaBytes(u16 tlutSlot, u8 *dst, u8 start, u8 count, u8 withAlpha) {
    s32 i;
    u16 *tlut;
    u32 entry;
    u8 c;
    u8 *alphaOut;
    u16 raw, alpha;

    tlut = &gTextureTluts[tlutSlot][start];
    if (withAlpha != 0) {
        for (i =0; i < count; i++) {
            entry = tlut[i];
            c = entry >> 0xB;
            *dst++ = (c << 3) | (c >> 2);

            c = (entry >> 6) & 0x1F;
            *dst++ = (c << 3) | (c >> 2);

            entry >>= 1;
            entry &= 0x1F;
            c = entry << 3;
            entry >>= 2;
            *dst++ = c | entry;

            alphaOut = dst++;
            raw = tlut[i];
            alpha = raw;
            alpha &= 1;
            *alphaOut = -alpha;
        }
    } else {
        for (i =0; i < count; i++) {
            entry = tlut[i];
            c = entry >> 0xB;
            *dst++ = (c << 3) | (c >> 2);

            c = (entry >> 6) & 0x1F;
            *dst++ = (c << 3) | (c >> 2);

            entry >>= 1;
            entry &= 0x1F;
            c = entry << 3;
            entry >>= 2;
            *dst++ = c | entry;
        }
    }
    return 1;
}

s32 rotateTlutEntries(u16 tlutSlot, u8 start, u8 count, s8 direction) {
    u16 saved;
    u16 i;
    u16 *tlut;

    tlut = gTextureTluts[tlutSlot];
    if (direction < 0) {
        saved = tlut[start];
        for (i = start + 1; i < start + count; i++) {
            tlut[i - 1] = tlut[i];
        }
        tlut[i - 1] = saved;
    } else {
        // ???
        saved = tlut[i = (start + count) - 1];
        for (; i > start; i--) {
            tlut[i] = tlut[i - 1];
        }
        tlut[i] = saved;
    }
    return 1;
}

s32 getTextureArenaFreeBytes(void) {
    return gTlutArenaLow - gTextureArenaNext;
}

INCLUDE_ASM("asm/nonmatchings/main/texture_loader", fake_func_80023968);

INCLUDE_RODATA("asm/nonmatchings/main/texture_loader", D_main_800009F0);
