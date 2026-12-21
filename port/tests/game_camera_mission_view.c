#include "mission_overlay/mission_flow.c"

#include <stddef.h>

#include "main/scene_slot_types.h"

_Static_assert(offsetof(struct PrimaryViewSetupView, height) == offsetof(struct SceneViewCamera, height), "mission cutscene view height");
_Static_assert(offsetof(struct PrimaryViewSetupView, fov) == offsetof(struct SceneViewCamera, fov), "mission cutscene view fov");
