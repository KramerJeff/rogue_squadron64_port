#include "menu_overlay/bridge_level_select.c"
#include "layout_check.h"

RS64_SAME_PLACE(struct MeshInstance, meshdef0, struct MeshListObj, node);

RS64_SAME_PLACE(struct MeshListNode, next, struct bridge_mini_hob, mini_meshdef0);

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct BridgeRenderCtx, head);
RS64_SAME_FIELD(struct SceneViewCamera, lights, struct BridgeRenderCtx, lights);
RS64_SAME_FIELD(struct SceneViewCamera, lateList, struct BridgeRenderCtx, late);
