#include "main/animation_phase_pools.c"
#include "main/texture_loader.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct TextureDescriptor, id, struct AnimTextureDesc, id);
RS64_SAME_FIELD(struct TextureDescriptor, ownsData, struct AnimTextureDesc, ownsData);
RS64_SAME_FIELD(struct TextureDescriptor, format, struct AnimTextureDesc, format);
RS64_SAME_FIELD(struct TextureDescriptor, transColor, struct AnimTextureDesc, unk06);
RS64_SAME_FIELD(struct TextureDescriptor, size, struct AnimTextureDesc, size);
RS64_SAME_FIELD(struct TextureDescriptor, data, struct AnimTextureDesc, data);
_Static_assert(sizeof(struct TextureDescriptor) == sizeof(struct AnimTextureDesc), "AnimTextureDesc is not the size of TextureDescriptor");
