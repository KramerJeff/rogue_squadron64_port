#include "main/voice_subtitles.c"

#include <stddef.h>

#include "main/scene_slot_types.h"

_Static_assert(offsetof(struct subtitle_owner, head) == offsetof(struct SceneViewCamera, lateList), "subtitle owner list is the camera late list");
_Static_assert(offsetof(struct subtitle_owner, viewWidth) == offsetof(struct SceneViewCamera, width), "subtitle owner width");
_Static_assert(offsetof(struct subtitle_owner, viewHeight) == offsetof(struct SceneViewCamera, height), "subtitle owner height");
