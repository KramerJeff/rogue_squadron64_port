#include "menu_overlay/intro_crawl.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct UnkModelViewerView, scene);
RS64_SAME_FIELD(struct SceneViewCamera, lights, struct UnkModelViewerView, lights);
RS64_SAME_FIELD(struct SceneViewCamera, lateList, struct UnkModelViewerView, lateList);
RS64_SAME_FIELD(struct SceneViewCamera, earlyList, struct UnkModelViewerView, earlyList);
RS64_SAME_FIELD(struct SceneViewCamera, width, struct UnkModelViewerView, width);
RS64_SAME_FIELD(struct SceneViewCamera, height, struct UnkModelViewerView, height);
RS64_SAME_FIELD(struct SceneViewCamera, centerX, struct UnkModelViewerView, centerX);
RS64_SAME_FIELD(struct SceneViewCamera, centerY, struct UnkModelViewerView, centerY);
RS64_SAME_FIELD(struct SceneViewCamera, fov, struct UnkModelViewerView, fov);
RS64_SAME_FIELD(struct SceneViewCamera, nearPlane, struct UnkModelViewerView, nearPlane);
RS64_SAME_FIELD(struct SceneViewCamera, farPlane, struct UnkModelViewerView, farPlane);
RS64_SAME_FIELD(struct SceneViewCamera, mtx, struct UnkModelViewerView, invMtx);

RS64_SAME_FIELD(struct UnkCrawlLists, meshList, struct UnkTextMesh, m.unk10);
RS64_SAME_FIELD(struct UnkCrawlLists, faceGroupList, struct UnkTextMesh, m.facegroup_pointer);

RS64_SAME_FIELD(struct meshdef0_inner, meshdef1_pointer, struct UnkCrawlLists, meshList);

RS64_SAME_PLACE(struct UnkCrawlNode, next, struct UnkGlyphFace, grp);

RS64_SAME_PLACE(struct UnkCrawlNode, next, struct UnkTextMesh, m);

RS64_SAME_FIELD(struct meshdef0_inner, meshdef1_pointer, struct UnkMeshListOwner, lines);

RS64_SAME_FIELD(struct meshdef0_inner, meshdef1_pointer, struct UnkModelViewer, lines);

RS64_SAME_PLACE(struct meshdef0_inner, next_meshdef0_pointer, struct UnkTextMesh, m);
