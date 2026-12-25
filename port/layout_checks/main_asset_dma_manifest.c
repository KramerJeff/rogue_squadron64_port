#include "main/asset_dma_manifest.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct AssetRequest, type, struct asset_load, type);
RS64_SAME_FIELD(struct AssetRequest, active, struct asset_load, active);
RS64_SAME_FIELD(struct AssetRequest, msg, struct asset_load, msg);
RS64_SAME_FIELD(struct AssetRequest, flags, struct asset_load, flags);
RS64_SAME_FIELD(struct AssetRequest, dmaSlot, struct asset_load, slot);
RS64_SAME_FIELD(struct AssetRequest, stream, struct asset_load, stream);
RS64_SAME_FIELD(struct AssetRequest, buf, struct asset_load, buf);
RS64_SAME_PLACE(struct AssetRequest, loadState, struct asset_load, unk4C);

RS64_SAME_FIELD(struct ServiceMessage, flagtype, struct svc_reply, flag);

RS64_SAME_FIELD(struct ServiceMessage, flagtype, struct svc_request, flag);
RS64_SAME_FIELD(struct ServiceMessage, serial, struct svc_request, serial);
RS64_SAME_FIELD(struct ServiceMessage, sendFlags, struct svc_request, sendFlags);
RS64_SAME_FIELD(struct ServiceMessage, replyQueue, struct svc_request, replyQueue);
RS64_SAME_FIELD(struct ServiceMessage, result, struct svc_request, result);
RS64_SAME_FIELD(struct ServiceMessage, next, struct svc_request, next);
RS64_SAME_FIELD(struct ServiceMessage, senderId, struct svc_request, id);
RS64_SAME_FIELD(struct ServiceMessage, source, struct svc_request, source);
RS64_SAME_FIELD(struct ServiceMessage, offset, struct svc_request, offset);
RS64_SAME_PLACE(struct ServiceMessage, size, struct svc_request, size);
RS64_SAME_FIELD(struct ServiceMessage, destination, struct svc_request, destination);

RS64_PLACE_INSIDE(struct ServiceMessage, source, __builtin_offsetof(struct asset_req, offset), struct ServiceMessage, offset);
RS64_PLACE_INSIDE(struct ServiceMessage, source, __builtin_offsetof(struct asset_req, size), struct ServiceMessage, size);
RS64_PLACE_INSIDE(struct ServiceMessage, source, __builtin_offsetof(struct asset_req, dest), struct ServiceMessage, destination);
