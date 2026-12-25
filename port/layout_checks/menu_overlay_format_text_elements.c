#include "menu_overlay/format_text_elements.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct BackdropTextureView, tileCount, struct TextureContext, tileCount);
RS64_SAME_FIELD(struct BackdropTextureView, uiElement, struct TextureContext, uiElement);
RS64_SAME_FIELD(struct BackdropTextureView, tileTextureIds, struct TextureContext, tileTextureIds);
RS64_SAME_FIELD(struct BackdropTextureView, flags, struct TextureContext, flags);

RS64_SAME_FIELD(struct ServiceMessage, senderId, struct FormatMsgReply, token);

RS64_SAME_PLACE(struct ServiceMessage, senderId, struct FormatMsgReq, ctx);
RS64_SAME_PLACE(struct ServiceMessage, source, struct FormatMsgReq, name);
