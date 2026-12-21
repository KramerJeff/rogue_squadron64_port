#include "mission_overlay/hud_targeting.c"

#include <stddef.h>

#include "main/scene_slot_types.h"

_Static_assert(offsetof(struct HudCam, tail) == offsetof(struct SceneViewCamera, lateList), "HUD camera late list");
_Static_assert(offsetof(struct HudCam, width) == offsetof(struct SceneViewCamera, width), "HUD camera width");
_Static_assert(offsetof(struct HudCam, height) == offsetof(struct SceneViewCamera, height), "HUD camera height");
_Static_assert(offsetof(struct HudCam, fov) == offsetof(struct SceneViewCamera, fov), "HUD camera fov");
_Static_assert(offsetof(struct HudCam, farZ) == offsetof(struct SceneViewCamera, farPlane), "HUD camera far plane");
_Static_assert(offsetof(struct HudCam, mtx) == offsetof(struct SceneViewCamera, mtx), "HUD camera matrix");
