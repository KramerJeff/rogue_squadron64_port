#include "menu_overlay/hangar_scene.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct HangarModel, objectEntry);
RS64_SAME_FIELD(struct MeshInstance, lodDistances, struct HangarModel, lodDistances);
RS64_SAME_PLACE(struct MeshInstance, meshdef0, struct HangarModel, link);

RS64_SAME_PLACE(struct HangarNode, link, struct ShadowHob, nextMeshdef0);
RS64_SAME_FIELD(struct HangarNode, link.prev, struct ShadowHob, prevMeshdef0);

RS64_SAME_FIELD(struct HangarSongCmd, handle, struct SongCmd, seqId1);
RS64_SAME_FIELD(struct HangarSongCmd, song, struct SongCmd, arr2);

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct HangarView, head);
RS64_SAME_FIELD(struct SceneViewCamera, lights, struct HangarView, lights);
RS64_SAME_FIELD(struct SceneViewCamera, lateList, struct HangarView, late);
RS64_SAME_FIELD(struct SceneViewCamera, earlyList, struct HangarView, early);
RS64_SAME_FIELD(struct SceneViewCamera, width, struct HangarView, width);
RS64_SAME_FIELD(struct SceneViewCamera, height, struct HangarView, height);
RS64_SAME_FIELD(struct SceneViewCamera, centerX, struct HangarView, centerX);
RS64_SAME_FIELD(struct SceneViewCamera, centerY, struct HangarView, centerY);
RS64_SAME_FIELD(struct SceneViewCamera, fov, struct HangarView, fov);
RS64_SAME_FIELD(struct SceneViewCamera, nearPlane, struct HangarView, nearPlane);
RS64_SAME_FIELD(struct SceneViewCamera, farPlane, struct HangarView, farPlane);
RS64_SAME_FIELD(struct SceneViewCamera, mtx, struct HangarView, mtx);
