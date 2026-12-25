#include "main/game_settings_save.c"
#include "main/scene_slot_types.h"
#include "layout_check.h"

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct IdleCameraArgs, scene);
RS64_SAME_FIELD(struct SceneViewCamera, lights, struct IdleCameraArgs, lights);
RS64_SAME_FIELD(struct SceneViewCamera, lateList, struct IdleCameraArgs, lateSubtitles);
RS64_SAME_FIELD(struct SceneViewCamera, earlyList, struct IdleCameraArgs, earlySubtitles);
RS64_SAME_FIELD(struct SceneViewCamera, width, struct IdleCameraArgs, width);
RS64_SAME_FIELD(struct SceneViewCamera, height, struct IdleCameraArgs, height);
RS64_SAME_FIELD(struct SceneViewCamera, centerX, struct IdleCameraArgs, centerX);
RS64_SAME_FIELD(struct SceneViewCamera, centerY, struct IdleCameraArgs, centerY);
RS64_SAME_FIELD(struct SceneViewCamera, fov, struct IdleCameraArgs, fov);
RS64_SAME_FIELD(struct SceneViewCamera, nearPlane, struct IdleCameraArgs, nearPlane);
RS64_SAME_FIELD(struct SceneViewCamera, farPlane, struct IdleCameraArgs, farPlane);
RS64_SAME_FIELD(struct SceneViewCamera, mtx, struct IdleCameraArgs, matrix);
